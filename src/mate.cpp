// BNS / df-pn mate solver; see mate.h for the model. The branch number
// arithmetic, the threshold loop and the PV fallback follow daishogi's
// src/mate.cpp.

#include "mate.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "movegen.h"
#include "notation.h"

namespace tenjiku {

// =====================================================================
// Section 10 predicates
// =====================================================================

namespace {

bool firePiece(const Piece p) { return p && info(p).fire; }

// Does the move leave a fire demon on m.to (the mover, or its promotion)?
bool fireAfter(const Position& pos, const Move& m) {
  const KindInfo& ki = info(pos.board[m.from]);
  return ki.fire || (m.promote && info(static_cast<Kind>(ki.promotesTo)).fire);
}

}  // namespace

// Can a piece of kind k standing on s reach t in one move on some board
// (blocking ignored)? A superset of its moves: offsets in Sente's view.
class Reach {
 public:
  Reach() {
    for (int k = 0; k < KindCount; ++k) {
      const Movement& mv = info(static_cast<Kind>(k)).move;
      auto set = [&](int dx, int dy) {
        if (dx || dy) table_[k][dy + 15][dx + 15] = true;
      };
      for (int dy = -15; dy <= 15; ++dy)
        for (int dx = -15; dx <= 15; ++dx) {
          const int r = std::max(std::abs(dx), std::abs(dy));
          if (mv.lion || mv.eagle) {
            if (r <= 2) set(dx, dy);
          }
          if ((mv.area || mv.tetrarch) && r <= 3) set(dx, dy);
        }
      for (Dir d : mv.steps) set(d.dx, d.dy);
      auto line = [&](int dx, int dy, int limit) {
        for (int i = 1; i <= 15 && (limit == 0 || i <= limit); ++i) set(dx * i, dy * i);
      };
      for (const Ray& r : mv.rays) line(r.dx, r.dy, r.limit);
      for (Dir d : mv.jumpRays) line(d.dx, d.dy, 0);
      for (Dir d : mv.lionLines) line(d.dx, d.dy, 2);
      if (mv.tetrarch)
        for (Dir d : {Dir{0, -1}, Dir{0, 1}, Dir{1, -1}, Dir{-1, -1}, Dir{1, 1}, Dir{-1, 1}}) line(d.dx, d.dy, 0);
    }
  }
  bool operator()(Piece p, int from, int to) const {
    int dx = sqX(to) - sqX(from), dy = sqY(to) - sqY(from);
    if (colorOf(p) == Gote) {
      dx = -dx;
      dy = -dy;
    }
    return table_[kindOf(p)][dy + 15][dx + 15];
  }

