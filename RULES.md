# Tenjiku Dai Shogi (天竺大将棋) — Adopted Rules

Version 1.10, 2026-11-27. This is the normative rule specification for the C++
implementation. Tenjiku dai shogi has no official rules; the historical
sources are terse and modern descriptions disagree. This document fixes one
rule set. Appendix A records each disputed point, the choice made and why.

"MUST", "MAY" and "cannot" are used in their plain sense. Where an
implementation detail is only a suggestion, the text says so.

## 1. Options

Two rules are switchable. Everything else is fixed.

| Option | Values | Default | Section |
|---|---|---|---|
| `jump_capture` | `any` (W) / `lower_only` (S) | `any` | 7.1 |
| `tetrarch_freeze` | `on` / `off` | `on` | 7.4, 9 |

## 2. Board, sides and coordinates

* The board is 16 × 16. There are no drops; a captured piece leaves the game.
* **Sente** (先手, black) moves first, starts at the bottom and moves towards
  rank `a`. **Gote** (後手, white) starts at the top.
* **Files** are numbered 1–16 from Sente's right to Sente's left, so a diagram
  shows 16, 15, …, 1 from left to right. **Ranks** are the letters `a`–`p`
  from top (Gote's back rank) to bottom (Sente's back rank).
* A **square** is the file number followed by the rank letter: `9p` is
  Sente's king, `1a` the top-right corner, `16p` the bottom-left corner.
* Directions are always given from the mover's own point of view:
  `F` forward, `B` backward, `L`, `R` sideways, and the diagonals `FL`, `FR`,
  `BL`, `BR`. All piece moves are left–right symmetric.
* Two squares are **adjacent** if they differ and their Chebyshev distance
  is 1 (the eight king neighbours). "Distance" below always means Chebyshev
  distance.

## 3. Pieces

### 3.1 Piece codes

A piece code is exactly two letters, uppercase for Sente and lowercase for
Gote. A promoted piece is `+` followed by the code of the piece it promoted
from. Codes shared with dai shogi are identical to those of the `daishogi`
repository (`docs/SFEN-DESIGN.md`).

There are 36 unpromoted kinds and 30 promoted kinds: 66 piece kinds per
side. A promoted piece never promotes again, so `+RO` (moves as a dragon
king) is a different kind from `DK` (which can still promote).

### 3.2 Unpromoted pieces

Movement terms are defined in section 4. Counts are per side.

| Code | Piece | 駒 | # | Movement | Promotes to |
|---|---|---|---|---|---|
| `KI` | King | 玉将 / 王将 | 1 | step: all 8. **Royal.** | — |
| `DE` | Drunk elephant | 酔象 | 1 | step: all except B | `+DE` Crown prince |
| `GO` | Gold general | 金将 | 2 | step: F, B, L, R, FL, FR | `+GO` Rook |
| `SI` | Silver general | 銀将 | 2 | step: F, FL, FR, BL, BR | `+SI` Vertical mover |
| `CO` | Copper general | 銅将 | 2 | step: F, FL, FR, B | `+CO` Side mover |
| `IR` | Iron general | 鉄将 | 2 | step: F, FL, FR | `+IR` Vertical soldier |
| `FL` | Ferocious leopard | 猛豹 | 2 | step: F, B, FL, FR, BL, BR | `+FL` Bishop |
| `BT` | Blind tiger | 盲虎 | 2 | step: all except F | `+BT` Flying stag |
| `KN` | Knight | 桂馬 | 2 | leap: two squares F then one square L or R | `+KN` Side soldier |
| `LA` | Lance | 香車 | 2 | slide: F | `+LA` White horse |
| `RC` | Reverse chariot | 反車 | 2 | slide: F, B | `+RC` Whale |
| `PA` | Pawn | 歩兵 | 16 | step: F | `+PA` Gold general |
| `DO` | Dog | 犬 | 2 | step: F, BL, BR | `+DO` Multi general |
| `KR` | Kirin | 麒麟 | 1 | step: FL, FR, BL, BR; leap: two squares F, B, L or R | `+KR` Lion |
| `PH` | Phoenix | 鳳凰 | 1 | step: F, B, L, R; leap: two squares FL, FR, BL or BR | `+PH` Free king |
| `SM` | Side mover | 横行 | 2 | slide: L, R; step: F, B | `+SM` Free boar |
| `VM` | Vertical mover | 竪行 | 2 | slide: F, B; step: L, R | `+VM` Flying ox |
| `BI` | Bishop | 角行 | 2 | slide: 4 diagonals | `+BI` Dragon horse |
| `RO` | Rook | 飛車 | 2 | slide: F, B, L, R | `+RO` Dragon king |
| `DH` | Dragon horse | 龍馬 | 2 | slide: 4 diagonals; step: F, B, L, R | `+DH` Horned falcon |
| `DK` | Dragon king | 龍王 | 2 | slide: F, B, L, R; step: 4 diagonals | `+DK` Soaring eagle |
| `FK` | Free king | 奔王 | 1 | slide: all 8 | `+FK` Free eagle |
| `SS` | Side soldier | 横兵 | 2 | slide: L, R; slide2: F; step: B | `+SS` Water buffalo |
| `VS` | Vertical soldier | 竪兵 | 2 | slide: F; slide2: L, R; step: B | `+VS` Chariot soldier |
| `CH` | Chariot soldier | 車兵 | 4 | slide: F, B, 4 diagonals; slide2: L, R | `+CH` Heavenly tetrarch |
| `WB` | Water buffalo | 水牛 | 2 | slide: L, R, 4 diagonals; slide2: F, B | `+WB` Fire demon |
| `HF` | Horned falcon | 角鷹 | 2 | slide: all except F; F: lion line (6.2) | `+HF` Bishop general |
| `SE` | Soaring eagle | 飛鷲 | 2 | slide: all except FL, FR; FL and FR: lion line (6.2) | `+SE` Rook general |
| `LI` | Lion | 獅子 | 1 | lion move (6.1) | `+LI` Lion hawk |
| `LH` | Lion hawk | 獅鷹 | 1 | lion move (6.1), or slide: 4 diagonals | — |
| `FE` | Free eagle | 奔鷲 | 1 | slide: all 8, or diagonal double step (6.3) | — |
| `BG` | Bishop general | 角将 | 2 | jump-slide: 4 diagonals (7.1) | `+BG` Vice general |
| `RG` | Rook general | 飛将 | 2 | jump-slide: F, B, L, R (7.1) | `+RG` Great general |
| `VG` | Vice general | 副将 | 1 | jump-slide: 4 diagonals (7.1), or area move (7.2) | — |
| `GG` | Great general | 大将 | 1 | jump-slide: all 8 (7.1) | — |
| `FI` | Fire demon | 火鬼 | 2 | slide: L, R, 4 diagonals, or area move (7.2); burns (7.3) | — |

