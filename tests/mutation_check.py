#!/usr/bin/env python3
"""Break one rule at a time in a copy of the engine and check that the
tests notice. Each mutant is built in a temporary directory together with
the unmodified tests; it is caught if tests/unit_tests or a short
tests/selfcheck, tests/gamecheck or tests/mate_test run fails.

Note what each test can see: the slow generator (tests/slow_movegen.cpp)
shares the piece table (src/types.cpp) and Position::apply with the engine,
so mutants there must be caught by the unit tests and the invariants of
tests/selfcheck, not by the generator comparison.

Usage: python3 tests/mutation_check.py [-j N] [names...]
"""

import argparse
import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# name, file, old text, new text
MUTANTS = [
    ("jump: equal rank does not block", "src/movegen.cpp",
     "if (r >= rank) return;", "if (r > rank) return;"),
    ("jump: lower_only allows equal rank", "src/movegen.cpp",
     "(jumped == 0 || !lowerOnly || r < rank)", "(jumped == 0 || !lowerOnly || r <= rank)"),
    ("jump: may jump without capture", "src/movegen.cpp",
     "        if (jumped == 0) add(t);\n        continue;", "        add(t);\n        continue;"),
    ("slide2 unlimited", "src/movegen.cpp",
     "(limit == 0 || k <= limit)", "(limit >= 0)"),
    ("lion: no pass", "src/movegen.cpp",
     "      if (empty(t1)) canPass = true;\n      if (!continues(t1)) continue;\n      for (int j = 0; j < nb.n[t1]; ++j) {",
     "      if (!continues(t1)) continue;\n      for (int j = 0; j < nb.n[t1]; ++j) {"),
    ("lion: no igui", "src/movegen.cpp",
     "        const int t2 = nb.sq[t1][j];\n        if (t2 == s_ || !own(t2)) add(t2, t1);",
     "        const int t2 = nb.sq[t1][j];\n        if (!own(t2)) add(t2, t1);"),
    ("lion-type: continue after the last royal", "src/movegen.cpp",
     "return enemy(t1) && !(lastRoyal_ && info(pos_.board[t1]).royal);", "return enemy(t1);"),
    ("lion line: no igui", "src/movegen.cpp",
     "      add(s_, t1);\n    }\n    if (empty(t1)) pass();", "    }\n    if (empty(t1)) pass();"),
    ("lion line: pass when t1 occupied", "src/movegen.cpp",
     "    if (empty(t1)) pass();", "    if (!own(t1)) pass();"),
    ("eagle: orthogonal second step", "src/movegen.cpp",
     "      for (int j = 4; j < 8; ++j) {", "      for (int j = 0; j < 8; ++j) {"),
    ("area: intermediate squares need not be empty", "src/movegen.cpp",
     "if (b != s_ && empty(b)) second.set(b);", "if (b != s_) second.set(b);"),
    ("area: pass without an empty neighbour", "src/movegen.cpp",
     "    if (canPass) pass();\n  }\n\n  // 7.4.", "    pass();\n  }\n\n  // 7.4."),
    ("tetrarch: distance 3 needs no empty square", "src/movegen.cpp",
     "if (dist(u, s_) == 2 && empty(u)) {", "if (dist(u, s_) == 2) {"),
    ("tetrarch: slide from the first square", "src/movegen.cpp",
     "for (Dir d : skipDirs) slide(d, 0, 2);", "for (Dir d : skipDirs) slide(d, 0, 1);"),
    ("tetrarch: no igui", "src/movegen.cpp",
     "      if (enemy(v)) add(s_, v);  // igui", ""),
    ("promotion: allowed when the mover is burned", "src/movegen.cpp",
     "    if (burned) continue;", ""),
    ("promotion: burn by a demon captured on the first square", "src/movegen.cpp",
     " && t != m.mid;", ";"),
    ("promotion: allowed on the last royal", "src/movegen.cpp",
     "    if (royalsTaken == theirRoyals) continue;", ""),
    ("promotion: any move touching the zone", "src/movegen.cpp",
     "inZone(s, us) ? captures : inZone(m.to, us)", "inZone(s, us) || inZone(m.to, us)"),
    ("frozen pieces may move", "src/movegen.cpp",
     "if (!p || colorOf(p) != us || frozen[s]) return;", "if (!p || colorOf(p) != us) return;"),
    ("freezing: seniority ignored", "src/position.cpp",
     "      if (active[t] && colorOf(pos.board[t]) != c) ok = false;", ""),
    ("passive burn by a frozen demon", "src/position.cpp",
     "info(p).fire && !frozenAtStart[t]) {", "info(p).fire) {"),
    ("active burn by a frozen demon", "src/position.cpp",
     "if (!p || !info(p).fire || frozen[s]) continue;", "if (!p || !info(p).fire) continue;"),
    ("passive burn uses freezing after the move", "src/position.cpp",
     "!frozenAtStart[t]) {", "!frozenSquares(*this)[t]) {"),
    ("igui loses seniority", "src/position.cpp",
     "if (e == m.to && m.to != m.from) continue;", "if (e == m.to) continue;"),
    ("promotion ignored", "src/position.cpp",
     "  if (m.promote) board[m.to] =", "  if (false) board[m.to] ="),
    ("burning after capturing the last royal", "src/position.cpp",
     "  if (royals(them) == 0) {", "  if (false) {"),
    ("fire demon burns its own side", "src/position.cpp",
     "if (board[t] && colorOf(board[t]) != colorOf(p)) {", "if (board[t]) {"),
    ("fire demon slides vertically (older sources)", "src/types.cpp",
     "base[FireDemon] = slides(rays({L, R, FL, FR, BL, BR}));",
     "base[FireDemon] = slides(rays({F, B, FL, FR, BL, BR}));"),
    ("soaring eagle lion line forward", "src/types.cpp",
     "base[SoaringEagle].lionLines = {FL, FR};", "base[SoaringEagle].lionLines = {F};"),
    ("crown prince not royal", "src/types.cpp",
     "i.royal = movesAs == King;", "i.royal = false;"),
    ("great general rank 2", "src/types.cpp",
     ": movesAs == GreatGeneral ? 3", ": movesAs == GreatGeneral ? 2"),
    ("SFEN: order may be omitted", "src/notation.cpp",
     "  } else if (tetrarchs > 0 && options().tetrarchFreeze) {", "  } else if (false) {"),
    ("SFEN: dead pawn rejected", "src/notation.cpp",
     "    pos.board[makeSq(x, y)] = makePiece(",
     "    if (k == Pawn && y == (upper ? 0 : 15)) return fail(error, \"dead\");\n    pos.board[makeSq(x, y)] = makePiece("),
    ("SFEN: leading zero accepted (v1.6)", "src/notation.cpp",
     "      if (c == '0' && i + 1 < b.size()", "      if (false && i + 1 < b.size()"),
    ("SFEN: move number 01 accepted (v1.7)", "src/notation.cpp",
     "    if (n[0] == '0') return fail", "    if (false) return fail"),
    ("no royal: set-up position has moves (v1.6)", "src/movegen.cpp",
     "  if (theirRoyals == 0 || pos.royals(us) == 0) return out;", "  if (false) return out;"),
    ("repetition: threefold", "src/game.cpp",
     "if (occ.size() >= 4) {", "if (occ.size() >= 3) {"),
    ("repetition: never perpetual check", "src/game.cpp",
     "      bool all = true;\n      for (size_t i = first;", "      bool all = false;\n      for (size_t i = first;"),
    ("perpetual check: whole game instead of from the first occurrence", "src/game.cpp",
     "for (size_t i = first; i <= last && all; ++i)", "for (size_t i = 0; i <= last && all; ++i)"),
    ("perpetual check by both: the other side wins", "src/game.cpp",
     "return {winner(p.sideToMove), EndReason::PerpetualCheck};", "return {winner(~p.sideToMove), EndReason::PerpetualCheck};"),
    ("no royals after burning: not a draw", "src/game.cpp",
     "    if (sente == 0 && gote == 0) return {Outcome::Draw, EndReason::NoRoyals};\n", ""),
    ("burn reported as capture", "src/game.cpp",
     "taken < before.royals(loser)", "taken < 0"),
    ("no legal move: the side to move wins", "src/game.cpp",
     "return {winner(~p.sideToMove), EndReason::NoLegalMoves};", "return {winner(p.sideToMove), EndReason::NoLegalMoves};"),
    ("check: exactly one royal (v1.2)", "src/movegen.cpp",
     "if (pos.royals(c) == 0 || pos.royals(~c) == 0) return false;", "if (pos.royals(c) != 1) return false;"),
    ("check: a mutual burn gives check", "src/movegen.cpp",
     "if (r.royals(c) == 0 && r.royals(~c) > 0) return true;", "if (r.royals(c) == 0) return true;"),
    ("random player: one stream for both sides", "src/game.cpp",
     "RandomPlayer players[2] = {RandomPlayer(derive.next()), RandomPlayer(derive.next())};",
     "RandomPlayer players[2] = {RandomPlayer(seed), RandomPlayer(seed)};"),
    ("check: burns ignored", "src/mate.cpp",
     "    if (!candidate && fireAfter(pos, m))", "    if (false)"),
    ("check: fire demon already next to the royal ignored", "src/mate.cpp",
     "    bool candidate = demonNext || hits(m);", "    bool candidate = hits(m);"),
    ("check: reach of lion-types radius 1", "src/mate.cpp",
     "            if (r <= 2) set(dx, dy);", "            if (r <= 1) set(dx, dy);"),
    ("check: tetrarch skip lines not reached", "src/mate.cpp",
     "      if (mv.tetrarch)\n        for (Dir d", "      if (false)\n        for (Dir d"),
    ("check: promotion to fire demon ignored", "src/mate.cpp",
     "const bool fire = ki.fire || (ki.promotesTo >= 0 && info(static_cast<Kind>(ki.promotesTo)).fire);",
     "const bool fire = ki.fire;"),
    ("fast check: exactly one royal (v1.2)", "src/mate.cpp",
     "bool fastInCheck(const Position& pos, Color c) {\n",
     "bool fastInCheck(const Position& pos, Color c) {\n  if (pos.royals(c) != 1) return false;\n"),
    ("fast check: a mutual burn wins", "src/mate.cpp",
     "    if (c.royals(d) == 0 && c.royals(a) > 0) return true;", "    if (c.royals(d) == 0) return true;"),
    ("mated: a drawing move is not an escape", "src/mate.cpp",
     "    if (c.royals(them) == 0) return false;  // ends the game as a win or a draw\n", ""),
    ("mated without check", "src/mate.cpp",
     "  if (!fastInCheck(pos, us)) return false;\n  for", "  for"),
    ("mate: losing the royal counts as an escape", "src/mate.cpp",
     "    if (c.royals(d) == 0) continue;  // D loses at once\n", ""),
    ("mate: a drawing escape ignored (v1.2)", "src/mate.cpp",
     "    if (c.royals(a) == 0) {  // D wins or draws at once: refuted",
     "    if (c.royals(d) == 0) continue;\n    if (c.royals(a) == 0) {"),
    ("mate: non-checking attacker moves", "src/mate.cpp",
     "    if (fastInCheck(c, d)) out.push_back", "    out.push_back"),
    ("mate: ply limit one short", "src/mate.cpp",
     "const bool atLimit = ply + 1 >= maxPly_;", "const bool atLimit = ply + 2 >= maxPly_;"),
]


