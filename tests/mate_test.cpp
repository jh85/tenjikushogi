// Tests of the mate solver (src/mate.h) under all four option settings.
//
//  1. The fast section 10 predicates (fastInCheck, canRemoveAllRoyals,
//     isMated) equal the definitions applied literally (inCheck of
//     movegen.h: every reply is played) on positions from random games,
//     sparse positions and dense positions with tetrarchs and fire demons.
//  2. The solver's verdict equals an exhaustive search of the same model,
//     for BNS and pn/dn arithmetic, with a fresh and a reused solver: at
//     ply limit 3 on positions from the last plies of random games that
//     ended by royal capture or burning, sparse positions and mating nets
//     (tests/positions.h), and at ply limit 5 on the mating nets.
//  3. Every proved mate's PV is checked against the model step by step,
//     and at ply limit 3 every proved mate is a forced win under the full
//     game rules (every defender reply, not only escapes).
//
// Usage: mate_test [--seed N] [--games N] [--positions N] [--deep N]
//   --games: random games whose last plies are used (per setting)
//   --positions: positions for the predicate comparison (per setting)
//   --deep: mating nets, also searched at ply limit 5 (per setting)

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <map>

#include "check.h"
#include "game.h"
#include "mate.h"
#include "positions.h"

using namespace tenjiku;
using namespace tenjiku::test;

