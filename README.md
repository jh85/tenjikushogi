# Tenjiku dai shogi (天竺大将棋) in C++

A C++17 implementation of tenjiku shogi (16×16, 156 pieces, 66 kinds)
following [RULES.md](RULES.md), which is normative. It is built in stages:

1. **Position, SFEN, move notation and the legal move generator** (done),
   with both rule options selectable at run time.
2. **A random player that plays complete games to a result** (done): the
   end-of-game rules of section 9 and the check of section 10.
3. **A mate checker** (done): BNS search with the check and mate of
   section 10.
4. An AlphaZero agent and training loop.

The layout and command line follow [daishogi](https://github.com/jh85/daishogi),
which uses the same SFEN and move conventions.

```
src/            engine (no dependencies beyond the C++17 standard library)
  types.*         piece table, coordinates, rule options
  position.*      board, tetrarch seniority and freezing, the turn sequence
                  (RULES.md section 5: capture, promotion, burning)
  notation.*      SFEN and move parsing and output, diagrams
  movegen.*       legal move generator, perft, check (section 10)
  game.*          game record, end of the game (section 9), random player
  mate.*          mate solver: BNS / pn-dn search (ported from daishogi),
                  fast exact section 10 predicates
  main.cpp        command-line tool `tenjiku`
tests/
  unit_tests.cpp  notation, the initial position, section 12, rule examples
  slow_movegen.*  an independent, literal move generator used as a reference
  selfcheck.cpp   perft, random games and random dense positions under all
                  four option settings (see below)
  gamecheck.cpp   game results checked against a reference recomputed from
                  the game record
  mate_test.cpp   mate solver against exhaustive search, predicates against
                  the literal definitions
  positions.h     random test positions (dense, sparse, mating nets)
  mutation_check.py  break one rule at a time; the tests must notice
docs/FORMAT.md  position and move formats, command-line and batch interface
```

## Build and test

```sh
make                 # builds ./tenjiku (g++ or clang++ with C++17)
make test            # unit tests + self-consistency checks (~1.5 min)
make selfcheck-long SEED=7          # a longer self-consistency run
make gamecheck-long SEED=7          # a longer game-rule run
make mate-test SEED=7               # a longer mate solver run (~1 min)
python3 tests/mutation_check.py     # 53 rule mutants; all must be caught
```

## Rule options (RULES.md section 1)

Every command takes

```
--jump-capture any|lower_only    (default any)
--tetrarch-freeze on|off         (default on)
```

The options are process-wide, as the rule switches of daishogi.

## Commands

```sh
./tenjiku show startpos                        # diagram, SFEN, number of legal moves
./tenjiku moves startpos --by-piece            # legal moves counted per piece kind
./tenjiku moves startpos 8l8k 9e9f             # legal moves after some moves
./tenjiku moves "<sfen>" --jump-capture lower_only
./tenjiku perft 3 startpos --divide
./tenjiku play --seed 42                       # one random-vs-random game
./tenjiku play --seed 1 --games 1000 --quiet   # 1000 games, results and summary
./tenjiku play --seed 7 --max-plies 300 --show # stop after 300 plies, print the board
./tenjiku mate "<sfen>" --ply 5                # mate search for the side to move
./tenjiku batch < commands.txt                 # line protocol, see docs/FORMAT.md
```

## Random games (stage 2)

`tenjiku play` plays random against random: each side picks uniformly
among the legal moves, from its own splitmix64 stream derived from the game
seed, so a seed reproduces a game exactly. Game *i* of a run uses seed
`seed + i - 1`. For each game the tool prints the result, the number of
plies, the start SFEN, the moves and the final SFEN (`--quiet`: the result
only). A game stopped by `--max-plies` is reported as a cutoff, which is not
a game result (section 9: a ply limit is an engine setting). There is no
limit by default.

Results follow section 9, tested in this order after every move:

| Token | Rule | Result |
|---|---|---|
| `royal` | 9.1, step 2 took the opponent's last royal | the mover wins |
| `burn` | 9.2, after burning one side has no royal | the other side wins |
| `noroyals` | 9.2, after burning neither side has a royal | draw |
| `repetition` | 9.4, the fourth occurrence of a position | draw |
| `perpetual` | 9.4, ditto, a side was in check in all its positions since the first occurrence | that side wins |
| `nomoves` | 9.3, the side to move has no legal move | it loses |

"In check" is the definition of section 10, computed by trying the
opponent's legal moves; it is evaluated only when a position occurs for the
fourth time. The seniority order is part of the position with
`tetrarch_freeze = on`.

2,000 games per option setting (seeds 1–2000), about 95,000 plies/s:

| Setting | royal | burn | nomoves | plies/game |
|---|---|---|---|---|
| `any`, freeze on | 983 | 1006 | 11 | 339 |
| `any`, freeze off | 967 | 1033 | 0 | 345 |
| `lower_only`, freeze on | 815 | 1165 | 20 | 389 |
| `lower_only`, freeze off | 833 | 1167 | 0 | 388 |

No game reached repetition or ran without end; uniform random play hardly
ever repeats a position four times.

## Mate solver (stage 3)

`tenjiku mate [SFEN|startpos] [moves...] [--ply N] [--nodes N] [--pndn]`
asks whether the side to move (the attacker) can mate. The search is
daishogi's BNS (branch number search) engine, with an optional
proof/disproof-number arithmetic; the model is section 10 of RULES.md:

Section 10 (v1.3) is defined by game results. A move *wins at once* if
afterwards the opponent has no royal piece and the mover still has one
(9.1, or 9.2 after burning); a move that leaves neither side a royal (the
draw of 9.2) is not a win. A player is in check if the opponent, on move,
would have a move that wins at once; with two royals that takes one move
removing both (a burn of both, a lion-type double capture, or a capture and
a burn).

* attacker to move: proved if a move wins at once; otherwise only checking
  moves are tried;
* defender to move: proved if the defender is mated (every legal move loses
  at once or leaves it in check); otherwise only escapes are tried. A move
  that ends the game at once as a win or a draw for the defender (taking
  the attacker's last royal, or burning both last royals) refutes the
  attack; the other escapes leave both sides a royal and the defender out
  of check.

So a reported mate is a forced win (repetition aside), "in check" includes
threats to burn the royal, a frozen piece gives no check and cannot escape,
and interposing a lower-ranked piece does not stop a jumping general. The
answer is `mate` with a principal variation that is re-validated move by
move, `nomate` (no checking sequence mates, at any length), or `unknown`,
with the reason: the node limit was reached, or the search finished and
found no mate within the ply limit (a longer one is not excluded). With
`--ply N`, nodes are searched to ply N - 1 and a proved mate wins within N
plies (N + 1 for even N). Repetition and the game history before the root
are not modelled: a line that returns to a position on the current route is
not a mate.

The check test does not play out every reply: a royal disappears only by
capture or by active burn, so only the attacking pieces that could reach a
royal (or, for fire demons and pieces that promote to one, a square next to
it) on an empty board are generated, unless an attacking fire demon already
stands next to the royal. `tests/mate_test` compares it with the literal
definition. The solver runs at roughly 1,000 nodes/s on full-board
positions and much faster on sparse ones.

## Tests

`tests/unit_tests` pins down the notation (every SFEN rejection required by
section 11.1, dead pieces, the tetrarch order), the initial position, the
section 12 values, and one or more examples for every movement and turn
rule: jumping generals and the 7.1 table under both options, lion moves,
lion lines, the free eagle, area moves, fire demon burning (passive,
active, demon against demon, water buffalo promotion), the tetrarch's
movement, freezing and seniority, promotion, and royal pieces. Every test
position is also checked against the slow generator.

`tests/selfcheck` runs under all four option settings:

* perft from the initial position, with the slow generator compared at
  every node up to depth 1;
* random games from the initial position and random dense positions packed
  with tetrarchs, fire demons, generals and lion-type pieces. At every
  position the engine's moves must equal the slow generator's, SFEN and
  moves must round-trip, and rotating the board (colors swapped) or
  mirroring it must map the move list onto itself. After every legal move,
  applying must commute with both symmetries, no piece may stand next to an
  unfrozen enemy fire demon (7.3), the seniority order must list every
  tetrarch once with new arrivals last, and the moved piece must be where
  the move put it.

`tests/gamecheck` plays games under all four settings with two policies,
uniform random and a "shuffling" policy that mostly undoes its own previous
move, from the initial position and from random sparse positions. After
every ply the game status must equal a reference recomputed from the game
record alone: royals counted on the board, step-2 captures decided by
replaying only the displacement, repetition by comparing SFEN strings, check
with the slow generator. The run must reach royal, burn, repetition and
perpetual-check endings; `noroyals` and `nomoves` are covered by unit tests
(and `nomoves` also occurs in random play with freezing on).

`tests/mate_test` compares, under all four settings, the fast check, "can
win at once" and mated predicates with the literal section 10 definitions
(every reply played) on dense, sparse, random-game and "burning net"
positions (kings next to enemy fire demons frozen by their own tetrarchs, so
that mutual burns occur), and requires that two-royal checks and mutual-burn
moves occurred;
and the solver's verdict (BNS and pn/dn, fresh and reused solver) with an
exhaustive search of the same model, at ply limit 3 on positions near the end
of random games, sparse positions and random mating nets, and at ply limit 5
on the mating nets. Every proved mate's line is checked against the
definitions, and every mate within 3 plies is checked to be a forced win
under the full game rules (every defender reply). The unit tests add
hand-made cases: two-royal defenders (in check by a lion double capture or
a burn of both, mated by a fire demon), a mutual burn that is not check and
that is an escape, escapes that take the attacker's royal or create a second
royal, freezing, burn threats, zugzwang, and a mate that needs ply limit 5.

The slow generator decides each written move separately from the rule
text: it enumerates king-step paths for area and tetrarch moves, walks
lines square by square for slides and jumps, and recomputes freezing from
the definition. It shares only the piece table and `Position::apply` with
the engine; mutants there are caught by the unit tests and the invariants.

## Mate survey near the initial position

`make survey` (`tools/mate_survey`) runs the stage 3 solver near the initial
position, with tetrarch_freeze = on, under both jump_capture settings. Every
search had a limit of 200,000 nodes, and none reached it, so a "no" below means
the solver searched every checking sequence up to that ply limit.

**From the initial position**, neither side has a forced mate at any length.
Sente's only check is 9m9a (the great general takes the drunk elephant next to
the king); one of Gote's escapes leaves Sente with no check at all, so the
disproof is final. After each of Sente's first moves (72 with `any`, 70 with
`lower_only`), Gote has no mate at any length either, except under `any` after
9m9c, 9m9d and 9m9e. There Gote's great general takes on 9c, 9d or 9e and mates
in one: it can jump down file 9 and take the king, the king is boxed in by its
own pieces, and only a great general or a royal can block the jump.

