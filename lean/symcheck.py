#!/usr/bin/env python3
"""Theorem (g), tested: for every sample position, the Lean model's legal
moves and results commute with 180-degree rotation plus colour swap and with
left-right mirroring (tenjiku-lean `symcheck`). Cores 30-31, nice 19.
Usage: symcheck.py  (writes results/symcheck.txt)"""
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
out = []
total_fail = 0
for jc in ("any", "lower_only"):
    for fr in ("on", "off"):
        files = [HERE / f"results/pos_{jc}_{fr}.txt", HERE / f"results/dense_{jc}_{fr}.txt"]
        lines = [l.split(" ", 1)[1].rstrip("\n") for f in files for l in open(f)]
        cmds = [f"options {jc} {fr}"] + [c for s in lines for c in (f"position sfen {s}", "symcheck")] + ["quit"]
        r = subprocess.run(["taskset", "-c", "30,31", "nice", "-n", "19", str(HERE / ".lake/build/bin/tenjiku-lean")],
                           input="\n".join(cmds) + "\n", capture_output=True, text=True)
        res = [l for l in r.stdout.splitlines() if l.startswith("symcheck")]
        fails = [(s, l) for s, l in zip(lines, res) if l != "symcheck ok"]
        total_fail += len(fails)
        out.append(f"{jc} {fr}: {len(res)} positions, {len(fails)} failures")
        out += [f"  FAIL {l} | {s}" for s, l in fails[:10]]
out.append(f"total failures: {total_fail}")
(HERE / "results/symcheck.txt").write_text("\n".join(out) + "\n")
print("\n".join(out))
