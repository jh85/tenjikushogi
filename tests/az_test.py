#!/usr/bin/env python3
"""Stage 4 pipeline checks (run with the project venv: make aztest).

  1. Self-play records (uniform net, all four option combinations) replay in
     ./tenjiku batch to the recorded result and final SFEN; every sample's
     policy indices are exactly the engine's canonical legal indices at that
     ply, the policy sums to 1, and the packed planes equal `encode`.
  2. model.MIRROR_INDEX agrees with the engine on mirrored USI text.
  3. The network's gathered logits equal a dense computation.
  4. Rule options: a checkpoint records them; the eval server refuses a
     worker with other options and serves one with the same; the buffer and
     the trainer refuse records played under other options; a few training
     steps lower the loss on a fixed batch.
"""

import base64
import json
import re
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import numpy as np
import torch

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "az"))
import buffer as B  # noqa: E402
import model as M  # noqa: E402

AZ = str(ROOT / "tenjiku-az")
REF = str(ROOT / "tenjiku")
PY = sys.executable
failures = 0
checks = 0


def check(cond, what):
    global failures, checks
    checks += 1
    if not cond:
        failures += 1
        print("FAIL", what, flush=True)


def rule_args(jc, tf="on"):
    return ["--jump-capture", jc, "--tetrarch-freeze", tf]


def engine(args, lines):
    p = subprocess.run(args, input="\n".join(lines + ["quit"]) + "\n", capture_output=True, text=True)
    return p.returncode, p.stdout.splitlines(), p.stderr


def mirror_usi(u):
    def sq(m):
        return f"{17 - int(m.group(1))}{m.group(2)}"
    return re.sub(r"(\d+)([a-p])", sq, u)


def check_records(tmp, jc, tf="on"):
    out = tmp / f"rec_{jc}" if tf == "on" else tmp / f"rec_{jc}_{tf}"
    rc, lines, err = engine([AZ, *rule_args(jc, tf)],
                            [f"selfplay --games 4 --seed 7 --sims 24 --batch 8 --full-prob 0.5 --fast-sims 8 --out {out}"])
    check(rc == 0, f"selfplay {jc} {tf}: {err}")
    files = sorted(out.glob("game_*.json"))
    check(len(files) == 4, f"{jc} {tf}: 4 records")
    for f in files:
        rec = json.loads(f.read_text())
        check(rec["rules"] == {"jump_capture": jc, "tetrarch_freeze": tf}, f"{jc}/{tf} {f.name} rules")
        mv = rec["moves"]
        rc, ref, _ = engine([REF, *rule_args(jc, tf), "batch"], ["position startpos moves " + " ".join(mv), "status", "sfen"])
        status = next(x for x in ref if x.startswith("status"))
        sfen = next(x for x in ref if x.startswith("sfen"))[5:]
        want = {1: "win sente", -1: "win gote", 0: "draw"}[rec["result"]]
        check(status.startswith("status " + want) or (rec["reason"] == "plycap" and status == "status ongoing"),
              f"{jc}/{tf} {f.name}: {status} vs {rec['result']} {rec['reason']}")
        check(sfen == rec["final"], f"{jc}/{tf} {f.name}: final SFEN")
        check(rec["plies"] == len(mv), f"{jc}/{tf} {f.name}: plies")
        # Samples against the engine at their plies.
        cmds = []
        for s in rec["samples"]:
            cmds += ["position startpos moves " + " ".join(mv[:s["ply"]]) if s["ply"] else "position startpos",
                     "legal-index", "encode"]
        rc, lines, err = engine([AZ, *rule_args(jc, tf)], cmds)
        legal = [x.split()[1:] for x in lines if x.startswith("legal-index")]
        planes = [x.split()[1:] for x in lines if x.startswith("planes")]
        check(len(legal) == len(rec["samples"]) == len(planes), f"{jc}/{tf} {f.name}: replies")
        check([s["ply"] for s in rec["samples"]] == list(range(len(mv))), f"{jc}/{tf} {f.name}: every position recorded")
        for s, li, pl in zip(rec["samples"], legal, planes):
            idx = [i for i, _ in s["policy"]]
            if s["full"]:
                check(sorted(idx) == sorted(int(x) for x in li) and len(set(idx)) == len(idx), f"{jc}/{tf} {f.name} ply {s['ply']}: policy indices = legal set")
                check(abs(sum(p for _, p in s["policy"]) - 1) < 1e-3, f"{jc}/{tf} {f.name} ply {s['ply']}: policy sum")
            else:
                check(idx == [], f"{jc}/{tf} {f.name} ply {s['ply']}: no policy target for a fast search")
            want_planes = np.array(pl, dtype=np.float32).reshape(1, M.NUM_PLANES, 16, 16)
            got = M.unpack(np.frombuffer(base64.b64decode(s["planes"]), dtype=np.uint8)[None], [s["progress"]])
            # progress is written with limited precision
            check(np.array_equal(got[0, :M.BINARY_PLANES].numpy(), want_planes[0, :M.BINARY_PLANES]),
                  f"{jc}/{tf} {f.name} ply {s['ply']}: binary planes")
            check(abs(float(got[0, -1, 0, 0]) - want_planes[0, -1, 0, 0]) < 1e-4, f"{jc}/{tf} {f.name}: progress")
            check(s["z"] == {1: 1.0, -1: 0.0, 0: 0.5}[rec["result"]] if s["stm"] == 0 else
                  s["z"] == {1: 0.0, -1: 1.0, 0: 0.5}[rec["result"]], f"{jc}/{tf} {f.name}: z")
    return out


