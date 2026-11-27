# Stage 4: AlphaZero agent and training loop

The layout follows daishogi's `src/az` and `az/`:

| File | Role |
|---|---|
| `src/az/encode.{h,cpp}` | input planes, policy indices, bit packing |
| `src/az/mcts.{h,cpp}` | PUCT search with exact terminals from the rules |
| `src/az/selfplay.{h,cpp}` | game loop and JSON records |
| `src/az/eval_client.{h,cpp}` | TCP client of the eval server |
| `src/az/main.cpp` | `tenjiku-az`, the worker and match player (line protocol) |
| `az/model.py` | the network, unpacking, the left-right mirror table |
| `az/eval_server.py` | batched inference for the workers (CPU or CUDA) |
| `az/inference_batcher.py` | merges requests across connections (copied from daishogi) |
| `az/buffer.py`, `az/train.py` | replay buffer and trainer |
| `az/run_loop.py` | self-play / train iterations |
| `az/run_status.py` | per-iteration game statistics of a run |
| `az/eval_games.py` | evaluation games of one checkpoint, optionally with the mate filter |
| `az/small_runs.sh` | the small pre-run under both `jump_capture` settings |
| `az/long_runs.sh` | the long runs; progress in `az/progress_<jump_capture>.md` |

Build with `make tenjiku-az`. `make aztest` runs `tests/az_encode_test`
(C++) and `tests/az_test.py`, which needs the project venv (`.venv`, with
PyTorch and numpy; `AZPY=` selects another interpreter).

## Rule options

Both options of RULES.md are selectable everywhere: `--jump-capture
any|lower_only` and `--tetrarch-freeze on|off` on `tenjiku-az`,
`eval_server.py`, `train.py` and `run_loop.py`.

* The network sees them as two broadcast input planes (145, 146).
* Every game record starts with `"rules": {"jump_capture": ...,
  "tetrarch_freeze": ...}`, written from the engine's own options.
* A checkpoint stores `"rules"` next to the weights, the net size and the
  step. `train.py` takes the options of a new net from the command line,
  and those of an existing checkpoint from the checkpoint. It refuses
  records played under other options.
* The eval server serves the options of its checkpoint. Each worker's
  connection opens with a hello carrying the worker's options, and the
  server refuses a mismatch; the worker then exits with an error. If
  `--watch` reloads a checkpoint trained under other options, the server
  exits.
* `run_loop.py --resume` continues a run only under its checkpoint's
  options.

## Design

### Input: 148 planes of 16 × 16

Each position is first put in the frame of the side to move. When Gote is
to move it is rotated 180° and the colors are swapped
(`Position::flipped`); the initial position is invariant under this.

| Planes | Content |
|---|---|
| 0–65 | our pieces, one plane per kind (66 kinds) |
| 66–131 | their pieces |
| 132, 133 | our / their frozen pieces (7.4; empty with freezing off) |
| 134 | active tetrarchs (either side) |
| 135–142 | tetrarch seniority: plane 135 + *r* marks the tetrarch of rank *r*, 0 = most senior |
| 143, 144 | the position occurred once / twice or more before |
| 145 | `jump_capture = any` |
| 146 | `tetrarch_freeze = on` |
| 147 | ply / 1000 |

The seniority order is part of the position (7.4, SFEN field 3). The
frozen and active planes show only its present effect: two positions that
differ only in seniority have the same active set until two enemy
tetrarchs meet. So the order is encoded in full, one rank per plane. A game
from the initial position has at most 8 tetrarchs (4 chariot soldiers per
side; vertical soldiers promote only to chariot soldiers). Ranks past 7
would share plane 142, which can happen only in set-up positions. With
freezing off, planes 132–142 are empty.

Planes 0–146 are binary and travel bit-packed (4,704 bytes per position).
Plane 147 travels as one fp16 number.

### Output: policy over 163,840 moves, WDL value

Moves are indexed in the canonical frame:

| Range | Moves |
|---|---|
| 0–65,535 | from × to; a pass is to = from |
| 65,536–131,071 | the same, promoting |
| 131,072–147,455 | two-step moves: from × first direction (8) × second direction (8) |
| 147,456–163,839 | the same, promoting |

