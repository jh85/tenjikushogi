// A second, deliberately naive legal move generator for testing. It shares
// only the piece table, the board representation and Position::apply with
// the engine; the movement rules, freezing and the promotion restrictions
// are re-implemented literally from RULES.md: for every own piece it tries
// every written move (<from><to>, <from><mid><to>) and decides it by
// enumerating king-step paths, walking lines square by square, etc.

#pragma once

#include <vector>

#include "position.h"

namespace tenjiku {

std::vector<Move> slowGenerateLegal(const Position& pos);

// Frozen pieces by the literal definition of 7.4 (independent of
// frozenSquares in the engine).
std::vector<bool> slowFrozen(const Position& pos);

}  // namespace tenjiku
