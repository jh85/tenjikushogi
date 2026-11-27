#!/usr/bin/env python3
"""Evaluation games of one checkpoint against itself, outside the loop.

The settings are those of run_loop.py's evaluation (no noise, full searches
only, moves sampled from the visit counts throughout by default; with
--temp-plies T >= 0 for the first T plies and the most visited move after
that, the loop's style before 2026-11-27; no records of samples), plus any
extra tenjiku-az selfplay options, e.g. the mate filter:

  eval_games.py --checkpoint az/data/long_any/ckpt/iter_0159.pt \\
      --out az/data/filter_any --extra "--mate-filter-nodes 10000"

The checkpoint's rule options are used. Prints the progress-table figures
and, with the mate filter, how often it changed the chosen move.
"""

import argparse
import json
import subprocess
import sys
import threading
from pathlib import Path

import torch

import model as M
from run_loop import ROOT, fmt_stats, free_port, run_games, stats


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--checkpoint", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--az", default=str(ROOT / "tenjiku-az"))
    ap.add_argument("--games", type=int, default=200)
    ap.add_argument("--sims", type=int, default=128)
    ap.add_argument("--batch", type=int, default=16)
    ap.add_argument("--temp-plies", type=int, default=-1)
    ap.add_argument("--ply-cap", type=int, default=1000)
    ap.add_argument("--workers", type=int, default=32)
    ap.add_argument("--server-threads", type=int, default=24)
    ap.add_argument("--seed", type=int, default=7_000_000_007)
    ap.add_argument("--extra", default="", help="more selfplay options")
    a = ap.parse_args()

    rules = M.rules_of(torch.load(a.checkpoint, map_location="cpu", weights_only=True))
    rule_args = ["--jump-capture", rules["jump_capture"], "--tetrarch-freeze", rules["tetrarch_freeze"]]
    port = free_port()
    server = subprocess.Popen([sys.executable, str(ROOT / "az/eval_server.py"), "--port", str(port),
                               "--checkpoint", a.checkpoint, "--threads", str(a.server_threads), *rule_args],
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    ready = threading.Event()

    def drain():
        for line in server.stdout:
            if "serving" in line:
                ready.set()

    threading.Thread(target=drain, daemon=True).start()
    try:
        if not ready.wait(120):
            raise RuntimeError("eval server did not start")
        out = Path(a.out)
        options = (f"--sims {a.sims} --batch {a.batch} --full-prob 1 --temp-plies {a.temp_plies} "
                   f"--root-policy-temp 1 --noise 0 --record 0 --ply-cap {a.ply_cap} {a.extra}")
        jobs = [(g, a.seed + g) for g in range(a.games)]
        run_games([a.az, *rule_args], port, a.workers, jobs, out, options)
        recs = [json.loads(f.read_text()) for f in sorted(out.rglob("game_*.json"))]
        s = stats([dict(plies=r["plies"], result=r["result"]) for r in recs])
        print(f"{rules}: {fmt_stats(s)}")
        checks = sum(r["stats"].get("filter_checks", 0) for r in recs)
        if checks:
            changed = sum(r["stats"]["filter_changed"] for r in recs)
            unsafe = sum(r["stats"]["filter_all_unsafe"] for r in recs)
            games_changed = sum(r["stats"]["filter_changed"] > 0 for r in recs)
            print(f"mate filter: {checks} moves checked, first choice forbidden on {changed} "
                  f"({100 * changed / checks:.2f}%), in {games_changed} of {len(recs)} games; "
                  f"every candidate allowed a mate on {unsafe}")
        print(json.dumps(dict(rules=rules, stats=s, checks=checks,
                              changed=sum(r["stats"].get("filter_changed", 0) for r in recs),
                              all_unsafe=sum(r["stats"].get("filter_all_unsafe", 0) for r in recs),
                              reasons={k: sum(r["reason"] == k for r in recs) for k in {r["reason"] for r in recs}})))
    finally:
        server.terminate()


if __name__ == "__main__":
    main()
