#include "position.h"

namespace tenjiku {

namespace {

uint64_t mix64(uint64_t z) {
  z += 0x9e3779b97f4a7c15ULL;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return z ^ (z >> 31);
}

struct Zobrist {
  uint64_t piece[kSquares][2 * KindCount + 1];
  uint64_t side;
  Zobrist() {
    uint64_t s = 0x7e1d1c5a0b5e5eedULL;
    for (auto& sq : piece)
      for (auto& v : sq) v = mix64(s++);
    side = mix64(s++);
  }
};

const Zobrist& zobrist() {
  static const Zobrist z;
  return z;
}

Neighbours buildNeighbours() {
  Neighbours nb{};
  for (int s = 0; s < kSquares; ++s) {
    int n = 0;
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx) {
        if (!dx && !dy) continue;
        const int x = sqX(s) + dx, y = sqY(s) + dy;
        if (onBoard(x, y)) nb.sq[s][n++] = static_cast<int16_t>(makeSq(x, y));
      }
    nb.n[s] = static_cast<uint8_t>(n);
  }
  return nb;
}

}  // namespace

const Neighbours& neighbours() {
  static const Neighbours nb = buildNeighbours();
  return nb;
}

int Position::royals(Color c) const {
  int n = 0;
  for (Piece p : board)
    if (p && colorOf(p) == c && info(p).royal) ++n;
  return n;
}

SquareSet activeTetrarchs(const Position& pos) {
  SquareSet active;
  const Neighbours& nb = neighbours();
  for (int i = 0; i < pos.orderLen; ++i) {
    const int s = pos.order[i];
    const Color c = colorOf(pos.board[s]);
    bool ok = true;
    for (int j = 0; j < nb.n[s] && ok; ++j) {
      const int t = nb.sq[s][j];
      if (active[t] && colorOf(pos.board[t]) != c) ok = false;
    }
    if (ok) active.set(s);
  }
  return active;
}

SquareSet frozenSquares(const Position& pos) {
  SquareSet frozen;
  if (!options().tetrarchFreeze || pos.orderLen == 0) return frozen;
  const SquareSet active = activeTetrarchs(pos);
  const Neighbours& nb = neighbours();
  for (int i = 0; i < pos.orderLen; ++i) {
    const int s = pos.order[i];
    if (!active[s]) continue;
    const Color c = colorOf(pos.board[s]);
    for (int j = 0; j < nb.n[s]; ++j) {
      const int t = nb.sq[s][j];
      if (pos.board[t] && colorOf(pos.board[t]) != c) frozen.set(t);
    }
  }
  return frozen;
}

void Position::apply(const Move& m) {
  const Color us = sideToMove, them = ~us;
  const bool freeze = options().tetrarchFreeze;
  const Neighbours& nb = neighbours();
  // Step 1 data: which fire demons were frozen at the start of the turn.
  const SquareSet frozenAtStart = frozenSquares(*this);

  // Step 2: movement and capture.
  const Piece mover = board[m.from];
  if (m.mid != kNoSquare) board[m.mid] = 0;
  if (m.to != m.from) {
    board[m.to] = mover;
    board[m.from] = 0;
  }

  // Seniority bookkeeping: drop tetrarchs that were captured or moved away;
  // a tetrarch that arrived on a new square (moved, or a chariot soldier
  // that promoted) goes to the end. Igui keeps its place.
  auto updateOrder = [&] {
    if (!freeze) return;
    int w = 0;
    for (int i = 0; i < orderLen; ++i) {
      const int e = order[i];
      if (e == m.to && m.to != m.from) continue;
      if (board[e] && info(board[e]).tetrarch) order[w++] = static_cast<uint8_t>(e);
    }
    orderLen = w;
    if (m.to != m.from && board[m.to] && info(board[m.to]).tetrarch)
      order[orderLen++] = static_cast<uint8_t>(m.to);
  };
  auto finish = [&] {
    sideToMove = them;
    ++moveNumber;
  };

  if (royals(them) == 0) {  // the game ends at once; steps 3-6 are skipped
    updateOrder();
    finish();
    return;
  }

  // Step 3: promotion.
  if (m.promote) board[m.to] = makePiece(static_cast<Kind>(info(mover).promotesTo), us);

  // Step 4: passive burn by an enemy fire demon that was not frozen at the
  // start of the turn and is still on the board.
  for (int j = 0; j < nb.n[m.to]; ++j) {
    const int t = nb.sq[m.to][j];
    const Piece p = board[t];
    if (p && colorOf(p) == them && info(p).fire && !frozenAtStart[t]) {
      board[m.to] = 0;
      break;
    }
  }

  // Step 5: seniority and freezing.
  updateOrder();

  // Step 6: active burn by every unfrozen fire demon, simultaneously.
  const SquareSet frozen = frozenSquares(*this);
  SquareSet burn;
  bool anyBurn = false;
  for (int s = 0; s < kSquares; ++s) {
    const Piece p = board[s];
    if (!p || !info(p).fire || frozen[s]) continue;
    for (int j = 0; j < nb.n[s]; ++j) {
      const int t = nb.sq[s][j];
      if (board[t] && colorOf(board[t]) != colorOf(p)) {
        burn.set(t);
        anyBurn = true;
      }
    }
  }
  if (anyBurn) {
    for (int s = 0; s < kSquares; ++s)
      if (burn[s]) board[s] = 0;
    if (freeze) {
      int w = 0;
      for (int i = 0; i < orderLen; ++i)
        if (board[order[i]]) order[w++] = order[i];
      orderLen = w;
    }
  }
  finish();
}

uint64_t Position::key() const {
  const Zobrist& z = zobrist();
  uint64_t h = sideToMove == Gote ? z.side : 0;
  for (int s = 0; s < kSquares; ++s)
    if (board[s]) h ^= z.piece[s][board[s]];
  if (options().tetrarchFreeze)
    for (int i = 0; i < orderLen; ++i)
      h ^= mix64(0x5e1110a17ULL + static_cast<uint64_t>(i) * kSquares + order[i]);
  return h;
}

bool Position::sameState(const Position& o) const {
  if (board != o.board || sideToMove != o.sideToMove) return false;
  if (!options().tetrarchFreeze) return true;
  if (orderLen != o.orderLen) return false;
  for (int i = 0; i < orderLen; ++i)
    if (order[i] != o.order[i]) return false;
  return true;
}

Position Position::flipped() const {
  Position r = *this;
  for (int s = 0; s < kSquares; ++s) r.board[flipSquare(s)] = flipPiece(board[s]);
  r.sideToMove = ~sideToMove;
  for (int i = 0; i < orderLen; ++i) r.order[i] = static_cast<uint8_t>(flipSquare(order[i]));
  return r;
}

Position Position::mirrored() const {
  Position r = *this;
  for (int s = 0; s < kSquares; ++s) r.board[mirrorSquare(s)] = board[s];
  for (int i = 0; i < orderLen; ++i) r.order[i] = static_cast<uint8_t>(mirrorSquare(order[i]));
  return r;
}

static Move mapMove(const Move& m, int (*f)(int)) {
  Move r = m;
  r.from = static_cast<int16_t>(f(m.from));
  r.to = static_cast<int16_t>(f(m.to));
  if (m.mid != kNoSquare) r.mid = static_cast<int16_t>(f(m.mid));
  return r;
}

Move flipMove(const Move& m) { return mapMove(m, flipSquare); }
Move mirrorMove(const Move& m) { return mapMove(m, mirrorSquare); }

}  // namespace tenjiku
