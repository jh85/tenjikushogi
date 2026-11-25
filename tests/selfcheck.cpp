// Self-consistency checks of the move generator and the turn sequence,
// run under all four combinations of the rule options:
//
//  * perft from the initial position (values printed), with the
//    independent slow generator compared at every node up to depth 1;
//  * random games from the initial position and random dense "scatter"
//    positions (tetrarchs, fire demons, generals, lion-types packed
//    together). At every position:
//      - the engine's moves equal the slow generator's (tests/slow_movegen),
//        each written form once;
//      - SFEN and move notation round-trip;
//      - rotating the board 180 degrees (colors swapped) and mirroring it
//        left-right map the move list onto itself;
//    and after every legal move:
//      - applying commutes with both symmetries;
//      - no piece stands next to an enemy fire demon that is not frozen
//        (7.3; with tetrarch_freeze = off: no exception);
//      - the seniority order lists every tetrarch exactly once, a tetrarch
//        that arrived on a new square is last;
//      - the moved piece is where the move put it (promoted if chosen)
//        unless it was burned, and no piece appeared.
//
// Usage: selfcheck [--seed N] [--games N] [--scatter N] [--perft D]
//                  [--max-plies N]

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <map>

#include "check.h"
#include "slow_movegen.h"

using namespace tenjiku;
using namespace tenjiku::test;

namespace {

class Rng {
 public:
  explicit Rng(uint64_t seed) : s_(seed) {}
  uint64_t next() {
    s_ += 0x9e3779b97f4a7c15ULL;
    uint64_t z = s_;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
  }
  uint64_t below(uint64_t n) {
    const uint64_t limit = UINT64_MAX - UINT64_MAX % n;
    uint64_t v;
    do v = next(); while (v >= limit);
    return v % n;
  }

