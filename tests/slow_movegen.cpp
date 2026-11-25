#include "slow_movegen.h"

#include <algorithm>
#include <cstdlib>

namespace tenjiku {

namespace {

struct XY { int x, y; };
XY xy(int sq) { return {sq % kFiles, sq / kFiles}; }
bool valid(int x, int y) { return x >= 0 && y >= 0 && x < kFiles && y < kRanks; }
int chebyshev(int a, int b) {
  return std::max(std::abs(xy(a).x - xy(b).x), std::abs(xy(a).y - xy(b).y));
}
std::vector<int> kingNeighbours(int s) {
  std::vector<int> r;
  for (int dy = -1; dy <= 1; ++dy)
    for (int dx = -1; dx <= 1; ++dx)
      if ((dx || dy) && valid(xy(s).x + dx, xy(s).y + dy)) r.push_back(makeSq(xy(s).x + dx, xy(s).y + dy));
  return r;
}

class Slow {
 public:
  explicit Slow(const Position& pos) : pos_(pos), us_(pos.sideToMove) {}

  bool own(int t) const { return pos_.board[t] && colorOf(pos_.board[t]) == us_; }
  bool enemy(int t) const { return pos_.board[t] && colorOf(pos_.board[t]) != us_; }
  bool empty(int t) const { return pos_.board[t] == 0; }
  int royals(Color c) const {
    int n = 0;
    for (Piece p : pos_.board) n += p && colorOf(p) == c && info(p).royal;
    return n;
  }

  // Direction (in Sente's view) and step count from s to t if t lies on a
  // straight or diagonal line from s; false otherwise.
  bool line(int s, int t, Dir& d, int& k) const {
    int dx = xy(t).x - xy(s).x, dy = xy(t).y - xy(s).y;
    if (dx == 0 && dy == 0) return false;
    if (dx != 0 && dy != 0 && std::abs(dx) != std::abs(dy)) return false;
    k = std::max(std::abs(dx), std::abs(dy));
    dx /= k;
    dy /= k;
    if (us_ == Gote) {
      dx = -dx;
      dy = -dy;
    }
    d = Dir{static_cast<int8_t>(dx), static_cast<int8_t>(dy)};
    return true;
  }
  // Squares strictly between s and t (on a line).
  std::vector<int> between(int s, int t) const {
    std::vector<int> r;
    const int k = chebyshev(s, t);
    const int dx = (xy(t).x - xy(s).x) / k, dy = (xy(t).y - xy(s).y) / k;
    for (int i = 1; i < k; ++i) r.push_back(makeSq(xy(s).x + i * dx, xy(s).y + i * dy));
    return r;
  }
  // Square at (dx, dy) in the mover's view from s, or -1.
  int rel(int s, int dx, int dy) const {
    if (us_ == Gote) {
      dx = -dx;
      dy = -dy;
    }
    const int x = xy(s).x + dx, y = xy(s).y + dy;
    return valid(x, y) ? makeSq(x, y) : -1;
  }

  // Area move path search (7.2): up to three king steps, squares entered
  // before the last one empty (the start square counts as empty once left).
  bool areaPath(int s, int cur, int t, int stepsLeft) const {
    for (int n : kingNeighbours(cur)) {
      if (n == t) return true;
      if (stepsLeft > 1 && (empty(n) || n == s) && areaPath(s, n, t, stepsLeft - 1)) return true;
    }
    return false;
  }
  // Tetrarch area move (7.4 item 2) by enumerating the paths literally: the
  // first step through any adjacent square, no stop there; later squares
  // entered before the last must be empty.
  bool tetrarchArea(int s, int t) const {
    if (chebyshev(s, t) < 2) return false;
    for (int a : kingNeighbours(s))
      for (int b : kingNeighbours(a)) {
        if (b == t) return true;
        if (!empty(b)) continue;
        for (int c : kingNeighbours(b))
          if (c == t) return true;
      }
    return false;
  }