`KI`, `LH`, `FE`, `VG`, `GG` and `FI` do not promote.

### 3.3 Promoted pieces

A promoted piece moves exactly like the piece named in the "Promotes to"
column and has all of that piece's special properties (royalty, jump rank,
burning, freezing). Eight promoted kinds
either move in a way that is not in table 3.2 or, in the case of the crown
prince, have a property that is not in it:

| Promoted code | Piece | 駒 | Movement |
|---|---|---|---|
| `+DE` | Crown prince | 太子 | step: all 8. **Royal.** |
| `+DO` | Multi general | 雑将 | slide: F, BL, BR |
| `+LA` | White horse | 白駒 | slide: F, B, FL, FR |
| `+RC` | Whale | 鯨鯢 | slide: F, B, BL, BR |
| `+BT` | Flying stag | 飛鹿 | slide: F, B; step: L, R, FL, FR, BL, BR |
| `+SM` | Free boar | 奔猪 | slide: L, R, 4 diagonals |
| `+VM` | Flying ox | 飛牛 | slide: F, B, 4 diagonals |
| `+CH` | Heavenly tetrarch | 四天王 | section 7.4 |

The remaining 22 promoted kinds reuse a movement from table 3.2: `+PA` gold,
`+GO` rook, `+SI` vertical mover, `+CO` side mover, `+IR` vertical soldier,
`+FL` bishop, `+KN` side soldier, `+KR` lion, `+PH` free king, `+BI` dragon
horse, `+RO` dragon king, `+DH` horned falcon, `+DK` soaring eagle, `+FK`
free eagle, `+SS` water buffalo, `+VS` chariot soldier, `+WB` fire demon,
`+HF` bishop general, `+SE` rook general, `+LI` lion hawk, `+BG` vice
general, `+RG` great general.

The codes `HT` (heavenly tetrarch) and `MG` (multi general) are reserved for
variants where those pieces exist unpromoted; they are not used here.

### 3.4 Initial position

