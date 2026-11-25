// Self-consistency checks of the game rules (RULES.md sections 9 and 10)
// and the random player, under all four combinations of the rule options.
//
// Games are played with two policies: uniform random, and a "shuffling"
// policy that often undoes its own previous move (to provoke repetitions
// and perpetual checks). They start from the initial position and from
// random sparse positions (royals, lion-types, rooks, generals, fire demons,
// tetrarchs). After every ply, Game::status() and Game::legalMoves() are
// compared with a reference computed directly from the game record:
//
//  * royals are counted on the board; whether the last royal was taken in
//    step 2 is decided by replaying only the displacement of the last move;
//  * repetition compares SFEN strings (without the move number), which
//    contain the seniority order exactly when tetrarch_freeze = on;
//  * check (section 10) is decided with the slow generator
//    (tests/slow_movegen) and Position::apply;
//  * "no legal move" uses the slow generator.
//
// Usage: gamecheck [--seed N] [--games N] [--max-plies N]

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <map>

#include "check.h"
#include "game.h"
#include "slow_movegen.h"

using namespace tenjiku;
using namespace tenjiku::test;

namespace {

int royalsOn(const std::array<Piece, kSquares>& b, Color c) {
  int n = 0;
  for (Piece p : b) n += p && colorOf(p) == c && info(p).royal;
  return n;
}

std::string stateString(const Position& p) {
  std::string s = toSfen(p);
  return s.substr(0, s.rfind(' '));  // drop the move number
}

// Reference for section 10.
bool slowInCheck(const Position& pos, Color c) {
  if (royalsOn(pos.board, c) != 1) return false;
  Position q = pos;
  q.sideToMove = ~c;
  for (const Move& m : slowGenerateLegal(q)) {
    Position r = q;
    r.apply(m);
    if (royalsOn(r.board, c) == 0) return true;
  }
  return false;
}

class Reference {
 public:
  void push(const Position& p, const Move* m) {
    hist_.push_back(p);
    keys_.push_back(stateString(p));
    checked_.push_back(-1);
    if (m) moves_.push_back(*m);
  }

  Status status() {
    const Position& p = hist_.back();
    const int s = royalsOn(p.board, Sente), g = royalsOn(p.board, Gote);
    if (s == 0 && g == 0) return {Outcome::Draw, EndReason::NoRoyals};
    if (s == 0 || g == 0) {
      const Color w = s ? Sente : Gote;
      const Outcome o = w == Sente ? Outcome::SenteWins : Outcome::GoteWins;
      if (moves_.empty()) return {o, EndReason::RoyalCaptured};
      const Position& before = hist_[hist_.size() - 2];
      const Move& m = moves_.back();
      std::array<Piece, kSquares> b = before.board;  // step 2 only
      const Piece mover = b[m.from];
      if (m.mid != kNoSquare) b[m.mid] = 0;
      if (m.to != m.from) {
        b[m.from] = 0;
        b[m.to] = mover;
      }
      const bool step2 = before.sideToMove == w && royalsOn(b, ~w) == 0;
      return {o, step2 ? EndReason::RoyalCaptured : EndReason::RoyalBurned};
    }
    std::vector<size_t> occ;
    for (size_t i = 0; i < hist_.size(); ++i)
      if (keys_[i] == keys_.back()) occ.push_back(i);
    if (occ.size() >= 4) {
      const size_t first = occ[occ.size() - 4];
      bool all[2] = {true, true};
      for (size_t i = first; i < hist_.size(); ++i) {
        const Color c = hist_[i].sideToMove;
        if (!all[c]) continue;
        if (checked_[i] < 0) checked_[i] = slowInCheck(hist_[i], c);
        if (!checked_[i]) all[c] = false;
      }
      if (all[Sente] && all[Gote])
        return {p.sideToMove == Sente ? Outcome::SenteWins : Outcome::GoteWins, EndReason::PerpetualCheck};
      if (all[Sente]) return {Outcome::SenteWins, EndReason::PerpetualCheck};
      if (all[Gote]) return {Outcome::GoteWins, EndReason::PerpetualCheck};
      return {Outcome::Draw, EndReason::Repetition};
    }
    if (slowGenerateLegal(p).empty())
      return {p.sideToMove == Sente ? Outcome::GoteWins : Outcome::SenteWins, EndReason::NoLegalMoves};
    return {};
  }