  // Can the piece on s move to t != s (written <s><t>)?
  bool reach2(int s, int t) const {
    if (own(t)) return false;
    const KindInfo& ki = info(pos_.board[s]);
    const Movement& mv = ki.move;
    const int dx = xy(t).x - xy(s).x, dy = xy(t).y - xy(s).y;
    const int vx = us_ == Sente ? dx : -dx, vy = us_ == Sente ? dy : -dy;  // mover's view
    for (Dir d : mv.steps)
      if (d.dx == vx && d.dy == vy) return true;
    Dir d{0, 0};
    int k = 0;
    const bool onLine = line(s, t, d, k);
    auto allEmpty = [&](const std::vector<int>& sq) {
      for (int b : sq)
        if (!empty(b)) return false;
      return true;
    };
    if (onLine) {
      for (const Ray& r : mv.rays)
        if (r.dx == d.dx && r.dy == d.dy && (r.limit == 0 || k <= r.limit) && allEmpty(between(s, t)))
          return true;
      for (Dir j : mv.jumpRays) {
        if (j.dx != d.dx || j.dy != d.dy) continue;
        const std::vector<int> mid = between(s, t);
        int jumped = 0;
        bool lower = true;  // every piece in between has a strictly lower rank
        for (int b : mid) {
          if (empty(b)) continue;
          ++jumped;
          if (info(pos_.board[b]).jumpRank >= ki.jumpRank) lower = false;
        }
        if (empty(t)) {
          if (jumped == 0) return true;  // ordinary slide; no jump without capture
          continue;
        }
        if (!lower) continue;
        if (jumped > 0 && options().jumpCapture == JumpCapture::LowerOnly &&
            info(pos_.board[t]).jumpRank >= ki.jumpRank)
          continue;
        return true;
      }
      for (Dir l : mv.lionLines)
        if (l.dx == d.dx && l.dy == d.dy && k <= 2) return true;
      if (mv.tetrarch && k >= 2 && d.dy != 0) {  // F, B and diagonals; not sideways
        // skip-slide: F, B and the four diagonals (not sideways)
        const std::vector<int> mid = between(s, t);
        bool ok = true;
        for (size_t i = 1; i < mid.size(); ++i)
          if (!empty(mid[i])) ok = false;
        if (ok) return true;
      }
    }
    const int r = chebyshev(s, t);
    if (mv.lion && r <= 2) return true;
    if (mv.eagle && r == 2 && (dx == 0 || dy == 0 || std::abs(dx) == std::abs(dy))) return true;
    if (mv.area && areaPath(s, s, t, 3)) return true;
    if (mv.tetrarch && tetrarchArea(s, t)) return true;
    return false;
  }

  // Can the piece on s capture on mid and continue to t (<s><mid><t>)?
  bool reach3(int s, int mid, int t) const {
    if (!enemy(mid) || chebyshev(s, mid) != 1 || chebyshev(mid, t) != 1) return false;
    if (t != s && own(t)) return false;
    const Movement& mv = info(pos_.board[s]).move;
    if (mv.tetrarch) return t == s;  // igui (7.4 item 3)
    // 11.3: a lion-type capture of the opponent's last royal on mid ends
    // the move on mid.
    if (info(pos_.board[mid]).royal && royals(~us_) == 1) return false;
    if (mv.lion) return true;
    Dir d{0, 0};
    int k = 0;
    line(s, mid, d, k);
    for (Dir l : mv.lionLines)
      if (l.dx == d.dx && l.dy == d.dy && (t == s || t == rel(s, 2 * d.dx, 2 * d.dy))) return true;
    const bool diag1 = xy(mid).x != xy(s).x && xy(mid).y != xy(s).y;
    const bool diag2 = xy(t).x != xy(mid).x && xy(t).y != xy(mid).y;
    if (mv.eagle && diag1 && diag2) return true;
    return false;
  }