 private:
  bool table_[KindCount][31][31] = {};
};

const Reach& reach() {
  static const Reach r;
  return r;
}

// A royal piece of D disappears only by capture in step 2 (on m.to or
// m.mid) or by active burn in step 6 (passive burn removes only the mover,
// which is not D's). A fire demon of A next to a royal after the move is
// either the mover (or a promoted mover) ending there, or one that already
// stands next to the royal. So, when no fire demon of A stands next to a
// royal of D, only captures of a royal and fire demon moves ending next to
// one can remove a royal: only the pieces that can reach a royal, or (fire
// demons and pieces promoting to one) a square next to a royal, are
// generated, and of their moves those are tried. Otherwise every move is
// tried. A move that removes all of D's royals removes at least one, so
// with two royals this is still a superset. Each candidate is played; it
// wins if D has no royal and A still has one afterwards (a step-2 capture of
// the last royal skips burning; the draw of 9.2 is not a win).
bool canWinAtOnce(const Position& pos) {
  const Color a = pos.sideToMove, d = ~a;
  int royals[kSquares];
  int nr = 0, ar = 0;
  for (int s = 0; s < kSquares; ++s) {
    const Piece p = pos.board[s];
    if (!p || !info(p).royal) continue;
    if (colorOf(p) == d) royals[nr++] = s;
    else ++ar;
  }
  if (nr == 0 || ar == 0) return false;  // the game is over: A has no move
  const Neighbours& nb = neighbours();
  bool demonNext = false;
  for (int i = 0; i < nr && !demonNext; ++i)
    for (int j = 0; j < nb.n[royals[i]]; ++j) {
      const Piece p = pos.board[nb.sq[royals[i]][j]];
      if (firePiece(p) && colorOf(p) == a) demonNext = true;
    }
  std::vector<Move> moves;
  if (demonNext) {
    moves = generateLegal(pos);
  } else {
    const SquareSet frozen = frozenSquares(pos);
    const Reach& rc = reach();
    for (int s = 0; s < kSquares; ++s) {
      const Piece p = pos.board[s];
      if (!p || colorOf(p) != a || frozen[s]) continue;
      const KindInfo& ki = info(p);
      const bool fire = ki.fire || (ki.promotesTo >= 0 && info(static_cast<Kind>(ki.promotesTo)).fire);
      bool relevant = false;
      for (int i = 0; i < nr && !relevant; ++i) {
        relevant = rc(p, s, royals[i]);
        for (int j = 0; fire && j < nb.n[royals[i]] && !relevant; ++j) relevant = rc(p, s, nb.sq[royals[i]][j]);
      }
      if (relevant) generatePieceMoves(pos, s, frozen, nr, moves);
    }
  }
  auto isRoyal = [&](int s) {
    if (s == kNoSquare) return false;
    const Piece p = pos.board[s];
    return p && colorOf(p) == d && info(p).royal;
  };
  auto hits = [&](const Move& m) { return (m.to != m.from && isRoyal(m.to)) || isRoyal(m.mid); };
  if (nr == 1)  // a step-2 capture of the last royal wins (9.1)
    for (const Move& m : moves)
      if (hits(m)) return true;
  for (const Move& m : moves) {
    bool candidate = demonNext || hits(m);
    if (!candidate && fireAfter(pos, m))
      for (int i = 0; i < nr && !candidate; ++i) candidate = dist(m.to, royals[i]) == 1;
    if (!candidate) continue;
    Position c = pos;
    c.apply(m);
    if (c.royals(d) == 0 && c.royals(a) > 0) return true;
  }
  return false;
}

bool fastInCheck(const Position& pos, Color c) {
  if (pos.sideToMove != c) return canWinAtOnce(pos);
  Position q = pos;
  q.sideToMove = ~c;
  return canWinAtOnce(q);
}

bool isMated(const Position& pos) {
  const Color us = pos.sideToMove, them = ~us;
  if (!fastInCheck(pos, us)) return false;
  for (const Move& m : generateLegal(pos)) {
    Position c = pos;
    c.apply(m);
    if (c.royals(them) == 0) return false;  // ends the game as a win or a draw
    if (c.royals(us) > 0 && !fastInCheck(c, us)) return false;
  }
  return true;
}

// =====================================================================
// Branch-number arithmetic (daishogi src/mate.cpp, from JHBR3/mate/bns.h)
// =====================================================================

namespace bns {

constexpr uint32_t kInf = 1u << 30;

inline uint32_t SatAdd(uint32_t a, uint32_t b) {
  const uint64_t s = static_cast<uint64_t>(a) + b;
  return s >= kInf ? kInf : static_cast<uint32_t>(s);
}

struct ChildView {
  uint32_t abn = 1, obn = 1;
};

struct Summary {
  uint32_t abn = 1, obn = 1;
  int best = -1;
  uint32_t second = kInf;
  uint32_t k = 0;
  bool proved = false, disproved = false;
  bool terminal() const { return proved || disproved; }
};

template <bool kOrNode, bool kPnDn>
inline Summary Summarize(const ChildView* c, int n) {
  Summary s;
  uint32_t best_rel = kInf, best_opp = kInf, second = kInf, k = 0;
  uint64_t opp_sum = 0;
  int best = -1;
  for (int i = 0; i < n; i++) {
    const uint32_t rel = kOrNode ? c[i].abn : c[i].obn;
    const uint32_t opp = kOrNode ? c[i].obn : c[i].abn;
    if (rel == 0) {
      s.best = i;
      s.proved = kOrNode;
      s.disproved = !kOrNode;
      if (kOrNode) {
        s.abn = 0;
        s.obn = kInf;
      } else {
        s.abn = kInf;
        s.obn = 0;
      }
      return s;
    }
    if (kPnDn) opp_sum += opp;
    if (rel >= kInf) continue;
    k++;
    if (rel < best_rel || (kPnDn && rel == best_rel && opp < best_opp)) {
      second = best_rel;
      best_rel = rel;
      best_opp = opp;
      best = i;
    } else if (rel < second) {
      second = rel;
    }
  }
  const bool exhausted = kPnDn ? opp_sum == 0 : k == 0;
  if (exhausted) {
    s.proved = !kOrNode;
    s.disproved = kOrNode;
    if (kOrNode) {
      s.abn = kInf;
      s.obn = 0;
    } else {
      s.abn = 0;
      s.obn = kInf;
    }
    return s;
  }
  const uint32_t node_rel = best_rel;
  const uint32_t node_opp = kPnDn ? (opp_sum >= kInf ? kInf : static_cast<uint32_t>(opp_sum))
                                  : SatAdd(best_opp, k - 1);
  s.abn = kOrNode ? node_rel : node_opp;
  s.obn = kOrNode ? node_opp : node_rel;
  s.best = best;
  s.second = second;
  s.k = k;
  return s;
}

template <bool kOrNode>
inline void ChildThresholds(const Summary& s, const ChildView& best, uint32_t abn_th, uint32_t obn_th,
                            uint32_t* child_abn_th, uint32_t* child_obn_th) {
  const uint32_t rel_th = kOrNode ? abn_th : obn_th;
  const uint32_t opp_th = kOrNode ? obn_th : abn_th;
  const uint32_t node_opp = kOrNode ? s.obn : s.abn;
  const uint32_t best_opp = kOrNode ? best.obn : best.abn;
  const uint32_t rel_out = rel_th < SatAdd(s.second, 1) ? rel_th : SatAdd(s.second, 1);
  const uint32_t opp_out = opp_th >= kInf ? kInf : opp_th - (node_opp - best_opp);
  *child_abn_th = kOrNode ? rel_out : opp_out;
  *child_obn_th = kOrNode ? opp_out : rel_out;
}

constexpr ChildView NoMateView() { return ChildView{kInf, 0}; }

}  // namespace bns

// =====================================================================
// MateSolver
// =====================================================================

namespace {

struct Child {
  Move move;
  uint64_t hash = 0;
  bns::ChildView view;
  bool pinned = false;  // view fixed locally; never re-probe the TT
  uint8_t taint = 0;    // route-dependent no-mate: kPlyTaint, kCycleTaint
};

constexpr uint64_t kGolden = 0x9E3779B97F4A7C15ull;
constexpr uint8_t kPlyTaint = 1, kCycleTaint = 2;

// Children of an OR node (A to move): checking moves. Returns true if A can
// win at once. A move that ends the game otherwise (A loses, or the draw of
// 9.2) leaves a side without a royal, so it is not check.
bool orChildren(const Position& pos, std::vector<Child>& out) {
  if (canWinAtOnce(pos)) return true;
  const Color d = ~pos.sideToMove;
  for (const Move& m : generateLegal(pos)) {
    Position c = pos;
    c.apply(m);
    if (fastInCheck(c, d)) out.push_back(Child{m, c.key(), {}, false, 0});
  }
  return false;
}

// Children of an AND node (D to move): escapes. Returns true if D is mated
// (no escape), given that D is in check.
bool andChildren(const Position& pos, std::vector<Child>& out) {
  const Color d = pos.sideToMove, a = ~d;
  for (const Move& m : generateLegal(pos)) {
    Position c = pos;
    c.apply(m);
    if (c.royals(a) == 0) {  // D wins or draws at once: refuted
      out.push_back(Child{m, c.key(), bns::NoMateView(), true, 0});
      continue;
    }
    if (c.royals(d) == 0) continue;  // D loses at once
    if (!fastInCheck(c, d)) out.push_back(Child{m, c.key(), {}, false, 0});
  }
  return out.empty();
}

}  // namespace

MateSolver::MateSolver(size_t ttMb) {
  const size_t want = (ttMb << 20) / sizeof(TTEntry);
  size_t n = size_t{1} << 16;
  while (n * 2 <= want) n *= 2;
  ttMask_ = n - 1;
  tt_.resize(n);
}

MateSolver::TTEntry* MateSolver::probe(uint64_t hash, int ply) {
  const uint64_t mixed = hash + static_cast<uint64_t>(ply) * kGolden;
  TTEntry& e = tt_[mixed & ttMask_];
  return e.tag == mixed && e.gen == gen_ ? &e : nullptr;
}

MateSolver::TTEntry* MateSolver::store(uint64_t hash, int ply) {
  const uint64_t mixed = hash + static_cast<uint64_t>(ply) * kGolden;
  TTEntry& e = tt_[mixed & ttMask_];
  e.tag = mixed;
  e.gen = gen_;
  return &e;
}

template <bool kOrNode, bool kPnDn>
void MateSolver::searchImpl(const Position& pos, uint64_t hash, int ply, uint32_t abnTh, uint32_t obnTh,
                            uint32_t& outAbn, uint32_t& outObn, uint8_t& outTaint) {
  ++nodes_;
  if (ply > maxPlySeen_) maxPlySeen_ = ply;

  if (TTEntry* e = probe(hash, ply)) {
    if (e->abn == 0 || e->obn == 0) {
      outAbn = e->abn;
      outObn = e->obn;
      outTaint = 0;
      return;
    }
  }
  auto finish = [&](uint32_t a, uint32_t o, uint8_t taint) {
    if (!taint) {
      TTEntry* e = store(hash, ply);
      e->abn = a;
      e->obn = o;
    }
    outAbn = a;
    outObn = o;
    outTaint = taint;
  };

  std::vector<Child> children;
  if constexpr (kOrNode) {
    if (orChildren(pos, children)) return finish(0, bns::kInf, 0);
    if (children.empty()) return finish(bns::kInf, 0, 0);  // no check: no mate
  } else {
    if (andChildren(pos, children)) return finish(0, bns::kInf, 0);  // mated
  }

  std::vector<bns::ChildView> views(children.size());
  const int n = static_cast<int>(children.size());
  int refreshOnly = -1;
  for (;;) {
    const int lo = refreshOnly < 0 ? 0 : refreshOnly;
    const int hi = refreshOnly < 0 ? n : refreshOnly + 1;
    for (int i = lo; i < hi; ++i) {
      if (children[i].pinned) {
        views[i] = children[i].view;
        continue;
      }
      if (TTEntry* e = probe(children[i].hash, ply + 1))
        views[i] = {e->abn, e->obn};
      else
        views[i] = {1, 1};
    }
    const bns::Summary s = bns::Summarize<kOrNode, kPnDn>(views.data(), n);

    if (s.terminal()) {
      uint8_t taint = 0;
      if (s.disproved) {
        if (s.best >= 0)
          taint = children[s.best].taint;
        else
          for (const Child& ch : children) taint |= ch.taint;
      }
      return finish(s.abn, s.obn, taint);
    }

    {
      TTEntry* e = store(hash, ply);
      e->abn = s.abn;
      e->obn = s.obn;
    }

    if (abnTh <= s.abn || obnTh <= s.obn || nodes_ >= nodeLimit_) {
      outAbn = s.abn;
      outObn = s.obn;
      outTaint = 0;
      return;
    }

    uint32_t cthA, cthB;
    bns::ChildThresholds<kOrNode>(s, views[s.best], abnTh, obnTh, &cthA, &cthB);
    Child& ch = children[s.best];

    // Route-dependent child terminals: ply limit, then a cycle on the route.
    const bool atLimit = ply + 1 >= maxPly_;
    if (atLimit || std::find(path_.begin(), path_.end(), ch.hash) != path_.end()) {
      ch.view = bns::NoMateView();
      ch.pinned = true;
      ch.taint = atLimit ? kPlyTaint : kCycleTaint;
      refreshOnly = s.best;
      continue;
    }

    Position cpos = pos;
    cpos.apply(ch.move);
    path_.push_back(ch.hash);
    uint32_t ra, rb;
    uint8_t rt;
    searchImpl<!kOrNode, kPnDn>(cpos, ch.hash, ply + 1, cthA, cthB, ra, rb, rt);
    path_.pop_back();
    ch.view = {ra, rb};
    ch.taint = rt;
    ch.pinned = true;  // keep returned values; tainted ones are not in the TT
    refreshOnly = s.best;
  }
}

bool MateSolver::pvValidates(const Position& root, const std::vector<Move>& pv) const {
  const Color a = root.sideToMove, d = ~a;
  if (static_cast<int>(pv.size()) > mateHorizon(maxPly_)) return false;
  Position pos = root;
  for (size_t i = 0; i < pv.size(); ++i) {
    if (pos.royals(d) == 0 || pos.royals(a) == 0) return false;  // the game is over
    if (!isLegal(pos, pv[i])) return false;
    pos.apply(pv[i]);
    if (i % 2 == 0) {  // A's move: wins at once, or gives check
      if (pos.royals(d) == 0) return pos.royals(a) > 0 && i + 1 == pv.size();
      if (!fastInCheck(pos, d)) return false;
    } else {  // D's move: an escape that does not end the game
      if (pos.royals(a) == 0 || pos.royals(d) == 0 || fastInCheck(pos, d)) return false;
    }
  }
  return pos.sideToMove == d && isMated(pos);
}

void MateSolver::extractPv(const Position& root, MateAnswer& out) {
  const Color a = root.sideToMove, d = ~a;
  Position pos = root;
  std::vector<Move> pv;
  for (int ply = 0; ply < mateHorizon(maxPly_); ++ply) {
    if (pos.royals(d) == 0) break;
    Move chosen;
    bool found = false;
    if (pos.sideToMove == a) {
      for (const Move& m : generateLegal(pos)) {
        Position c = pos;
        c.apply(m);
        if (c.royals(d) == 0 && c.royals(a) > 0) {
          chosen = m;
          found = true;
          break;
        }
      }
      if (!found)
        for (const Move& m : generateLegal(pos)) {
          Position c = pos;
          c.apply(m);
          TTEntry* e = probe(c.key(), ply + 1);
          if (e && e->abn == 0 && fastInCheck(c, d)) {
            chosen = m;
            found = true;
            break;
          }
        }
    } else {
      if (isMated(pos)) break;
      for (const Move& m : generateLegal(pos)) {
        Position c = pos;
        c.apply(m);
        if (c.royals(a) == 0 || c.royals(d) == 0 || fastInCheck(c, d)) continue;
        TTEntry* e = probe(c.key(), ply + 1);
        if (e && e->abn == 0) {
          chosen = m;
          found = true;
          break;
        }
      }
    }
    if (!found) break;
    pv.push_back(chosen);
    pos.apply(chosen);
  }
  out.pv = std::move(pv);
  out.matePly = static_cast<int>(out.pv.size());
}

void MateSolver::extractPvByResolve(const Position& root, MateAnswer& out, size_t budget) {
  // Greedy re-solve walk: each candidate child is re-solved with a ply limit
  // equal to the remaining line budget, taking the child whose proof is
  // shallowest; the budget then shrinks to that depth, so the walk ends.
  const Color a = root.sideToMove, d = ~a;
  const int savedMaxPly = maxPly_;
  extractPv_ = false;
  Position pos = root;
  std::vector<Move> pv;
  std::vector<uint64_t> seen{pos.key()};
  int lineBudget = savedMaxPly;
  for (int ply = 0; ply < mateHorizon(savedMaxPly); ++ply) {
    maxPly_ = lineBudget - 1 > 0 ? lineBudget - 1 : 1;
    Move best;
    int bestDepth = 0;
    bool found = false, done = false;
    if (pos.sideToMove == d) {
      if (isMated(pos)) break;
      for (const Move& m : generateLegal(pos)) {
        Position c = pos;
        c.apply(m);
        if (c.royals(a) == 0 || c.royals(d) == 0 || fastInCheck(c, d)) continue;
        if (std::count(seen.begin(), seen.end(), c.key())) continue;
        MateAnswer sub = solveInternal(c, budget);
        if (sub.result != MateResult::kMate) continue;
        if (!found || sub.proofDepth < bestDepth) {
          best = m;
          bestDepth = sub.proofDepth;
          found = true;
        }
      }
    } else {
      for (const Move& m : generateLegal(pos)) {
        Position c = pos;
        c.apply(m);
        if (c.royals(d) == 0 && c.royals(a) > 0) {
          best = m;
          found = done = true;
          break;
        }
        if (!fastInCheck(c, d) || std::count(seen.begin(), seen.end(), c.key())) continue;
        MateAnswer sub = solveAndInternal(c, budget);
        if (sub.result != MateResult::kMate) continue;
        if (!found || sub.proofDepth < bestDepth) {
          best = m;
          bestDepth = sub.proofDepth;
          found = true;
        }
      }
    }
    if (!found) {
      pv.clear();
      break;
    }
    pv.push_back(best);
    pos.apply(best);
    seen.push_back(pos.key());
    lineBudget = bestDepth + 1 < lineBudget ? bestDepth + 1 : lineBudget - 1;
    if (done) break;
  }
  maxPly_ = savedMaxPly;
  extractPv_ = true;
  out.pv = std::move(pv);
  out.matePly = static_cast<int>(out.pv.size());
}

MateAnswer MateSolver::solve(const Position& root, size_t nodeLimit, bool wantPv) {
  if (root.royals(Sente) == 0 || root.royals(Gote) == 0) return MateAnswer{};
  const bool saved = extractPv_;
  extractPv_ = wantPv;
  MateAnswer out = solveInternal(root, nodeLimit);
  extractPv_ = saved;
  return out;
}

MateAnswer MateSolver::solveInternal(const Position& root, size_t nodeLimit) {
  return solveRooted<true>(root, nodeLimit);
}

MateAnswer MateSolver::solveAndInternal(const Position& root, size_t nodeLimit) {
  return solveRooted<false>(root, nodeLimit);
}

template <bool kOrRoot>
MateAnswer MateSolver::solveRooted(const Position& root, size_t nodeLimit) {
  if (++gen_ == 0) {  // generation counter wrapped: clear once
    std::fill(tt_.begin(), tt_.end(), TTEntry{});
    gen_ = 1;
  }
  path_.clear();
  nodes_ = 0;
  nodeLimit_ = nodeLimit;
  maxPlySeen_ = 0;

  MateAnswer out;
  const uint64_t h = root.key();
  path_.push_back(h);
  uint32_t ra, rb;
  uint8_t rt;
  if (pndn_)
    searchImpl<kOrRoot, true>(root, h, 0, bns::kInf, bns::kInf, ra, rb, rt);
  else
    searchImpl<kOrRoot, false>(root, h, 0, bns::kInf, bns::kInf, ra, rb, rt);

  out.nodes = nodes_;
  out.proofDepth = maxPlySeen_;
  if (ra == 0) {
    out.result = MateResult::kMate;
    if (kOrRoot && extractPv_) {
      extractPv(root, out);
      if (!pvValidates(root, out.pv)) extractPvByResolve(root, out, nodeLimit);
      if (!pvValidates(root, out.pv)) {
        std::fprintf(stderr, "error: mate pv failed self-validation: %s\n", toSfen(root).c_str());
        out.result = MateResult::kUnknown;
        out.pv.clear();
        out.matePly = 0;
      }
    }
  } else if (rb == 0 && !(rt & kPlyTaint)) {
    // A disproof that rests on cycles relative to the root's own route is
    // final; one that met the ply limit is not.
    out.result = MateResult::kNoMate;
  } else if (rb != 0) {
    out.nodeLimitReached = true;
  }
  return out;
}

}  // namespace tenjiku
