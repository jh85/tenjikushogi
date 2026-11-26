// Mate survey near the initial position with the stage 3 solver (RULES.md
// section 10). For one setting of the rule options:
//
//  1. The initial position: does Sente (to move) have a forced mate, and
//     after which of Sente's first moves does Gote have one? Each search
//     runs at ply limits 1, 3, 5, ... until it is final (mate, or no mate at
//     any length), the node limit stops it, or --initial-ply is reached.
//  2. Positions after k = 1..--max-depth plies: every position reachable in
//     k plies for k <= --exhaustive, else --walks random walks of k uniform
//     random legal plies (seeds independent of the rule options). For each:
//     is the side to move in check, can it win at once, does it have a
//     forced mate within 3 and within 5 plies, and which piece makes the
//     last move of the mating line.
//
// Usage: mate_survey [--jump-capture any|lower_only] [--tetrarch-freeze on|off]
//          [--seed N] [--walks N] [--exhaustive K] [--max-depth K]
//          [--nodes N] [--initial-ply N] [--threads N]

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "game.h"
#include "mate.h"
#include "movegen.h"
#include "notation.h"

using namespace tenjiku;

namespace {

size_t gNodes = 200000;
int gThreads = 0;

template <class F>
void parallelFor(size_t n, F f) {
  std::atomic<size_t> next{0};
  std::vector<std::thread> ts;
  const int k = gThreads > 0 ? gThreads : static_cast<int>(std::thread::hardware_concurrency());
  for (int t = 0; t < k; ++t)
    ts.emplace_back([&] {
      MateSolver solver(16);
      for (size_t i; (i = next++) < n;) f(i, solver);
    });
  for (auto& t : ts) t.join();
}

// One search, classified.
struct Verdict {
  enum Kind { Mate, NoMateFinal, NoMateWithin, NodeLimit } kind = NodeLimit;
  std::vector<Move> pv;
  uint64_t nodes = 0;
};

Verdict search(MateSolver& s, const Position& p, int ply) {
  s.setMaxPly(ply);
  const MateAnswer a = s.solve(p, gNodes);
  Verdict v;
  v.nodes = a.nodes;
  v.pv = a.pv;
  if (a.result == MateResult::kMate) v.kind = Verdict::Mate;
  else if (a.result == MateResult::kNoMate) v.kind = Verdict::NoMateFinal;
  else v.kind = a.nodeLimitReached ? Verdict::NodeLimit : Verdict::NoMateWithin;
  return v;
}

std::string join(const std::vector<Move>& pv) {
  std::string r;
  for (const Move& m : pv) r += (r.empty() ? "" : " ") + moveToUsi(m);
  return r;
}

// Iterative deepening over odd ply limits until the answer is final.
struct Deep {
  Verdict last;
  int ply = 0;  // the limit of `last`
};

Deep deepen(MateSolver& s, const Position& p, int maxPly) {
  Deep d;
  for (int ply = 1; ply <= maxPly; ply += 2) {
    d.last = search(s, p, ply);
    d.ply = ply;
    if (d.last.kind != Verdict::NoMateWithin) break;
  }
  return d;
}

std::string describe(const Deep& d) {
  switch (d.last.kind) {
    case Verdict::Mate: return "mate in " + std::to_string(d.last.pv.size()) + " plies: " + join(d.last.pv);
    case Verdict::NoMateFinal:
      return "no mate at any length (final disproof at ply limit " + std::to_string(d.ply) + ")";
    case Verdict::NoMateWithin: return "no mate within " + std::to_string(d.ply) + " plies";
    case Verdict::NodeLimit:
      return "unknown at ply limit " + std::to_string(d.ply) + " (node limit " + std::to_string(gNodes) +
             " reached; no mate within " + std::to_string(d.ply - 2) + " plies)";
  }
  return "";
}

// The piece that makes the last move of a mating line, by its code.
std::string deliverer(const Position& root, const std::vector<Move>& pv) {
  Position p = root;
  for (size_t i = 0; i + 1 < pv.size(); ++i) p.apply(pv[i]);
  const Move& m = pv.back();
  return info(p.board[m.from]).code + (m.promote ? "(promoting)" : "");
}

struct Row {
  long positions = 0, over = 0, inCheck = 0, winNow = 0;
  long mate3 = 0, unknown3 = 0, mate5 = 0, unknown5 = 0;  // mates exclude wins at once
  std::map<std::string, long> piecesNow, pieces3, pieces5;
  std::map<int, long> length5;  // mate within 5: PV length
};

struct Item {
  bool over = false, inCheck = false, winNow = false;
  Verdict v3, v5;
};

bool gameOver(const Position& p) {
  return p.royals(Sente) == 0 || p.royals(Gote) == 0 || generateLegal(p).empty();
}

void printPieces(const char* what, const std::map<std::string, long>& m) {
  std::vector<std::pair<long, std::string>> v;
  for (const auto& [k, n] : m) v.push_back({n, k});
  std::sort(v.rbegin(), v.rend());
  std::printf("    %s:", what);
  if (v.empty()) std::printf(" -");
  for (const auto& [n, k] : v) std::printf(" %s %ld", k.c_str(), n);
  std::printf("\n");
}

}  // namespace

