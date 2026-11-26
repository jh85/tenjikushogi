// Legal move generation for tenjiku dai shogi (RULES.md sections 4-8, 11.3).

#pragma once

#include <vector>

#include "position.h"

namespace tenjiku {

// All legal moves of the side to move, sorted, each written form once
// (11.3). Empty when either side has no royal piece left (the game is
// over). Repetition is a property of the game history, not of the position.
std::vector<Move> generateLegal(const Position& pos);

bool isLegal(const Position& pos, const Move& m);

// The legal moves of the piece on s (appended to `out`, sorted): what
// generateLegal emits for that piece. Nothing unless it belongs to the side
// to move and is not frozen. `frozen` = frozenSquares(pos), `theirRoyals`
// = the opponent's royal count; both sides must have a royal piece.
void generatePieceMoves(const Position& pos, int s, const SquareSet& frozen, int theirRoyals,
                        std::vector<Move>& out);

// Section 10 (v1.3): the opponent, if it were the opponent's turn, would
// have a legal move that wins at once (9.1 or 9.2): afterwards c has no
// royal piece and the opponent still has one. Whose turn it is in `pos`
// does not matter. False if c has no royal piece (the game is over).
bool inCheck(const Position& pos, Color c);

// Number of leaf nodes at the given depth (no repetition handling).
uint64_t perft(const Position& pos, int depth);

}  // namespace tenjiku
