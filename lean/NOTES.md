# Notes on the Lean formalization (stage 5)

## What is here

| Path | Contents |
|---|---|
| `Tenjiku/` | The executable model of RULES.md sections 2–10 (v1.8), both rule options. About 900 lines, core Lean 4 only (v4.36.0, no Mathlib). |
| `Main.lean` | `tenjiku-lean`, a line protocol used by the cross-checks (`legal`, `transitions`, `status`, `perft`, `symcheck`, ...). |
| `Tests/Regression.lean` | The finding positions and SFEN cases as `#guard` checks, run on every build. |
| `Proofs/` | The theorems of step 3, about 2,100 lines. `Proofs/Summary.lean` prints the axioms each one uses (`results/axioms.txt`). |
| `FINDINGS.md`, `CROSSCHECK.md` | Steps 1 and 2. |

Build: `./build.sh` (2 cores, nice 19). A clean build of everything
(model, executable, regression tests and all proofs) takes about 25 seconds
on 2 cores.

## Status of the theorems

"Proved" means checked by Lean with no `sorry`, using only the standard
axioms (`propext`, `Classical.choice`, `Quot.sound`). Nothing uses
`native_decide`. The finite facts are checked by `decide +kernel`, that is,
by evaluation in the kernel.

| | Statement | Status | Lean name |
|---|---|---|---|
| a | Move resolution is total and deterministic | Proved, mostly by construction. `playMove` is a total function of (options, position, written move). Also proved: removals depend only on the set of removed squares, so step 6 is simultaneous; and a legal move always has a mover. | `resolution_total_det`, `removal_order_irrelevant`, `legal_has_mover` |
| b | After a move with which the game continues, no piece is adjacent to an unfrozen enemy fire demon | Proved, for 256-square boards (every SFEN position; moves keep the size, `playMove_size`). | `fire_demon_invariant` |
| c | The seniority order lists each tetrarch on the board exactly once, and nothing else | Proved as an invariant: valid before a legal move ⇒ valid after it, including after a game-ending capture (v1.6 step 2). Not proved: that `parseSfen` only accepts valid orders (tested by the F6/F7 regression cases). | `order_valid` |
| d | The result is exactly one of Sente wins, Gote wins, draw, ongoing | Proved. The four-way split is by construction. The substantive part, also proved for games reached by legal moves: a 9.1/9.2 ending never coincides with a repetition, a repetition never coincides with "no legal move", and the no-royal rule of section 9 competes with 9.3 only in a set-up position (F16). | `Game.outcome_spec`, `section9_no_conflict` |
| e | Mate is sound | Proved, on games with their history (as v1.6 section 10 says). If the side to move is mated, then after any of its legal moves it has lost, or the opponent has a legal move that wins at once. | `mate_sound` |
| f | The two descriptions of the tetrarch area move agree | Proved, for every position and start square on the board. The generator (description 1, read with the 7.2 rule as v1.6 now says) gives exactly the normative set (description 2). | `tArea_equiv` |
| g | Legal moves and results commute with 180° rotation plus colour swap, and with mirroring | **Not proved (`sorry`).** Tested exactly (equal positions, orders and results) on all 7,652 sample positions under all four option combinations, with 0 failures (`symcheck.py`, `results/symcheck.txt`). Proved ingredient: every piece profile is left-right symmetric. | `symmetry_rot`, `symmetry_mir` (+ `_onto`) |
| h | Written moves are unambiguous | Proved. Two moves with on-board squares and the same written form are equal, hence so are two legal moves; the effect is a function of the written move. | `toUsi_injective`, `legal_toUsi_injective` |
| i | Every game terminates | Proved. A game reached by legal moves from a well-formed set-up position (256 squares, known pieces, valid order) has at most 3·\|U\| + 1 positions, where U is an explicit finite list of positions. The bound is astronomically large; the content is that it exists. | `game_terminates` |

