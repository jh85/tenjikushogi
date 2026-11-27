# Cross-check: Lean model against ./tenjiku (stage 5, step 2)

RULES.md v1.9 and v1.10 (2026-11-27) only add to Appendix A (the measured
`any` / `lower_only` comparison), so nothing below changes.

**Rerun under RULES.md v1.8 (2026-11-26).** Both programs follow v1.8
(FINDINGS.md, "Behaviour changed by v1.6" and "by v1.7 and v1.8"). Everything
below was rerun (`rerun_v17.sh`, `results/rerun_v17.txt`; the C++ suite again
after the v1.8 unit tests were added, `results/cpp_tests_v18.txt`). Earlier
reruns under v1.6 (`results/rerun_v16.txt`) gave the same results.

| Check | Result |
|---|---|
| C++ `make test` (unit, selfcheck, gamecheck, mate_test) | 0 failures |
| `tests/az_encode_test` | 0 failures |
| `tests/az_test.py` | 0 failures (run between the AlphaZero runs with the binary they used, `results/az_test_current_binary.txt`, and after the rebuild, `results/az_test_rebuilt_binary.txt`; since 2026-11-27 its record replay covers all four option combinations, 9,176 checks, `results/az_test_four_combinations.txt`) |
| `tests/mutation_check.py` (60 mutants, 3 of them new for v1.6–v1.7) | 60/60 caught |
| Lean regression tests (`Tests/Regression.lean`) | all pass |
| Cross-check, all 7,652 positions, 4 option combinations | 0 differences |
| Perft depth 4, 4 option combinations | equal to section 12 |
| Symmetry test, theorem (g) (`results/symcheck.txt`) | 0 failures |
| SFEN probe, move numbers and no-royal status (`results/v18_probe.txt`) | both programs agree on every case |

The Lean model (`lean/Tenjiku/`, run as `.lake/build/bin/tenjiku-lean`) was
written from RULES.md alone. Here it is compared with the C++ reference
engine. The Lean model is the third implementation; the C++ engine's
independent slow generator was the second.
Every run used cores 30–31 at nice 19, next to the AlphaZero run.

**Disagreements found: none.** None of the runs below differed in any move,
in any position after a move, or in any result.

## Perft from the initial position (section 12)

The model counts legal moves and does not expand positions where the game is
over (see FINDINGS.md F8).

| Depth | `any` (freeze on / off) | `lower_only` (freeze on / off) | Table |
|---|---|---|---|
| 1 | 72 / 72 | 70 / 70 | 72 / 70 |
| 2 | 5,255 | 4,963 | 5,255 / 4,963 |
| 3 | 434,615 | 401,078 | 434,615 / 401,078 |
| 4 | 36,701,506 / 36,701,506 | 33,114,172 / 33,114,172 | 36,701,506 / 33,114,172 |

Depths 2–3 were run with freezing on. Depth 4 takes about 15 minutes per
option combination on one core.

**Depth 5** below selected first moves, compared with `./tenjiku perft 4`
from the position after the move (`results/perft5_subtrees.txt`):

| Options | First move | `./tenjiku` | Lean |
|---|---|---|---|
| `any`, on | `9m9a` (the ply-3 wins of F8) | 69,261,015 | 69,261,015 |
| `any`, on | `10m10d` (rook general burned) | 46,348,048 | 46,348,048 |
| `any`, on | `11m3e+` | 77,610,696 | 77,610,696 |
| `any`, on | `7l7k` | 58,915,813 | 58,915,813 |
| `lower_only`, on | `9m9a` | 62,499,139 | 62,499,139 |
| `lower_only`, on | `8m16e` | 62,005,030 | 62,005,030 |

Full depth 5 would take about 20 hours per option combination on one core.

The model also reproduces the per-piece breakdown of section 12 and the
piece counts of table 3.2 (`bypiece`, `counts`).

## Legal moves, positions after each move, and results

For each position, both programs list every legal move together with the
position after it (board, side to move and seniority order; the move number
is ignored), and give the status. Moves are compared as sets of written
forms. `crosscheck.py` reports any difference in the sets, in the position
after a common move, or in the result.

The positions come from `tools/dump_positions` (the C++ generators of
`tests/positions.h`, used only to make positions):

* **scatter**: a 5×5 to 12×12 window packed with pieces, half of them
  tetrarchs, fire demons, generals and lion-types; 0–2 royals per side; a
  random seniority order.
* **sparse**: royals and a few strong pieces anywhere.
* **matenet**: a king near the edge with attackers.
* **burnnet** (freezing on only): kings next to enemy fire demons frozen by
  their own tetrarchs.
* **game**: every 10th position of random games from the start.
* **final**: the last position of each random game.

| Run | Options | Positions | Moves compared | Differences |
|---|---|---|---|---|
| sample | `any`, on | 649 | 134,591 | 0 |
| sample | `any`, off | 699 | 160,009 | 0 |
| sample | `lower_only`, on | 676 | 153,485 | 0 |
| sample | `lower_only`, off | 578 | 122,302 | 0 |
| dense | `any`, on | 1,394 | 188,903 | 0 |
| dense | `any`, off | 1,131 | 167,191 | 0 |
| dense | `lower_only`, on | 1,394 | 188,497 | 0 |
| dense | `lower_only`, off | 1,131 | 166,821 | 0 |
| **total** | | **7,652** | **1,281,799** | **0** |

Hand-made positions (`results/special.txt`), each on the case it was built
for; all agree:

| Case | Tests | Both programs |
|---|---|---|
| `burn2` | F2: two adjacent fire demons unfrozen by the same move | both burned |
| `frozenfd` | F1: fire demon next to a frozen enemy fire demon | the mover survives and burns it |
| `chain2` | F3: a chain of three tetrarchs | the newcomer is active; the Gote pawn is frozen |
| `tetking` | F4: a tetrarch takes the last royal | order `8a` |
| `noroyal`, `noroyal2` | F5: a side without a royal | Sente wins |
| SFEN order variants | F6, F7 | the same rejections |
| 7.1 example | the jump-capture table | exactly the table's entries |
| repetition | 9.4: lions pass four times each | draw at the fourth occurrence (ply 6) |
| perpetual | 9.4: rook checks, king steps aside | Gote (the checked side) wins at ply 12 |

## What this does and does not show

* **Agreement is not correctness.** Both programs come from the same author
  and the same reading of the text. The readings recorded in FINDINGS.md
  were made the same way in both, so the cross-check cannot detect them.
  They are listed there instead.
* **The sample has gaps.** The random positions rarely reach repetition,
  perpetual check, promotion of a chariot soldier next to frozen fire
  demons, or the two-royal cases of section 10. Repetition and perpetual
  check were tested only on the two sequences above. Section 10's check and
  mate are not compared here: neither program's protocol prints them for a
  position.

## Reproducing

```
cd lean && ./build.sh
./perft.sh 4                      # results/perft4.txt
./perft5_subtrees.sh              # results/perft5_subtrees.txt
python3 crosscheck.py any on results/pos_any_on.txt     # etc.
```
