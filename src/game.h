// Game record and the end-of-game rules of RULES.md section 9; the random
// player of stage 2.

#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "movegen.h"

namespace tenjiku {

enum class Outcome { Ongoing, SenteWins, GoteWins, Draw };

enum class EndReason {
  None,
  RoyalCaptured,   // 9.1: a capture in step 2 took the opponent's last royal
  RoyalBurned,     // 9.2: after burning one side has no royal (it loses)
  NoRoyals,        // 9.2: after burning neither side has a royal (draw)
  NoLegalMoves,    // 9.3: the side to move has no legal move and loses
  Repetition,      // 9.4: fourth occurrence of a position (draw)
  PerpetualCheck,  // 9.4: fourth occurrence; the side that was in check in
                   // every one of its positions since the first wins
};

struct Status {
  Outcome outcome = Outcome::Ongoing;
  EndReason reason = EndReason::None;
  bool operator==(const Status& o) const { return outcome == o.outcome && reason == o.reason; }
};

std::string describe(const Status& s);     // "sente wins (gote's last royal captured)"
std::string statusToken(const Status& s);  // "win sente royal", "draw repetition", ...

// Splitmix64; reproducible on every platform.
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
  // Uniform integer in [0, n), n > 0.
  uint64_t below(uint64_t n) {
    const uint64_t limit = UINT64_MAX - UINT64_MAX % n;
    uint64_t v;
    do v = next();
    while (v >= limit);
    return v % n;
  }

 private:
  uint64_t s_;
};

class Game {
 public:
  explicit Game(const Position& start);

  const Position& current() const { return history_.back(); }
  const Position& initial() const { return history_.front(); }
  const std::vector<Position>& history() const { return history_; }
  const std::vector<Move>& moves() const { return moves_; }
  size_t plies() const { return moves_.size(); }

  // Status of the current position (section 9).
  Status status() const;
  // Legal moves of the current position; empty once the game is over
  // (including by repetition).
  const std::vector<Move>& legalMoves() const;

  // Plays a move; returns false (and changes nothing) if the game is over or
  // the move is not legal.
  bool play(const Move& m);
  // Plays a move known to be legal in an ongoing game.
  void playUnchecked(const Move& m);

  // Section 10: is the side to move of history()[i] in check? Cached.
  bool checkedAt(size_t i) const;

 private:
  Status computeStatus() const;
  const std::vector<Move>& rawLegal() const;  // ignores the game status

  std::vector<Position> history_;
  std::vector<Move> moves_;
  // Indices into history_ of the positions with each repetition key.
  std::unordered_map<uint64_t, std::vector<uint32_t>> seen_;
  mutable std::vector<int8_t> checked_;  // -1 unknown, 0, 1
  mutable bool statusValid_ = false, legalValid_ = false;
  mutable Status status_;
  mutable std::vector<Move> legal_;
};

// Picks uniformly at random among the legal moves.
class RandomPlayer {
 public:
  explicit RandomPlayer(uint64_t seed) : rng_(seed) {}
  Move choose(const std::vector<Move>& legal) { return legal[rng_.below(legal.size())]; }

 private:
  Rng rng_;
};

// Plays random against random from `start` until the game ends or
// `maxPlies` plies have been played (0 = no limit; a ply limit is an engine
// setting, not a rule). Each side draws from its own stream derived from
// `seed`, so a seed reproduces the game. `cutoff` tells whether the limit
// stopped the game.
Game playRandomGame(const Position& start, uint64_t seed, long maxPlies, bool& cutoff);

}  // namespace tenjiku
