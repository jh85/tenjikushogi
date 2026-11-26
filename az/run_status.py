#!/usr/bin/env python3
"""Self-play summary of a run directory: per iteration and in total, the
number of games, Sente's win rate, the draw rate, the mean game length, the
share of games that end within 20 plies, and the endings.

Usage: run_status.py RUN_DIR [--short 20] [--json]
"""

import argparse
import json
import math
from collections import Counter
from pathlib import Path


def summarize(records, short):
    n = len(records)
    if n == 0:
        return {"games": 0}
    sente = sum(r["result"] == 1 for r in records)
    gote = sum(r["result"] == -1 for r in records)
    draws = n - sente - gote
    plies = [r["plies"] for r in records]

    def rate(k):
        p = k / n
        return {"count": k, "rate": p, "stderr": math.sqrt(p * (1 - p) / n)}

    return {
        "games": n,
        "sente_wins": rate(sente),
        "gote_wins": rate(gote),
        "draws": rate(draws),
        "mean_plies": sum(plies) / n,
        "median_plies": sorted(plies)[n // 2],
        f"within_{short}_plies": rate(sum(p <= short for p in plies)),
        "endings": dict(Counter(("draw " if r["result"] == 0 else "win ") + r["reason"] for r in records)),
        "rules": records[0].get("rules"),
    }


def load(run_dir):
    iters = {}
    for d in sorted((Path(run_dir) / "games").glob("iter_*")):
        recs = []
        for f in sorted(d.rglob("game_*.json")):
            r = json.loads(f.read_text())
            recs.append({k: r[k] for k in ("result", "reason", "plies", "rules")})
        iters[d.name] = recs
    return iters


def fmt(s, short):
    if not s["games"]:
        return "no games"
    w = s[f"within_{short}_plies"]
    return (f"{s['games']:5d} games  Sente {100 * s['sente_wins']['rate']:5.1f}%  "
            f"draws {100 * s['draws']['rate']:5.1f}%  mean {s['mean_plies']:6.1f} plies  "
            f"<= {short}: {100 * w['rate']:5.1f}%  {s['endings']}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("run_dir")
    ap.add_argument("--short", type=int, default=20)
    ap.add_argument("--json", action="store_true")
    a = ap.parse_args()
    iters = load(a.run_dir)
    out = {k: summarize(v, a.short) for k, v in iters.items()}
    out["total"] = summarize([r for v in iters.values() for r in v], a.short)
    if a.json:
        print(json.dumps(out, indent=1))
        return
    for k, s in out.items():
        print(f"{k:>12}  {fmt(s, a.short)}")


if __name__ == "__main__":
    main()