 private:
  std::vector<Position> hist_;
  std::vector<std::string> keys_;
  std::vector<Move> moves_;
  std::vector<int8_t> checked_;
};

// A sparse random position: one or two royals per side and a few strong
// pieces, placed anywhere.
Position sparse(Rng& rng) {
  static const Kind kinds[] = {Lion,       Rook,       FireDemon,  Tetrarch,  GreatGeneral, HornedFalcon,
                               FreeEagle,  ViceGeneral, Pawn,      Dog,       BishopGeneral, RookGeneral,
                               LionHawk,   SoaringEagle, WaterBuffalo, Knight, Lance,       Iron};
  Position p;
  p.board.fill(0);
  auto place = [&](Kind k, Color c) {
    for (;;) {
      const int s = static_cast<int>(rng.below(kSquares));
      if (p.board[s]) continue;
      p.board[s] = makePiece(k, c);
      return s;
    }
  };
  std::vector<int> tetrarchs;
  for (Color c : {Sente, Gote}) {
    place(King, c);
    if (rng.below(4) == 0) place(CrownPrince, c);
    const int n = 1 + static_cast<int>(rng.below(4));
    for (int i = 0; i < n; ++i) {
      const Kind k = kinds[rng.below(sizeof kinds / sizeof kinds[0])];
      const int s = place(k, c);
      if (info(k).tetrarch) tetrarchs.push_back(s);
    }
  }
  if (options().tetrarchFreeze) {
    for (size_t i = tetrarchs.size(); i > 1; --i) std::swap(tetrarchs[i - 1], tetrarchs[rng.below(i)]);
    for (int s : tetrarchs) p.order[p.orderLen++] = static_cast<uint8_t>(s);
  }
  p.sideToMove = rng.below(2) ? Gote : Sente;
  return p;
}

// Undoes its own previous move with probability 3/4 when that is legal.
Move shuffle(const Game& g, Rng& rng) {
  const std::vector<Move>& legal = g.legalMoves();
  if (g.plies() >= 2 && rng.below(4) != 0) {
    const Move& prev = g.moves()[g.plies() - 2];
    const Move back{prev.to, kNoSquare, prev.from, false};
    if (prev.mid == kNoSquare && std::binary_search(legal.begin(), legal.end(), back)) return back;
  }
  return legal[rng.below(legal.size())];
}

void report(const Game& g, const std::string& what) {
  std::printf("FAIL %s after %zu plies\n  start %s\n  now   %s\n  moves", what.c_str(), g.plies(),
              toSfen(g.initial()).c_str(), toSfen(g.current()).c_str());
  for (const Move& m : g.moves()) std::printf(" %s", moveToUsi(m).c_str());
  std::printf("\n");
  ++failures;
}

// Plays one game, checking every ply against the reference. Returns the
// ending ("cutoff" if the ply limit stopped it).
std::string checkGame(const Position& start, uint64_t seed, bool shuffling, int maxPlies) {
  Rng rng(seed);
  Game g(start);
  Reference ref;
  ref.push(start, nullptr);
  for (;;) {
    const Status st = g.status(), want = ref.status();
    ++checks;
    if (!(st == want)) {
      report(g, "status " + statusToken(st) + ", reference " + statusToken(want));
      return "mismatch";
    }
    const std::vector<Move> gen = generateLegal(g.current());
    ++checks;
    if (st.outcome == Outcome::Ongoing ? g.legalMoves() != gen : !g.legalMoves().empty()) {
      report(g, "legalMoves() inconsistent with the status");
      return "mismatch";
    }
    if (st.outcome != Outcome::Ongoing) return statusToken(st);
    if (static_cast<int>(g.plies()) >= maxPlies) return "cutoff";
    const Move m = shuffling ? shuffle(g, rng) : g.legalMoves()[rng.below(g.legalMoves().size())];
    g.playUnchecked(m);
    ref.push(g.current(), &m);
  }
}

}  // namespace

int main(int argc, char** argv) {
  uint64_t seed = 1;
  int games = 12, maxPlies = 600;
  for (int i = 1; i + 1 < argc; i += 2) {
    const std::string a = argv[i];
    const long v = std::atol(argv[i + 1]);
    if (a == "--seed") seed = static_cast<uint64_t>(v);
    else if (a == "--games") games = static_cast<int>(v);
    else if (a == "--max-plies") maxPlies = static_cast<int>(v);
    else {
      std::fprintf(stderr, "unknown option %s\n", a.c_str());
      return 2;
    }
  }
  const auto t0 = std::chrono::steady_clock::now();
  std::map<std::string, int> total;
  for (JumpCapture jc : {JumpCapture::Any, JumpCapture::LowerOnly})
    for (bool freeze : {true, false}) {
      setJumpCapture(jc);
      setTetrarchFreeze(freeze);
      Position start;
      parseSfen(kStartSfen, start);
      std::printf("[%s]\n", optionsSummary().c_str());
      Rng posRng(seed * 104729 + 3);
      const struct {
        const char* name;
        bool sparseStart, shuffling;
      } kinds[] = {{"start, random", false, false},
                   {"start, shuffling", false, true},
                   {"sparse, random", true, false},
                   {"sparse, shuffling", true, true}};
      for (const auto& k : kinds) {
        std::map<std::string, int> endings;
        for (int i = 0; i < games; ++i) {
          const Position p = k.sparseStart ? sparse(posRng) : start;
          const std::string e = checkGame(p, seed * 1000003 + static_cast<uint64_t>(i), k.shuffling, maxPlies);
          ++endings[e];
          ++total[e.substr(0, e.find(' ')) == "win" ? e.substr(e.rfind(' ') + 1) : e];
        }
        std::printf("  %-18s", k.name);
        for (const auto& [e, n] : endings) std::printf(" [%s] %d", e.c_str(), n);
        std::printf("\n");
      }
    }
  // The run must have reached every kind of ending that random play can
  // reach; otherwise the comparison above proved little.
  for (const char* e : {"royal", "burn", "draw repetition", "perpetual"}) {
    ++checks;
    if (!total.count(e)) {
      std::printf("FAIL coverage: no game ended with '%s'\n", e);
      ++failures;
    }
  }
  const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::printf("gamecheck: endings");
  for (const auto& [e, n] : total) std::printf(" [%s] %d", e.c_str(), n);
  std::printf(", %.1f s\n%d checks, %d failures\n", sec, checks, failures);
  return failures ? 1 : 0;
}