```
     16  15  14  13  12  11  10   9   8   7   6   5   4   3   2   1
  |  la  kn  fl  ir  co  si  go  de  ki  go  si  co  ir  fl  kn  la  | a
  |  rc   .  ch  ch   .  bt  ph  fk  li  kr  bt   .  ch  ch   .  rc  | b
  |  ss  vs  bi  dh  dk  wb  fi  fe  lh  fi  wb  dk  dh  bi  vs  ss  | c
  |  sm  vm  ro  hf  se  bg  rg  vg  gg  rg  bg  se  hf  ro  vm  sm  | d
  |  pa  pa  pa  pa  pa  pa  pa  pa  pa  pa  pa  pa  pa  pa  pa  pa  | e
  |   .   .   .   .  do   .   .   .   .   .   .  do   .   .   .   .  | f
  |   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .  | g
  |   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .  | h
  |   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .  | i
  |   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .   .  | j
  |   .   .   .   .  DO   .   .   .   .   .   .  DO   .   .   .   .  | k
  |  PA  PA  PA  PA  PA  PA  PA  PA  PA  PA  PA  PA  PA  PA  PA  PA  | l
  |  SM  VM  RO  HF  SE  BG  RG  GG  VG  RG  BG  SE  HF  RO  VM  SM  | m
  |  SS  VS  BI  DH  DK  WB  FI  LH  FE  FI  WB  DK  DH  BI  VS  SS  | n
  |  RC   .  CH  CH   .  BT  KR  LI  FK  PH  BT   .  CH  CH   .  RC  | o
  |  LA  KN  FL  IR  CO  SI  GO  KI  DE  GO  SI  CO  IR  FL  KN  LA  | p
```

Gote's set-up is Sente's rotated by 180°. SFEN (section 11):

```
laknflircosigodekigosicoirflknla/rc1chch1btphfklikrbt1chch1rc/ssvsbidhdkwbfifelhfiwbdkdhbivsss/smvmrohfsebgrgvgggrgbgsehfrovmsm/papapapapapapapapapapapapapapapa/4do6do4/16/16/16/16/4DO6DO4/PAPAPAPAPAPAPAPAPAPAPAPAPAPAPAPA/SMVMROHFSEBGRGGGVGRGBGSEHFROVMSM/SSVSBIDHDKWBFILHFEFIWBDKDHBIVSSS/RC1CHCH1BTKRLIFKPHBT1CHCH1RC/LAKNFLIRCOSIGOKIDEGOSICOIRFLKNLA b - 1
```

## 4. Basic movement

A piece never moves onto a square occupied by a friendly piece. Moving onto a
square occupied by an enemy piece captures it. Any piece may be captured,
including a king; there is no obligation to answer check (section 10).

* **step** (direction): move one square in that direction.
* **slide** (direction): move any number of squares in that direction over
  empty squares; the move may end on the first occupied square if it holds an
  enemy piece. The piece cannot pass over any piece.
* **slide2** (direction): a slide limited to two squares. The second square
  is reachable only if the first is empty.
* **leap**: move directly to the stated square, ignoring any pieces in
  between.

A piece with several movements chooses exactly one of them per turn. In
particular a slide is never combined with a lion move, a diagonal double
step or an area move.

## 5. Turn structure

A turn consists of one move by one piece, resolved in this order:

1. **Frozen check** (`tetrarch_freeze = on` only). A piece that is frozen at
   the start of the turn (section 7.4) cannot move in any way.
2. **Movement and capture.** The piece moves; captures by displacement and
   igui happen as the piece moves. If at any point in this step the opponent
   has no royal piece left, the game ends at once and the mover wins; steps
   3–6 are skipped, except that the tetrarch seniority order is brought up
   to date as in step 5, so that the final position is a valid position.
3. **Promotion**, if the move is eligible and the player chooses it
   (section 8).
4. **Passive burn.** If the moved piece now stands adjacent to an enemy fire
   demon that was on the board and not frozen at the start of this turn, and
   that fire demon is still on the board, the moved piece is removed.
5. **Tetrarch seniority and freezing** are updated (section 7.4).
6. **Active burn.** Every fire demon of either side that is not frozen burns
   all enemy pieces adjacent to it. The burn is simultaneous over all fire
   demons: the set of pieces to remove is determined from the position as it
   stands at the start of this step, and then all of them are removed
   together. Two adjacent enemy fire demons that are both unfrozen therefore
   burn each other. Tetrarch seniority is then updated once more.
7. **Game end** is tested (section 9), and the turn passes to the opponent.

"The moved piece" in step 4 is the piece that made the move, on its final
square, including a piece that ended on its starting square (igui, pass).
Burning is evaluated only at the end of the move: a piece that merely passes
next to a fire demon during a multi-step move is not burned.

A burned piece counts as lost for section 9, but burning is not a capture
for the promotion rule (fire demons do not promote).

## 6. Lion-type pieces

### 6.1 Lion move (`LI`, `+KR`, `LH`, `+LI`)

From its square *s* the piece may do exactly one of:

1. **Step** to an adjacent square (empty or enemy).
2. **Leap** to any square at distance 2 from *s* (16 squares), ignoring the
   pieces in between. The target may be empty or hold an enemy piece.
3. **Capture and continue.** Capture an enemy piece on an adjacent square
   *t1*, then step from *t1* to any square *t2* adjacent to *t1* that is not
   occupied by a friendly piece. *t2* may be empty, may hold a second enemy
   piece (double capture), or may be *s* itself (**igui**, 居喰い: capture
   without moving).
