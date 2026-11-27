#!/usr/bin/env python3
"""How the evaluation games of a run end, and how many of them are distinct.

Reads the records of RUN/eval/games_NNNNNN (read only) and prints, per
evaluation point:
  * n, the share of games within 20 plies, Sente / Gote / draw;
  * draws by reason: fourth occurrence (repetition), perpetual check (a win,
    listed for completeness), ply cap;
  * distinct games (identical move lists counted once), distinct openings
    (the first --temp-plies plies, where moves are sampled), and the largest
    number of copies of one game;
  * determinism after the opening: how many openings shared by 2+ games
    have more than one continuation;
  * for repetition draws, replayed in ./tenjiku batch (which also checks the
    recorded result): the ply at which the final position first occurred, how
    many of those are within the sampled opening, and the ply at which some
    position first occurred a second time (medians).

Usage: eval_draws.py az/data/long_any [--points 35000,75000] [--temp-plies 8]
"""

import argparse
import collections
import glob
import json
import os
import statistics
import subprocess


ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def replay(rec):
    """Replay a record in ./tenjiku batch. Returns the positions (board, side,
    order: the SFEN without the move number) from the start through every
    ply, and the final status line."""
    r = rec["rules"]
    cmds = [f"position sfen {rec['initial']}", "sfen"]
    for m in rec["moves"]:
        cmds += [f"move {m}", "sfen"]
    cmds += ["status", "quit"]
    out = subprocess.run([os.path.join(ROOT, "tenjiku"), "batch", "--jump-capture", r["jump_capture"],
                          "--tetrarch-freeze", r["tetrarch_freeze"]],
                         input="\n".join(cmds) + "\n", capture_output=True, text=True).stdout.splitlines()
    pos = [" ".join(l.split()[1:4]) for l in out if l.startswith("sfen ")]
    status = [l for l in out if l.startswith("status")]
    return pos, (status[-1] if status else "")


def loop_of(rec):
    """For a repetition draw: (ply of the first occurrence of the final
    position, ply of the first time any position occurred a second time),
    and whether the replay ends in the recorded result."""
    pos, status = replay(rec)
    final = pos[-1]
    first = pos.index(final)
    seen, second = set(), None
    for i, q in enumerate(pos):
        if q in seen:
            second = i
            break
        seen.add(q)
    return first, second, status == "status draw repetition" and len(pos) == len(rec["moves"]) + 1


def point(run, games, temp_plies, replay_draws):
    files = sorted(glob.glob(os.path.join(run, "eval", f"games_{games:06d}", "**", "game_*.json"), recursive=True))
    recs = [json.load(open(f)) for f in files]
    n = len(recs)
    res = collections.Counter(r["result"] for r in recs)
    reasons = collections.Counter(r["reason"] for r in recs if r["result"] == 0)
    perpetual = sum(1 for r in recs if r["reason"].startswith("perpetual"))
    short = sum(1 for r in recs if r["plies"] <= 20)
    seqs = collections.Counter(tuple(r["moves"]) for r in recs)
    openings = collections.defaultdict(set)
    for s in seqs:
        openings[s[:temp_plies]].add(s[temp_plies:])
    opening_counts = collections.Counter(tuple(r["moves"][:temp_plies]) for r in recs)
    shared = [o for o, c in opening_counts.items() if c > 1]
    branching = sum(1 for o in shared if len(openings[o]) > 1)
    loops = [loop_of(r) for r in recs if r["result"] == 0 and r["reason"] == "repetition"] if replay_draws else []
    # all games: did some position occur a second time, and how did those games end
    twice = twice_drawn = 0
    if replay_draws:
        for r in recs:
            if r["result"] == 0 and r["reason"] == "repetition":
                twice += 1; twice_drawn += 1
                continue
            pos, _ = replay(r)
            if len(set(pos)) < len(pos):
                twice += 1
                twice_drawn += r["result"] == 0
    first_occ = [x[0] for x in loops]
    seconds = [x[1] for x in loops]
    mismatches = sum(1 for x in loops if not x[2])
    draws = res[0]
    by_seq_result = {}
    for r in recs:
        by_seq_result[tuple(r["moves"])] = r["result"]
    distinct_draws = sum(1 for s, v in by_seq_result.items() if v == 0)
    distinct_dec = sum(1 for s, v in by_seq_result.items() if v != 0)
    return {
        "games": games, "n": n, "short": short, "sente": res[1], "gote": res[-1], "draws": draws,
        "rep": reasons.get("repetition", 0), "cap": sum(v for k, v in reasons.items() if k != "repetition"),
        "other_draw_reasons": {k: v for k, v in reasons.items() if k != "repetition"},
        "perpetual": perpetual, "distinct": len(seqs), "openings": len(opening_counts),
        "max_copies": max(seqs.values()) if seqs else 0, "shared_openings": len(shared),
        "branching": branching, "distinct_draws": distinct_draws, "distinct_decisive": distinct_dec,
        "first_occ_median": statistics.median(first_occ) if loops else None,
        "first_occ_le_temp": sum(1 for x in first_occ if x <= temp_plies),
        "second_median": statistics.median(seconds) if loops else None,
        "replayed": len(loops), "mismatches": mismatches, "twice": twice, "twice_drawn": twice_drawn,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("run")
    ap.add_argument("--points", default="")
    ap.add_argument("--temp-plies", type=int, default=8)
    ap.add_argument("--no-replay", action="store_true", help="skip replaying the draws in ./tenjiku")
    a = ap.parse_args()
    pts = ([int(x) for x in a.points.split(",")] if a.points else
           sorted(int(d.split("_")[-1]) for d in glob.glob(os.path.join(a.run, "eval", "games_*"))))
    print("| Games | n | <=20 | Sente | Gote | Draws | 4th occ. | perpetual | ply cap | distinct games "
          "| distinct draws | openings | max copies | shared openings w/ 2+ continuations "
          "| repeated position first seen (median ply) | of which at ply <= temp plies "
          "| first repeat of any position (median ply) | replay mismatches "
          "| games with a position seen twice | of which drawn |")
    print("|" + "---:|" * 20)
    for g in pts:
        r = point(a.run, g, a.temp_plies, not a.no_replay)
        pct = lambda k: f"{100 * k / r['n']:.1f}%"
        print(f"| {g:,} | {r['n']} | {pct(r['short'])} | {r['sente']} | {r['gote']} | {r['draws']} ({pct(r['draws'])}) "
              f"| {r['rep']} | {r['perpetual']} | {r['cap']} | {r['distinct']} | {r['distinct_draws']} "
              f"| {r['openings']} | {r['max_copies']} | {r['branching']} of {r['shared_openings']} "
              f"| {r['first_occ_median']} | {r['first_occ_le_temp']} of {r['replayed']} "
              f"| {r['second_median']} | {r['mismatches']} | {r['twice']} | {r['twice_drawn']} |")
        if r["other_draw_reasons"]:
            print("  other draw reasons:", r["other_draw_reasons"])


if __name__ == "__main__":
    main()
