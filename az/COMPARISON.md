# `any` against `lower_only` (64 x 6, tetrarch freezing on)

The budget rule as revised on 2026-11-27: H is fixed at 15.2 compute hours
(self-play and training, without evaluations). That is what the `any` run
used for 100,000 games (54,699 s). `lower_only` was stopped at the end of the
iteration in which it passed 15.2 h (54,720 s): iteration 136, after
**17,125 games, 15.33 h** (55,204 s), 14,574 training steps. `any` was not
resumed.

Rows compared:

* **Equal compute**: `any` at 100,000 games (15.2 h, 32,000 steps) against
  `lower_only` at 17,125 games (15.3 h).
* **Equal games**: `lower_only` at 17,125 games against `any` at 15,000
  games, the nearest `any` row (1.0 h, 4,800 steps).

Every net is evaluated in two styles. Both use 200 games of the net against itself, with no noise and
128 simulations on every move:

* **mv**: moves sampled from the visit counts for the first 8 plies, the
  most visited move after that (the loop's evaluation);
* **sampled**: moves sampled from the visit counts throughout
  (`--temp-plies -1`).

Seeds are the loop's: game g of the evaluation at G games uses
7,000,000,007 + 1,000 G + g, in both styles. Because of that, the two styles
play **the same first 8 plies** for the same net. The `lower_only` final net
does not fall on a 5,000-game row and was evaluated outside the loop with
`az/eval_games.py` (records: `data/eval_final/lower_only_017125` and
`data/eval_sampled/lower_only_017125`). The settings recorded in its games are
identical to the loop's evaluation except `temp_plies`.

Tables from `az/eval_compare.py`; self-play trend from `az/sp_trend.py`;
draws from `az/eval_draws.py`.

RULES.md v1.10 (Appendix A) quotes the sampled rows, the sampled 100k
short-game figures and the table of Gote's replies. Since 2026-11-27,
sampled throughout is the main evaluation style (`az/README.md`).

## Results

| Basis | Net | Style | Mean | Median | <=20 | Sente wins | Gote wins | Draws | royal captured | royal burned | no legal move | 4th occurrence | ply cap |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| compute | `any` 100k | mv | 95.4 | 66 | 29.0% | 52 (26.0%) | 35 (17.5%) | 113 (56.5%) | 86 | 1 | 0 | 113 | 0 |
| compute | `any` 100k | sampled | 91.1 | 48.5 | 31.5% | 106 (53.0%) | 87 (43.5%) | 7 (3.5%) | 164 | 29 | 0 | 7 | 0 |
| both | `lower_only` 17,125 | mv | 40.0 | 27 | 10.5% | 1 (0.5%) | 0 (0.0%) | 199 (99.5%) | 1 | 0 | 0 | 199 | 0 |
| both | `lower_only` 17,125 | sampled | 584.8 | 540 | 0.0% | 57 (28.5%) | 66 (33.0%) | 77 (38.5%) | 80 | 43 | 0 | 22 | 55 |
| games | `any` 15k | mv | 39.5 | 13 | 64.5% | 103 (51.5%) | 97 (48.5%) | 0 (0.0%) | 180 | 20 | 0 | 0 | 0 |
| games | `any` 15k | sampled | 26.4 | 12 | 74.5% | 99 (49.5%) | 101 (50.5%) | 0 (0.0%) | 185 | 15 | 0 | 0 | 0 |
| (ref.) | `any` 50k | mv | 77.6 | 67.5 | 26.0% | 55 (27.5%) | 43 (21.5%) | 102 (51.0%) | 89 | 9 | 0 | 102 | 0 |

No game in any of these sets ended by perpetual check or with no royals.

**`lower_only`, mv**: 199 of the 200 games are draws by fourth occurrence.
All 200 are distinct, and a position recurs early. The first repeat of any position
comes at median ply 21, and the draw at median ply 27 (earliest 15). The
repeated position is first seen at median ply 19, and in 1 game within the
sampled 8 plies. 21 of these draws end within 20 plies. The one decisive
game is a Sente royal capture at ply 99. The loop's earlier evaluations of
this run were the same: 100% draws by fourth occurrence at 5k, 10k and 15k
(median 33, 45, 39.5 plies). The `lower_only` net, playing its most
visited move, falls into a repetition almost at once. With moves
sampled throughout, the same net plays long games with only 11% drawn by
repetition.

**`lower_only`, sampled**: the decisive games are long:
* royal captured: median ply 254, earliest 56;
* royal burned: median ply 593, earliest 155.

Of the 77 draws, 55 reached the ply cap (27.5% of all games), and 22 ended by
fourth occurrence (median ply 304). No game ended within 20 plies; the shortest
was 56 plies.

## Short games (decisive, at most 20 plies)

The loser's critical move is the last move before the winner first has a mate
within 3 plies (`./tenjiku batch`, `mate 3 20000`). Every query was decided:
none was undecided within 20,000 nodes. In no game did the loser's own last
move end the game without such a mate first ("self": 0 everywhere). With the
same seeds, the two styles share plies 1–8, so the critical moves at plies
1–8 are the same games in both styles.

| Net | Style | Short decisive | Loser | Games | ply 1-2 | ply 3-8 | ply 9-20 |
|---|---|---:|---|---:|---:|---:|---:|
| `any` 15k | mv | 129 | Sente | 58 | 0 | 34 | 24 |
| | | | Gote | 71 | 21 | 32 | 18 |
| `any` 15k | sampled | 149 | Sente | 70 | 0 | 34 | 36 |
| | | | Gote | 79 | 21 | 32 | 26 |
| `any` 50k | mv | 52 | Sente | 21 | 0 | 13 | 8 |
| | | | Gote | 31 | 13 | 13 | 5 |
| `any` 100k | mv | 58 | Sente | 21 | 0 | 10 | 11 |
| | | | Gote | 37 | 12 | 13 | 12 |
| `any` 100k | sampled | 63 | Sente | 28 | 0 | 10 | 18 |
| | | | Gote | 35 | 12 | 13 | 10 |
| `lower_only` 17,125 | mv | 0 | | | | | |
| `lower_only` 17,125 | sampled | 0 | | | | | |

`lower_only` has no decisive game within 20 plies in either style (the 21 short mv games are repetition draws).

Critical plies, exact (ply: games):

| Net | Style | Sente lost | Gote lost |
|---|---|---|---|
| `any` 15k | mv | 3: 10, 5: 16, 7: 8, 9: 7, 11: 4, 13: 4, 15: 8, 17: 1 | 2: 21, 4: 13, 6: 13, 8: 6, 10: 10, 12: 4, 14: 1, 16: 3 |
| `any` 15k | sampled | 3: 10, 5: 16, 7: 8, 9: 15, 11: 3, 13: 10, 15: 5, 17: 3 | 2: 21, 4: 13, 6: 13, 8: 6, 10: 10, 12: 8, 14: 4, 16: 4 |
| `any` 50k | mv | 3: 4, 5: 7, 7: 2, 9: 2, 11: 1, 13: 1, 15: 2, 17: 2 | 2: 13, 4: 6, 6: 4, 8: 3, 10: 1, 12: 2, 14: 1, 16: 1 |
| `any` 100k | mv | 3: 2, 5: 4, 7: 4, 9: 4, 11: 2, 13: 1, 15: 2, 17: 2 | 2: 12, 4: 3, 6: 7, 8: 3, 10: 4, 12: 7, 16: 1 |
| `any` 100k | sampled | 3: 2, 5: 4, 7: 4, 9: 5, 11: 2, 13: 7, 17: 4 | 2: 12, 4: 3, 6: 7, 8: 3, 10: 5, 12: 1, 14: 3, 16: 1 |

A Gote loss at ply 2 means Gote's first move already allowed Sente a mate
within 3 plies. Such games make up 21 of the 200 at 15k, 13 at 50k and 12 at 100k.

### First moves that most often lead to short games

Short decisive games by Sente's first move, with the number of evaluation
games that began with that move.

| Net | Style | First move | Short games | Sente lost | Gote lost | Games with this move | Short share |
|---|---|---|---:|---:|---:|---:|---:|
| `any` 15k | mv | 7l7k | 47 | 15 | 32 | 67 | 70.1% |
| | | 11m3e+ | 22 | 12 | 10 | 39 | 56.4% |
| | | 9m1e | 14 | 5 | 9 | 19 | 73.7% |
| `any` 15k | sampled | 7l7k | 51 | 17 | 34 | 67 | 76.1% |
| | | 11m3e+ | 29 | 15 | 14 | 39 | 74.4% |
| | | 9m1e | 16 | 6 | 10 | 19 | 84.2% |
| `any` 50k | mv | 7l7k | 14 | 2 | 12 | 60 | 23.3% |
| | | 11m3e+ | 14 | 5 | 9 | 46 | 30.4% |
| | | 12m14k | 3 | 1 | 2 | 15 | 20.0% |
| | | 8l8k | 3 | 1 | 2 | 8 | 37.5% |
| `any` 100k | mv | 7l7k | 12 | 4 | 8 | 42 | 28.6% |
| | | 11m3e+ | 12 | 2 | 10 | 47 | 25.5% |
| | | 9m1e | 11 | 5 | 6 | 25 | 44.0% |
| | | 12m14k | 5 | 3 | 2 | 17 | 29.4% |
| | | 11m2d+ | 5 | 2 | 3 | 16 | 31.2% |
| `any` 100k | sampled | 7l7k | 17 | 6 | 11 | 42 | 40.5% |
| | | 11m3e+ | 14 | 5 | 9 | 47 | 29.8% |
| | | 9m1e | 11 | 6 | 5 | 25 | 44.0% |

Most common first two plies in short games:

| Net | Style | First two plies (games) |
|---|---|---|
| `any` 15k | mv | 7l7k 5d3f (28), 9m1e 1d1e (12), 11m3e+ 4d3e (10), 11m3e+ 3d3e (7), 7l7k 11d3l+ (5) |
| `any` 15k | sampled | 7l7k 5d3f (32), 11m3e+ 3d3e (12), 11m3e+ 4d3e (12), 9m1e 1d1e (12), 7l7k 11d3l+ (5) |
| `any` 50k | mv | 7l7k 5d3f (7), 11m3e+ 4d3e (5), 7l7k 10d10l (3), 11m3e+ 3d3e (3), 11m3e+ 6d14l (2) |
| `any` 100k | mv | 9m1e 1d1e (10), 7l7k 5d3f (8), 11m3e+ 4d3e (4), 11m2d+ 5d3f (2), 10l10k 5d3f (2) |
| `any` 100k | sampled | 7l7k 5d3f (13), 9m1e 1d1e (10), 11m3e+ 4d3e (7), 11m2d+ 10e10f (2), 12m14k 6d14l+ (2) |

The same three first moves lead the list at every point: 7l7k, 11m3e+ and 9m1e.
From 15k to 100k their short share falls, from 56–74% to 26–44% (mv), and they
stay the most common first moves.

### Gote's replies after the three openings

From the initial position neither side has a forced mate at any length
(`make survey`, README.md, "Mate survey near the initial position"). After
each of the three openings, Gote's legal replies with the number after which
Sente has no mate within 3 or within 5 plies (`./tenjiku batch`, `mate 3` and
`mate 5`, 200,000 nodes; every query decided, `any`, freezing on). A mate
here includes a move that wins at once.

| Opening | Gote's replies | No Sente mate within 3 | No Sente mate within 5 | Those within 5 |
|---|---:|---:|---:|---|
| 7l7k | 71 | 3 | 3 | 5d3f, 8d8p, 2e2f |
| 11m3e+ | 73 | 5 | 3 | 3d3e, 4d3e, 8d8p |
| 9m1e | 72 | 4 | 2 | 1d1e, 8d8p |

The most common two-ply starts of the short games (7l7k 5d3f, 9m1e 1d1e,
11m3e+ 4d3e) are these safe replies. In those games Gote's critical move
comes later.

## `lower_only` self-play: game length and the ply cap

Self-play games of the run (root temperature 1.25, Dirichlet noise, moves
sampled throughout, ply cap 1000). The **Ply cap** column counts draws at the
cap. The **Other draws** column counts draws by fourth occurrence.

| Games | n | Mean | Median | 90th pct | Ply cap | Other draws | Sente wins | Gote wins |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 1-1,250 | 1250 | 155.5 | 146 | 243 | 0 (0.0%) | 0 (0.0%) | 50.5% | 49.5% |
| 1,251-2,500 | 1250 | 223.2 | 198 | 367 | 3 (0.2%) | 9 (0.7%) | 48.6% | 50.4% |
| 2,501-3,750 | 1250 | 254.2 | 217 | 455 | 7 (0.6%) | 31 (2.5%) | 49.8% | 47.2% |
| 3,751-5,000 | 1250 | 284.9 | 225 | 561 | 21 (1.7%) | 18 (1.4%) | 47.8% | 49.0% |
| 5,001-6,250 | 1250 | 311.3 | 241.5 | 626 | 41 (3.3%) | 30 (2.4%) | 47.1% | 47.2% |
| 6,251-7,500 | 1250 | 323.1 | 266 | 645 | 35 (2.8%) | 26 (2.1%) | 47.8% | 47.4% |
| 7,501-8,750 | 1250 | 351.5 | 277.5 | 731 | 52 (4.2%) | 30 (2.4%) | 42.5% | 51.0% |
| 8,751-10,000 | 1250 | 354.2 | 283 | 754 | 65 (5.2%) | 34 (2.7%) | 46.6% | 45.4% |
| 10,001-11,250 | 1250 | 363.2 | 281 | 797 | 66 (5.3%) | 36 (2.9%) | 47.5% | 44.3% |
| 11,251-12,500 | 1250 | 370.4 | 278 | 820 | 80 (6.4%) | 32 (2.6%) | 44.6% | 46.5% |
| 12,501-13,750 | 1250 | 382.4 | 297.5 | 841 | 83 (6.6%) | 25 (2.0%) | 45.8% | 45.5% |
| 13,751-15,000 | 1250 | 387.8 | 300 | 877 | 92 (7.4%) | 35 (2.8%) | 44.4% | 45.4% |
| 15,001-16,250 | 1250 | 390.8 | 302.5 | 890 | 91 (7.3%) | 33 (2.6%) | 43.3% | 46.8% |
| 16,251-17,125 | 875 | 406.0 | 324 | 918 | 75 (8.6%) | 30 (3.4%) | 43.7% | 44.3% |

By 5,000-game rows (these agree with the SP columns of
`progress_lower_only.md`):

| Games | n | Mean | Median | 90th pct | Ply cap | Other draws |
|---|---:|---:|---:|---:|---:|---:|
| 1-5,000 | 5000 | 229.5 | 188 | 402 | 31 (0.6%) | 58 (1.2%) |
| 5,001-10,000 | 5000 | 335.0 | 267 | 680 | 193 (3.9%) | 120 (2.4%) |
| 10,001-15,000 | 5000 | 376.0 | 288 | 835 | 321 (6.4%) | 128 (2.6%) |
| 15,001-17,125 | 2125 | 397.0 | 311 | 903 | 166 (7.8%) | 63 (3.0%) |

Games got longer through the whole run:
* the mean went from 155 to 406 plies;
* the 90th percentile reached 918 plies;
* the share at the ply cap rose steadily, from 0% to 8.6% in the last block;
* fourth-occurrence draws stayed at 2–3%.

The growth slowed but had not stopped when the run ended. The sampled evaluation
(no noise, root temperature 1) is longer still: mean 585, with 27.5% at the cap.
Self-play time per iteration grew with game length, from 130–175 s at the start to about 500 s at the
end. The `any` run reached 15,000 games in 1.0 h; `lower_only` needed 13.0 h.

## Binary rebuild (after both runs)

Both runs and every evaluation above used the `tenjiku-az` built on
2026-11-26 at 03:47 (sha256 `d8f37524…`, kept as `az/data/bin/tenjiku-az.old`).
Since then only `src/notation.cpp` (SFEN parsing for RULES.md v1.6–v1.8) had
changed. Rebuilt on 2026-11-27 (sha256 `a3ea1a96…`). Same seeds, old against
new:

| Test | Games | Old binary against its own earlier games | New against old |
|---|---:|---|---|
| Uniform evaluator (no net, no server), 4 option combinations, self-play and evaluation settings, 32 games each | 256 | identical (64-game check) | identical, whole records including search statistics |
| `any` 100k net, the loop's evaluation (mv) | 200 | identical to the loop's records | identical |
| `lower_only` 17,125 net, mv | 200 | identical to `data/eval_final` | identical |

Games are compared by move list, result and reason. Batched inference through
the evaluation server did not affect reproducibility. `tests/az_test.py` with the
new binary: 4,603 checks, 0 failures (`lean/results/az_test_rebuilt_binary.txt`).