4. **Pass**, if at least one adjacent square is empty. The position does not
   change.

There are **no lion-trading restrictions**. The chu shogi rules about
protected lions, 先獅子 and 付け喰い do not exist in this game.

### 6.2 Lion line (`HF`, `+DH` forward; `SE`, `+DK` forward-left and forward-right)

Along a lion line, with *t1* the first and *t2* the second square in that
direction, the piece may do exactly one of:

1. step to *t1* (empty or enemy);
2. leap to *t2* (empty or enemy), ignoring *t1*;
3. capture an enemy piece on *t1* and continue to *t2* (empty or enemy);
4. capture an enemy piece on *t1* and return to its starting square (igui);
5. pass, if *t1* is empty.

A soaring eagle treats its two lion lines independently; the second step
cannot switch to the other diagonal. In all other directions listed in
table 3.2 these pieces slide.

### 6.3 Diagonal double step (`FE`, `+FK`)

In addition to sliding in all 8 directions, the free eagle may do exactly
one of:

1. **leap** to any of the 8 squares two squares away orthogonally or
   diagonally (offsets (±2, 0), (0, ±2), (±2, ±2)), ignoring pieces in
   between; the target may be empty or enemy;
2. **capture and continue**: capture an enemy piece on a diagonally adjacent
   square *t1*, then make one diagonal step from *t1* to a square not
   occupied by a friendly piece. The second step may go in any of the four
   diagonal directions, so it ends on the starting square (igui) or on one of
   the squares of item 1; it may capture a second enemy piece;
3. **pass**, if at least one diagonally adjacent square is empty.

## 7. Pieces special to tenjiku shogi

### 7.1 Jumping generals (`BG`, `RG`, `VG`, `GG`, `+HF`, `+SE`, `+BG`, `+RG`)

Every piece has a **jump rank**:

| Rank | Pieces |
|---|---|
| 4 | King, Crown prince |
| 3 | Great general (`GG`, `+RG`) |
| 2 | Vice general (`VG`, `+BG`) |
| 1 | Rook general (`RG`, `+SE`), Bishop general (`BG`, `+HF`) |
| 0 | all other pieces |

A **jump-slide** in a direction is:

* **Without capture:** an ordinary slide. The general moves over empty
  squares only and cannot jump.
* **With capture:** the general may capture an enemy piece on a square in
  that direction if **every piece standing between** the general and the
  target, friendly or enemy, has a jump rank **strictly lower** than the
  general's own. Any number of such pieces may be jumped. Jumped pieces are
  not affected in any way.

A piece of equal or higher rank therefore blocks the line, whichever side it
belongs to. A general can never jump a king or crown prince of either side.

The option `jump_capture` decides which pieces may be captured **after
jumping at least one piece**:

* `any` (default, "W"): any enemy piece, whatever its rank, including a king
  or crown prince.
* `lower_only` ("S"): only an enemy piece whose jump rank is strictly lower
  than the general's.

Under both values a capture with **no** piece jumped is an ordinary slide
capture and may take any enemy piece.

Example. A rook general (rank 1) looks along a line containing, in order: an
enemy pawn, an empty square, an enemy bishop, an enemy vice general (rank 2)
and an enemy free king.

| Target | `any` | `lower_only` |
|---|---|---|
| pawn | yes (no jump) | yes (no jump) |
| the empty square | no (a jump must capture) | no |
| bishop | yes (jumps the pawn) | yes |
| vice general | yes (jumps pawn and bishop) | no |
| free king | no (cannot jump the vice general) | no |

### 7.2 Area move (`VG`, `+BG`, `FI`, `+WB`)

Instead of its slide or jump-slide, a vice general or fire demon may make up to three king
steps in one turn, changing direction freely between steps:

* every square entered before the last one must be empty (the piece's own
  starting square counts as empty once it has left);
* the last square may be empty or hold an enemy piece, which is captured;
  the move ends with the first capture, so at most one piece is captured;
* the piece cannot jump, and jump ranks play no part in an area move;
* the piece may return to its starting square, which is a **pass**. A pass
  needs at least one empty adjacent square.

Only the starting square and the final square matter; different routes to
the same square are the same move.

### 7.3 Fire demon (`FI`, `+WB`)

A fire demon slides sideways (L, R) and diagonally, or makes an area move.
It does not slide forward or backward.

Burning follows steps 4 and 6 of section 5. In plain terms:

* **Passive burn.** A piece that ends its move adjacent to an unfrozen enemy
  fire demon is removed. Any captures it made during the move stand.
* **Active burn.** A fire demon that ends its move burns every adjacent enemy
  piece.
