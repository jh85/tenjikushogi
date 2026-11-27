#!/usr/bin/env python3
"""Self-play game length and ply-cap share over a run (read only).

  sp_trend.py az/data/long_lower_only [--block 10] [--ply-cap 1000]

For every block of --block iterations (125 games each in the long runs), and
for every 5,000 games: games, mean / median / 90th-percentile length, the
share of games that reached the ply cap (reason "plycap"), the other draws
(fourth occurrence), and Sente / Gote wins. Reads only the head of each
record (the result fields come before the training samples).
"""

import argparse
import glob
import os
import re
import statistics

FIELDS = re.compile(rb'"result": ?(-?\d+).*?"reason": ?"(\w+)".*?"plies": ?(\d+)', re.S)


def read(path):
    with open(path, "rb") as f:
        head = f.read(1 << 16)
    m = FIELDS.search(head)
    if not m:
        raise ValueError(f"no result fields in the first 64 KB of {path}")
    return int(m.group(1)), m.group(2).decode(), int(m.group(3))


def summary(label, recs, cap):
    n = len(recs)
    p = sorted(r[2] for r in recs)
    pct = lambda k: f"{100 * k / n:.1f}%"
    capped = sum(r[1] == "plycap" for r in recs)
    rep = sum(r[0] == 0 and r[1] != "plycap" for r in recs)
    return (f"| {label} | {n} | {statistics.mean(p):.1f} | {statistics.median(p):g} | {p[int(0.9 * (n - 1))]} "
            f"| {capped} ({pct(capped)}) | {rep} ({pct(rep)}) | {pct(sum(r[0] == 1 for r in recs))} "
            f"| {pct(sum(r[0] == -1 for r in recs))} | {sum(x >= cap for x in p)} |")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("run")
    ap.add_argument("--block", type=int, default=10, help="iterations per row of the first table")
    ap.add_argument("--games-per-iter", type=int, default=125)
    ap.add_argument("--ply-cap", type=int, default=1000)
    a = ap.parse_args()
    iters = sorted(glob.glob(os.path.join(a.run, "games", "iter_[0-9]*")))
    per = {}
    for d in iters:
        it = int(d.rsplit("_", 1)[1])
        per[it] = [read(f) for f in glob.glob(os.path.join(d, "**", "game_*.json"), recursive=True)]
    head = ("| {} | Games | Mean | Median | 90th pct | Ply cap | Other draws | Sente wins | Gote wins "
            "| plies >= cap |")
    sep = "|---|" + "---:|" * 9
    g = a.games_per_iter
    for title, size in ((f"Games (blocks of {a.block} iterations)", a.block), ("Games (5,000-game rows)", 5000 // g)):
        print(head.format(title))
        print(sep)
        last = max(per)
        for lo in range(0, last + 1, size):
            hi = min(lo + size, last + 1)
            recs = [r for i in range(lo, hi) for r in per.get(i, [])]
            print(summary(f"{lo * g + 1:,}-{hi * g:,}", recs, a.ply_cap))
        print()


if __name__ == "__main__":
    main()
