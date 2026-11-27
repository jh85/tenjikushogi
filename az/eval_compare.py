#!/usr/bin/env python3
"""Comparison tables for evaluation games (read only; replays in ./tenjiku).

  eval_compare.py LABEL=DIR [LABEL=DIR ...] [--short LABEL,LABEL,...]

DIR is any directory holding game_*.json records (searched recursively),
e.g. az/data/long_any/eval/games_050000 or az/data/eval_sampled/any_100000.

Table 1, per DIR: games, mean and median length, share within 20 plies,
Sente wins, Gote wins, draws, and how the games ended (decisive: royal
captured, royal burned, no legal move, perpetual check; draws: fourth
occurrence, ply cap, no royals).

With --short, for the labelled DIRs, the decisive games of at most 20
plies: who lost, and the ply of the loser's critical move, the last move
before the winner first has a mate within 3 plies (./tenjiku batch
`mate 3 NODES`, as in az/README.md); and the first moves that most often
lead to such games. A game in which the winner never has such a mate
before the end (the loser's own move ends it, e.g. its royal burned) is
counted with its last move as the critical move and listed as "self".
"""

import argparse
import collections
import glob
import json
import os
import statistics
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REF = os.path.join(ROOT, "tenjiku")
DECISIVE = [("royal", "royal captured"), ("burn", "royal burned"), ("nomoves", "no legal move"),
            ("perpetual", "perpetual check")]
DRAWN = [("repetition", "4th occurrence"), ("plycap", "ply cap"), ("noroyals", "no royals")]


def load(d):
    files = sorted(glob.glob(os.path.join(d, "**", "game_*.json"), recursive=True))
    return [json.load(open(f)) for f in files]


def pct(k, n):
    return f"{100 * k / n:.1f}%" if n else "-"


def row(label, recs):
    n = len(recs)
    plies = [r["plies"] for r in recs]
    res = collections.Counter(r["result"] for r in recs)
    dec = collections.Counter(r["reason"] for r in recs if r["result"] != 0)
    drw = collections.Counter(r["reason"] for r in recs if r["result"] == 0)
    known = {k for k, _ in DECISIVE} | {k for k, _ in DRAWN}
    other = {k: v for k, v in (dec + drw).items() if k not in known}
    cells = [label, str(n), f"{statistics.mean(plies):.1f}", f"{statistics.median(plies):g}",
             pct(sum(p <= 20 for p in plies), n), f"{res[1]} ({pct(res[1], n)})", f"{res[-1]} ({pct(res[-1], n)})",
             f"{res[0]} ({pct(res[0], n)})"]
    cells += [str(dec[k]) for k, _ in DECISIVE] + [str(drw[k]) for k, _ in DRAWN]
    return "| " + " | ".join(cells) + " |" + (f" other: {other}" if other else "")


def batch(rules, cmds):
    out = subprocess.run([REF, "batch", "--jump-capture", rules["jump_capture"], "--tetrarch-freeze",
                          rules["tetrarch_freeze"]], input="\n".join(cmds + ["quit"]) + "\n",
                         capture_output=True, text=True).stdout
    return out.splitlines()


def critical(rec, nodes):
    """(loser, ply of the critical move, 'mate' | 'self', unknown answers)."""
    winner_sente = rec["result"] == 1
    moves = rec["moves"]
    # positions 0..len-1 (before each move); the side to move at position i is
    # Sente for even i when the record starts with Sente to move
    sente_first = rec["initial"].split()[1] == "b" if len(rec["initial"].split()) > 1 else True
    cmds = [f"position sfen {rec['initial']}"]
    asked = []
    for i, m in enumerate(moves):
        stm_sente = (i % 2 == 0) == sente_first
        if stm_sente == winner_sente and i > 0:
            cmds.append(f"mate 3 {nodes}")
            asked.append(i)
        cmds.append(f"move {m}")
    lines = [l for l in batch(rec["rules"], cmds) if l.startswith("mate ")]
    unknown = 0
    for i, l in zip(asked, lines):
        if l.startswith("mate mate"):
            return ("Gote" if winner_sente else "Sente"), i, "mate", unknown
        if l.startswith("mate unknown nodes"):  # "unknown ply": no mate within 3 plies
            unknown += 1
    return ("Gote" if winner_sente else "Sente"), len(moves), "self", unknown


def short_report(label, recs, nodes):
    short = [r for r in recs if r["result"] != 0 and r["plies"] <= 20]
    print(f"\n### {label}: {len(short)} decisive games of at most 20 plies "
          f"(of {len(recs)}; {sum(1 for r in recs if r['result'] == 0 and r['plies'] <= 20)} draws within 20)")
    if not short:
        return
    crit = [critical(r, nodes) for r in short]
    unknown = sum(c[3] for c in crit)
    by = collections.defaultdict(collections.Counter)
    for loser, ply, kind, _ in crit:
        by[loser][ply] += 1
    print("\n| Loser | Games | ply 1-2 | ply 3-8 | ply 9-20 | critical plies (ply: games) | self |")
    print("|---|---:|---:|---:|---:|---|---:|")
    for loser in ("Sente", "Gote"):
        c = by[loser]
        tot = sum(c.values())
        b = lambda lo, hi: sum(v for k, v in c.items() if lo <= k <= hi)
        selfs = sum(1 for l, _, k, _ in crit if l == loser and k == "self")
        print(f"| {loser} | {tot} | {b(1, 2)} | {b(3, 8)} | {b(9, 20)} | "
              f"{', '.join(f'{k}: {v}' for k, v in sorted(c.items()))} | {selfs} |")
    if unknown:
        print(f"\n{unknown} mate queries were undecided within {nodes} nodes (counted as no mate).")
    # first moves
    first_all = collections.Counter(r["moves"][0] for r in recs if r["moves"])
    first_short = collections.Counter(r["moves"][0] for r in short)
    lost_by = collections.defaultdict(collections.Counter)
    for r, (loser, ply, _, _) in zip(short, crit):
        lost_by[r["moves"][0]][loser] += 1
    print("\n| Sente's first move | short games | Sente lost | Gote lost | games with this first move | short share |")
    print("|---|---:|---:|---:|---:|---:|")
    for m, k in first_short.most_common(8):
        print(f"| {m} | {k} | {lost_by[m]['Sente']} | {lost_by[m]['Gote']} | {first_all[m]} | "
              f"{pct(k, first_all[m])} |")
    two = collections.Counter(" ".join(r["moves"][:2]) for r in short if len(r["moves"]) >= 2)
    print("\nMost common first two plies in these games: " +
          ", ".join(f"{m} ({k})" for m, k in two.most_common(5)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dirs", nargs="+", help="LABEL=DIR")
    ap.add_argument("--short", default="", help="comma-separated labels for the short-game analysis")
    ap.add_argument("--nodes", type=int, default=20000)
    a = ap.parse_args()
    sets = []
    for spec in a.dirs:
        label, d = spec.split("=", 1)
        sets.append((label, load(d)))
    print("| Set | n | Mean | Median | <=20 | Sente wins | Gote wins | Draws | "
          + " | ".join(t for _, t in DECISIVE) + " | " + " | ".join(t for _, t in DRAWN) + " |")
    print("|---|" + "---:|" * (7 + len(DECISIVE) + len(DRAWN)))
    for label, recs in sets:
        print(row(label, recs))
    wanted = [x for x in a.short.split(",") if x]
    for label, recs in sets:
        if label in wanted:
            short_report(label, recs, a.nodes)


if __name__ == "__main__":
    main()
