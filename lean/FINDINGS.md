# Findings: RULES.md v1.4 under formalization

Stage 5 models sections 2–10 in Lean 4 (`lean/Tenjiku/`) from RULES.md
alone. This file records every place where the text left a case open,
contradicted itself, or forced a reading. RULES.md was not changed.

Each entry gives the section, what the text says, the possible readings,
what the Lean model does, what `./tenjiku` does on the same position, and a
suggested fix. All example positions are in `lean/results/special.txt`, and
both programs were run on each of them.

**Caveat on independence.** Both implementations were written by the same
author (Claude), the C++ one in stages 1–3 and the Lean one here from the
text. Where both made the same choice, that shows the text was read the same
way twice. It does not show that the text settles the question.

Kinds: **C** contradiction, **G** gap (case not covered), **R** reading
forced, **E** editorial (wording that is wrong or loose, but where the
intent is clear).

| # | Kind | Section | Subject |
|---|---|---|---|
| F1 | C | 7.3 vs 5, 7.4 | The "plain terms" burn bullets ignore freezing |
| F2 | G | 5 step 6 | Order of burning between fire demons |
| F3 | C | 7.4 | "The one that was there first is active" is false for chains |
| F4 | G | 5 step 2, 7.4 | Seniority order after a game-ending capture |
| F5 | G | 9, 11.1 | Result of a set-up position without a royal |
| F6 | G | 11.1 | Order field listing squares that hold no tetrarch |
| F7 | C | 11.1 | Default `b - 1` with tetrarchs on the board |
| F8 | G | 12 | Perft convention for finished games |
| F9 | E | 7.3, 12 | The fire-demon invariant fails after a 9.1 win |
| F10 | E | 3.3 | "Seven movements" over an eight-row table |
| F11 | R | 7.4 | Rules for the later steps of the tetrarch area move |
| F12 | E | 7.2 | "Instead of sliding" for the vice general |
| F13 | G | 11.1 | Parser rejections not listed |
| F14 | E | 7.4 | "Suicide move" is undefined |
| F15 | R | 10, 9.4 | Mate depends on the game history |

---

### F1 (C): 7.3's "plain terms" bullets ignore freezing

**Text.** 7.3: "**Passive burn.** A piece that ends its move adjacent to an
enemy fire demon is removed." and "**Passive burn has priority.** A fire
demon that ends its move adjacent to an enemy fire demon is itself removed
and burns nothing; the stationary fire demon and its neighbours survive."
Section 5 step 4 removes the moved piece only if the enemy fire demon "was
on the board and **not frozen** at the start of this turn". 7.4 adds that a
frozen fire demon "takes no part in steps 4 and 6".

**Conflict.** With `tetrarch_freeze = on`, a fire demon that moves next to a
*frozen* enemy fire demon is not removed. If it is itself unfrozen after
step 5, it burns the frozen one in step 6. The 7.3 bullet says the opposite.

**Example** (`frozenfd`, freezing on, Sente to move):

```
8ki7/16/16/16/16/16/16/6+CHfi8/16/8FI7/16/16/16/16/16/7KI8 b 10h 1
```

The Gote fire demon on 9h is frozen by the Sente tetrarch on 10h. Sente
plays `8j8i` (an area step) next to it.

* By section 5 / 7.4: the Sente fire demon survives, and the one on 9h is burned.
* By the 7.3 bullet: the Sente fire demon is removed, and 9h survives.

Both programs follow section 5: after the move the board is `.../6+CH9/8FI7/...`.

**Fix.** Add "unfrozen" to both 7.3 bullets, or mark the bullets as
describing `tetrarch_freeze = off`.

### F2 (G): order of burning between fire demons in step 6

**Text.** Step 6: "Every fire demon of either side that is not frozen burns:
all enemy pieces adjacent to it are removed, simultaneously."
"Simultaneously" covers the neighbours of one fire demon. Whether the fire
demons burn at once, or one after another in some order, is not said.

**When it matters.** Two adjacent enemy fire demons are both unfrozen after
step 5. Invariant F9 / theorem (b) shows this cannot happen at the start of
a turn, but step 5 can create it.

**Example** (`burn2`, freezing on, Sente to move):

```
8ki7/16/16/16/16/16/16/6+CHfiFI+ch6/16/16/16/16/16/16/16/7KI8 b 7h,10h 1
```

The Sente fire demon on 8h is frozen by the Gote tetrarch on 7h, and the
Gote fire demon on 9h by the Sente tetrarch on 10h. Sente plays `10h7h`:
the tetrarch takes the Gote tetrarch by an area move and lands where it
touches neither fire demon. After step 5 both fire demons are unfrozen and
adjacent.

* (a) All at once: both are removed.
* (b) One by one, Sente's first (the mover's): 9h is removed and 8h survives.
* (c) One by one, Gote's first: 8h is removed and 9h survives.

