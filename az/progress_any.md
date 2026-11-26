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

| Games | SP n | SP mean | SP median | SP <=20 | SP Sente | SP draws | EV n | EV mean | EV median | EV <=20 | EV Sente | EV draws | Policy loss | Hours |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | - | - | - | - | - | - | 200 | 47.3 | 9 | 65.5% | 45.5% | 9.0% | - | 0.0 |
| 5,000 | 5000 | 22.6 | 10 | 78.3% | 50.6% | 0.0% | 200 | 33.6 | 13 | 73.0% | 44.0% | 3.0% | 4.1380 | 0.4 |
| 10,000 | 5000 | 18.7 | 10 | 81.6% | 51.7% | 0.0% | 200 | 24.7 | 10 | 78.0% | 55.5% | 3.0% | 4.0576 | 0.7 |
| 15,000 | 5000 | 17.3 | 10 | 82.2% | 53.1% | 0.0% | 200 | 25.3 | 8 | 71.0% | 50.5% | 9.0% | 4.0018 | 1.0 |
| 20,000 | 5000 | 18.0 | 10 | 81.3% | 52.9% | 0.0% | 200 | 22.2 | 9 | 70.0% | 54.0% | 8.0% | 3.5822 | 1.4 |