namespace {

void fail(const std::string& what, const Position& p) {
  std::printf("FAIL %s [%s]\n  %s\n", what.c_str(), optionsSummary().c_str(), toSfen(p).c_str());
  ++failures;
}

// ---- Section 10, applied literally ----

bool literalRemove(const Position& pos) {
  const Color d = ~pos.sideToMove;
  if (pos.royals(d) == 0) return false;
  for (const Move& m : generateLegal(pos)) {
    Position c = pos;
    c.apply(m);
    if (c.royals(d) == 0) return true;
  }
  return false;
}

bool literalMated(const Position& pos) {
  const Color us = pos.sideToMove;
  if (!inCheck(pos, us)) return false;
  for (const Move& m : generateLegal(pos)) {
    Position c = pos;
    c.apply(m);
    if (c.royals(us) > 0 && !inCheck(c, us)) return false;
  }
  return true;
}

void checkPredicates(const Position& p) {
  for (Color c : {Sente, Gote}) {
    ++checks;
    if (fastInCheck(p, c) != inCheck(p, c)) fail(std::string("fastInCheck ") + (c == Sente ? "sente" : "gote"), p);
  }
  ++checks;
  if (canRemoveAllRoyals(p) != literalRemove(p)) fail("canRemoveAllRoyals", p);
  ++checks;
  if (isMated(p) != literalMated(p)) fail("isMated", p);
}

// ---- Exhaustive search of the solver's model (mate.h) ----

bool andNode(const Position& pos, int ply, int maxPly, std::vector<uint64_t>& path);

bool orNode(const Position& pos, int ply, int maxPly, std::vector<uint64_t>& path) {
  const Color d = ~pos.sideToMove;
  if (canRemoveAllRoyals(pos)) return true;
  if (ply + 1 >= maxPly) return false;
  for (const Move& m : generateLegal(pos)) {
    Position c = pos;
    c.apply(m);
    if (!fastInCheck(c, d)) continue;
    if (std::find(path.begin(), path.end(), c.key()) != path.end()) continue;
    path.push_back(c.key());
    const bool win = andNode(c, ply + 1, maxPly, path);
    path.pop_back();
    if (win) return true;
  }
  return false;
}

bool andNode(const Position& pos, int ply, int maxPly, std::vector<uint64_t>& path) {
  const Color d = pos.sideToMove, a = ~d;
  std::vector<Position> escapes;
  for (const Move& m : generateLegal(pos)) {
    Position c = pos;
    c.apply(m);
    if (c.royals(d) == 0 || fastInCheck(c, d)) continue;
    if (c.royals(a) == 0) return false;  // took A's last royal
    escapes.push_back(c);
  }
  if (escapes.empty()) return true;  // mated
  if (ply + 1 >= maxPly) return false;
  for (const Position& c : escapes) {
    if (std::find(path.begin(), path.end(), c.key()) != path.end()) return false;
    path.push_back(c.key());
    const bool win = orNode(c, ply + 1, maxPly, path);
    path.pop_back();
    if (!win) return false;
  }
  return true;
}

bool bruteMate(const Position& root, int maxPly) {
  std::vector<uint64_t> path{root.key()};
  return orNode(root, 0, maxPly, path);
}

// Does A (to move) have a move that wins at once under the game rules
// (9.1, 9.2): D has no royal afterwards and A still has one?
bool winsNow(const Position& pos) {
  const Color a = pos.sideToMove, d = ~a;
  for (const Move& m : generateLegal(pos)) {
    Position c = pos;
    c.apply(m);
    if (c.royals(d) == 0 && c.royals(a) > 0) return true;
  }
  return false;
}

// A proved mate within 3 plies is a forced win under the full rules: the
// first PV move wins at once, or after it every legal reply of D either
// loses at once or allows an immediate win.
void checkFullRules(const Position& root, const std::vector<Move>& pv) {
  const Color a = root.sideToMove, d = ~a;
  Position p = root;
  p.apply(pv[0]);
  ++checks;
  if (p.royals(d) == 0) {
    if (p.royals(a) == 0) fail("mate in 1 is a draw (both royals gone)", root);
    return;
  }
  for (const Move& r : generateLegal(p)) {
    Position q = p;
    q.apply(r);
    const bool ok = (q.royals(d) == 0 && q.royals(a) > 0) || (q.royals(a) > 0 && q.royals(d) > 0 && winsNow(q));
    if (!ok) {
      fail("proved mate " + moveToUsi(pv[0]) + " is refuted by " + moveToUsi(r), root);
      return;
    }
  }
}

// The PV against the model, step by step, with the literal predicates.
void checkPv(const Position& root, const std::vector<Move>& pv, int maxPly) {
  const Color a = root.sideToMove, d = ~a;
  ++checks;
  if (pv.empty() || static_cast<int>(pv.size()) > mateHorizon(maxPly)) {
    fail("PV length " + std::to_string(pv.size()), root);
    return;
  }
  Position p = root;
  for (size_t i = 0; i < pv.size(); ++i) {
    if (!isLegal(p, pv[i])) {
      fail("PV move " + moveToUsi(pv[i]) + " illegal", root);
      return;
    }
    p.apply(pv[i]);
    if (i % 2 == 0) {
      if (p.royals(d) == 0) {
        if (i + 1 != pv.size()) fail("PV continues after the royals are gone", root);
        return;
      }
      if (!inCheck(p, d)) {
        fail("PV move " + moveToUsi(pv[i]) + " is not check", root);
        return;
      }
    } else if (p.royals(d) == 0 || inCheck(p, d)) {
      fail("PV reply " + moveToUsi(pv[i]) + " is not an escape", root);
      return;
    }
  }
  if (!(p.sideToMove == d && literalMated(p))) fail("PV does not end in mate", root);
}

struct Tally {
  int mates[6] = {0}, longer[6] = {0}, positions[6] = {0};
};

void compare(const Position& p, int maxPly, MateSolver& reused, Tally& t) {
  const bool want = bruteMate(p, maxPly);
  ++t.positions[maxPly];
  t.mates[maxPly] += want;
  t.longer[maxPly] += want && !canRemoveAllRoyals(p);
  for (bool pndn : {false, true}) {
    MateSolver fresh(4);
    for (MateSolver* s : {&fresh, &reused}) {
      s->setMaxPly(maxPly);
      s->setPnDnArithmetic(pndn);
      const MateAnswer ans = s->solve(p, 5000000);
      ++checks;
      if (ans.result == MateResult::kUnknown && ans.nodes >= 5000000) {
        fail("node limit", p);
        continue;
      }
      if ((ans.result == MateResult::kMate) != want) {
        fail(std::string(pndn ? "pn/dn" : "bns") + (s == &fresh ? "" : " (reused)") + " ply " +
                 std::to_string(maxPly) + ": solver " + (ans.result == MateResult::kMate ? "mate" : "no mate") +
                 ", exhaustive " + (want ? "mate" : "no mate"),
             p);
        continue;
      }
      if (ans.result == MateResult::kMate) {
        checkPv(p, ans.pv, maxPly);
        if (maxPly <= 3 && s == &fresh && !pndn) checkFullRules(p, ans.pv);
      }
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  uint64_t seed = 1;
  int games = 8, positions = 300, deep = 12;
  for (int i = 1; i + 1 < argc; i += 2) {
    const std::string a = argv[i];
    const long v = std::atol(argv[i + 1]);
    if (a == "--seed") seed = static_cast<uint64_t>(v);
    else if (a == "--games") games = static_cast<int>(v);
    else if (a == "--positions") positions = static_cast<int>(v);
    else if (a == "--deep") deep = static_cast<int>(v);
    else {
      std::fprintf(stderr, "unknown option %s\n", a.c_str());
      return 2;
    }
  }
  const auto t0 = std::chrono::steady_clock::now();
  for (JumpCapture jc : {JumpCapture::Any, JumpCapture::LowerOnly})
    for (bool freeze : {true, false}) {
      setJumpCapture(jc);
      setTetrarchFreeze(freeze);
      Position start;
      parseSfen(kStartSfen, start);
      Rng rng(seed * 7919 + 5);

      // 1. Predicates.
      int predicatePositions = 0;
      for (int i = 0; i < positions; ++i) {
        checkPredicates(scatter(rng));
        checkPredicates(sparse(rng));
        predicatePositions += 2;
      }

      // 2. and 3. The solver on the last plies of random games and on
      // sparse positions.
      std::vector<Position> near;
      for (int g = 0; g < games; ++g) {
        bool cut = false;
        const Game game = playRandomGame(start, seed * 1000 + static_cast<uint64_t>(g), 0, cut);
        const auto& h = game.history();
        for (size_t k = 1; k <= 10 && k < h.size(); ++k) {
          checkPredicates(h[h.size() - 1 - k]);
          ++predicatePositions;
          near.push_back(h[h.size() - 1 - k]);
        }
      }
      for (int i = 0; i < games * 4; ++i) near.push_back(sparse(rng));
      for (int i = 0; i < deep;) {
        const Position p = mateNet(rng);
        if (canRemoveAllRoyals(p)) continue;
        checkPredicates(p);
        ++predicatePositions;
        near.push_back(p);
        ++i;
      }
      MateSolver reused(16);
      Tally t;
      for (const Position& p : near)
        if (p.royals(Sente) && p.royals(Gote)) compare(p, 3, reused, t);
      // Ply 5 on the mating nets.
      for (size_t i = near.size() - static_cast<size_t>(deep); i < near.size(); ++i) compare(near[i], 5, reused, t);
      std::printf("[%s] predicates: %d positions; ply 3: %d/%d mates (%d longer than 1 ply); "
                  "ply 5: %d/%d (%d)\n",
                  optionsSummary().c_str(), predicatePositions, t.mates[3], t.positions[3], t.longer[3], t.mates[5],
                  t.positions[5], t.longer[5]);
    }
  const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::printf("mate_test: %.1f s\n%d checks, %d failures\n", sec, checks, failures);
  return failures ? 1 : 0;
}
