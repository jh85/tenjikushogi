# Training progress: jump_capture = any, tetrarch_freeze = on

Written by `az/run_loop.py` (run `long_any`, 64 x 6 net).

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

**Compute note (2026-11-26).** From about 12:00 to 19:00 UTC (about 7 h,
roughly games 31,000 to 70,000 of this run), a stray process from the
Lean cross-check work (`lean/tools/dump_positions`, stuck in a loop) ran at
100% of one CPU core at nice 0, without the usual pinning to cores 30-31.
It competed with this run for that period; the effect on the Hours column
was not measured. Take it into account when matching compute budgets.

| Games | SP n | SP mean | SP median | SP <=20 | SP Sente | SP draws | EV n | EV mean | EV median | EV <=20 | EV Sente | EV draws | Steps | Policy loss | Hours |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | - | - | - | - | - | - | 200 | 47.3 | 9 | 65.5% | 45.5% | 9.0% | 0 | - | 0.0 |
| 5,000 | 5000 | 15.1 | 8 | 88.1% | 55.8% | 0.0% | 200 | 8.3 | 5 | 97.0% | 75.5% | 1.0% | 1,600 | 3.4969 | 0.3 |
| 10,000 | 5000 | 12.0 | 7 | 91.6% | 62.0% | 0.0% | 200 | 19.8 | 9.5 | 79.0% | 54.0% | 0.0% | 3,200 | 3.4448 | 0.6 |
| 15,000 | 5000 | 16.8 | 9 | 84.6% | 57.5% | 0.0% | 200 | 39.5 | 13 | 64.5% | 51.5% | 0.0% | 4,800 | 3.4032 | 1.0 |
| 20,000 | 5000 | 22.1 | 11 | 76.4% | 56.9% | 0.0% | 200 | 56.6 | 20.5 | 50.0% | 60.0% | 0.5% | 6,400 | 3.4032 | 1.5 |
| 25,000 | 5000 | 26.4 | 12 | 70.0% | 55.7% | 0.0% | 200 | 66.0 | 21.5 | 48.5% | 52.0% | 4.0% | 8,000 | 3.4936 | 2.0 |
| 30,000 | 5000 | 32.7 | 15 | 63.6% | 54.9% | 0.0% | 200 | 61.6 | 27 | 41.0% | 44.0% | 13.0% | 9,600 | 3.5986 | 2.7 |
| 35,000 | 5000 | 35.8 | 16 | 59.6% | 56.5% | 0.0% | 200 | 81.6 | 40 | 41.0% | 39.0% | 28.5% | 11,200 | 3.8257 | 3.4 |
| 40,000 | 5000 | 41.6 | 18 | 53.9% | 55.1% | 0.1% | 200 | 81.6 | 47.5 | 32.5% | 36.5% | 36.0% | 12,800 | 3.7899 | 4.1 |
| 45,000 | 5000 | 44.8 | 19 | 52.1% | 54.8% | 0.0% | 200 | 80.3 | 71.5 | 22.5% | 25.0% | 54.0% | 14,400 | 3.6290 | 4.8 |
| 50,000 | 5000 | 48.2 | 20 | 50.2% | 54.5% | 0.0% | 200 | 77.6 | 67.5 | 26.0% | 27.5% | 51.0% | 16,000 | 3.5775 | 5.6 |
| 55,000 | 5000 | 47.6 | 20 | 50.4% | 54.0% | 0.1% | 200 | 96.4 | 82 | 24.5% | 25.0% | 53.0% | 17,600 | 3.7782 | 6.4 |
| 60,000 | 5000 | 51.1 | 22 | 47.7% | 54.4% | 0.2% | 200 | 84.7 | 77 | 25.0% | 32.5% | 48.0% | 19,200 | 3.6626 | 7.3 |
| 65,000 | 5000 | 54.8 | 23 | 46.3% | 52.6% | 0.1% | 200 | 116.1 | 92.5 | 23.5% | 26.0% | 51.0% | 20,800 | 3.6828 | 8.2 |
| 70,000 | 5000 | 56.9 | 24 | 46.0% | 53.6% | 0.2% | 200 | 87.1 | 73 | 24.5% | 24.0% | 56.0% | 22,400 | 3.6833 | 9.1 |
| 75,000 | 5000 | 57.9 | 24 | 45.2% | 55.6% | 0.2% | 200 | 92.7 | 75 | 26.5% | 23.0% | 54.5% | 24,000 | 3.6940 | 10.2 |
| 80,000 | 5000 | 59.0 | 24 | 45.5% | 53.5% | 0.3% | 200 | 107.2 | 96.5 | 23.5% | 29.0% | 58.0% | 25,600 | 3.8038 | 11.2 |
| 85,000 | 5000 | 60.6 | 24 | 45.4% | 54.3% | 0.2% | 200 | 127.0 | 110 | 21.5% | 29.0% | 55.5% | 27,200 | 3.7657 | 12.2 |
| 90,000 | 5000 | 64.9 | 27 | 42.2% | 51.5% | 0.3% | 200 | 76.3 | 71 | 22.5% | 18.0% | 66.5% | 28,800 | 3.7222 | 13.1 |
| 95,000 | 5000 | 61.9 | 27 | 42.8% | 53.0% | 0.4% | 200 | 116.2 | 96.5 | 18.5% | 19.0% | 67.5% | 30,400 | 3.6560 | 14.2 |
| 100,000 | 5000 | 68.0 | 28 | 40.7% | 52.8% | 0.4% | 200 | 95.4 | 66 | 29.0% | 26.0% | 56.5% | 32,000 | 3.7308 | 15.2 |
