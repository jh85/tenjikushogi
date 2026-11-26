# Tenjiku shogi position and move formats

The normative definitions are in [RULES.md](../RULES.md), sections 2, 3.1
and 11. This file describes the implementation's interfaces.

## Board coordinates

Files 1–16 from Sente's right to Sente's left, ranks `a`–`p` from Gote's
back rank to Sente's. A square is the file number and the rank letter:
`9p` is Sente's king, `8a` Gote's. Internally a square is `y * 16 + x` with
`x = file - 1` and `y = rank letter - 'a'`.

## Piece codes

Two letters, uppercase for Sente and lowercase for Gote; a promoted piece is
`+` and the code of its origin. The 36 unpromoted codes are those of table
3.2 of RULES.md; the 30 promoted codes are `+DE`, `+GO`, `+SI`, `+CO`,
`+IR`, `+FL`, `+BT`, `+KN`, `+LA`, `+RC`, `+PA`, `+DO`, `+KR`, `+PH`,
`+SM`, `+VM`, `+BI`, `+RO`, `+DH`, `+DK`, `+FK`, `+SS`, `+VS`, `+CH`,
`+WB`, `+HF`, `+SE`, `+LI`, `+BG`, `+RG`. `KI`, `LH`, `FE`, `VG`, `GG` and
`FI` do not promote. `HT` and `MG` are reserved and rejected.

## SFEN

```
<board> <side to move> <tetrarch order> <move number>
```

Fields may be omitted from the right only (defaults `b - 1`). The tetrarch
order lists the squares of all tetrarchs, most senior first, separated by
commas, or is `-`. With `tetrarch_freeze = on` it must list exactly the
squares that hold a tetrarch, each once (so `-`, written or by omission, is
rejected when there are tetrarchs). With
`tetrarch_freeze = off` there is no seniority: `-` is written, and on input
`-` or a valid complete order is accepted and the order is ignored.

The parser rejects a single letter, a mixed-case code, an unknown or
reserved code, `+` on a piece that cannot promote, `++`, a rank that does
not add up to 16 squares, an empty-square count of 0, above 16 or with a
leading zero (a run of digits is one number), a board without exactly 16
ranks, a bad side to move, a bad tetrarch order, a move number that is not
a positive decimal integer of at most 9 digits written without sign or
leading zero (`1`, `27`, `999999999`; not `0`, `01`, `+1`, `1000000000`), and any field after the fourth. Dead pieces (an
unpromoted pawn, lance or iron general on the last rank, a knight on the
last two ranks) and positions without a royal piece are accepted; the
latter are finished games (RULES.md section 9, v1.6).

The initial position, `startpos` on the command line:

```
laknflircosigodekigosicoirflknla/rc1chch1btphfklikrbt1chch1rc/ssvsbidhdkwbfifelhfiwbdkdhbivsss/smvmrohfsebgrgvgggrgbgsehfrovmsm/papapapapapapapapapapapapapapapa/4do6do4/16/16/16/16/4DO6DO4/PAPAPAPAPAPAPAPAPAPAPAPAPAPAPAPA/SMVMROHFSEBGRGGGVGRGBGSEHFROVMSM/SSVSBIDHDKWBFILHFEFIWBDKDHBIVSSS/RC1CHCH1BTKRLIFKPHBT1CHCH1RC/LAKNFLIRCOSIGOKIDEGOSICOIRFLKNLA b - 1
```

## Moves

| Form | Meaning | Example |
|---|---|---|
| `<from><to>` | any move without a capture on a first square: step, slide, leap, jump-slide, area move, tetrarch move | `8m14g` |
| `<from><to>+` | the same, promoting | `10m10e+` |
| `<from><t1><to>` | lion-type capture on `t1`, then a second step | `9o8n7m` |
| `<from><victim><from>` | igui by a lion-type piece or a tetrarch | `9o8n9o` |
| `<from><from>` | pass | `9o9o` |

Each written form is generated once (RULES.md 11.3). A move that ends with
the moving piece burned, or that captures the opponent's last royal piece,
has no promoting form. A lion-type piece that captures the opponent's last
royal on its first square stops there: it is written `<from><royal>`, and
`<from><royal><t2>` (including igui) is not a move. A lion-type piece that
takes another piece first and the last royal second is written
`<from><t1><royal>`; a tetrarch takes it by igui, `<from><royal><from>`.

## Command line

```
tenjiku moves  [SFEN|startpos] [moves...] [--by-piece]
tenjiku perft  DEPTH [SFEN|startpos] [moves...] [--divide]
tenjiku show   [SFEN|startpos] [moves...]
tenjiku play   [--seed N] [--games N] [--max-plies N] [--sfen SFEN] [--quiet] [--show]
tenjiku mate   [SFEN|startpos] [moves...] [--ply N] [--nodes N] [--pndn]
tenjiku batch
options: --jump-capture any|lower_only  --tetrarch-freeze on|off
```

A SFEN may be given as one quoted argument or as separate fields.

`batch` keeps a game (the position and its history, for repetition) and
reads one command per line:

| Command | Reply |
|---|---|
| `position startpos [moves m1 m2 ...]` | nothing, or `error ...` |
| `position sfen <fields> [moves ...]` | nothing, or `error ...` (each move is validated; none after the game ended) |
| `legal` | `legal m1 m2 ...` (nothing once the game is over) |
| `transitions` | `<move> <sfen after the move>` for each legal move, then `end` |
| `sfen` | `sfen <current position>` |
| `status` | `status ongoing`, `status win <sente\|gote> <reason>` or `status draw <reason>`; reasons `royal`, `burn`, `noroyals`, `nomoves`, `repetition`, `perpetual` |
| `move <move>` | `ok` or `error ...` |
| `perft <depth>` | `perft <nodes>` |
| `seed <n>` | `ok`; seeds `go random` |
| `go random` | `bestmove <move>` or `bestmove none` |
| `mate <ply> <nodes>` | `mate mate <pv...>`, `mate nomate` or `mate unknown nodes\|ply\|over` (the side to move attacks; `nodes`: the node limit was reached; `ply`: the search finished and found no mate within the ply limit; `over`: a side has no royal) |
| `display` | diagram |
| `quit` | — |
