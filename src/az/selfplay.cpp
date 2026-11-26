// Follows daishogi src/az/selfplay.cpp; see selfplay.h.

#include "selfplay.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <memory>
#include <random>

#include "../game.h"
#include "../mate.h"
#include "../notation.h"

namespace az {

using namespace tenjiku;

namespace {

const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64(const std::vector<uint8_t>& data) {
  std::string out;
  for (size_t i = 0; i < data.size(); i += 3) {
    uint32_t v = data[i] << 16;
    if (i + 1 < data.size()) v |= data[i + 1] << 8;
    if (i + 2 < data.size()) v |= data[i + 2];
    out += kB64[(v >> 18) & 63];
    out += kB64[(v >> 12) & 63];
    out += i + 1 < data.size() ? kB64[(v >> 6) & 63] : '=';
    out += i + 2 < data.size() ? kB64[v & 63] : '=';
  }
  return out;
}

// "win sente royal" -> "royal", "draw repetition" -> "repetition".
std::string reasonOf(const Status& st) {
  const std::string token = statusToken(st);
  return token.substr(token.rfind(' ') + 1);
}

}  // namespace

void UniformEval::evaluate(int n, const float*, const std::vector<std::vector<int>>& indices,
                           std::vector<std::vector<float>>& logits, float* wdl) {
  for (int i = 0; i < n; ++i) {
    logits[i].assign(indices[i].size(), 0.f);
    wdl[3 * i] = wdl[3 * i + 1] = wdl[3 * i + 2] = 0.f;
  }
}

Move selectSelfplayMove(const SearchResult& search, int tempPlies, int ply, std::mt19937_64& rng) {
  if (tempPlies >= 0 && ply >= tempPlies) return search.bestMove;
  std::uniform_real_distribution<float> uni(0.f, 1.f);
  const float pick = uni(rng);
  float acc = 0.f;
  for (const auto& kv : search.policy) {
    if (kv.second <= 0.f) continue;
    acc += kv.second;
    if (pick <= acc + 1e-9f) return indexToMove(kv.first);
  }
  return search.bestMove;
}

GameRecord playGame(const std::string& initialSfen, const SelfplayConfig& cfg, Evaluator& eval) {
  Position start;
  if (!parseSfen(initialSfen, start)) {
    std::fprintf(stderr, "error: bad initial SFEN\n");
    return {};
  }
  std::mt19937_64 rng(cfg.seed);
  GameRecord rec;
  rec.cfg = cfg;
  rec.initialSfen = initialSfen;
  Game game(start);
  std::vector<uint64_t> hashes;  // keys of the positions before the current one
  Mcts full(cfg.mcts);
  MctsConfig fastCfg = cfg.mcts;
  fastCfg.sims = std::max(1, cfg.fastSims);
  fastCfg.rootNoise = false;
  Mcts fast(fastCfg);
  std::uniform_real_distribution<float> coin(0.f, 1.f);
  std::vector<float> planes(kNumPlanes * kBoard);
  std::unique_ptr<MateSolver> solver;
  if (cfg.mateFilterNodes) {
    solver = std::make_unique<MateSolver>(4);
    solver->setMaxPly(cfg.mateFilterPly);
  }
  // Does playing m in the canonical position c give the opponent a proven
  // mate within the filter's ply limit?
  auto allowsMate = [&](const Position& c, const Move& m) {
    Position next = c;
    next.apply(m);
    if (exactResult(next) >= 0) return false;  // the game ends at once
    return solver->solve(next, cfg.mateFilterNodes, false).result == MateResult::kMate;
  };

  for (;;) {
    const Position& pos = game.current();
    const int plies = static_cast<int>(game.plies());
    const Status st = game.status();
    if (st.outcome != Outcome::Ongoing) {
      rec.reason = reasonOf(st);
      rec.result = st.outcome == Outcome::SenteWins ? 1 : st.outcome == Outcome::GoteWins ? -1 : 0;
      break;
    }
    if (plies >= cfg.mcts.maxPlyCap) {
      rec.reason = "plycap";
      rec.result = 0;
      break;
    }
    const bool flip = pos.sideToMove == Gote;
    const Position canon = flip ? pos.flipped() : pos;
    const uint64_t key = gameKey(pos);
    const int repCount = static_cast<int>(std::count(hashes.begin(), hashes.end(), key));
    const bool isFull = cfg.fullSearchProb >= 1.f || coin(rng) < cfg.fullSearchProb;
    Mcts& mcts = isFull ? full : fast;
    SearchResult res = mcts.search(canon, flip, hashes, plies, eval, rng);
    rec.immediateWins += res.immediateWin;
    rec.rootMates += res.provenMate;
    rec.mateNodes += res.mateNodes;
    if (res.policy.empty()) {  // no legal move; the status should have caught it
      rec.reason = "nomoves";
      rec.result = flip ? 1 : -1;
      break;
    }
    if (cfg.recordSamples && (isFull || cfg.recordFast)) {
      Sample smp;
      smp.ply = plies;
      smp.stm = pos.sideToMove;
      encodePlanes(canon, repCount, plies, planes.data());
      smp.packedPlanes.resize(kPackedBytes);
      smp.progress = packPlanes(planes.data(), smp.packedPlanes.data());
      smp.full = isFull;
      if (isFull) smp.policy = res.policy;
      smp.rootQ = res.rootQ;
      rec.samples.push_back(std::move(smp));
    }
    Move chosen = selectSelfplayMove(res, cfg.tempPlies, plies, rng);
    if (solver && !res.immediateWin && !res.provenMate && !res.allLose) {
      const Move first = chosen;
      const size_t candidates = res.policy.size() - static_cast<size_t>(res.excludedMoves);
      ++rec.filterChecks;
      while (allowsMate(canon, chosen)) {
        mcts.rootForbidden.push_back(chosen);
        if (mcts.rootForbidden.size() >= candidates) {  // every candidate allows a mate
          chosen = first;
          ++rec.filterAllUnsafe;
          break;
        }
        res = mcts.search(canon, flip, hashes, plies, eval, rng);
        chosen = selectSelfplayMove(res, cfg.tempPlies, plies, rng);
      }
      rec.filterChanged += !(chosen == first);
      mcts.rootForbidden.clear();
    }
    const Move real = flip ? flipMove(chosen) : chosen;
    rec.moves.push_back(moveToUsi(real));
    hashes.push_back(key);
    game.playUnchecked(real);
  }
  rec.finalSfen = toSfen(game.current());
  for (Sample& s : rec.samples)
    s.z = rec.result == 0 ? 0.5f : ((s.stm == 0) == (rec.result == 1) ? 1.f : 0.f);
  return rec;
}

void writeGameRecord(const GameRecord& rec, const std::string& path) {
  std::ofstream f(path + ".tmp");
  const SelfplayConfig& c = rec.cfg;
  f << "{\"rules\": {\"jump_capture\": \"" << jumpCaptureName(options().jumpCapture)
    << "\", \"tetrarch_freeze\": \"" << (options().tetrarchFreeze ? "on" : "off") << "\"},\n";
  f << " \"selfplay\": {\"sims\": " << c.sims << ", \"batch\": " << c.batchSize
    << ", \"temp_plies\": " << c.tempPlies << ", \"root_policy_temperature\": " << c.mcts.rootPolicyTemperature
    << ", \"full_search_prob\": " << c.fullSearchProb << ", \"fast_sims\": " << c.fastSims
    << ", \"noise\": " << (c.mcts.rootNoise ? "true" : "false") << ", \"record_samples\": "
    << (c.recordSamples ? "true" : "false") << ", \"dirichlet_alpha\": " << c.mcts.dirichletAlpha << ", \"ply_cap\": " << c.mcts.maxPlyCap
    << ", \"mate_nodes\": " << c.mcts.rootMateNodes << ", \"record_fast\": " << (c.recordFast ? "true" : "false")
    << ", \"mate_filter_nodes\": " << c.mateFilterNodes << ", \"mate_filter_ply\": " << c.mateFilterPly
    << ", \"seed\": " << c.seed << "},\n";
  f << " \"stats\": {\"immediate_wins\": " << rec.immediateWins << ", \"root_mates\": " << rec.rootMates
    << ", \"mate_nodes\": " << rec.mateNodes << ", \"filter_checks\": " << rec.filterChecks
    << ", \"filter_changed\": " << rec.filterChanged << ", \"filter_all_unsafe\": " << rec.filterAllUnsafe << "},\n";
  f << " \"initial\": \"" << rec.initialSfen << "\",\n \"final\": \"" << rec.finalSfen << "\",\n";
  f << " \"result\": " << rec.result << ", \"reason\": \"" << rec.reason << "\", \"plies\": " << rec.moves.size()
    << ",\n \"moves\": [";
  for (size_t i = 0; i < rec.moves.size(); ++i) f << (i ? ", " : "") << "\"" << rec.moves[i] << "\"";
  f << "],\n \"samples\": [\n";
  for (size_t i = 0; i < rec.samples.size(); ++i) {
    const Sample& s = rec.samples[i];
    f << "  {\"ply\": " << s.ply << ", \"stm\": " << s.stm << ", \"full\": " << (s.full ? "true" : "false")
      << ", \"policy\": [";
    for (size_t j = 0; j < s.policy.size(); ++j)
      f << (j ? ", " : "") << "[" << s.policy[j].first << ", " << s.policy[j].second << "]";
    f << "], \"rootq\": " << s.rootQ << ", \"z\": " << s.z << ", \"progress\": " << s.progress
      << ", \"planes\": \"" << base64(s.packedPlanes) << "\"}" << (i + 1 < rec.samples.size() ? ",\n" : "\n");
  }
  f << "]}\n";
  f.close();
  std::rename((path + ".tmp").c_str(), path.c_str());
}

}  // namespace az
