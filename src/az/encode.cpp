// Follows daishogi src/az/encode.cpp; see encode.h.

#include "encode.h"

#include <algorithm>
#include <stdexcept>

#include "../types.h"

namespace az {

using namespace tenjiku;

namespace {

// Unit directions of the two-step block, in (dx, dy) board coordinates.
constexpr int kDx[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
constexpr int kDy[8] = {-1, -1, -1, 0, 0, 1, 1, 1};

int dirIndex(int dx, int dy) {
  for (int i = 0; i < 8; ++i)
    if (kDx[i] == dx && kDy[i] == dy) return i;
  return -1;
}

}  // namespace

int moveToIndex(const Move& m) {
  if (m.mid == kNoSquare) {
    const int idx = m.from * kBoard + m.to;
    return m.promote ? kPolicyMove + idx : idx;
  }
  const int md = dirIndex(sqX(m.mid) - sqX(m.from), sqY(m.mid) - sqY(m.from));
  const int td = dirIndex(sqX(m.to) - sqX(m.mid), sqY(m.to) - sqY(m.mid));
  if (md < 0 || td < 0) throw std::logic_error("two-step move with non-adjacent steps");
  return kDoubleBase + (m.promote ? kPolicyDouble : 0) + m.from * 64 + md * 8 + td;
}

Move indexToMove(int idx) {
  Move m;
  if (idx < kDoubleBase) {
    m.promote = idx >= kPolicyMove;
    const int i = idx % kPolicyMove;
    m.from = static_cast<int16_t>(i / kBoard);
    m.to = static_cast<int16_t>(i % kBoard);
    return m;
  }
  int i = idx - kDoubleBase;
  m.promote = i >= kPolicyDouble;
  i %= kPolicyDouble;
  m.from = static_cast<int16_t>(i / 64);
  const int md = (i / 8) % 8, td = i % 8;
  const int mx = sqX(m.from) + kDx[md], my = sqY(m.from) + kDy[md];
  m.mid = static_cast<int16_t>(makeSq(mx, my));
  m.to = static_cast<int16_t>(makeSq(mx + kDx[td], my + kDy[td]));
  return m;
}

void encodePlanes(const Position& pos, int repCount, int ply, float* out) {
  std::fill(out, out + kNumPlanes * kBoard, 0.0f);
  for (int s = 0; s < kBoard; ++s) {
    const Piece p = pos.board[s];
    if (!p) continue;
    const int kind = static_cast<int>(kindOf(p));
    const bool ours = colorOf(p) == pos.sideToMove;
    out[(ours ? kind : kKindPlanes + kind) * kBoard + s] = 1.0f;
  }
  if (options().tetrarchFreeze) {
    const SquareSet frozen = frozenSquares(pos), active = activeTetrarchs(pos);
    for (int s = 0; s < kBoard; ++s) {
      if (frozen[s])
        out[(colorOf(pos.board[s]) == pos.sideToMove ? kOurFrozenPlane : kTheirFrozenPlane) * kBoard + s] = 1.0f;
      if (active[s]) out[kActiveTetrarchPlane * kBoard + s] = 1.0f;
    }
    for (int r = 0; r < pos.orderLen; ++r)
      out[(kSeniorityPlane + std::min(r, kSeniorityRanks - 1)) * kBoard + pos.order[r]] = 1.0f;
  }
  auto broadcast = [&](int plane, float v) {
    std::fill(out + plane * kBoard, out + (plane + 1) * kBoard, v);
  };
  if (repCount >= 1) broadcast(kRepeatOncePlane, 1.0f);
  if (repCount >= 2) broadcast(kRepeatTwicePlane, 1.0f);
  if (options().jumpCapture == JumpCapture::Any) broadcast(kJumpAnyPlane, 1.0f);
  if (options().tetrarchFreeze) broadcast(kFreezeOnPlane, 1.0f);
  broadcast(kProgressPlane, std::min(static_cast<float>(ply) / kPlyCap, 1.0f));
}

void encodePosition(const Position& pos, int repCount, int ply, float* out) {
  if (pos.sideToMove == Gote)
    encodePlanes(pos.flipped(), repCount, ply, out);
  else
    encodePlanes(pos, repCount, ply, out);
}

float packPlanes(const float* planes, uint8_t* out) {
  std::fill(out, out + kPackedBytes, 0);
  for (int bit = 0; bit < kBinaryPlanes * kBoard; ++bit)
    if (planes[bit] != 0.f) out[bit / 8] |= static_cast<uint8_t>(0x80 >> (bit % 8));
  return planes[kProgressPlane * kBoard];
}

}  // namespace az