Further theorems proved along the way:
* kind counts 36 / 30 (`kind_counts`);
* exactly KI, LH, FE, VG, GG, FI do not promote (`non_promoting`);
* promotion lands in the table and is final (`promotion_closed`);
* all profiles are left-right symmetric (`profiles_symmetric`);
* section 8 dead pieces have no moves (`dead_no_moves`);
* active tetrarchs are never frozen (`active_not_frozen`);
* every generated move starts on its piece, stays on the board, never ends on a friendly piece except back on its start, and its first-step capture square holds an enemy (`legal_ok`);
* square geometry: `mem_neighbours`, `dist_triangle`, `midpoint`.

Checked by computation but not proved: perft, the cross-check, and that
the 3.4 diagram equals the SFEN.

## What was hard, and what it cost

Rough effort, in proof lines and build iterations:

| Theorem | Lines | Iterations | Main difficulty |
|---|---|---|---|
| d | 230 | 4 | Game histories (`dropLast`, `getLast?`) and the royal count after a game-ending capture |
| e | 50 | 3 | Nothing, once (d)'s lemmas existed |
| tables, dead pieces | 130 | 6 | `decide` cannot evaluate `String` functions; `decide +kernel` can |
| b | 300 | 5 | Showing step 6 leaves the active tetrarchs unchanged: a fold-simulation lemma for the seniority procedure |
| f | 65 | 2 | Plus 80 lines of geometry shared with b, c, h |
| generators | 270 | 4 | Twelve movement kinds, each unfolded once |
| c | 250 | 6 | The case analysis of `playMove` (four nested branches) |
| h | 120 | 2 | Peeling square names off a character list |
| i | 290 | 3 | The finite universe and the pigeonhole lemma |

Things that cost the most time, worth knowing for the next variant:

1. **`abbrev Sq := Nat` hides `Nat` from `omega`.** The fix is a `somega`
   macro that unfolds `Sq` and normalises `Int.ofNat` before `omega`. A
   `structure Sq` with a bounded field would avoid it, at some cost to the
   executable model.
2. **Derived `BEq` is not lawful.** The model first derived `BEq`, so `==`
   on positions and moves could not be turned into `=`. Switching to
   `DecidableEq` fixed it and changed no behaviour.
3. **Inlined `let`s in the model.** `playMove` is written with local `let`s.
   After unfolding, the goal is one large term, and the reliable way in was
   `generalize` on its sub-terms. Two local functions were lifted to
   top-level definitions (`areaStep`, `areaVisit`); behaviour is the same
   (rebuilt and rerun through the cross-check). Writing the model that way
   from the start would save most of this.
4. **Board size.** Squares are indices into an `Array`, and nothing in the
   type says it has 256 entries. Several theorems carry `board.size = 256`
   as a hypothesis, plus `playMove_size`. A fixed-size `Vector` would remove
   these hypotheses.
5. **Core Lean only.** There is no `by_contra`, `∃!`, `tauto` or
   `push_cast`, but `omega`, `simp` and `decide +kernel` covered what was
   needed. Mathlib was not worth the build time under the 2-core limit.

## What carries over to maka dai dai and taikyoku

* **Data-driven pieces.** A kind is a code, a movement profile (a list of
  `Movement` components), flags (`royal`, `burns`, `tetrarch`), a rank and
  a promotion target. New variants mostly add table rows. The table facts
  (`kind_counts`, `promotion_closed`, `profiles_symmetric`) are re-proved by
  `decide +kernel` for any table.
* **Movement components.** New components (range-limited slides, hook
  moves, area moves of other lengths) need a generator and one more case in
  `genComponent_ok`. That proof is case-by-case, so it grows linearly.
* **Board size.** `N` is a parameter. The proofs hard-code 256 in a few
  places (`N_eq`, the 256 bounds). Replacing those with `N * N` is
  mechanical; the geometry lemmas do not depend on the value.