* **Passive burn has priority.** A fire demon that ends its move adjacent to
  an unfrozen enemy fire demon is itself removed and burns nothing; the
  stationary fire demon and its neighbours survive. (If the enemy fire demon
  is frozen, step 4 does not apply: the mover survives and burns it in
  step 6.)
* Capturing a fire demon by landing on it is harmless to the capturing piece,
  unless it thereby stands adjacent to a second enemy fire demon.
* A water buffalo that promotes becomes a fire demon before step 4, so it
  burns the adjacent enemy pieces on the same turn (or is itself burned if
  it stands next to an enemy fire demon).
* A fire demon burns only enemy pieces.

The following invariant is useful for testing. In every position reached
by a move after which the game continues, **no piece stands adjacent to an
unfrozen enemy fire demon.** With `tetrarch_freeze = off` every fire demon
is unfrozen. The invariant need not hold in a set-up position, nor in the
final position of a game won under rule 9.1, where burning is skipped.

### 7.4 Heavenly tetrarch (`+CH`)

**Movement.** A tetrarch can never end a move on a square adjacent to its
starting square. It has three kinds of move:

1. **Slide skipping the first square**, in the directions F, B, FL, FR, BL,
   BR. The adjacent square in that direction is ignored whatever it contains.
   From the second square on, the move is an ordinary slide: the tetrarch may
   stop on the second square or beyond while the squares from the second
   onward are empty, and may capture the first enemy piece met from the
   second square onward.
2. **Area move skipping the first ring.** Up to three king steps, where the
   first step passes through any adjacent square regardless of its contents
   and the tetrarch cannot stop there; the later steps follow section 7.2.
   The normative statement is the set of destinations: the tetrarch may
   move to
   * any square at distance 2 that is not occupied by a friendly piece; or
   * any square at distance 3 that is not occupied by a friendly piece and is
     adjacent to an **empty** square at distance 2.

   Capturing ends the move; at most one piece is captured.
3. **Igui.** Capture an enemy piece on any adjacent square without moving.
   This is a full move and captures one piece.

A tetrarch cannot pass.

**Freezing** (`tetrarch_freeze = on`).

* The tetrarchs on the board are kept in **seniority order**: the order in
  which they arrived on their current squares. A tetrarch that moves to a new
  square, and a chariot soldier that promotes, goes to the end of the order.
  A tetrarch that performs igui keeps its place.
* **Active tetrarchs** are determined by going through the order from most
  senior to least senior: a tetrarch is active unless it is adjacent to an
  enemy tetrarch already found active. This procedure is the definition.
  In the simple case of two adjacent enemy tetrarchs with no third one
  involved, the one that was there first is active and the newcomer is not.
  With three or more, a newcomer next to an inactive enemy tetrarch can be
  active.
* A piece is **frozen** if it is adjacent to an active enemy tetrarch. This
  includes an inactive tetrarch.
* A frozen piece **cannot move at all** on its owner's turn: no move, no
  capture, no igui and no pass. Freezing is tested once, at
  the start of the turn, for the piece's starting square. A piece that comes
  next to an active tetrarch in the middle of a multi-step move finishes
  that move normally.
* A frozen fire demon does not burn: it takes no part in steps 4 and 6 of
  section 5. Consequently a fire demon that moves next to an active enemy
  tetrarch burns nothing, while a tetrarch that moves next to an unfrozen
  enemy fire demon is burned in step 4.
* When a freezing tetrarch is captured or moves away, the freed fire demon
  burns all adjacent enemy pieces in step 6 of that same turn.
* Frozen pieces can be captured normally.

Seniority is part of the position: it appears in the SFEN (section 11) and
in the repetition key (section 9).

With `tetrarch_freeze = off` the tetrarch moves in the same way but freezes
nothing; there is no seniority order, steps 1 and 5 of section 5 do nothing,
and every fire demon is always unfrozen.

## 8. Promotion

* The **promotion zone** is the five ranks farthest from the player: ranks
  `a`–`e` for Sente, ranks `l`–`p` for Gote.
* A move is **eligible** for promotion if the piece has a promoted form and
  either
  1. the move starts outside the zone and ends inside it, or
  2. the move starts inside the zone and captures at least one piece by
     displacement or igui (wherever it ends).
* For multi-step moves only the starting square, the final square and
  whether any capture was made are considered.
* Promotion is **always optional**. A piece that declined can promote later
  on any eligible move, i.e. by capturing from inside the zone or by leaving
  the zone and entering it again.
* Promotion is permanent, and each piece promotes at most once.
* **Dead pieces are allowed.** An unpromoted pawn, lance or iron general on
  the last rank, or an unpromoted knight on the last two ranks, has no legal
  move and stays on the board. There is no forced promotion and no special
  promotion right for such pieces. A position containing dead pieces is
  legal and MUST be accepted by the SFEN parser.

## 9. End of the game

