// Tenjiku dai shogi position, tetrarch freezing and the turn sequence of
// RULES.md section 5.

#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <string>

#include "types.h"

namespace tenjiku {

using SquareSet = std::bitset<kSquares>;

struct Position {
  std::array<Piece, kSquares> board{};  // 0 = empty
  Color sideToMove = Sente;
  // Tetrarch seniority order (7.4), most senior first. Kept only with
  // tetrarch_freeze = on; empty otherwise. Third SFEN field.
  std::array<uint8_t, kSquares> order{};
  int orderLen = 0;
  int moveNumber = 1;  // fourth SFEN field; not part of the game state

  Piece at(int sq) const { return board[sq]; }
  int royals(Color c) const;

  // Plays one turn (section 5, steps 2-6) with a move assumed legal; the
  // frozen check of step 1 is the generator's job. If step 2 leaves the
  // opponent without a royal piece, steps 3-6 are skipped (the game is
  // over); the seniority order is still kept consistent with the board so
  // that the position remains a valid SFEN. Step 7 (game end) is decided by
  // the caller from the resulting position: see game.h.
  void apply(const Move& m);

  // Zobrist key of the repetition state (section 9.4): board, side to move
  // and, with tetrarch_freeze = on, the seniority order.
  uint64_t key() const;

  // Same position for repetition (moveNumber ignored).
  bool sameState(const Position& o) const;

  // The board rotated by 180 degrees with colors and side to move swapped:
  // an equivalent position for the other player.
  Position flipped() const;
  // The board mirrored left-right (file f -> 17 - f); all piece moves are
  // left-right symmetric (section 2).
  Position mirrored() const;
};

inline int flipSquare(int sq) { return kSquares - 1 - sq; }
inline int mirrorSquare(int sq) { return makeSq(kFiles - 1 - sqX(sq), sqY(sq)); }
inline Piece flipPiece(Piece p) {
  return p ? static_cast<Piece>(((p - 1) ^ 1) + 1) : Piece{0};
}
Move flipMove(const Move& m);
Move mirrorMove(const Move& m);

inline Dir physical(Dir d, Color c) {
  return c == Sente ? d : Dir{static_cast<int8_t>(-d.dx), static_cast<int8_t>(-d.dy)};
}

// The eight neighbours of each square (fewer on the edge).
struct Neighbours {
  std::array<std::array<int16_t, 8>, kSquares> sq;
  std::array<uint8_t, kSquares> n;
};
const Neighbours& neighbours();

// Pieces of either color that are frozen in `pos` (7.4): adjacent to an
// active enemy tetrarch. Empty with tetrarch_freeze = off.
SquareSet frozenSquares(const Position& pos);
// Active tetrarchs, by going through the seniority order.
SquareSet activeTetrarchs(const Position& pos);

}  // namespace tenjiku
