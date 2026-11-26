#!/usr/bin/env python3
"""AZ self-play / training loop (follows daishogi's az/run_loop.py).

One eval server (--watch on ckpt/current.pt), W self-play workers (the C++
tenjiku-az, one game per job, games handed to free workers), then the
trainer. Each iteration:

  1. the workers play --games games against the current checkpoint;
  2. the trainer trains --train-steps steps on the newest --max-positions
     positions and publishes current.pt (the server reloads it);
  3. the checkpoint is archived as ckpt/iter_NNNN.pt.

The rule options (--jump-capture, --tetrarch-freeze) are passed to every
worker, to the server and to the trainer; the checkpoint records them, the
server refuses workers with other options, and --resume continues only
under the checkpoint's own options.

Usage: run_loop.py --run-dir az/data/NAME [--jump-capture any|lower_only]
         [--tetrarch-freeze on|off] [--iterations N] [--games G]
         [--workers W] [--train-steps S] [--resume] ...
"""

import argparse
import json
import queue
import re
import shutil
import socket
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import torch

import model as M

ROOT = Path(__file__).resolve().parent.parent


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def run_games(engine, port, workers, jobs, out_dir, options):
    """jobs: list of (game number, seed). Returns [(plies, reason, result)]."""
    q = queue.Queue()
    for j in jobs:
        q.put(j)
    results, errors, lock = [], [], threading.Lock()

    def consume():
        while not errors:
            try:
                g, seed = q.get_nowait()
            except queue.Empty:
                return
            cmd = (f"selfplay --games 1 --seed {seed} --out {out_dir}/game_{g:05d} "
                   f"--eval pipe --port {port} {options}\nquit\n")
            p = subprocess.run(engine, input=cmd, capture_output=True, text=True)
            m = re.search(r"game 0: (\d+) plies, (\w+), result (-?\d)", p.stdout)
            with lock:
                if p.returncode or not m:
                    errors.append(f"game {g}: exit {p.returncode}: {p.stderr[-800:]}")
                else:
                    results.append((int(m.group(1)), m.group(2), int(m.group(3))))

    with ThreadPoolExecutor(workers) as ex:
        for _ in range(workers):
            ex.submit(consume)
    if errors:
        raise RuntimeError(errors[0])
    return results


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--run-dir", required=True)
    ap.add_argument("--az", default=str(ROOT / "tenjiku-az"))
    ap.add_argument("--python", default=sys.executable)
    ap.add_argument("--jump-capture", choices=["any", "lower_only"], default="any")
    ap.add_argument("--tetrarch-freeze", choices=["on", "off"], default="on")
    ap.add_argument("--channels", type=int, default=64, help="network size of a new run")
    ap.add_argument("--blocks", type=int, default=6)
    ap.add_argument("--iterations", type=int, default=10)
    ap.add_argument("--games", type=int, default=128, help="games per iteration")
    ap.add_argument("--workers", type=int, default=32)
    ap.add_argument("--server-threads", type=int, default=24)
    ap.add_argument("--train-threads", type=int, default=16)
    ap.add_argument("--sims", type=int, default=128)
    ap.add_argument("--batch", type=int, default=16, help="MCTS leaf batch")
    ap.add_argument("--full-prob", type=float, default=0.25)
    ap.add_argument("--fast-sims", type=int, default=32)
    ap.add_argument("--temp-plies", type=int, default=-1)
    ap.add_argument("--root-policy-temp", type=float, default=1.25)
    ap.add_argument("--alpha", type=float, default=0.05)
    ap.add_argument("--mate-nodes", type=int, default=0)
    ap.add_argument("--ply-cap", type=int, default=1000)
    ap.add_argument("--train-steps", type=int, default=0,
                    help="0: --reuse * new positions / --train-batch, at most --samples-per-game * games")
    ap.add_argument("--reuse", type=float, default=3.0,
                    help="training samples per new recorded position (daishogi: ~2.6)")
    ap.add_argument("--samples-per-game", type=int, default=240)
    ap.add_argument("--train-batch", type=int, default=256)
    ap.add_argument("--lr", type=float, default=1e-3)
    ap.add_argument("--value-fraction", type=float, default=0.1)
    ap.add_argument("--max-positions", type=int, default=500_000)
    ap.add_argument("--eval-max-batch", type=int, default=256)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--resume", action="store_true")
    ap.add_argument("--stop-file", default="")
    a = ap.parse_args()

    run = Path(a.run_dir).resolve()
    games_dir, ckpt_dir = run / "games", run / "ckpt"
    games_dir.mkdir(parents=True, exist_ok=True)
    ckpt_dir.mkdir(parents=True, exist_ok=True)
    current = ckpt_dir / "current.pt"
    rules = {"jump_capture": a.jump_capture, "tetrarch_freeze": a.tetrarch_freeze}
    if current.exists():
        if not a.resume:
            ap.error("the run has a checkpoint; use --resume or a new --run-dir")
        saved = M.rules_of(torch.load(current, map_location="cpu", weights_only=True))
        if saved != rules:
            ap.error(f"the run was trained under {saved}; pass those options to resume")
    (run / "loop_config.json").write_text(json.dumps(vars(a), indent=2) + "\n")
    log = open(run / "loop.log", "a")

    def say(msg):
        print(msg, flush=True)
        log.write(msg + "\n")
        log.flush()

    rule_args = ["--jump-capture", a.jump_capture, "--tetrarch-freeze", a.tetrarch_freeze]
    trainer = [a.python, str(ROOT / "az/train.py")]
    if not current.exists():
        subprocess.run(trainer + ["--games-dirs", str(games_dir), "--out", str(current), "--init-only",
                                  "--channels", str(a.channels), "--blocks", str(a.blocks),
                                  "--seed", str(a.seed), *rule_args], check=True, capture_output=True)
        shutil.copy(current, ckpt_dir / "iter_init.pt")
    port = free_port()
    server = subprocess.Popen([a.python, str(ROOT / "az/eval_server.py"), "--port", str(port), "--checkpoint",
                               str(current), "--watch", "--threads", str(a.server_threads), "--max-batch",
                               str(a.eval_max_batch), *rule_args],
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    ready = threading.Event()

    def drain():
        for line in server.stdout:
            log.write(line)
            log.flush()
            if "serving" in line:
                ready.set()

    threading.Thread(target=drain, daemon=True).start()
    try:
        if not ready.wait(120):
            raise RuntimeError("eval server did not start")
        engine = [a.az, *rule_args]
        options = (f"--sims {a.sims} --batch {a.batch} --full-prob {a.full_prob} --fast-sims {a.fast_sims} "
                   f"--temp-plies {a.temp_plies} --root-policy-temp {a.root_policy_temp} --alpha {a.alpha} "
                   f"--mate-nodes {a.mate_nodes} --ply-cap {a.ply_cap}")
        it0 = 0
        if a.resume:
            done = sorted(ckpt_dir.glob("iter_[0-9]*.pt"))
            it0 = int(done[-1].stem.split("_")[1]) + 1 if done else 0
        say(f"[loop] {rules}, server :{port}, starting at iteration {it0}")
        for it in range(it0, it0 + a.iterations):
            if a.stop_file and Path(a.stop_file).exists():
                say("[loop] stop file found")
                break
            t0 = time.time()
            jobs = [(g, a.seed * 1_000_003 + it * 10_007 + g) for g in range(a.games)]
            res = run_games(engine, port, a.workers, jobs, games_dir / f"iter_{it:04d}", options)
            n = len(res)
            plies = sum(r[0] for r in res)
            sente = sum(r[2] == 1 for r in res)
            draws = sum(r[2] == 0 for r in res)
            short = sum(r[0] <= 20 for r in res)
            dt = time.time() - t0
            say(f"[loop] iter {it}: {n} games, Sente {sente}, draws {draws}, mean {plies / n:.0f} plies, "
                f"<=20 plies {short}, {dt:.0f}s ({plies / dt:.1f} plies/s)")
            positions = sum(len(json.loads(f.read_text())["samples"])
                            for f in (games_dir / f"iter_{it:04d}").rglob("game_*.json"))
            steps = a.train_steps or max(1, round(min(a.reuse * positions, a.samples_per_game * n)
                                                  / a.train_batch))
            t0 = time.time()
            t = subprocess.run(trainer + ["--games-dirs", str(games_dir), "--out", str(current), "--init-from",
                                          str(current), "--steps", str(steps), "--batch",
                                          str(a.train_batch), "--lr", str(a.lr), "--value-fraction",
                                          str(a.value_fraction), "--max-positions", str(a.max_positions),
                                          "--threads", str(a.train_threads), "--seed", str(a.seed + it)],
                               capture_output=True, text=True)
            (run / f"train_{it:04d}.log").write_text(t.stdout + t.stderr)
            if t.returncode:
                say("[loop] trainer failed:\n" + t.stdout[-1500:] + t.stderr[-1500:])
                return 1
            last = [x for x in t.stdout.splitlines() if " loss " in x]
            say(f"[loop] iter {it}: trained {steps} steps on {positions} new positions in {time.time() - t0:.0f}s; "
                f"{last[-1] if last else ''}")
            shutil.copy(current, ckpt_dir / f"iter_{it:04d}.pt")
        say("[loop] finished")
        return 0
    finally:
        server.terminate()
        log.close()


if __name__ == "__main__":
    sys.exit(main())