 private:
  uint64_t s_;
};

int reported = 0;
void report(const std::string& what, const Position& pos, const std::string& detail) {
  ++failures;
  if (++reported > 20) return;
  std::printf("FAIL %s [%s]\n  sfen %s\n  %s\n", what.c_str(), optionsSummary().c_str(),
              toSfen(pos).c_str(), detail.c_str());
}

int countPieces(const Position& p, Color c) {
  int n = 0;
  for (Piece x : p.board) n += x && colorOf(x) == c;
  return n;
}

void checkTransition(const Position& pos, const Move& m) {
  ++checks;
  const Color us = pos.sideToMove, them = ~us;
  Position next = pos;
  next.apply(m);
  const std::string mv = moveToUsi(m);
  // Symmetries commute with apply.
  Position a = pos.flipped();
  a.apply(flipMove(m));
  if (!a.sameState(next.flipped())) report("flip does not commute with " + mv, pos, toSfen(next));
  Position b = pos.mirrored();
  b.apply(mirrorMove(m));
  if (!b.sameState(next.mirrored())) report("mirror does not commute with " + mv, pos, toSfen(next));
  if (next.sideToMove != them) report("side to move after " + mv, pos, "");
  // No piece appears; the opponent loses at least what was captured.
  if (countPieces(next, us) > countPieces(pos, us) || countPieces(next, them) > countPieces(pos, them))
    report("piece count grew after " + mv, pos, toSfen(next));
  // Step-2 game end: steps 3-6 are skipped.
  int royalsTaken = 0;
  if (m.mid != kNoSquare) royalsTaken += info(pos.board[m.mid]).royal;
  if (m.to != m.from && pos.board[m.to]) royalsTaken += info(pos.board[m.to]).royal;
  const bool step2End = royalsTaken == pos.royals(them);
  // The moved piece.
  const Piece mover = pos.board[m.from];
  const Piece expect = m.promote ? makePiece(static_cast<Kind>(info(mover).promotesTo), us) : mover;
  if (next.board[m.to] != expect && next.board[m.to] != 0)
    report("moved piece wrong after " + mv, pos, toSfen(next));
  if (step2End && next.board[m.to] != mover)
    report("step-2 win must leave the mover in place " + mv, pos, toSfen(next));
  // Seniority order.
  if (options().tetrarchFreeze) {
    int tetrarchs = 0;
    for (Piece x : next.board) tetrarchs += x && info(x).tetrarch;
    SquareSet seen;
    bool ok = next.orderLen == tetrarchs;
    for (int i = 0; i < next.orderLen; ++i) {
      const int s = next.order[i];
      if (seen[s] || !next.board[s] || !info(next.board[s]).tetrarch) ok = false;
      seen.set(s);
    }
    if (next.board[m.to] && info(next.board[m.to]).tetrarch && m.to != m.from &&
        (next.orderLen == 0 || next.order[next.orderLen - 1] != m.to))
      ok = false;
    if (!ok) report("seniority order after " + mv, pos, toSfen(next));
  } else if (next.orderLen != 0) {
    report("seniority order kept with freezing off", pos, toSfen(next));
  }
  // 7.3 invariant.
  if (!step2End) {
    const SquareSet frozen = frozenSquares(next);
    for (int s = 0; s < kSquares; ++s) {
      const Piece f = next.board[s];
      if (!f || !info(f).fire || frozen[s]) continue;
      for (int t = 0; t < kSquares; ++t)
        if (dist(s, t) == 1 && next.board[t] && colorOf(next.board[t]) != colorOf(f))
          report("piece next to an unfrozen enemy fire demon after " + mv, pos,
                 toSfen(next) + " (" + squareName(t) + " next to " + squareName(s) + ")");
    }
  }
}

std::vector<Move> sortedMap(const std::vector<Move>& ms, Move (*f)(const Move&)) {
  std::vector<Move> r;
  for (const Move& m : ms) r.push_back(f(m));
  std::sort(r.begin(), r.end());
  return r;
}

// Checks one position; returns its legal moves.
std::vector<Move> checkPosition(const Position& pos, bool transitions) {
  ++checks;
  const std::vector<Move> fast = generateLegal(pos);
  for (size_t i = 1; i < fast.size(); ++i)
    if (!(fast[i - 1] < fast[i])) report("moves not sorted or duplicated", pos, moveToUsi(fast[i]));
  const std::vector<Move> slow = slowGenerateLegal(pos);
  if (fast != slow) {
    const auto a = moveSet(fast), b = moveSet(slow);
    report("engine and slow generator disagree", pos,
           "engine only: " + missing(a, b) + "\n  slow only: " + missing(b, a));
  }
  Position q;
  std::string err;
  if (!parseSfen(toSfen(pos), q, &err) || !q.sameState(pos) || q.moveNumber != pos.moveNumber)
    report("SFEN round trip", pos, err);
  for (const Move& m : fast) {
    Move r;
    if (!parseUsi(moveToUsi(m), r) || r != m) report("move notation round trip", pos, moveToUsi(m));
  }
  if (generateLegal(pos.flipped()) != sortedMap(fast, flipMove)) report("flip symmetry", pos, "");
  if (generateLegal(pos.mirrored()) != sortedMap(fast, mirrorMove)) report("mirror symmetry", pos, "");
  if (transitions)
    for (const Move& m : fast) checkTransition(pos, m);
  return fast;
}

// A random dense position: one king (sometimes plus or instead a crown
// prince) per side and `n` random pieces packed into a window, weighted
// towards the special pieces.
Position scatter(Rng& rng) {
  static const Kind special[] = {Tetrarch, Tetrarch, ChariotSoldier, FireDemon, FireDemon,
                                 PromBuffalo, WaterBuffalo, ViceGeneral, GreatGeneral,
                                 BishopGeneral, RookGeneral, PromFalcon, PromEagle,
                                 PromBishopGen, PromRookGen, Lion, LionHawk, PromKirin,
                                 PromLion, FreeEagle, PromFreeKing, HornedFalcon, SoaringEagle,
                                 PromHorse, PromDragon, Kirin, Phoenix, Knight, Pawn, King,
                                 CrownPrince, DrunkElephant};
  Position p;
  p.board.fill(0);
  const int w = 5 + static_cast<int>(rng.below(8));  // window width/height
  const int x0 = static_cast<int>(rng.below(kFiles - w + 1)), y0 = static_cast<int>(rng.below(kRanks - w + 1));
  auto randomSquare = [&](bool window) {
    while (true) {
      const int s = window ? makeSq(x0 + static_cast<int>(rng.below(w)), y0 + static_cast<int>(rng.below(w)))
                           : static_cast<int>(rng.below(kSquares));
      if (!p.board[s]) return s;
    }
  };
  for (Color c : {Sente, Gote}) {
    const int r = static_cast<int>(rng.below(4));
    if (r != 3) p.board[randomSquare(rng.below(2))] = makePiece(King, c);
    if (r >= 2) p.board[randomSquare(rng.below(2))] = makePiece(CrownPrince, c);
  }
  const int n = 4 + static_cast<int>(rng.below(w * w * 3 / 4));
  for (int i = 0; i < n; ++i) {
    const Kind k = rng.below(2) ? special[rng.below(sizeof special / sizeof special[0])]
                                : static_cast<Kind>(rng.below(KindCount));
    p.board[randomSquare(true)] = makePiece(k, rng.below(2) ? Sente : Gote);
  }
  p.sideToMove = rng.below(2) ? Sente : Gote;
  if (options().tetrarchFreeze) {
    std::vector<int> t;
    for (int s = 0; s < kSquares; ++s)
      if (p.board[s] && info(p.board[s]).tetrarch) t.push_back(s);
    for (size_t i = t.size(); i > 1; --i) std::swap(t[i - 1], t[rng.below(i)]);
    for (int s : t) p.order[p.orderLen++] = static_cast<uint8_t>(s);
  }
  return p;
}

}  // namespace

