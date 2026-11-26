#include "movegen.h"

#include <algorithm>

namespace tenjiku {

namespace {

// Raw (non-promoting) moves of the piece on s, possibly with duplicates.
class PieceMoves {
 public:
  PieceMoves(const Position& pos, int s, bool lastRoyal, std::vector<Move>& out)
      : pos_(pos), s_(s), us_(colorOf(pos.board[s])), lastRoyal_(lastRoyal), out_(out) {}

  void generate() {
    const KindInfo& ki = info(pos_.board[s_]);
    const Movement& mv = ki.move;
    for (Dir d : mv.steps) {
      int t;
      if (target(physical(d, us_), 1, t) && !own(t)) add(t);
    }
    for (const Ray& r : mv.rays) slide(physical(Dir{r.dx, r.dy}, us_), r.limit, 1);
    for (Dir d : mv.jumpRays) jumpSlide(physical(d, us_), ki.jumpRank);
    if (mv.lion) lion();
    for (Dir d : mv.lionLines) lionLine(physical(d, us_));
    if (mv.eagle) eagle();
    if (mv.area) area();
    if (mv.tetrarch) tetrarch();
  }

 private:
  bool own(int t) const { return pos_.board[t] && colorOf(pos_.board[t]) == us_; }
  bool enemy(int t) const { return pos_.board[t] && colorOf(pos_.board[t]) != us_; }
  bool empty(int t) const { return !pos_.board[t]; }
  // 11.3: capturing the opponent's last royal on the first square of a
  // lion-type move ends the move there (<from><t1> only; no continuation,
  // no igui).
  bool continues(int t1) const {
    return enemy(t1) && !(lastRoyal_ && info(pos_.board[t1]).royal);
  }
  void add(int to, int mid = kNoSquare) {
    out_.push_back(Move{static_cast<int16_t>(s_), static_cast<int16_t>(mid),
                        static_cast<int16_t>(to), false});
  }
  void pass() { add(s_); }
  // The square k steps of d away from s, if on the board.
  bool target(Dir d, int k, int& t) const { return offset(d.dx * k, d.dy * k, t); }
  bool offset(int dx, int dy, int& t) const {
    const int x = sqX(s_) + dx, y = sqY(s_) + dy;
    if (!onBoard(x, y)) return false;
    t = makeSq(x, y);
    return true;
  }

  // Ordinary slide from the `first`-th square on (limit 0 = unlimited).
  void slide(Dir d, int limit, int first) {
    int t;
    for (int k = first; (limit == 0 || k <= limit) && target(d, k, t); ++k) {
      if (own(t)) return;
      add(t);
      if (enemy(t)) return;
    }
  }

  // 7.1: ordinary slide without capture; a capture may jump any number of
  // pieces of strictly lower jump rank.
  void jumpSlide(Dir d, int rank) {
    const bool lowerOnly = options().jumpCapture == JumpCapture::LowerOnly;
    int jumped = 0, t;
    for (int k = 1; target(d, k, t); ++k) {
      const Piece p = pos_.board[t];
      if (!p) {
        if (jumped == 0) add(t);
        continue;
      }
      const int r = info(p).jumpRank;
      if (colorOf(p) != us_ && (jumped == 0 || !lowerOnly || r < rank)) add(t);
      if (r >= rank) return;
      ++jumped;
    }
  }

  // 6.1.
  void lion() {
    int t;
    for (int dy = -2; dy <= 2; ++dy)
      for (int dx = -2; dx <= 2; ++dx)
        if ((dx || dy) && offset(dx, dy, t) && !own(t)) add(t);
    const Neighbours& nb = neighbours();
    bool canPass = false;
    for (int i = 0; i < nb.n[s_]; ++i) {
      const int t1 = nb.sq[s_][i];
      if (empty(t1)) canPass = true;
      if (!continues(t1)) continue;
      for (int j = 0; j < nb.n[t1]; ++j) {
        const int t2 = nb.sq[t1][j];
        if (t2 == s_ || !own(t2)) add(t2, t1);
      }
    }
    if (canPass) pass();
  }

  // 6.2.
  void lionLine(Dir d) {
    int t1, t2;
    if (!target(d, 1, t1)) return;
    const bool hasT2 = target(d, 2, t2);
    if (!own(t1)) add(t1);
    if (hasT2 && !own(t2)) add(t2);
    if (continues(t1)) {
      if (hasT2 && !own(t2)) add(t2, t1);
      add(s_, t1);
    }
    if (empty(t1)) pass();
  }

  // 6.3.
  void eagle() {
    static const Dir all8[] = {{0, -1}, {0, 1}, {1, 0}, {-1, 0},
                               {1, -1}, {-1, -1}, {1, 1}, {-1, 1}};
    int t;
    for (Dir d : all8)
      if (target(d, 2, t) && !own(t)) add(t);
    bool canPass = false;
    for (int i = 4; i < 8; ++i) {
      int t1;
      if (!target(all8[i], 1, t1)) continue;
      if (empty(t1)) canPass = true;
      if (!continues(t1)) continue;
      for (int j = 4; j < 8; ++j) {
        const int x = sqX(t1) + all8[j].dx, y = sqY(t1) + all8[j].dy;
        if (!onBoard(x, y)) continue;
        const int t2 = makeSq(x, y);
        if (t2 == s_ || !own(t2)) add(t2, t1);
      }
    }
    if (canPass) pass();
  }

