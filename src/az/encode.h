// AlphaZero input encoding and policy indexing for tenjiku shogi.
//
// Follows daishogi (src/az/encode.h, itself from chushogi), adapted to the
// 16x16 board, the 66 kinds, tetrarch freezing and the two rule options.
//
// Positions are canonicalized to the side to move's view first
// (Position::flipped() when Gote is to move: 180-degree rotation and color
// swap; the initial position is invariant under it), then encoded as 140
// planes of 16x16:
//
//   planes   0..65  : our pieces, one plane per Kind (src/types.h order)
//   planes  66..131 : their pieces
//   plane  132      : our frozen pieces (7.4; empty with freezing off)
//   plane  133      : their frozen pieces
//   plane  134      : active tetrarchs of either side
//   plane  135      : broadcast 1 if the position occurred once before
//   plane  136      : broadcast 1 if it occurred twice or more before
//   plane  137      : broadcast 1 if jump_capture = any
//   plane  138      : broadcast 1 if tetrarch_freeze = on
//   plane  139      : broadcast ply / kPlyCap (game progress)
//
// Policy space (163,840 logits), moves in the canonical frame:
//   [0, 65,536)          from x to (256 x 256), no promotion; to == from
//                        with no mid is a pass
//   [65,536, 131,072)    the same with promotion
//   [131,072, 147,456)   two-step moves (lion power, eagle and falcon lines,
//                        tetrarch igui): from x midDir(8) x toDir(8); the
//                        mid square is adjacent to from, to adjacent to mid
//                        (to == from is igui)
//   [147,456, 163,840)   the same with promotion
// Legal-move masking and the softmax happen outside the net.

#pragma once

#include <cstdint>
#include <vector>

#include "../position.h"

namespace az {

constexpr int kBoard = tenjiku::kSquares;                         // 256
constexpr int kPolicyMove = kBoard * kBoard;                      // 65,536
constexpr int kPolicyDouble = kBoard * 64;                        // 16,384
constexpr int kDoubleBase = 2 * kPolicyMove;                      // 131,072
constexpr int kPolicySize = 2 * kPolicyMove + 2 * kPolicyDouble;  // 163,840

constexpr int kKindPlanes = tenjiku::KindCount;          // 66
constexpr int kOurFrozenPlane = 2 * kKindPlanes;         // 132
constexpr int kTheirFrozenPlane = kOurFrozenPlane + 1;   // 133
constexpr int kActiveTetrarchPlane = kOurFrozenPlane + 2;  // 134
constexpr int kRepeatOncePlane = kOurFrozenPlane + 3;    // 135
constexpr int kRepeatTwicePlane = kOurFrozenPlane + 4;   // 136
constexpr int kJumpAnyPlane = kOurFrozenPlane + 5;       // 137
constexpr int kFreezeOnPlane = kOurFrozenPlane + 6;      // 138
constexpr int kProgressPlane = kOurFrozenPlane + 7;      // 139
constexpr int kNumPlanes = kProgressPlane + 1;           // 140
constexpr int kBinaryPlanes = kProgressPlane;            // 0..138

// Game length cap (plies from the game start): an engine setting, not a
// rule (RULES.md section 9). Reaching it ends a self-play game as a draw.
// The progress plane is ply / kPlyCap.
constexpr int kPlyCap = 1000;

// Move <-> policy index. Moves must be in the canonical frame.
int moveToIndex(const tenjiku::Move& m);
tenjiku::Move indexToMove(int idx);

// Encodes `pos` (already canonicalized by the caller: Sente to move) into
// `out` (kNumPlanes * kBoard floats, plane-major). repCount = how many times
// this position occurred earlier in the game (0/1/2+), ply = plies played.
void encodePlanes(const tenjiku::Position& pos, int repCount, int ply, float* out);

// Canonicalize, then encode.
void encodePosition(const tenjiku::Position& pos, int repCount, int ply, float* out);

// Packs the binary planes 0..138 MSB-first (139 * 256 bits = 4,448 bytes);
// returns the progress value.
constexpr int kPackedBytes = (kBinaryPlanes * kBoard + 7) / 8;
float packPlanes(const float* planes, uint8_t* out);

}  // namespace az