int main(int argc, char** argv) {
  uint64_t seed = 1;
  int games = 12, scatterCount = 1500, perftDepth = 2, maxPlies = 1500;
  for (int i = 1; i + 1 < argc; i += 2) {
    const std::string a = argv[i];
    const long v = std::atol(argv[i + 1]);
    if (a == "--seed") seed = static_cast<uint64_t>(v);
    else if (a == "--games") games = static_cast<int>(v);
    else if (a == "--scatter") scatterCount = static_cast<int>(v);
    else if (a == "--perft") perftDepth = static_cast<int>(v);
    else if (a == "--max-plies") maxPlies = static_cast<int>(v);
    else {
      std::fprintf(stderr, "unknown option %s\n", a.c_str());
      return 2;
    }
  }
  const auto t0 = std::chrono::steady_clock::now();
  Position start;
  parseSfen(kStartSfen, start);
  long positions = 0, plies = 0, tetrarchPositions = 0;
  for (JumpCapture jc : {JumpCapture::Any, JumpCapture::LowerOnly})
    for (bool freeze : {true, false}) {
      setJumpCapture(jc);
      setTetrarchFreeze(freeze);
      Position st;
      parseSfen(kStartSfen, st);
      std::printf("[%s]\n  perft:", optionsSummary().c_str());
      for (int d = 1; d <= perftDepth; ++d) std::printf(" %llu", static_cast<unsigned long long>(perft(st, d)));
      std::printf("\n");
      for (const Move& m : checkPosition(st, true)) {
        Position next = st;
        next.apply(m);
        checkPosition(next, false);
        ++positions;
      }
      // Random games.
      std::map<std::string, int> endings;
      long gamePlies = 0;
      for (int g = 0; g < games; ++g) {
        Rng rng(seed * 1000003 + static_cast<uint64_t>(g));
        Position pos = st;
        int ply = 0;
        std::string end = "ply limit";
        for (; ply < maxPlies; ++ply) {
          const std::vector<Move> legal = checkPosition(pos, true);
          ++positions;
          if (pos.orderLen > 0) ++tetrarchPositions;
          if (legal.empty()) {
            end = pos.royals(Sente) == 0 || pos.royals(Gote) == 0 ? "royal gone" : "no legal move";
            break;
          }
          pos.apply(legal[rng.below(legal.size())]);
        }
        ++endings[end];
        gamePlies += ply;
      }
      plies += gamePlies;
      std::printf("  %d random games, %ld plies:", games, gamePlies);
      for (const auto& [k, v] : endings) std::printf(" [%s] %d", k.c_str(), v);
      std::printf("\n");
      // Scatter positions.
      Rng rng(seed * 7919 + 17);
      long moves = 0;
      for (int i = 0; i < scatterCount; ++i) {
        const Position p = scatter(rng);
        moves += static_cast<long>(checkPosition(p, true).size());
        ++positions;
        if (p.orderLen > 0) ++tetrarchPositions;
      }
      std::printf("  %d scatter positions, %ld moves applied\n", scatterCount, moves);
    }
  const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::printf("selfcheck: %ld positions (%ld with tetrarch order), %ld game plies, %.1f s\n", positions,
              tetrarchPositions, plies, sec);
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