The two-step block covers lion moves, the eagle and falcon lines and
tetrarch igui. A survey of random games found that every two-step move
steps to an adjacent square and then to a square adjacent to that. The
index is a bijection on legal moves: `tests/az_encode_test` checks the
round trip and uniqueness on every legal move of 2,214 positions under all
four option combinations.

The network computes logits only for the legal moves, which the worker
sends with each position (at most 839 in the positions surveyed). The
softmax runs over the legal set in search and in training. Self-play
records store the target over every legal move, so the trainer knows the
legal set.

### Network

A residual CNN: a 3×3 stem, then *B* residual blocks of *C* channels.

* **From-to logits** are bilinear: q(from) · k(to) / 8, with 64-dimensional
  q and k from 1×1 convolutions, separate for normal and promoting moves.
  A dense from × to head would need 65,536 × *C* weights per block.
* **Two-step logits** come from a 1×1 convolution with 128 outputs per
  square (64 direction pairs, ×2 for promotion), read at the from square.
* **The value head** is 3 WDL logits from an 8-channel 1×1 convolution
  and two linear layers.

The default size is 64 × 6 (0.5 M parameters). 96 × 8 is the alternative
(see "Hardware"). The receptive field of 6 blocks is 27 squares, more than
the board.

Training mirrors half of each batch left-right. The rules are left-right
symmetric: every piece's moves are, and so is the initial position. The
mirror is applied to the planes and to the policy indices
(`model.MIRROR_INDEX`). `tests/az_test.py` checks the mirror table against
the engine on mirrored move text, and `tests/az_encode_test` checks it on
`Position::mirrored`.

### Search

PUCT as in daishogi: c_init 1.25, c_base 19,652, FPU reduction 0.27 (0 at
the root), and virtual loss over a leaf batch of 16.

**Exact terminals.** Nodes are terminal by the rules alone, without
calling the network:

* the side to move has no royal (loss), or neither side has one (draw);
* the side to move has no legal move (loss);
* the side to move can win at once (win);
* the side to move is mated in the sense of section 10 (loss);
* the ply cap is reached (draw; 1,000 plies is an engine setting, not a
  rule);