Royal pieces are the king (`KI`) and the crown prince (`+DE`).

A position in which a side has no royal piece is a finished game, whether
it arose in play or was set up from a SFEN: there are no legal moves, the
side that still has a royal piece has won, and if neither side has one the
game is a draw.

1. **Capturing the last royal.** If a capture made in step 2 of section 5
   leaves the opponent without a royal piece, the mover wins immediately.
   Burning is not evaluated, so a king that takes the opponent's last royal
   on a square next to an enemy fire demon wins.
2. **After burning** (step 7 of section 5):
   * neither side has a royal piece: **draw**;
   * the opponent has none: the mover wins;
   * the mover has none: the opponent wins.
3. **No legal move.** A player who has no legal move on their turn loses.
   This rule applies only while both sides have a royal piece; a position
   in which a side has none is already finished and is decided by the
   paragraph above, not by this rule.
4. **Repetition.** When the same position occurs for the **fourth** time, the
   game ends. A position is the board, the side to move and, with
   `tetrarch_freeze = on`, the tetrarch seniority order. The result is a
   draw, except for perpetual check: if, in every position from the first of
   the four occurrences to the fourth in which one player was to move, that
   player was in check, that player wins (the checking side loses). If this
   holds for both players, the player to move in the repeated position wins.

Moving into check, leaving a royal piece in check and moving a royal piece
next to an enemy fire demon are all legal. A player with two royal pieces
may give one up.

The move number is not part of the rules. A ply limit for self-play is an
engine setting, not a rule.

## 10. Check and mate (definitions for the mate solver)

These terms do not restrict legal moves. They are used by rule 9.4 and by
the mate solver. Both are defined by game results, so that a reported mate
is always a forced win.

* A player is **in check** if the opponent, if it were the opponent's turn,
  would have a legal move that **wins the game immediately** under rule 9.1
  or 9.2. A move after which neither side has a royal piece (the draw of
  rule 9.2) is not a win and does not give check.
* A player is **mated** if it is their turn, they are in check, and every
  legal move either loses the game immediately or leaves them in check.
  A move that ends the game at once as a win or as a draw is an escape.

A player with two royal pieces is in check only when a single move would
remove both. That can happen by burning both, by a lion-type double capture
(for example `8d8c8b` taking king and crown prince), or by capturing one and
burning the other.

Because jumping generals ignore lower-ranked pieces, interposing a piece of
lower rank does not answer a check by a general.

Under the full rules a move into a fourth occurrence also ends the game
(rule 9.4): as a draw, which is an escape, or as a loss under perpetual
check. "Mated" is therefore a property of a game with its history, not of a
position alone. For a position without history the two agree, because no
fourth occurrence can arise from a line that never repeats a position.

The mate solver works on a single position, ignores rule 9.4, and never
counts a line that returns to a position already on that line. Its mates
are therefore valid for a position given without history; if the position
was reached in a game, a fourth occurrence may still escape the mate.

## 11. Notation

### 11.1 SFEN

```
<board> <side to move> <tetrarch order> <move number>
```

1. **Board**: 16 ranks from `a` to `p`, separated by `/`. Each rank lists
   files 16 → 1. A token is a decimal number 1–16 (that many empty squares),
   two uppercase letters (Sente piece), two lowercase letters (Gote piece),
   or `+` followed by two letters (promoted piece). Every rank must add up
   to exactly 16 squares.
2. **Side to move**: `b` Sente, `w` Gote.
3. **Tetrarch order**: `-` if there is no tetrarch on the board or
   `tetrarch_freeze = off`; otherwise the squares of all tetrarchs of both
   sides in seniority order, most senior first, separated by commas, e.g.
   `8h,9g,3c`.
4. **Move number**: informational.

Fields may be omitted from the right only (the move number; or the order
and the move number; or all three). Omitted fields take the values of
`b - 1`.

A run of digits is always one number token. The parser MUST reject: a
single letter, a mixed-case code, an unknown code, `+` on a piece that
cannot promote, a wrong rank length, a number of ranks other than 16, an
empty-square count that is 0, greater than 16 or written with a leading
zero, a side to move other than `b` or `w`, a move number that is not a
positive decimal integer of at most 9 digits written without sign or
leading zero (`1`, `27`, `999999999`; not `0`, `01`, `+1`, `1000000000`), and any field after the fourth. It MUST accept dead pieces (section 8) and
positions without a royal piece (section 9).

Tetrarch order, with `tetrarch_freeze = on`:

* The field MUST be a list of exactly the squares that hold a tetrarch,
  each once; a list that omits a tetrarch, repeats a square or names any
  other square is rejected.
* `-`, written or by omission, is valid only if there is no tetrarch on the
  board. A board with tetrarchs and the order `-` is rejected: the order is
  part of the position and is never guessed.