The model reads (a), and so does `./tenjiku`: after `10h7h` the board shows
only the tetrarch, on 7h.

**Fix.** "All burns of step 6 happen at once: the pieces removed are those
adjacent to an enemy fire demon that is unfrozen after step 5."

### F3 (C): "the one that was there first is active" is false for chains

**Text.** 7.4 defines activity: "going through the order from most senior
to least senior: a tetrarch is active unless it is adjacent to an enemy
tetrarch already found active". It then concludes: "So when two enemy
tetrarchs are adjacent, the one that was there first is active and the
newcomer is not."

**Conflict.** The conclusion fails when the senior one is itself inactive.

**Example** (`chain2`, Gote to move):

```
8ki7/16/16/16/16/16/16/6+CH+ch+CHpa6/16/16/16/16/16/16/16/7KI8 w 10h,9h,8h 1
```

There are three tetrarchs in a row: Sente on 10h (most senior), Gote on 9h,
and Sente on 8h (newest).

* By the definition: 10h is active, 9h is inactive (next to 10h), and 8h is
  active, because its only enemy neighbour, 9h, is not active.
* 9h and 8h are adjacent, and the newcomer 8h is the active one, against the
  "So ..." sentence.
* Observable effect: the Gote pawn on 7h is frozen by 8h. Gote has only king
  moves, in both programs.

**Fix.** "So when two enemy tetrarchs are adjacent, the newcomer is never
active while the one that was there first is active." Or drop the sentence.

### F4 (G): seniority order after a game-ending capture

**Text.** Step 2: when a capture leaves the opponent without a royal, "the
game ends at once ...; steps 3–6 are skipped". Seniority is updated in
step 5.

**Gap.** If a tetrarch makes the winning capture, or a tetrarch is
captured, the final position's seniority order is not defined. Without
step 5 it would list the tetrarch's old square, or a captured tetrarch, and
the final SFEN would break 11.1's "every tetrarch exactly once".

**Example** (`tetking`, Sente to move):

```
8ki7/16/8+CH7/16/16/16/16/16/16/16/16/16/16/16/16/7KI8 b 8c 1
```

`8c8a` (skip-slide) takes the king. If the order is left as it was, it is
still `8c`, but the tetrarch stands on 8a.

The model drops captured tetrarchs and moves the mover to the end, but does
nothing else from steps 3–6. `./tenjiku` writes the same: `... w 8a`.

**Fix.** "The seniority order of the final position is updated as in step 5
(captured tetrarchs removed, a tetrarch that moved goes to the end); no
other step is applied."

### F5 (G): result of a set-up position in which a side has no royal

**Text.** Section 9 decides results only after a move (9.1, 9.2), for a
player with no legal move (9.3), and for repetition (9.4). 11.1 does not
forbid SFEN positions without royal pieces.

**Gap.** For example `16/…/16/7KI8 w - 1` (Gote has no royal): is the game
over, and with what result?

* The model reads it as 9.2 with the side not to move as the mover: Sente
  wins, and a position with no royal on either side is a draw.
* `./tenjiku` reports `win sente royal`.

**Fix.** Either require at least one royal per side in 11.1, or say that
9.2 applies to a set-up position.

### F6 (G): order field listing squares that hold no tetrarch

**Text.** 11.1: the parser MUST reject "a tetrarch order that does not list
every tetrarch exactly once".

**Gap.** An order that lists every tetrarch once and also an empty square
or another piece (`... b 7h,10h,3c 1`) lists every tetrarch exactly once.

Both programs reject it: the model says the order "does not list every
tetrarch exactly once", and `./tenjiku` says "lists 3c, which holds no
tetrarch".

**Fix.** "... a tetrarch order that is not a list of exactly the tetrarchs'
squares, each once".

### F7 (C): the default `b - 1` with tetrarchs on the board

**Text.** 11.1: "Fields 2–4 may be omitted and default to `b - 1`." The
parser MUST reject an order that does not list every tetrarch.

**Conflict.** With `tetrarch_freeze = on`, a board-only SFEN that has
tetrarchs defaults to the order `-`, which must be rejected. So the
omission that the first sentence allows is an error whenever there are
tetrarchs.

Both programs reject it (the `burn2` board alone, or with `b`, or with
`b - 1`). It is also not said whether fields can be omitted one at a time
(only the move number, or the order and the move number).

**Fix.** "Fields 2–4 may be omitted from the right; an omitted order
defaults to `-`, which is valid only if there is no tetrarch or freezing is
off."

### F8 (G): perft convention for finished games

**Text.** Section 12 gives perft values "as computed by the reference
engine" but does not say whether positions where the game is over are
expanded.

**It matters.** Games end within 3 plies, for example `9m9a 3a2b 9a8a`. The
great general jumps the file and takes the drunk elephant next to Gote's
king, then takes the king. There are 72 game-ending moves at ply 3 under
`any` and 70 under `lower_only`, so depth 4 depends on the convention.