* the position recurs inside the tree (draw; daishogi's early cutoff).

The real game is adjudicated by `tenjiku::Game`, including the fourth
occurrence and perpetual check.

**Root.** Every legal move is classified before the search:

* A move that wins at once is played without search. Failing that, so is a
  move after which the opponent is mated.
* A move after which the opponent can win at once is never searched,
  played or given target mass, unless every move is such a move.

The root mate solver (`--mate-nodes`) is off. Measured costs were 16 ms for
mate-in-3 at 2,000 nodes and 140 ms for mate-in-5 at 5,000 nodes, against
about 10 ms for a whole fast search. The at-once checks above cost microseconds.

**Self-play settings** (daishogi's later runs):

* 128 simulations, with playout cap randomization: 25% of the moves get
  the full search and are recorded; the rest get 32 unrecorded
  simulations.
* Moves are sampled from the visit distribution throughout the game
  (`--temp-plies -1`) at root policy temperature 1.25.
* Dirichlet noise with α = 0.05 (about 1 / the mean number of legal
  moves) and weight 0.25 on full searches.
* Games are capped at 1,000 plies, scored as a draw.
* Every position is recorded. Full searches carry the policy target;
  fast searches carry only the result, for the value head.

**Training:**

* AdamW with learning rate 1e-3 after a 200-step warmup, weight decay
  1e-4, batch 256, bf16 autocast.
* Each step has 256 **policy rows**, drawn uniformly from the full-search
  positions. Steps per iteration = 3 × the iteration's new full-search
  positions / 256, at most 240 × games / 256, and **at least 40**. Under
  `lower_only` the first term gives about 50 steps, so the floor rarely
  binds. Under `any` (about 4.5 full searches per game) it does: each
  position is then sampled about 18 times instead of 3.
* **Value rows** are drawn separately: a game uniformly from the buffer,
  then any one of its positions, fast searches included. Each iteration has
  16 × games of them, spread over its steps, so every game gets about
  16 value rows over its time in the buffer, whatever its length. Each
  value row weighs as much as a policy row (both sums are divided by 256).
  daishogi's run1 value head memorized games at 1,200 value samples per
  game. Its remedy was the value loss on 10% of the rows, which gave about
  10 value rows per game under `lower_only` but about 1.4 under `any`.
* The buffer holds the newest 15,000 games, about the 500,000 full-search
  positions of `lower_only` that the first design used. With a position
  window, `any` would have kept every game since the start. Each record
  is parsed once and cached as `.npz` next to it.
* The first `any` run (to 20,000 games, `az/progress_any_v1.md`) used
  only the reuse rule (about 7 steps per iteration) and the 10% value rows,
  and recorded full searches only.

### Hardware

The intended host is CPU only: an AMD Ryzen 9 9955HX with 16 cores / 32
threads and 89 GB of RAM. It has an integrated GPU only, so there is no
CUDA. Every component falls back to CUDA unchanged when it is present.
Other jobs (at nice 10) used 4–5 cores during the measurements below.

**Inference** (bf16, 16 threads, legal-move gather):

| Network | Positions/s |
|---|---|
| 64 × 6 | 5,000–7,000 |
| 96 × 8 | 3,000–4,500 |
| 128 × 10 | ~2,000 |

A small transformer (128 wide, 4 layers) peaked near 1,000 positions/s.

**Self-play** (32 worker processes, a 24-thread eval server, the settings
above, fresh nets, 128 games):

| Network | Plies/s |
|---|---|
| 64 × 6 | 95 |
| 96 × 8 | 60 |

That is about 56 simulations per ply. The eval server is the bottleneck:
varying workers or threads moved the rate by under 10%.

**Training:** 0.15 s per step of 256 for 64 × 6, and 0.34 s for 96 × 8
(bf16, 16 threads; 96 × 8 in fp32 takes 0.70 s).

## Small runs (148 planes, 64 × 6, `tetrarch_freeze = on`)

`az/small_runs.sh`: 10 iterations of 128 games per setting, each followed
by 120 training steps of 256, starting from a random net (1,200 steps in
all). Every number below is over all 1,280 games of the run. The standard
error of a rate near 50% is 1.4 points.

| | `any` | `lower_only` |
|---|---|---|
| Games | 1,280 | 1,280 |
| Sente wins | 653 (51.0%) | 623 (48.7%) |
| Draws | 0 | 0 |
| Mean length | 21.6 plies | 137.4 plies |
| Median (p10–p90) | 12 (6–40) | 129 (70–212) |
| Shortest / longest | 4 / 309 | 21 / 384 |
| Ended within 20 plies | 959 (74.9%) | 0 |
| Ended by burning the last royal | 33 | 560 |

* Every game ended by the capture or burning of the last royal; none was
  a draw and none reached the 1,000-ply cap.
* Under `any` the short share rose over the run, from 64% in iteration 0
  to 75–85% in iterations 4–9.
* The shortest `any` games are the openings the mate survey found, for
  example `9m9c 8d9c <any> 9c9p`: Sente's jumping general goes forward and
  Gote wins the king.
* A first run with the 140-plane encoding (no seniority planes) gave the
  same picture: `any` 74% of games within 20 plies, `lower_only` 0.

These games come from a nearly untrained network: the policy loss fell
only from 4.02 to 3.95 (`any`) and from 5.18 to 4.82 (`lower_only`),
measured at the end of the first and last iterations.
The numbers mostly show what search with exact rule terminals does on top
of a weak prior. They are not estimates of the rules' balance.

## Mate filter (evaluation only)

`tenjiku-az selfplay --mate-filter-nodes N` (and `az/eval_games.py
--extra`) forbids a chosen move if the opponent then has a mate within 3
plies. The mate is proven by `src/mate.h` within N nodes; an unproven
mate counts as safe. The search is then run again without that move,
until the chosen move is safe. If every move that does not lose at once
allows such a mate, the first choice is played. It is never used in
self-play or training.

Evaluation settings (128 simulations, no noise, moves sampled for 8
plies), 200 games each, N = 10,000:

| | `any`, 20k net (v1) | `any`, 20k net, filter | `lower_only`, untrained | `lower_only`, untrained, filter |
|---|---|---|---|---|
| Mean / median length | 22.2 / 9 | 89.6 / 73.5 | 167.3 / 135 | 285.3 / 204 |
| Within 20 plies | 70.0% | 20.0% | 0 | 0 |
| Sente wins | 54.0% | 26.0% | 20.0% | 16.5% |
| Draws | 8.0% | 48.5% (all repetition) | 52.5% | 65.5% (8 at the ply cap) |
| Moves checked | | 17,618 | | 56,847 |
| First choice forbidden | | 380 (2.2%), in 148 games | | 1,149 (2.0%), in 86 games |
| Every candidate allowed a mate | | 103 moves | | 69 moves |

The unfiltered `any` column is the 20,000-game row of
`az/progress_any_v1.md` (other opening seeds).

### Where the short `any` games are lost (v1 net at 20,000 games)

There were 140 decisive evaluation games of 20 plies or fewer. In each, the
loser's critical move is the last one before the winner first has a mate
within 3 plies (20,000-node solver; no position stayed undecided). At that
move, the loser's legal moves were classified:

| Loser's ply | Games | Legal (median) | Safe (median) | Safe share of the net's prior | Visit share on safe moves | Most visited move safe |
|---|---|---|---|---|---|---|
| 1–2 | 32 (all ply 2) | 71 | 3 | 9% (median) | 5% | 0 of 32 |
| 3–8 | 89 | 87 | 5 | 10% | 6% | 15 of 89 |
| 9–20 | 19 | 109 | 5 (7 games with none) | 10% | 6% | 2 of 19 |

* Sente never lost on its first move.
* All 32 ply-2 losses follow one of two Sente first moves. After 7l7k, 3
  of 71 Gote replies are safe; it was played in 35 games and Gote lost 26
  of them at once. After 11m3e+, 5 of 73 replies are safe; it was played in
  19 games and Gote lost 6 of them at once.
* Over all 72 first moves, 90.7% of Gote's replies are safe. Weighted by
  how often the net played each first move as Sente in these 200 games,
  69.5% are.

## Reading the evaluation draw rate

The evaluation in the progress tables plays the most visited move after the
first 8 plies (`--eval-temp-plies 8`). Once a position recurs, both sides
tend to repeat the same choices until the fourth occurrence. The search
also scores a position that recurs inside the tree as a draw. So the
evaluation draw rate measures mostly this lock-in, not how often the net
reaches drawn positions. **Read it next to an evaluation of the same net
with moves sampled throughout** (`az/eval_games.py --temp-plies -1`, same
seeds; otherwise the same settings).

**Since 2026-11-27, moves sampled throughout is the main evaluation style**,
the default of `run_loop.py` (`--eval-temp-plies -1`) and `eval_games.py`
(`--temp-plies -1`): the most-visited style locks into repetition under both
jump_capture settings (`az/COMPARISON.md`). The progress tables written before
then (`progress_any.md`, `progress_lower_only.md`) use the most-visited style;
to resume such a run with a consistent table, pass `--eval-temp-plies 8`.

Long `any` run, 200 games each, same seeds (`az/eval_draws.py`,
`az/eval_compare.py`):

| Net | After ply 8 | Draws | Mean / median length | Within 20 plies |
|---|---|---|---|---|
| 35k games | most visited move | 28.5% (all 4th occurrence) | 81.6 / 40 | 41.0% |
| 35k games | sampled | 0.0% | 50.7 / 19 | 51.5% |
| 100k games | most visited move | 56.5% (all 4th occurrence) | 95.4 / 66 | 29.0% |
| 100k games | sampled | 3.5% | 91.1 / 48.5 | 31.5% |

In the most-visited-move evaluations, every draw ended by fourth occurrence
except one ply-cap draw at 80k. From 15k on, at least 198 of the 200
games were distinct at every evaluation. The repeated position always
appeared well after the sampled opening (from 25k on, median ply 75–148). At 100k, 113 of the 122 games in
which some position occurred twice ended drawn; at 35k, 57 of 102 did.
Sampling every move also weakens the play, so the sampled figures show the
mechanism, not the result of equally strong play.
