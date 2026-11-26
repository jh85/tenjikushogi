#!/usr/bin/env python3
"""Stage 5 cross-check: the Lean model (tenjiku-lean) against ./tenjiku on
sample positions under one option combination.

For each position both programs list every legal move with the position
after it (board, side to move, seniority order; the move number is
ignored), and give the status. Every difference is printed.

Usage: crosscheck.py any|lower_only on|off POSITIONS_FILE [--limit N]
POSITIONS_FILE: "<kind> <sfen>" lines (tools/dump_positions).
Both programs run on cores 30-31 at nice 19.
"""
import subprocess
import sys
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
PIN = ["taskset", "-c", "30,31", "nice", "-n", "19"]


class Engine:
    def __init__(self, cmd, says_ok):
        self.p = subprocess.Popen(PIN + cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
        self.says_ok = says_ok

    def send(self, line):
        self.p.stdin.write(line + "\n")
        self.p.stdin.flush()

    def line(self):
        return self.p.stdout.readline().rstrip("\n")

    def position(self, sfen):
        self.send("position sfen " + sfen)
        if self.says_ok:
            r = self.line()
            if r != "ok":
                return r
        return None

    def transitions(self):
        self.send("transitions")
        out = {}
        while (l := self.line()) != "end":
            mv, rest = l.split(" ", 1)
            out[mv] = " ".join(rest.split()[:3])
        return out

    def status(self):
        self.send("status")
        return self.line().split(" ", 1)[1]


def outcome(st):
    w = st.split()
    return " ".join(w[:2]) if w[0] == "win" else w[0]


def main():
    jc, fr, path = sys.argv[1], sys.argv[2], sys.argv[3]
    limit = int(sys.argv[sys.argv.index("--limit") + 1]) if "--limit" in sys.argv else 10 ** 9
    ref = Engine([str(HERE.parent / "tenjiku"), "--jump-capture", jc, "--tetrarch-freeze", fr, "batch"], False)
    lean = Engine([str(HERE / ".lake/build/bin/tenjiku-lean")], True)
    lean.send(f"options {jc} {fr}")
    assert lean.line() == "ok"
    stats, diffs = Counter(), 0
    for n, l in enumerate(open(path)):
        if n >= limit:
            break
        kind, sfen = l.rstrip("\n").split(" ", 1)
        stats[kind] += 1
        err = lean.position(sfen)
        ref.position(sfen)
        if err:
            print(f"DIFF {kind} parse: lean {err} | {sfen}")
            diffs += 1
            continue
        a, b = ref.transitions(), lean.transitions()
        sa, sb = ref.status(), lean.status()
        stats["moves"] += len(a)
        if outcome(sa) != outcome(sb):
            print(f"DIFF {kind} status: ref {sa} | lean {sb} | {sfen}")
            diffs += 1
        if a != b:
            diffs += 1
            only_ref = sorted(set(a) - set(b))
            only_lean = sorted(set(b) - set(a))
            after = [m for m in set(a) & set(b) if a[m] != b[m]]
            print(f"DIFF {kind} moves: ref-only {only_ref[:12]} lean-only {only_lean[:12]} "
                  f"different-after {sorted(after)[:6]} | {sfen}")
            for m in sorted(after)[:2]:
                print(f"     {m}: ref {a[m]}\n     {' ' * len(m)}  lean {b[m]}")
    print(f"{jc} {fr}: {dict(stats)}; {diffs} positions differ")


if __name__ == "__main__":
    main()
