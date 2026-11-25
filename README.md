# Tenjiku dai shogi (天竺大将棋) in C++

A C++17 implementation of tenjiku shogi (16×16, 156 pieces, 66 kinds)
following [RULES.md](RULES.md), which is normative. It is built in stages:

1. **Position, SFEN, move notation and the legal move generator** (done),
   with both rule options selectable at run time.
2. A random player that plays complete games to a result.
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
  movegen.*       legal move generator, perft
  main.cpp        command-line tool `tenjiku`
tests/
  unit_tests.cpp  notation, the initial position, section 12, rule examples
  slow_movegen.*  an independent, literal move generator used as a reference
  selfcheck.cpp   perft, random games and random dense positions under all
                  four option settings (see below)
  mutation_check.py  break one rule at a time; the tests must notice
docs/FORMAT.md  position and move formats, command-line and batch interface
```

## Build and test

```sh
make                 # builds ./tenjiku (g++ or clang++ with C++17)
make test            # unit tests + self-consistency checks (~40 s)
make selfcheck-long SEED=7          # a longer self-consistency run
python3 tests/mutation_check.py     # 33 rule mutants; all must be caught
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
./tenjiku batch < commands.txt                 # line protocol, see docs/FORMAT.md
```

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
