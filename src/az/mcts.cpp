// Follows daishogi src/az/mcts.cpp; see mcts.h for the differences.

#include "mcts.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "../movegen.h"

namespace az {

using namespace tenjiku;

int exactResult(const Position& pos) {
  const Color us = pos.sideToMove;
  const int mine = pos.royals(us), theirs = pos.royals(~us);
  if (mine == 0 && theirs == 0) return 2;
  if (mine == 0) return 0;
  if (theirs == 0) return 1;
  if (generateLegal(pos).empty()) return 0;
  if (canWinAtOnce(pos)) return 1;
  if (isMated(pos)) return 0;
  return -1;
}

namespace {

int occurrences(uint64_t hash, const std::vector<uint64_t>& gameHashes,
                const std::vector<uint64_t>& hashPath, uint64_t rootHash) {
  return static_cast<int>(std::count(gameHashes.begin(), gameHashes.end(), hash) +
                          std::count(hashPath.begin(), hashPath.end(), hash)) +
         (hash == rootHash ? 1 : 0);
}

float terminalValue(int t) { return t == 2 ? 0.5f : (t == 1 ? 1.0f : 0.0f); }

}  // namespace

Mcts::Mcts(MctsConfig cfg) : cfg_(cfg) {
  if (!std::isfinite(cfg_.rootPolicyTemperature) || cfg_.rootPolicyTemperature <= 0.f)
    throw std::invalid_argument("root policy temperature must be finite and positive");
}

uint64_t Mcts::realKey(const Position& pos) const {
  return gameKey(rootFlipped_ ? pos.flipped() : pos);
}

int Mcts::newNode() {
  arena_.emplace_back();
  return static_cast<int>(arena_.size()) - 1;
}

bool Mcts::rootMate(MateAnswer& out) {
  if (cfg_.rootMateNodes == 0) return false;
  int plyBudget = std::min(cfg_.rootMatePly, cfg_.maxPlyCap - gamePly_);
  while (plyBudget > 0 && gamePly_ + mateHorizon(plyBudget) > cfg_.maxPlyCap) --plyBudget;
  if (plyBudget < 3) return false;
  if (!mate_) mate_ = std::make_unique<MateSolver>(4);
  mate_->setMaxPly(plyBudget);
  out = mate_->solve(rootPos_, cfg_.rootMateNodes, true);
  if (out.result != MateResult::kMate || out.pv.empty()) return false;
  // A fourth occurrence would end the game before the mate.
  std::vector<uint64_t> seen{rootKey_};
  Position p = rootPos_;
  for (const Move& m : out.pv) {
    p.apply(m);
    const uint64_t k = realKey(p);
    if (std::count(gameHashes_.begin(), gameHashes_.end(), k) + std::count(seen.begin(), seen.end(), k) >= 3)
      return false;
    seen.push_back(k);
  }
  return true;
}

void Mcts::fillNode(int nodeIdx, const Position&, const std::vector<Move>& legal,
                    const std::vector<int>& indices, const std::vector<float>& logits, const float* wdl) {
  Node& node = arena_[nodeIdx];
  if (node.evaluated) return;  // duplicate leaves can occur within a batch
  {
    const float mx = std::max(wdl[0], std::max(wdl[1], wdl[2]));
    const float e0 = std::exp(wdl[0] - mx), e1 = std::exp(wdl[1] - mx), e2 = std::exp(wdl[2] - mx);
    const float s = e0 + e1 + e2;
    node.wdl = {{e0 / s, e1 / s, e2 / s}};
    node.leafValue = (e0 + 0.5f * e1) / s;
  }
  std::vector<float> p(legal.size());
  float maxLogit = -1e30f;
  for (size_t i = 0; i < legal.size(); ++i) {
    p[i] = nodeIdx == root_ ? logits[i] / cfg_.rootPolicyTemperature : logits[i];
    maxLogit = std::max(maxLogit, p[i]);
  }
  float sum = 0.f;
  for (float& x : p) sum += (x = std::exp(x - maxLogit));
  node.edges.resize(legal.size());
  for (size_t i = 0; i < legal.size(); ++i) {
    node.edges[i].move = legal[i];
    node.edges[i].policyIndex = indices[i];
    node.edges[i].prior = p[i] / sum;
  }
  node.evaluated = true;
}

int Mcts::pickChild(int nodeIdx, bool isRoot) const {
  const Node& node = arena_[nodeIdx];
  const int parentN = std::max(1, node.visits);
  const float c = (isRoot ? cfg_.cInitRoot : cfg_.cInit) +
                  std::log((parentN + (isRoot ? cfg_.cBaseRoot : cfg_.cBase) + 1) /
                           (isRoot ? cfg_.cBaseRoot : cfg_.cBase));
  const float sqrtN = std::sqrt(static_cast<float>(parentN));
  float visitedMass = 0.f, sumW = 0.f;
  int32_t sumN = 0;
  for (const Edge& e : node.edges) {
    if (e.n > 0) visitedMass += e.prior;
    sumW += e.w;
    sumN += e.n;
  }
  const float parentQ = sumN > 0 ? sumW / sumN : 0.5f;
  const float fpu = parentQ - (isRoot ? cfg_.fpuReductionRoot : cfg_.fpuReduction) * std::sqrt(visitedMass);
  int best = -1;
  float bestScore = -1e30f;
  for (size_t i = 0; i < node.edges.size(); ++i) {
    const Edge& e = node.edges[i];
    if (isRoot && e.child >= 0 && arena_[e.child].excludedAtRoot) continue;
    const float q = e.n + e.inflight > 0 ? e.w / (e.n + e.inflight) : fpu;
    const float score = q + c * e.prior * sqrtN / (1 + e.n + e.inflight);
    if (score > bestScore) {
      bestScore = score;
      best = static_cast<int>(i);
    }
  }
  return best;
}

Mcts::Descent Mcts::descend() {
  Descent d;
  d.pos = rootPos_;
  int nodeIdx = root_;
  for (;;) {
    Node& node = arena_[nodeIdx];
    if (node.terminal >= 0) {
      d.leaf = nodeIdx;
      d.value = node.leafValue;
      return d;
    }
    if (!node.evaluated) {  // queued for evaluation already in this batch
      d.leaf = nodeIdx;
      d.needsEval = true;
      return d;
    }
    const int ei = pickChild(nodeIdx, nodeIdx == root_);
    Edge& e = node.edges[ei];
    ++e.inflight;
    ++e.n;
    ++node.visits;
    d.path.emplace_back(nodeIdx, ei);
    d.pos.apply(e.move);
    const uint64_t h = realKey(d.pos);
    const int ply = gamePly_ + static_cast<int>(d.hashPath.size()) + 1;
    if (e.child < 0) {
      const int child = newNode();
      arena_[nodeIdx].edges[ei].child = child;  // the arena may have grown
      int t = exactResult(d.pos);
      if (t < 0 && ply >= cfg_.maxPlyCap) t = 2;
      if (t < 0 && occurrences(h, gameHashes_, d.hashPath, rootKey_) >= 1) t = 2;  // early cutoff
      d.hashPath.push_back(h);
      Node& c = arena_[child];
      if (t >= 0) {
        c.terminal = static_cast<int8_t>(t);
        c.leafValue = terminalValue(t);
        c.evaluated = true;
        d.leaf = child;
        d.value = c.leafValue;
        return d;
      }
      d.leaf = child;
      d.needsEval = true;
      return d;
    }
    d.hashPath.push_back(h);
    nodeIdx = e.child;
  }
}

void Mcts::backup(const Descent& d) {
  float v = 1.f - d.value;  // the last edge leads into the leaf
  for (auto it = d.path.rbegin(); it != d.path.rend(); ++it) {
    Edge& e = arena_[it->first].edges[it->second];
    --e.inflight;
    e.w += v;
    v = 1.f - v;
  }
}

void Mcts::runBatch(Evaluator& eval) {
  std::vector<Descent> batch;
  batch.reserve(cfg_.batchSize);
  for (int i = 0; i < cfg_.batchSize; ++i) batch.push_back(descend());
  std::vector<int> want;
  for (int i = 0; i < static_cast<int>(batch.size()); ++i)
    if (batch[i].needsEval) want.push_back(i);
  if (!want.empty()) {
    const int n = static_cast<int>(want.size());
    std::vector<float> planes(size_t(n) * kNumPlanes * kBoard), wdl(size_t(n) * 3);
    std::vector<std::vector<int>> indices(n);
    std::vector<std::vector<float>> logits(n);
    std::vector<std::vector<Move>> legal(n);
    for (int j = 0; j < n; ++j) {
      const Descent& d = batch[want[j]];
      const uint64_t key = realKey(d.pos);
      const int repCount = static_cast<int>(std::count(gameHashes_.begin(), gameHashes_.end(), key));
      encodePosition(d.pos, repCount, gamePly_ + static_cast<int>(d.hashPath.size()),
                     planes.data() + size_t(j) * kNumPlanes * kBoard);
      legal[j] = generateLegal(d.pos);
      for (const Move& m : legal[j]) indices[j].push_back(canonicalIndex(d.pos, m));
    }
    eval.evaluate(n, planes.data(), indices, logits, wdl.data());
    for (int j = 0; j < n; ++j)
      fillNode(batch[want[j]].leaf, batch[want[j]].pos, legal[j], indices[j], logits[j], wdl.data() + 3 * j);
  }
  for (Descent& d : batch) {
    if (d.needsEval) d.value = arena_[d.leaf].leafValue;
    backup(d);
  }
}

SearchResult Mcts::search(const Position& root, bool rootFlipped, const std::vector<uint64_t>& gameHashes,
                          int gamePly, Evaluator& eval, std::mt19937_64& rng) {
  arena_.clear();
  gameHashes_ = gameHashes;
  gamePly_ = gamePly;
  rootPos_ = root;
  rootFlipped_ = rootFlipped;
  rootKey_ = realKey(rootPos_);
  SearchResult res;
  const std::vector<Move> legal = generateLegal(rootPos_);
  if (legal.empty() || rootPos_.royals(Sente) == 0 || rootPos_.royals(Gote) == 0) return res;
  std::vector<int> indices;
  for (const Move& m : legal) indices.push_back(moveToIndex(m));

  // Classify every root move by the rules.
  // A move that ends the game with a win comes first; otherwise a move
  // after which the opponent is mated (it wins on the next move).
  std::vector<int> childTerm(legal.size());
  int winNow = -1, mateInOne = -1, losing = 0;
  for (size_t i = 0; i < legal.size(); ++i) {
    Position c = rootPos_;
    c.apply(legal[i]);
    childTerm[i] = exactResult(c);  // the opponent's view
    if (childTerm[i] == 0) {
      int& slot = c.royals(Gote) == 0 ? winNow : mateInOne;
      if (slot < 0) slot = static_cast<int>(i);
    }
    losing += childTerm[i] == 1;
  }
  const int winning = winNow >= 0 ? winNow : mateInOne;
  auto oneHot = [&](int chosen) {
    res.bestMove = legal[chosen];
    for (size_t i = 0; i < legal.size(); ++i) res.policy.emplace_back(indices[i], int(i) == chosen ? 1.f : 0.f);
    res.rootQ = res.rootValue = 1.f;
  };
  if (winning >= 0) {
    res.immediateWin = true;
    oneHot(winning);
    return res;
  }
  MateAnswer mate;
  if (rootMate(mate)) {
    res.provenMate = true;
    res.mateLength = mate.matePly;
    res.mateNodes = mate.nodes;
    oneHot(static_cast<int>(std::find(legal.begin(), legal.end(), mate.pv.front()) - legal.begin()));
    return res;
  }
  res.excludedMoves = losing;
  res.allLose = losing == static_cast<int>(legal.size());

  root_ = newNode();
  {
    std::vector<float> planes(kNumPlanes * kBoard), wdl(3);
    const int repCount = static_cast<int>(std::count(gameHashes_.begin(), gameHashes_.end(), rootKey_));
    encodePlanes(rootPos_, repCount, gamePly_, planes.data());
    std::vector<std::vector<int>> idx{indices};
    std::vector<std::vector<float>> logits(1);
    eval.evaluate(1, planes.data(), idx, logits, wdl.data());
    fillNode(root_, rootPos_, legal, indices, logits[0], wdl.data());
  }
  // Children that end the game are created now; losing ones are excluded
  // from the search unless every move loses.
  for (size_t i = 0; i < legal.size(); ++i) {
    if (childTerm[i] < 0) continue;
    const int child = newNode();
    Node& c = arena_[child];
    c.terminal = static_cast<int8_t>(childTerm[i]);
    c.leafValue = terminalValue(childTerm[i]);
    c.evaluated = true;
    c.excludedAtRoot = childTerm[i] == 1 && !res.allLose;
    arena_[root_].edges[i].child = child;
  }
  // Forbidden moves are excluded too, unless that would leave no move.
  auto isForbidden = [&](size_t i) {
    return childTerm[i] < 0 && std::find(rootForbidden.begin(), rootForbidden.end(), legal[i]) != rootForbidden.end();
  };
  bool keepsOne = false;
  for (size_t i = 0; i < legal.size(); ++i) keepsOne |= childTerm[i] != 1 && !isForbidden(i);
  for (size_t i = 0; i < legal.size() && keepsOne && !res.allLose; ++i) {
    if (!isForbidden(i)) continue;
    const int child = newNode();  // never visited: pickChild skips it
    arena_[child].excludedAtRoot = true;
    arena_[root_].edges[i].child = child;
  }
  Node& rootNode = arena_[root_];
  if (cfg_.rootNoise) {
    std::gamma_distribution<float> gamma(cfg_.dirichletAlpha, 1.0f);
    std::vector<float> noise(rootNode.edges.size());
    float sum = 0.f;
    for (float& x : noise) sum += (x = gamma(rng));
    if (sum > 0.f)
      for (size_t i = 0; i < noise.size(); ++i)
        rootNode.edges[i].prior =
            (1 - cfg_.dirichletEps) * rootNode.edges[i].prior + cfg_.dirichletEps * noise[i] / sum;
  }
  for (int done = 0; done < cfg_.sims; done += cfg_.batchSize) {
    if (done > 0 && cfg_.stop && cfg_.stop->load(std::memory_order_relaxed)) break;
    runBatch(eval);
  }

  const Node& r = arena_[root_];
  auto excluded = [&](const Edge& e) { return e.child >= 0 && arena_[e.child].excludedAtRoot; };
  float sumW = 0.f, priorMass = 0.f;
  int32_t sumN = 0;
  for (const Edge& e : r.edges)
    if (!excluded(e)) {
      sumW += e.w;
      sumN += e.n;
      priorMass += e.prior;
    }
  res.rootVisits = sumN;
  res.rootValue = r.leafValue;
  res.rootQ = sumN > 0 ? sumW / sumN : r.leafValue;
  const Edge* best = nullptr;
  for (const Edge& e : r.edges) {
    float p = 0.f;
    if (!excluded(e)) {
      p = sumN > 0 ? float(e.n) / sumN : (priorMass > 0.f ? e.prior / priorMass : 0.f);
      if (!best || e.n > best->n || (e.n == best->n && e.prior > best->prior)) best = &e;
    }
    res.policy.emplace_back(e.policyIndex, p);
  }
  res.bestMove = best ? best->move : legal[0];
  return res;
}

}  // namespace az
