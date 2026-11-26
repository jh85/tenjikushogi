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
| `az/small_runs.sh` | the small pre-run under both `jump_capture` settings |

Build with `make tenjiku-az`. `make aztest` runs `tests/az_encode_test`
(C++) and `tests/az_test.py`, which needs the project venv (`.venv`, with
PyTorch and numpy; `AZPY=` selects another interpreter).

## Rule options

Both options of RULES.md are selectable everywhere: `--jump-capture
any|lower_only` and `--tetrarch-freeze on|off` on `tenjiku-az`,
`eval_server.py`, `train.py` and `run_loop.py`.

* The network sees them as two broadcast input planes (137, 138).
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

### Input: 140 planes of 16 × 16

Each position is first put in the frame of the side to move. When Gote is
to move it is rotated 180° and the colors are swapped
(`Position::flipped`); the initial position is invariant under this.

| Planes | Content |
|---|---|
| 0–65 | our pieces, one plane per kind (66 kinds) |
| 66–131 | their pieces |
| 132, 133 | our / their frozen pieces (7.4; empty with freezing off) |
| 134 | active tetrarchs |
| 135, 136 | the position occurred once / twice or more before |
| 137 | `jump_capture = any` |
| 138 | `tetrarch_freeze = on` |
| 139 | ply / 1000 |

Planes 0–138 are binary and travel bit-packed (4,448 bytes per position).
Plane 139 travels as one fp16 number.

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

**Training:**

* AdamW with learning rate 1e-3 after a 200-step warmup, weight decay
  1e-4, batch 256, bf16 autocast.
* Steps per iteration = 240 × games / 256, about 240 training samples per
  game. daishogi's run1 value head memorized games at five times that.
* The value loss covers a random 10% of each batch's rows (daishogi run4).
* The buffer holds the newest 500,000 positions.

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

**Training:** 0.34 s per step of 256 for 96 × 8 with bf16 on 16 threads
(fp32: 0.70 s).