With `tetrarch_freeze = off`, a third field that lists squares is accepted
if it would be valid with freezing on, and is then ignored; the engine
always writes `-`.

### 11.2 Moves

A move is written as squares joined without separators, with `+` appended
when the piece promotes.

| Move | Form | Example |
|---|---|---|
| Ordinary move or capture, leap, jump-slide, area move, tetrarch move | `<from><to>` | `8m14g`, `10m10e+` |
| Lion-type capture on the first square, then a second step | `<from><t1><to>` | `9o8n7m` |
| Igui by a lion-type piece or a tetrarch | `<from><victim><from>` | `9o8n9o` |
| Pass | `<from><from>` | `9o9o` |

### 11.3 Move identity

Two moves are the same move if and only if their written forms are equal.
The generator MUST emit each move once:

* A lion-type move that captures nothing on its first square is written
  `<from><to>` whatever route is imagined.
* An area move is identified by its start and end squares only.
* If the moving piece is removed by passive burn (section 5, step 4), the
  promotion choice has no effect. Only the non-promoting form is legal.
* A capture that leaves the opponent without a royal piece is the last
  action of the move: the game is over (section 5, step 2), nothing follows
  that capture, and the move is never written with `+`. The legal forms are:
  * `<from><royal>` for a capture by displacement, including a lion-type
    piece that takes the last royal on its first square. Such a piece has no
    continuation: `<from><royal><t2>`, including igui, is not a legal move.
  * `<from><t1><royal>` for a lion-type piece that captures another piece on
    its first square *t1* and the last royal on its second square.
  * `<from><royal><from>` for a heavenly tetrarch that takes the last royal
    by igui. The tetrarch does not move, so section 7.4 is not violated.

## 12. Test values

* Legal moves in the initial position: **72**, promotion and non-promotion
  counted separately. Breakdown: pawns 14, dogs 2, horned falcons 2, soaring
  eagles 4, kirin 1, blind tigers 2, ferocious leopards 2, iron generals 2,
  copper generals 2, silver generals 2, chariot soldiers 4, vertical
  soldiers 2, bishops 2, dragon horses 2, dragon kings 2, water buffaloes 2,
  great general 6, vice general 1, rook generals 6, bishop generals 12.
  Each rook general has three moves: `10m10e`, `10m10e+` and `10m10d` (and
  `7m7e`, `7m7e+`, `7m7d`). The capture on `10d` / `7d` lands next to the
  fire demon on `10c` / `7c`, so the rook general is burned and only the
  non-promoting form exists (section 11.3).
* With `jump_capture = lower_only` the rook generals cannot capture the
  enemy rook general (one move each), giving **70**.
* Perft from the initial position. Perft(d) counts the move sequences of
  length d; a finished game has no legal moves and is not expanded, so a
  game that ends before ply d contributes nothing. Values computed by the
  reference engine and reproduced by the independent Lean model (not by an
  outside source):

  | Depth | `any` | `lower_only` |
  |---|---|---|
  | 1 | 72 | 70 |
  | 2 | 5,255 | 4,963 |
  | 3 | 434,615 | 401,078 |
  | 4 | 36,701,506 | 33,114,172 |

  These values are the same for both settings of `tetrarch_freeze`.
* In every position reached by a move after which the game continues, no
  piece is adjacent to an unfrozen enemy fire demon (section 7.3).

## Appendix A. Decision log

Sources: English Wikipedia "Tenjiku shogi" (EW); Chinese Wikipedia (ZW);
Chess Variant Pages, H. G. Muller's rules page (CVP); Shogitter rule 59 as
implemented in `na2hiro/haitaka-variants` (SG); the akasaka0x16 blog,
entries 128 and 148 (BL). Japanese Wikipedia was only partly readable and
the Edo-period texts were not consulted directly.

