# Tenjiku dai shogi (天竺大将棋) in C++

A C++17 implementation of tenjiku shogi (16×16, 156 pieces, 66 kinds)
following [RULES.md](RULES.md), which is normative. It is built in stages:

1. **Position, SFEN, move notation and the legal move generator** (done),
   with both rule options selectable at run time.
2. **A random player that plays complete games to a result** (done): the
   end-of-game rules of section 9 and the check of section 10.
3. A mate checker (BNS).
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
  main.cpp        command-line tool `tenjiku`
tests/
  unit_tests.cpp  notation, the initial position, section 12, rule examples
  slow_movegen.*  an independent, literal move generator used as a reference
  selfcheck.cpp   perft, random games and random dense positions under all
                  four option settings (see below)
  gamecheck.cpp   game results checked against a reference recomputed from
                  the game record
  mutation_check.py  break one rule at a time; the tests must notice
docs/FORMAT.md  position and move formats, command-line and batch interface
```

## Build and test

```sh
make                 # builds ./tenjiku (g++ or clang++ with C++17)
make test            # unit tests + self-consistency checks (~1 min)
make selfcheck-long SEED=7          # a longer self-consistency run
make gamecheck-long SEED=7          # a longer game-rule run
python3 tests/mutation_check.py     # 43 rule mutants; all must be caught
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

The slow generator decides each written move separately from the rule
text: it enumerates king-step paths for area and tetrarch moves, walks
lines square by square for slides and jumps, and recomputes freezing from
the definition. It shares only the piece table and `Position::apply` with
the engine; mutants there are caught by the unit tests and the invariants.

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

These are the values recorded in section 12 of RULES.md v1.1.

**Provisional.** A tetrarch's igui of the opponent's last royal
(`<from><royal><from>`) is generated as a legal move: it captures one piece
without moving and has no continuation. RULES.md 11.3 says such a capture
ends the move on the royal's square, while 7.4 forbids the tetrarch to end
on an adjacent square; this case awaits a decision.