  bool canPass(int s) const {
    const Movement& mv = info(pos_.board[s]).move;
    bool anyEmpty = false, diagEmpty = false;
    for (int n : kingNeighbours(s)) {
      if (!empty(n)) continue;
      anyEmpty = true;
      if (xy(n).x != xy(s).x && xy(n).y != xy(s).y) diagEmpty = true;
    }
    if (mv.lion && anyEmpty) return true;
    if (mv.eagle && diagEmpty) return true;
    if (mv.area && areaPath(s, s, s, 3)) return true;
    for (Dir l : mv.lionLines) {
      const int t1 = rel(s, l.dx, l.dy);
      if (t1 >= 0 && empty(t1)) return true;
    }
    return false;
  }

 private:
  const Position& pos_;
  const Color us_;
};

}  // namespace

std::vector<bool> slowFrozen(const Position& pos) {
  std::vector<bool> frozen(kSquares, false);
  if (!options().tetrarchFreeze) return frozen;
  std::vector<int> active;
  for (int i = 0; i < pos.orderLen; ++i) {
    const int s = pos.order[i];
    bool ok = true;
    for (int a : active)
      if (chebyshev(a, s) == 1 && colorOf(pos.board[a]) != colorOf(pos.board[s])) ok = false;
    if (ok) active.push_back(s);
  }
  for (int t = 0; t < kSquares; ++t)
    for (int a : active)
      if (pos.board[t] && chebyshev(a, t) == 1 && colorOf(pos.board[a]) != colorOf(pos.board[t]))
        frozen[t] = true;
  return frozen;
}

std::vector<Move> slowGenerateLegal(const Position& pos) {
  std::vector<Move> out;
  const Color us = pos.sideToMove, them = ~us;
  auto royalsOf = [&](const std::array<Piece, kSquares>& b, Color c) {
    int n = 0;
    for (Piece p : b) n += p && colorOf(p) == c && info(p).royal;
    return n;
  };
  if (royalsOf(pos.board, us) == 0 || royalsOf(pos.board, them) == 0) return out;
  const std::vector<bool> frozen = slowFrozen(pos);
  const Slow g(pos);

  auto emit = [&](Move m) {
    const Piece p = pos.board[m.from];
    out.push_back(m);
    const KindInfo& ki = info(p);
    if (ki.promotesTo < 0) return;
    // Board after step 2.
    std::array<Piece, kSquares> b = pos.board;
    bool captured = false;
    if (m.mid != kNoSquare) {
      captured = true;
      b[m.mid] = 0;
    }
    if (m.to != m.from) {
      captured = captured || b[m.to] != 0;
      b[m.to] = p;
      b[m.from] = 0;
    }
    const bool startIn = us == Sente ? m.from / kFiles <= 4 : m.from / kFiles >= 11;
    const bool endIn = us == Sente ? m.to / kFiles <= 4 : m.to / kFiles >= 11;
    if (!((!startIn && endIn) || (startIn && captured))) return;
    if (royalsOf(b, them) == 0) return;  // game ended in step 2
    for (int n = 0; n < kSquares; ++n)
      if (chebyshev(n, m.to) == 1 && b[n] && colorOf(b[n]) == them && info(b[n]).fire && !frozen[n])
        return;  // passively burned
    m.promote = true;
    out.push_back(m);
  };

  for (int s = 0; s < kSquares; ++s) {
    if (!g.own(s) || frozen[s]) continue;
    for (int t = 0; t < kSquares; ++t) {
      const bool ok = t == s ? g.canPass(s) : g.reach2(s, t);
      if (ok) emit(Move{static_cast<int16_t>(s), kNoSquare, static_cast<int16_t>(t), false});
    }
    for (int mid = 0; mid < kSquares; ++mid) {
      if (chebyshev(s, mid) != 1) continue;
      for (int t = 0; t < kSquares; ++t)
        if (g.reach3(s, mid, t))
          emit(Move{static_cast<int16_t>(s), static_cast<int16_t>(mid), static_cast<int16_t>(t), false});
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

}  // namespace tenjiku
