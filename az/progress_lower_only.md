# Training progress: jump_capture = lower_only, tetrarch_freeze = on

Written by `az/run_loop.py` (run `long_lower_only`, 64 x 6 net).

* **Games**: self-play games played when the row was written; the net
  evaluated has been trained on all of them.
* **Self-play** (SP): the 5,000 self-play games since the previous row
  (root temperature 1.25, Dirichlet noise, 128 / 32 simulations,
  moves sampled throughout).
* **Evaluation** (EV): 200 games of the net against itself, no noise,
  128 simulations on every move, moves sampled from the visit
  counts for the first 8 plies and the most visited move after that.
* Length in plies; <=20: share of games that ended within 20 plies;
  ply cap 1000 (a draw).
* **Training**: steps of 256 policy rows, 3 x the new full-search
  positions / 256, at least 40 per iteration of 125 games;
  16 value rows per game; buffer of the newest 15,000 games.
  Steps: total SGD steps; policy loss: the last step's.
* **Hours**: self-play and training time, without the evaluations.

| Games | SP n | SP mean | SP median | SP <=20 | SP Sente | SP draws | EV n | EV mean | EV median | EV <=20 | EV Sente | EV draws | Steps | Policy loss | Hours |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | - | - | - | - | - | - | 200 | 167.3 | 135 | 0.0% | 20.0% | 52.5% | 0 | - | 0.0 |
| 5,000 | 5000 | 229.5 | 188 | 0.0% | 49.2% | 1.8% | 200 | 37.3 | 33 | 8.5% | 0.0% | 100.0% | 3,357 | 4.4887 | 2.9 |
| 10,000 | 5000 | 335.0 | 267 | 0.0% | 46.0% | 6.3% | 200 | 51.9 | 45 | 2.0% | 0.0% | 100.0% | 7,925 | 4.3337 | 7.6 |
| 15,000 | 5000 | 376.0 | 288 | 0.0% | 45.6% | 9.0% | 200 | 59.0 | 39.5 | 2.5% | 0.0% | 100.0% | 12,585 | 4.2706 | 13.0 |

**Stopped at 17,125 games** (iteration 136, 15.33 compute hours, 14,574
steps) under the revised budget rule of 2026-11-27: H fixed at 15.2 compute
hours, what the `any` run used for 100,000 games; the run stopped at the end
of the iteration in which it passed 15.2 h. No row is written for 17,125
games. The final net's evaluations (both styles) were run outside the loop;
see `az/COMPARISON.md`.