def run(mutant, cxx):
    name, path, old, new = mutant
    with tempfile.TemporaryDirectory() as tmp:
        for d in ("src", "tests"):
            shutil.copytree(os.path.join(ROOT, d), os.path.join(tmp, d),
                            ignore=shutil.ignore_patterns("unit_tests", "selfcheck", "gamecheck", "mate_test", "*.py"))
        target = os.path.join(tmp, path)
        text = open(target).read()
        if text.count(old) != 1:
            return name, "BAD MUTANT (pattern found %d times)" % text.count(old)
        open(target, "w").write(text.replace(old, new))
        src = [os.path.join(tmp, "src", f) for f in
               ("types.cpp", "position.cpp", "notation.cpp", "movegen.cpp", "game.cpp", "mate.cpp")]
        lib = src + [os.path.join(tmp, "tests", "slow_movegen.cpp")]
        caught = []
        for prog, args in (("unit_tests", []),
                           ("selfcheck", ["--games", "3", "--scatter", "300", "--max-plies", "400"]),
                           ("gamecheck", ["--games", "4", "--max-plies", "300"]),
                           ("mate_test", ["--games", "2", "--positions", "60", "--deep", "6"])):
            exe = os.path.join(tmp, prog)
            build = subprocess.run([cxx, "-std=c++17", "-O2", "-I", os.path.join(tmp, "src"), "-o", exe]
                                   + lib + [os.path.join(tmp, "tests", prog + ".cpp")],
                                   capture_output=True, text=True)
            if build.returncode != 0:
                return name, "BUILD FAILED\n" + build.stderr[-2000:]
            r = subprocess.run([exe] + args, capture_output=True, text=True)
            if r.returncode != 0:
                caught.append(prog)
        return name, ("caught by " + ", ".join(caught)) if caught else "NOT CAUGHT"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-j", type=int, default=os.cpu_count() or 4)
    ap.add_argument("names", nargs="*")
    a = ap.parse_args()
    cxx = os.environ.get("CXX", "g++")
    mutants = [m for m in MUTANTS if not a.names or any(n in m[0] for n in a.names)]
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(a.j) as ex:
        for name, result in ex.map(lambda m: run(m, cxx), mutants):
            ok = result.startswith("caught")
            bad += not ok
            print("%-55s %s" % (name, result), flush=True)
    print("%d/%d mutants caught" % (len(mutants) - bad, len(mutants)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