* **Reusable as is:** board-update lemmas, geometry, `Reachable`, the
  section 9 conflict theorems, mate soundness, written-move injectivity
  (with a decoder for larger file numbers), and the termination argument.
  They are all independent of the piece set.
* **Tenjiku-specific:** freezing and seniority (b and c), the burn rules
  and the tetrarch area move (f). They carry over only if the variant keeps
  those pieces.
* **Not done:** (g). See the next section.

## Theorem (g): what a proof would need

(g) is stated in `Proofs/Symmetry.lean` with `sorry`. It is tested exactly
on 7,652 positions, but not proved. With the model as it is, a proof would
need these steps, in order:

1. **Geometry under the two maps.** `rotSq` and `mirSq` are involutions of
   the 256 squares. `offset` commutes with them, once directions are mapped
   too: (dx, dy) becomes (−dx, −dy) under rotation and (−dx, dy) under
   mirroring. Both maps preserve `dist`, and `neighbours` commutes with them
   as a set. A few hundred lines, in the style of `Proofs/Geometry.lean`.
2. **Piece data.** Under rotation with colours swapped, a piece's absolute
   directions are negated, because "forward" depends on colour. Under
   mirroring, the profile maps to itself: `profiles_symmetric` (already
   proved) is the only data fact needed. The 7.1 jump ranks and the
   promotion table don't change under either map.
3. **Board queries.** `at`, `isEmpty`, `isColor`, `royals` and
   `tetrarchSquares` commute with the maps (`royals` with colours swapped).
4. **The twelve generators, one by one.** For each, a move is in the image's
   list exactly when it is the image of a move in the original list. This is
   a second pass over the case structure of `Proofs/Generators.lean`. It has
   to be stated on sets, not lists: the maps change the order in which rays
   and neighbours are visited, and `eraseDups` keeps first occurrences.
5. **Freezing and burning.** Mapping the order with `List.map` gives
   `activeTetrarchs`, `frozenWith` and the burn victims commuting with the
   maps. This repeats the fold-simulation of `Proofs/Freeze.lean` once more.
6. **`playMove`.** Captures, step 6, `pruneOrder` and the result commute.
   The positions are rebuilt arrays, so equal positions also need array
   extensionality for a 256-entry board, plus the size lemma.
7. **Games.** Repetition (9.4) commutes because both maps are injective on
   positions. Check (section 10) commutes because it is defined by results.

Estimated cost: 800 to 1,200 lines, about as much as (b) and (c) together.
Steps 4 and 6 are the bulk.

**Would it be cheaper if the model were built symmetric from the start?**
Yes, and much more so in a larger variant:

* **Rotation, by construction.** Generate moves only for Sente, and define
  Gote's moves as rotate, generate, rotate back. Then the rotation half of
  (g) follows from rotation being an involution, a few lines instead of a
  traversal. The cross-check against the C++ engine would still test that
  this definition agrees with an engine that does not use it.
* **Mirroring, by combinators.** Build every movement from a small set of
  combinators (step, ray, jump, range-limited ray, area, hook) written
  against an abstract board isometry. Equivariance is then proved once per
  combinator, for any isometry that maps the piece's profile to itself. Each
  piece inherits it; mirror symmetry of the profiles is the table fact that
  `decide +kernel` already checks.
* **Scaling.** With the current model the cost grows with the number of
  hand-written generators. With combinators it grows with the number of
  combinators. Maka dai dai and taikyoku add many pieces but few new kinds
  of movement, so that is the larger saving. Board size does not matter in
  either design.
* **Do it before the model is fixed.** It changes the model's structure, so
  the cross-check and the generator proofs would have to be redone. That is
  cheap for a new variant and expensive to retrofit here.

One caveat: rotation by construction turns half of (g) into a definition.
The theorem then says less about whether the rules are symmetric, and that
evidence has to come from the cross-check instead.