int main(int argc, char** argv) {
  uint64_t seed = 1;
  int walks = 2000, exhaustive = 2, maxDepth = 6, initialPly = 41;
  JumpCapture jc = JumpCapture::Any;
  bool freeze = true;
  for (int i = 1; i + 1 < argc; i += 2) {
    const std::string a = argv[i], v = argv[i + 1];
    if (a == "--jump-capture") jc = v == "lower_only" ? JumpCapture::LowerOnly : JumpCapture::Any;
    else if (a == "--tetrarch-freeze") freeze = v != "off";
    else if (a == "--seed") seed = std::strtoull(v.c_str(), nullptr, 10);
    else if (a == "--walks") walks = std::atoi(v.c_str());
    else if (a == "--exhaustive") exhaustive = std::atoi(v.c_str());
    else if (a == "--max-depth") maxDepth = std::atoi(v.c_str());
    else if (a == "--nodes") gNodes = std::strtoull(v.c_str(), nullptr, 10);
    else if (a == "--initial-ply") initialPly = std::atoi(v.c_str());
    else if (a == "--threads") gThreads = std::atoi(v.c_str());
    else {
      std::fprintf(stderr, "unknown option %s\n", a.c_str());
      return 2;
    }
  }
  setJumpCapture(jc);
  setTetrarchFreeze(freeze);
  const auto t0 = std::chrono::steady_clock::now();
  Position start;
  parseSfen(kStartSfen, start);
  std::printf("mate survey [%s], node limit %zu per search\n\n", optionsSummary().c_str(), gNodes);

  // 1. The initial position.
  {
    MateSolver s(64);
    const Deep d = deepen(s, start, initialPly);
    std::printf("initial position, Sente to move: %s (%llu nodes)\n", describe(d).c_str(),
                static_cast<unsigned long long>(d.last.nodes));
    std::printf("  Sente in check: %d, Gote in check: %d\n", fastInCheck(start, Sente), fastInCheck(start, Gote));
    const std::vector<Move> first = generateLegal(start);
    std::vector<Deep> after(first.size());
    parallelFor(first.size(), [&](size_t i, MateSolver& sv) {
      Position p = start;
      p.apply(first[i]);
      after[i] = deepen(sv, p, initialPly);
    });
    std::map<std::string, int> kinds;
    std::printf("Gote to move after each of Sente's %zu first moves:\n", first.size());
    for (size_t i = 0; i < first.size(); ++i) {
      const Deep& d = after[i];
      std::string k = d.last.kind == Verdict::Mate ? "mate" : d.last.kind == Verdict::NoMateFinal ? "no mate (final)"
                      : d.last.kind == Verdict::NoMateWithin ? "no mate within the limit" : "unknown (node limit)";
      ++kinds[k];
      if (d.last.kind != Verdict::NoMateFinal)
        std::printf("  %-8s %s\n", moveToUsi(first[i]).c_str(), describe(d).c_str());
    }
    std::printf("  summary:");
    for (const auto& [k, n] : kinds) std::printf(" [%s] %d", k.c_str(), n);
    std::printf("\n\n");
  }

  // 2. Positions after k plies.
  std::printf("positions after k plies (side to move = the attacker):\n");
  for (int k = 1; k <= maxDepth; ++k) {
    std::vector<Position> pos;
    long overBefore = 0;
    if (k <= exhaustive) {
      std::vector<Position> frontier{start};
      for (int d = 0; d < k; ++d) {
        std::vector<Position> next;
        for (const Position& p : frontier)
          for (const Move& m : generateLegal(p)) {
            Position c = p;
            c.apply(m);
            if (d + 1 < k && gameOver(c)) {
              ++overBefore;
              continue;
            }
            next.push_back(c);
          }
        frontier.swap(next);
      }
      pos = frontier;
    } else {
      for (int w = 0; w < walks; ++w) {
        Rng rng(seed * 1000003 + static_cast<uint64_t>(k) * 7919 + static_cast<uint64_t>(w));
        Position p = start;
        bool ended = false;
        for (int d = 0; d < k && !ended; ++d) {
          const std::vector<Move> ms = generateLegal(p);
          p.apply(ms[rng.below(ms.size())]);
          if (d + 1 < k && gameOver(p)) ended = true;
        }
        if (ended) ++overBefore;
        else pos.push_back(p);
      }
    }
    std::vector<Item> items(pos.size());
    parallelFor(pos.size(), [&](size_t i, MateSolver& sv) {
      const Position& p = pos[i];
      Item& it = items[i];
      it.over = gameOver(p);
      if (it.over) return;
      it.inCheck = fastInCheck(p, p.sideToMove);
      it.winNow = canWinAtOnce(p);
      it.v3 = search(sv, p, 3);
      it.v5 = it.v3.kind == Verdict::Mate ? it.v3 : search(sv, p, 5);
    });
    Row r;
    for (size_t i = 0; i < pos.size(); ++i) {
      const Item& it = items[i];
      ++r.positions;
      if (it.over) {
        ++r.over;
        continue;
      }
      r.inCheck += it.inCheck;
      if (it.winNow) {  // the solver's answer is the winning move itself
        ++r.winNow;
        ++r.piecesNow[deliverer(pos[i], it.v3.pv)];
        continue;
      }
      if (it.v3.kind == Verdict::Mate) {
        ++r.mate3;
        ++r.pieces3[deliverer(pos[i], it.v3.pv)];
      }
      r.unknown3 += it.v3.kind == Verdict::NodeLimit;
      if (it.v5.kind == Verdict::Mate) {
        ++r.mate5;
        ++r.pieces5[deliverer(pos[i], it.v5.pv)];
        ++r.length5[static_cast<int>(it.v5.pv.size())];
      }
      r.unknown5 += it.v5.kind == Verdict::NodeLimit;
    }
    const long live = r.positions - r.over;
    auto pct = [&](long n) { return live ? 100.0 * static_cast<double>(n) / static_cast<double>(live) : 0.0; };
    std::printf("k=%d (%s, %s to move): %ld positions", k, k <= exhaustive ? "all positions" : "random walks",
                k % 2 ? "Gote" : "Sente", r.positions);
    if (overBefore) std::printf(" (%ld walks/lines ended earlier, excluded)", overBefore);
    std::printf(", %ld game over\n", r.over);
    std::printf("  in check %ld (%.2f%%)\n", r.inCheck, pct(r.inCheck));
    std::printf("  can win at once (the opponent's royal can be taken or burned) %ld (%.2f%%)\n", r.winNow,
                pct(r.winNow));
    printPieces("by", r.piecesNow);
    std::printf("  otherwise, mate within 3 plies %ld (%.2f%%), unknown (node limit) %ld\n", r.mate3, pct(r.mate3),
                r.unknown3);
    printPieces("last move by", r.pieces3);
    std::printf("  otherwise, mate within 5 plies %ld (%.2f%%), unknown (node limit) %ld; PV lengths", r.mate5,
                pct(r.mate5), r.unknown5);
    for (const auto& [l, n] : r.length5) std::printf(" %d:%ld", l, n);
    std::printf("\n");
    printPieces("last move by", r.pieces5);
    std::fflush(stdout);
  }
  const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::printf("\n%.1f s\n", sec);
  return 0;
}
