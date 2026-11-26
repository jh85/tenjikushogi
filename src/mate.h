// Tenjiku mate solver: BNS (branch number search), with an optional
// proof/disproof-number (df-pn style) arithmetic. The search engine (branch
// number arithmetic, transposition table, PV extraction) is ported from
// daishogi (src/mate.{h,cpp}), itself a port of chushogi's; the check and
// mate model is that of RULES.md section 10.
//
// Model (section 10, RULES.md v1.3: defined by game results). The side to
// move at the root is the attacker A, the other side the defender D. A
// move "wins at once" if afterwards the opponent has no royal piece and the
// mover still has one (9.1, or 9.2 after burning); a move after which
// neither side has a royal (the draw of 9.2) is not a win.
//  * A node where A is to move (OR node) is proved if A has a move that
//    wins at once. Otherwise A's candidate moves are the checking moves:
//    those after which D is in check (A, if on move, would have a move that
//    wins at once). Without one the node is not a mate.
//  * A node where D is to move (AND node) is proved if D is mated: in check,
//    and every legal move either loses at once or leaves D in check, which
//    includes having no legal move at all. A move of D that ends the game
//    at once as a win or a draw for D (A has no royal afterwards) is an
//    escape that refutes the mate. The other escapes are the moves after
//    which both sides have a royal and D is not in check.
//
// A player with two royal pieces is in check only if one move would remove
// both (a burn of both, a lion-type double capture, or a capture and a
// burn).
//
// A proved root therefore means: A can give check on every move and mate D
// within the ply limit, a forced win under 9.1-9.3 (repetition aside).
// Checks and escapes are the exact section 10 predicates; the fast check
// test decides them without trying every reply.
//
// Not modelled: repetition (section 9.4) and the game history before the
// root. A line that returns to a position on the current route is not a
// mate (a proof is acyclic); such results are not stored in the
// transposition table. A disproof that met the ply limit is reported as
// kUnknown, one that met only cycles as kNoMate.
//
// Line length. The root is ply 0; nodes are searched up to ply maxPly - 1.
// A proved mate removes D's last royal within mateHorizon(maxPly) plies
// (moves), the removing move included.

#pragma once

#include <cstdint>
#include <vector>

#include "position.h"

namespace tenjiku {

enum class MateResult { kMate, kNoMate, kUnknown };

inline int mateHorizon(int maxPly) { return maxPly % 2 ? maxPly : maxPly + 1; }

// Section 10, decided without applying every reply. All functions are
// exact: they agree with the definitions applied literally (movegen.h,
// inCheck).
//
// Can the side to move of `pos` play a legal move that wins at once: the
// other side has no royal piece afterwards and the mover still has one?
bool canWinAtOnce(const Position& pos);
// Is player c in check in `pos` (whoever is to move)? False if c has no
// royal piece (the game is already over).
bool fastInCheck(const Position& pos, Color c);
// Is the side to move mated (section 10)?
bool isMated(const Position& pos);

struct MateAnswer {
  MateResult result = MateResult::kUnknown;
  std::vector<Move> pv;  // mating line when kMate (and the PV was requested)
  uint64_t nodes = 0;
  int matePly = 0;       // pv length
  int proofDepth = 0;    // deepest ply the search reached
  // kUnknown only: true if the node limit stopped the search; false if the
  // search finished and found no mate within the ply limit (or the game
  // was already over at the root).
  bool nodeLimitReached = false;
};

class MateSolver {
 public:
  explicit MateSolver(size_t ttMb = 32);

  // Branch-number (BNS) arithmetic when false (default), proof/disproof
  // number arithmetic when true.
  void setPnDnArithmetic(bool v) { pndn_ = v; }
  void setMaxPly(int p) { maxPly_ = p; }
  int maxPly() const { return maxPly_; }

  // kMate: proved (see the model above). kNoMate: no checking sequence
  // mates at any length (A may still win by other means). kUnknown: the
  // node or ply limit was reached first, or the game is already over at the
  // root (a side without a royal piece).
  MateAnswer solve(const Position& root, size_t nodeLimit, bool wantPv = true);

  // For the PV walk: solve() without the entry guard, and the AND-rooted
  // variant (the root is the defender to move; kMate means the attacker's
  // mate still holds).
  MateAnswer solveInternal(const Position& root, size_t nodeLimit);
  MateAnswer solveAndInternal(const Position& root, size_t nodeLimit);

  // Does `pv` replay legally from `root` and end with D's royals gone or D
  // mated, within the ply limit?
  bool pvValidates(const Position& root, const std::vector<Move>& pv) const;

 private:
  bool pndn_ = false;
  int maxPly_ = 41;
  size_t ttMask_ = 0;
  uint32_t gen_ = 0;

  struct TTEntry {
    uint64_t tag = 0;
    uint32_t abn = 1, obn = 1;
    uint32_t gen = 0;
  };
  std::vector<TTEntry> tt_;

  size_t nodes_ = 0, nodeLimit_ = 0;
  int maxPlySeen_ = 0;
  std::vector<uint64_t> path_;  // keys along the current route
  bool extractPv_ = true;

  template <bool kOrRoot>
  MateAnswer solveRooted(const Position& root, size_t nodeLimit);

  TTEntry* probe(uint64_t hash, int ply);
  TTEntry* store(uint64_t hash, int ply);

  template <bool kOrNode, bool kPnDn>
  void searchImpl(const Position& pos, uint64_t hash, int ply, uint32_t abnTh, uint32_t obnTh,
                  uint32_t& outAbn, uint32_t& outObn, uint8_t& outTaint);

  void extractPv(const Position& root, MateAnswer& out);
  // Fallback when the TT walk cannot reproduce a line: re-solve each child.
  void extractPvByResolve(const Position& root, MateAnswer& out, size_t budget);
};

}  // namespace tenjiku