The model does not expand finished positions, and with that convention it
reproduces the table exactly at depths 1–4 (see the cross-check).

**Fix.** "Perft counts legal moves; a position in which the game is over
has none."

### F9 (E): the fire-demon invariant fails after a 9.1 win

**Text.** 7.3 and 12: "no piece stands adjacent to an enemy fire demon"
"in every position between turns" (freezing off).

**Problem.** 9.1 itself describes a king that takes the last royal next to
an enemy fire demon and wins. Steps 3–6 are skipped, so the final position
breaks the invariant. Set-up positions can break it too.

**Fix.** "... in every position reached by a move after which the game
continues". Theorem (b) is stated that way.

### F10 (E): "Seven movements" over an eight-row table

**Text.** 3.3: "Seven movements occur only on promoted pieces:" and the
table that follows has eight rows (`+DE`, `+DO`, `+LA`, `+RC`, `+BT`,
`+SM`, `+VM`, `+CH`).

The crown prince moves like the king (step: all 8), so its movement is not
new. The count of seven new movements is right, but `+DE` is in the table
for its royalty. The "remaining 22" is right: 30 − 8.

**Fix.** "Eight promoted kinds move in ways not in table 3.2, or (the crown
prince) have a property not in it:"

### F11 (R): rules for the later steps of the tetrarch area move

**Text.** 7.4, kind 2, first description: "Up to three king steps, where the
first step passes through any adjacent square regardless of its contents
and the tetrarch cannot stop there."

**Reading.** The text does not say whether the later steps follow 7.2:
* the squares entered before the last must be empty, and the start counts as
  empty;
* nor whether a second step that stays in the first ring also ignores
  contents.

The second description ("adjacent to an **empty** square at distance 2")
implies the 7.2 rule for the distance-2 square.

All readings give the same set of destinations. Theorem (f) proves the
first description, read with the 7.2 rule, equal to the second; that proof
needs no assumption about first-ring squares at the second step. The model
uses the first description with the 7.2 rule.

**Fix.** "... and the tetrarch cannot stop there; the later steps follow
7.2."

### F12 (E): "Instead of sliding" (7.2)

**Text.** "Instead of sliding, a vice general or fire demon may make up to
three king steps". The vice general does not slide. It jump-slides (7.1),
and a jump-slide without capture is a slide.

**Fix.** "Instead of its line moves, ...".

### F13 (G): parser rejections not listed (11.1)

The MUST list does not cover:
* a board with other than 16 ranks;
* a side-to-move letter other than `b` / `w`;
* a number token with a leading zero;
* two adjacent number tokens: `44` reads as one token, 44, which is too
  long, so a run of digits is always one token. That is implied, not
  stated.

Both programs reject the first two.

**Fix.** List them, or say "anything else is rejected".

### F14 (E): "suicide move" (7.4)

**Text.** "A frozen piece cannot move at all ...: no move, no capture, no
igui, no pass, and no suicide move." "Suicide move" is not defined
elsewhere. It presumably means a move that ends next to an enemy fire
demon. The sentence's meaning (a frozen piece has no legal move) is clear
without it.

### F15 (R): mate depends on the game history

**Text.** Section 10: "A player is mated if it is their turn, they are in
check, and every legal move either loses the game immediately or leaves them
in check. A move that ends the game at once as a win or as a draw is an
escape."

**Reading.** A move into a fourth occurrence ends the game at once (9.4) as
a draw, which makes it an escape, or as a loss under perpetual check. So
"mated" is a property of the game (with its history), not of the position.
The mate solver ignores repetition (stated in `src/mate.h`, not in
RULES.md).

The model defines mate on games. Theorem (e) is stated that way. On a
position with no history the two definitions agree, because no fourth
occurrence is possible there.

**Fix.** Say that the definition uses the game history, and that a solver
that ignores repetition can report a mate that a fourth occurrence escapes.

---

## Points checked and found consistent

These were checked by computation, with no proof:

* 3.2 piece counts per side in the initial position, and the per-piece
  breakdown of section 12 (`counts` and `bypiece` in `tenjiku-lean`).
* 3.4: the diagram equals the SFEN, and Gote's set-up is Sente's rotated by
  180° with colours swapped (a script over the RULES.md text).
* Section 12: 72 / 70 moves, including the three rook-general moves.
* Section 12: perft to depth 4 under all four option combinations. The
  values match the table, and freezing on and off give the same values, as
  stated.
* 7.1's example table (RG on 8m; pawn, empty, bishop, VG, FK on file 8):
  both programs give exactly the yes / no entries of both columns.

Left for step 3 as theorems: 6.3's continuation squares, 7.2's pass
condition, section 8's dead pieces, and that 9.3 and 9.4 never apply
together.