| # | Point | Adopted | Alternatives |
|---|---|---|---|
| 1 | Lion-trading rules | None (EW, ZW, CVP, BL) | SG keeps 先獅子, protection and 付け喰い for `LI` and `+KR` |
| 2 | Jumping without capture | Not allowed (EW, CVP) | Allowed in SG and, per ZW, in the Japanese sources |
| 3 | Jump-capturing a general of equal or higher rank | Allowed; option `lower_only` forbids it (EW, CVP allow) | Forbidden in ZW, SG, BL |
| 4 | Jump-capturing a king or prince | Same switch as point 3 (EW allows) | CVP allows point 3 but forbids this; ZW, SG, BL forbid |
| 5 | Fate of jumped pieces | Unaffected (EW, CVP, ZW, SG) | BL: all pieces passed are removed, friendly ones included (貫通走り); BL's revised version lets this end only on an empty square |
| 6 | Fire demon slide | Sideways and diagonal (EW, CVP presets, SG, BL; Edo sources per EW) | Vertical and diagonal in older Western sources |
| 7 | Fire demon meets fire demon | Mover is burned and burns nothing (all sources) | Some programs also burn the other neighbours |
| 8 | Water buffalo promotion | Burns at once (EW, CVP, SG, BL) | ZW reports a Western source that delays it one turn |
| 9 | Heavenly tetrarch movement | SG / BL version: skip-slide in 6 directions, three king steps skipping the first ring, igui | EW, CVP: no area move; sideways two or three squares |
| 10 | Tetrarch freezing | On by default, first-come priority, seniority order kept (SG, BL); option to switch off | EW, CVP: no freezing |
| 11 | Free eagle | Free king plus diagonal double step with leap (EW, CVP, SG, BL) | Older Western: free king plus kirin-like jump |
| 12 | Lion hawk | Full lion plus bishop slide (EW, CVP, SG, BL) | Older Western: two-step area move without lion powers |
| 13 | Promotion | Enter the zone, or capture starting inside it (EW, CVP, BL) | SG: any move touching the zone |
| 14 | Immobile pieces | Remain as dead pieces, no relief (BL; EW calls it uncertain) | SG: forced promotion |
| 15 | Repetition | Fourth occurrence is a draw; perpetual checker loses (SG) | EW describes the longer JCSA-style rule |
| 16 | No legal move | Loss | SG: loss only when not in check |
| 17 | Both sides lose their last royal | Capture first wins; simultaneous burn is a draw | SG: draw in both cases, except a capture in the middle of a multi-step move |
| 18 | Passing with vice general and fire demon | Allowed (EW, SG) | CVP does not list it |

Why `any` is the default for points 3 and 4: with `lower_only`, a
higher-ranked general attacking along a line cannot be answered by the
lower-ranked general standing on that same line, which favours the side that
strikes first. With `any`, an attacking general is always exposed to the
generals it attacks through. The price is that a king enclosed by its own
pieces can be captured over them (smothered mate), so king safety needs
active care. `any` is also the rule of the yearly Tenjiku Shogi Championship
on Richard's PBEM server and of the current English Wikipedia text;
`lower_only` is the reading of Shogitter and Chinese Wikipedia.

**Measured comparison (November 2026).** Both settings were trained with
the same AlphaZero pipeline (64-channel, 6-block network, 128 simulations,
`tetrarch_freeze = on`) for about the same compute budget (15.19 hours for
`any`, 15.33 hours for `lower_only`), and the
final networks were evaluated on 200 games each with moves sampled
throughout. The networks are weak and the samples small, so these figures
describe the character of each setting, not its balance under strong play.

| | `any` (100,000 games) | `lower_only` (17,125 games) |
|---|---|---|
| Mean / median length (plies) | 91.1 / 48.5 | 584.8 / 540 |
| Decided within 20 plies | 31.5% | 0% |
| Sente wins / Gote wins / draws | 106 / 87 / 7 | 57 / 66 / 77 |
| Draws by ply cap (1,000 plies) | 0 | 55 |

* `any`: about three games in ten are still decided within 20 plies after
  training. The short losses fall somewhat more on Gote. In the same
  sampled evaluation, 63 games were decisive within 20 plies: Gote lost 35
  and Sente 28. Gote's first reply was already the losing move in 12 games;
  Sente's first move never was. The openings `7l7k`, `11m3e+` and `9m1e`
  lead to 42 of the 63. From the initial position neither side has a forced
  mate, and after each of these openings Gote has safe replies, but few:

  | Opening | Gote replies | No Sente mate within 3 plies | Within 5 plies |
  |---|---|---|---|
  | `7l7k` | 71 | 3 | 3 |
  | `11m3e+` | 73 | 5 | 3 |
  | `9m1e` | 72 | 4 | 2 |

* `lower_only`: no early mates at all and no visible first-move advantage,
  but very long games that were still getting longer when the run ended.

**Decision and review condition.** `any` stays the default as long as the
picture is "Sente appears to have the initiative, but Gote has a defence".
If stronger play shows a clear first-move advantage under `any` (a
persistent Sente win rate well above Gote's, or a forced line from the
initial position), the default should be changed to `lower_only`. Both
settings are supported and tested equally. In this document the change is
one line in section 1; the engine repository sets the default in a few
places, which must be changed together. The full data are in `az/COMPARISON.md` in the engine
repository.

## Appendix B. Differences from the Shogitter engine

An implementation of this document will not match Shogitter (rule 59) move
for move. With the default options the differences are points 1, 2, 3, 4,
13, 14, 16 and 17 of Appendix A, plus the definition of check in section 10
(Shogitter tests an attack on any royal piece by an ordinary move). The
tetrarch, the freezing rule, the burn order of section 5 and the repetition
rule follow Shogitter.