  // 7.2: up to three king steps; squares entered before the last must be
  // empty (the start square counts as empty once left).
  void area() {
    const Neighbours& nb = neighbours();
    SquareSet second;  // empty squares reachable in two steps
    bool canPass = false;
    auto dest = [&](int t) {
      if (t != s_ && !own(t)) add(t);
    };
    for (int i = 0; i < nb.n[s_]; ++i) {
      const int a = nb.sq[s_][i];
      dest(a);
      if (!empty(a)) continue;
      canPass = true;
      for (int j = 0; j < nb.n[a]; ++j) {
        const int b = nb.sq[a][j];
        dest(b);
        if (b != s_ && empty(b)) second.set(b);
      }
    }
    for (int i = 0; i < nb.n[s_]; ++i) {  // the third step, via the second ring
      const int a = nb.sq[s_][i];
      if (!empty(a)) continue;
      for (int j = 0; j < nb.n[a]; ++j) {
        const int b = nb.sq[a][j];
        if (!second[b]) continue;
        second.reset(b);
        for (int k = 0; k < nb.n[b]; ++k) dest(nb.sq[b][k]);
      }
    }
    if (canPass) pass();
  }

  // 7.4.
  void tetrarch() {
    static const Dir skipDirs[] = {{0, -1}, {0, 1}, {1, -1}, {-1, -1}, {1, 1}, {-1, 1}};
    for (Dir d : skipDirs) slide(d, 0, 2);
    const Neighbours& nb = neighbours();
    int t;
    for (int dy = -3; dy <= 3; ++dy)
      for (int dx = -3; dx <= 3; ++dx) {
        const int r = std::max(std::abs(dx), std::abs(dy));
        if (r < 2 || !offset(dx, dy, t) || own(t)) continue;
        if (r == 2) {
          add(t);
          continue;
        }
        for (int j = 0; j < nb.n[t]; ++j) {
          const int u = nb.sq[t][j];
          if (dist(u, s_) == 2 && empty(u)) {
            add(t);
            break;
          }
        }
      }
    for (int i = 0; i < nb.n[s_]; ++i) {
      const int v = nb.sq[s_][i];
      if (enemy(v)) add(s_, v);  // igui
    }
  }

  const Position& pos_;
  const int s_;
  const Color us_;
  const bool lastRoyal_;  // the opponent has exactly one royal piece
  std::vector<Move>& out_;
};

}  // namespace

namespace {

void pieceMoves(const Position& pos, int s, const SquareSet& frozen, int theirRoyals, std::vector<Move>& raw,
                std::vector<Move>& out) {
  const Piece p = pos.board[s];
  const Color us = pos.sideToMove, them = ~us;
  if (!p || colorOf(p) != us || frozen[s]) return;
  const Neighbours& nb = neighbours();
  raw.clear();
  PieceMoves(pos, s, theirRoyals == 1, raw).generate();
  std::sort(raw.begin(), raw.end());
  raw.erase(std::unique(raw.begin(), raw.end()), raw.end());
  const KindInfo& ki = info(p);
  for (const Move& m : raw) {
    out.push_back(m);
    if (ki.promotesTo < 0) continue;
    const Piece atTo = m.to != s ? pos.board[m.to] : Piece{0};
    const Piece atMid = m.mid != kNoSquare ? pos.board[m.mid] : Piece{0};
    const bool captures = atTo || atMid;
    const bool eligible = inZone(s, us) ? captures : inZone(m.to, us);
    if (!eligible) continue;
    // 11.3: no promoting form if the game ends in step 2 ...
    const int royalsTaken = (atTo && info(atTo).royal) + (atMid && info(atMid).royal);
    if (royalsTaken == theirRoyals) continue;
    // ... or if the piece is removed by passive burn (step 4).
    bool burned = false;
    for (int j = 0; j < nb.n[m.to] && !burned; ++j) {
      const int t = nb.sq[m.to][j];
      const Piece q = pos.board[t];
      burned = q && colorOf(q) == them && info(q).fire && !frozen[t] && t != m.mid;
    }
    if (burned) continue;
    Move pm = m;
    pm.promote = true;
    out.push_back(pm);
  }
}

}  // namespace

void generatePieceMoves(const Position& pos, int s, const SquareSet& frozen, int theirRoyals,
                        std::vector<Move>& out) {
  std::vector<Move> raw;
  pieceMoves(pos, s, frozen, theirRoyals, raw, out);
}

std::vector<Move> generateLegal(const Position& pos) {
  std::vector<Move> out;
  const Color us = pos.sideToMove, them = ~us;
  const int theirRoyals = pos.royals(them);
  if (theirRoyals == 0 || pos.royals(us) == 0) return out;
  const SquareSet frozen = frozenSquares(pos);
  out.reserve(256);
  std::vector<Move> raw;
  raw.reserve(128);
  for (int s = 0; s < kSquares; ++s)
    if (pos.board[s] && colorOf(pos.board[s]) == us) pieceMoves(pos, s, frozen, theirRoyals, raw, out);
  return out;
}

bool isLegal(const Position& pos, const Move& m) {
  const std::vector<Move> moves = generateLegal(pos);
  return std::binary_search(moves.begin(), moves.end(), m);
}

bool inCheck(const Position& pos, Color c) {
  if (pos.royals(c) == 0 || pos.royals(~c) == 0) return false;
  Position q = pos;
  q.sideToMove = ~c;
  for (const Move& m : generateLegal(q)) {
    Position r = q;
    r.apply(m);
    if (r.royals(c) == 0 && r.royals(~c) > 0) return true;
  }
  return false;
}

uint64_t perft(const Position& pos, int depth) {
  if (depth == 0) return 1;
  const std::vector<Move> moves = generateLegal(pos);
  if (depth == 1) return moves.size();
  uint64_t n = 0;
  for (const Move& m : moves) {
    Position next = pos;
    next.apply(m);
    n += perft(next, depth - 1);
  }
  return n;
}

}  // namespace tenjiku