def check_mirror(rec_dir):
    rec = json.loads(sorted(rec_dir.glob("game_*.json"))[-1].read_text())
    mv = rec["moves"]
    cmds = []
    for k in range(0, len(mv), max(1, len(mv) // 6)):
        cmds += ["position startpos moves " + " ".join(mv[:k]) if k else "position startpos", "legal-index"]
    rc, lines, _ = engine([AZ], cmds)
    idx = sorted({int(x) for ln in lines if ln.startswith("legal-index") for x in ln.split()[1:]})
    rc, lines, _ = engine([AZ], ["index-move " + " ".join(map(str, idx))])
    usi = lines[0].split()[1:]
    rc, lines, _ = engine([AZ], ["move-index " + " ".join(mirror_usi(u) for u in usi)])
    got = [int(x) for x in lines[0].split()[1:]]
    check(len(idx) > 100, f"mirror: {len(idx)} distinct indices")
    check(got == [int(M.MIRROR_INDEX[i]) for i in idx], "MIRROR_INDEX = engine on mirrored USI")
    check(np.array_equal(M.MIRROR_INDEX[M.MIRROR_INDEX], np.arange(M.POLICY_SIZE)), "mirror is an involution")
    # Two-step moves among them, so the double block is covered.
    check(any(i >= M.DOUBLE_BASE for i in idx), "mirror covers two-step indices")


def check_gather():
    torch.manual_seed(0)
    net = M.TenjikuNet(16, 1).eval()
    x = torch.rand(2, M.NUM_PLANES, 16, 16)
    idx = torch.tensor([5, 65_536 + 300, M.DOUBLE_BASE + 777, M.DOUBLE_BASE + M.POLICY_DOUBLE + 99, 1234])
    bi = torch.tensor([0, 1, 0, 1, 1])
    with torch.no_grad():
        logits, wdl = net(x, bi, idx)
        h = net.trunk(net.stem(x))
        q, k, d = net.q(h).reshape(2, 2, 64, 256), net.k(h).reshape(2, 2, 64, 256), net.dbl(h).reshape(2, 128, 256)
        dense = torch.cat([torch.einsum("bpcf,bpct->bpft", q, k).reshape(2, -1) / 8,
                           d.reshape(2, 2, 64, 256).permute(0, 1, 3, 2).reshape(2, -1)], 1)
    check(dense.shape[1] == M.POLICY_SIZE, "dense policy size")
    check(torch.allclose(logits, dense[bi, idx], atol=1e-5), "gathered logits = dense")
    check(wdl.shape == (2, 3), "wdl shape")


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def check_filter(tmp):
    """Mate filter: no move of a filtered game lets the opponent mate within
    3 plies (the engine's solver, same node budget), unless the record says
    every candidate did."""
    out = tmp / "filter"
    rc, lines, err = engine([AZ], [f"selfplay --games 2 --seed 11 --sims 16 --batch 8 --full-prob 1 --temp-plies 6 "
                                   f"--noise 0 --record 0 --mate-filter-nodes 10000 --ply-cap 120 --out {out}"])
    check(rc == 0, "filtered selfplay: " + err[-300:])
    changed = 0
    for f in sorted(out.glob("game_*.json")):
        rec = json.loads(f.read_text())
        st, mv = rec["stats"], rec["moves"]
        changed += st["filter_changed"]
        check(st["filter_checks"] > 0 and rec["samples"] == [], f"{f.name}: filter stats, no samples")
        if st["filter_all_unsafe"]:
            continue
        cmds = []
        for k in range(1, len(mv) + 1):
            cmds += ["position startpos moves " + " ".join(mv[:k]), "status", "mate 3 10000"]
        rc, lines, _ = engine([REF, "batch"], cmds)
        st_lines = [x for x in lines if x.startswith("status")]
        mates = [x for x in lines if x.startswith("mate")]
        bad = [k for k in range(len(mv)) if st_lines[k] == "status ongoing" and mates[k].split()[1] == "mate"]
        check(not bad, f"{f.name}: moves allowing a mate in 3 at plies {bad}")
    check(changed > 0, f"the filter changed {changed} moves")


def check_rules(tmp, rec_any, rec_lower):
    ck = tmp / "lower.pt"
    r = subprocess.run([PY, str(ROOT / "az/train.py"), "--games-dirs", str(rec_lower), "--out", str(ck),
                        "--init-only", "--channels", "16", "--blocks", "1", *rule_args("lower_only")],
                       capture_output=True, text=True)
    check(r.returncode == 0, "init-only: " + r.stderr[-300:])
    state = torch.load(ck, map_location="cpu", weights_only=True)
    check(M.rules_of(state) == {"jump_capture": "lower_only", "tetrarch_freeze": "on"}, "checkpoint rules")
    check(M.net_config(state) == {"channels": 16, "blocks": 1}, "checkpoint config")
    port = free_port()
    # The checkpoint's rules win over the command line's.
    srv = subprocess.Popen([PY, str(ROOT / "az/eval_server.py"), "--checkpoint", str(ck), "--port", str(port),
                            "--threads", "2", "--jump-capture", "any"], stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True)
    try:
        for line in srv.stdout:
            if "serving" in line:
                break
        rc, out, err = engine([AZ, *rule_args("any")],
                              [f"selfplay --games 1 --sims 8 --eval pipe --port {port} --out {tmp}/refused"])
        check(rc != 0 and "other rule options" in err, "server refuses jump_capture=any worker")
        rc, out, err = engine([AZ, *rule_args("lower_only", "off")],
                              [f"selfplay --games 1 --sims 8 --eval pipe --port {port} --out {tmp}/refused"])
        check(rc != 0, "server refuses tetrarch_freeze=off worker")
        rc, out, err = engine([AZ, *rule_args("lower_only")],
                              [f"selfplay --games 1 --sims 8 --batch 4 --eval pipe --port {port} --out {tmp}/served"])
        check(rc == 0 and out and out[0].startswith("game 0:"), "server serves lower_only worker: " + err[-300:])
    finally:
        srv.terminate()
        srv.wait()
    # Buffer and trainer refuse records of other rules.
    try:
        B.Buffer([str(rec_any)], {"jump_capture": "lower_only", "tetrarch_freeze": "on"})
        check(False, "buffer refuses records of other rules")
    except B.RuleMismatch:
        check(True, "")
    r = subprocess.run([PY, str(ROOT / "az/train.py"), "--games-dirs", str(rec_any), "--out", str(tmp / "x.pt"),
                        "--init-from", str(ck), "--steps", "1"], capture_output=True, text=True)
    check(r.returncode != 0 and "RuleMismatch" in r.stderr, "trainer refuses records of other rules")
    # Training lowers the loss on a fixed batch.
    for c in rec_lower.rglob("*.npz"):
        c.unlink()
    buf = B.Buffer([str(rec_lower)], M.rules_of(state))  # from JSON, writes the cache
    check(len(buf) > 0, "buffer has samples")
    cached = B.Buffer([str(rec_lower)], M.rules_of(state))
    check(len(cached) == len(buf) and cached.games == buf.games
          and all(np.array_equal(x, y) for k in ("packed", "idx", "p", "z", "progress", "starts")
                  for x, y in zip(getattr(buf, k), getattr(cached, k)))
          and np.array_equal(buf.pg, cached.pg) and np.array_equal(buf.pr, cached.pr),
          "cached buffer = parsed buffer")
    recs = [json.loads(f.read_text()) for f in rec_lower.rglob("game_*.json")]
    n_full = sum(s["full"] for r in recs for s in r["samples"])
    n_all = sum(len(r["samples"]) for r in recs)
    check(len(buf) == n_full and buf.value_positions == n_all and n_full < n_all,
          f"buffer: {n_full} policy rows, {n_all} value positions")
    check(all(r["samples"][0]["full"] in (True, False) for r in recs), "records mark full searches")
    # Value rows: every game about equally often, any of its positions.
    vr = np.random.default_rng(3)
    gs, rs = buf.value_rows(40_000, vr)
    per_game = np.bincount(gs, minlength=buf.games)
    check(per_game.min() > 0.8 * 40_000 / buf.games and per_game.max() < 1.2 * 40_000 / buf.games,
          f"value rows per game {per_game.min()}..{per_game.max()}")
    check(bool(np.all(rs < buf.lengths[gs])) and len(set(zip(gs.tolist(), rs.tolist()))) > 0.9 * n_all,
          "value rows cover the positions")
    vp, vt = buf.value_batch(gs[:8], rs[:8], np.zeros(8, bool))
    check(torch.equal(vp, M.unpack(np.stack([buf.packed[g][r] for g, r in zip(gs[:8], rs[:8])]),
                                   np.array([buf.progress[g][r] for g, r in zip(gs[:8], rs[:8])])))
          and np.array_equal(vt, B.wdl_targets(np.array([buf.z[g][r] for g, r in zip(gs[:8], rs[:8])]))),
          "value batch")
    torch.manual_seed(1)
    net = M.TenjikuNet(16, 1)
    opt = torch.optim.Adam(net.parameters(), 3e-3)
    rows = np.arange(min(len(buf), 32))
    planes, bi, idx, tp, tv = buf.batch(rows, np.zeros(len(rows), bool))
    import train as T
    losses = []
    for _ in range(30):
        logits, wdl = net(planes, torch.from_numpy(bi), torch.from_numpy(idx))
        loss = T.policy_loss(logits, torch.from_numpy(bi), torch.from_numpy(tp), len(rows)) - \
            (torch.from_numpy(tv) * torch.log_softmax(wdl, 1)).sum(1).mean()
        opt.zero_grad()
        loss.backward()
        opt.step()
        losses.append(loss.item())
    check(losses[-1] < 0.8 * losses[0], f"loss {losses[0]:.3f} -> {losses[-1]:.3f}")
    # A mirrored batch has the same targets on mirrored indices.
    p2, bi2, idx2, tp2, _ = buf.batch(rows, np.ones(len(rows), bool))
    check(torch.equal(p2, planes.flip(-1)) and np.array_equal(idx2, M.MIRROR_INDEX[idx]) and np.array_equal(tp2, tp),
          "mirrored batch")


def main():
    t0 = time.time()
    with tempfile.TemporaryDirectory() as d:
        tmp = Path(d)
        rec_any = check_records(tmp, "any")
        rec_lower = check_records(tmp, "lower_only")
        check_records(tmp, "any", "off")
        check_records(tmp, "lower_only", "off")
        check_mirror(rec_lower)
        check_gather()
        check_rules(tmp, rec_any, rec_lower)
        check_filter(tmp)
    print(f"az_test: {checks} checks, {failures} failures ({time.time() - t0:.0f}s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