**Positions after k plies.** For k = 1 to 3 the survey covers every position
reached in k plies; for k = 4 to 6 it plays 100,000 walks of k uniform random
plies each, with the same seeds for both settings. The columns give the
percentage of positions where the side to move:

* is in check;
* can win at once (it can take or burn the opponent's last royal);
* has a forced mate within 3 or within 5 plies, counted only where it cannot
  win at once.

| k | positions (any / lower_only) | in check | win at once | mate ≤ 3 | mate ≤ 5 |
|---|---|---|---|---|---|
| 1 | 72 / 70 | 1.39 / 1.43 | 0 / 0 | 4.17 / 0 | 4.17 / 0 |
| 2 | 5,255 / 4,963 | 1.45 / 1.41 | 1.37 / 1.41 | 7.92 / 0 | 8.05 / 0 |
| 3 | 434,615 / 401,078 | 3.19 / 2.53 | 1.44 / 1.40 | 11.13 / 0 | 11.66 / 0 |
| 4 | 99,981 / 99,987 | 2.96 / 2.31 | 2.59 / 2.05 | 13.45 / 0 | 14.22 / 0 |
| 5 | 99,969 / 99,968 | 4.19 / 2.79 | 2.77 / 2.17 | 15.05 / 0 | 16.20 / 0 |
| 6 | 99,944 / 99,953 | 4.36 / 2.86 | 4.00 / 2.62 | 16.87 / 0 | 18.35 / 0 |

With `any`, nearly every mate is a mate in one move by a jumping general: the
great general, the vice general (VG, or a promoted bishop general +BG), or a
promoted rook general (+RG). The few 3-ply mates also use fire demons and rooks.
With `lower_only`, no position in the survey has a mate within 5 plies. The
immediate wins are almost all the great general taking a king that was left
next to it.

**Random play** (stage 2 random player, seeds 1 to 20,000, freezing on). No
game ended in a draw.

| jump_capture | games | Sente wins | Gote wins | plies/game |
|---|---|---|---|---|
| `any` | 20,000 | 50.18% ± 0.35 | 49.82% | 343 |
| `lower_only` | 20,000 | 50.01% ± 0.35 | 49.99% | 392 |

## Results (stage 1)

| | `any` | `lower_only` |
|---|---|---|
| perft 1 | 72 | 70 |
| perft 2 | 5,255 | 4,963 |
| perft 3 | 434,615 | 401,078 |
| perft 4 | 36,701,506 | 33,114,172 |

The values are the same with `tetrarch_freeze` on and off. They are this
engine's own values, cross-checked against the slow generator, not
external reference values.

These are the values recorded in section 12 of RULES.md.
