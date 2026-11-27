#!/usr/bin/env python3
"""AZ self-play / training loop (follows daishogi's az/run_loop.py).

One eval server (--watch on ckpt/current.pt), W self-play workers (the C++
tenjiku-az, one game per job, games handed to free workers), then the
trainer. Each iteration:

  1. the workers play --games games against the current checkpoint;
  2. the trainer trains on the newest --max-games games and publishes
     current.pt (the server reloads it). Steps of --train-batch policy
     rows: --reuse x the iteration's new full-search positions / batch, at
     most --samples-per-game x games / batch, at least --min-train-steps.
     Each step also has value rows, --value-per-game x games / steps of
     them, so that every game gets about --value-per-game value rows in
     all, drawn from all its positions (fast searches are recorded for the
     value with --record-fast 1);
  3. the checkpoint is archived as ckpt/iter_NNNN.pt;
  4. every --eval-every games (and before the first iteration), the
     latest net plays --eval-games games against itself without noise:
     full searches only, moves sampled from the visit counts throughout
     (the default since 2026-11-27, --eval-temp-plies -1; with T >= 0, for
     the first T plies and the most visited move after that), no training
     records. A row with the evaluation and the self-play figures
     of the same period is appended to --progress (a Markdown table).

The rule options (--jump-capture, --tetrarch-freeze) are passed to every
worker, to the server and to the trainer; the checkpoint records them, the
server refuses workers with other options, and --resume continues only
under the checkpoint's own options.

Usage: run_loop.py --run-dir az/data/NAME [--jump-capture any|lower_only]
         [--tetrarch-freeze on|off] [--iterations N | --until-games N]
         [--until-hours H] [--games G] [--workers W] [--resume] ...

Hours: the run's compute time, self-play and training, without the
evaluations (kept in RUN/compute_seconds; RUN/elapsed_seconds has the
total).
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


def stats(recs):
    n = len(recs)
    if not n:
        return None
    plies = sorted(r["plies"] for r in recs)
    return dict(n=n, mean=sum(plies) / n, median=plies[n // 2] if n % 2 else (plies[n // 2 - 1] + plies[n // 2]) / 2,
                short=sum(p <= 20 for p in plies) / n, sente=sum(r["result"] == 1 for r in recs) / n,
                draws=sum(r["result"] == 0 for r in recs) / n)


def fmt_stats(s):
    if s is None:
        return "-"
    return (f"{s['n']} games, mean {s['mean']:.1f}, median {s['median']:g}, <=20 {100 * s['short']:.1f}%, "
            f"Sente {100 * s['sente']:.1f}%, draws {100 * s['draws']:.1f}%")


def period_records(games_dir, it_from, it_to):
    recs = []
    for it in range(it_from, it_to):
        for f in (games_dir / f"iter_{it:04d}").rglob("game_*.json"):
            r = json.loads(f.read_text())
            recs.append(dict(plies=r["plies"], result=r["result"], reason=r["reason"]))
    return recs


def append_progress(path, a, rules, games_done, sp, ev, train_line, steps, hours):
    ev_style = ("  counts throughout.\n" if a.eval_temp_plies < 0 else
                f"  counts for the first {a.eval_temp_plies} plies and the most visited move after that.\n")
    if not path.exists():
        path.write_text(
            f"# Training progress: jump_capture = {rules['jump_capture']}, "
            f"tetrarch_freeze = {rules['tetrarch_freeze']}\n\n"
            f"Written by `az/run_loop.py` (run `{Path(a.run_dir).name}`, {a.channels} x {a.blocks} net).\n\n"
            f"* **Games**: self-play games played when the row was written; the net\n"
            f"  evaluated has been trained on all of them.\n"
            f"* **Self-play** (SP): the {a.eval_every:,} self-play games since the previous row\n"
            f"  (root temperature {a.root_policy_temp}, Dirichlet noise, {a.sims} / {a.fast_sims} simulations,\n"
            f"  moves sampled throughout).\n"
            f"* **Evaluation** (EV): {a.eval_games} games of the net against itself, no noise,\n"
            f"  {a.eval_sims} simulations on every move, moves sampled from the visit\n"
            f"{ev_style}"
            f"* Length in plies; <=20: share of games that ended within 20 plies;\n"
            f"  ply cap {a.ply_cap} (a draw).\n"
            f"* **Training**: steps of {a.train_batch} policy rows, {a.reuse:g} x the new full-search\n"
            f"  positions / {a.train_batch}, at least {a.min_train_steps} per iteration of {a.games} games;\n"
            f"  {a.value_per_game} value rows per game; buffer of the newest {a.max_games:,} games.\n"
            f"  Steps: total SGD steps; policy loss: the last step's.\n"
            f"* **Hours**: self-play and training time, without the evaluations.\n\n"
            "| Games | SP n | SP mean | SP median | SP <=20 | SP Sente | SP draws "
            "| EV n | EV mean | EV median | EV <=20 | EV Sente | EV draws | Steps | Policy loss | Hours |\n"
            "|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|\n")

    def cols(s):
        if s is None:
            return ["-"] * 6
        return [str(s["n"]), f"{s['mean']:.1f}", f"{s['median']:g}", f"{100 * s['short']:.1f}%",
                f"{100 * s['sente']:.1f}%", f"{100 * s['draws']:.1f}%"]

    m = re.search(r"\(p ([0-9.]+)", train_line)
    row = ([f"{games_done:,}"] + cols(stats(sp)) + cols(stats(ev))
           + [f"{steps:,}", m.group(1) if m else "-", f"{hours:.1f}"])
    with open(path, "a") as f:
        f.write("| " + " | ".join(row) + " |\n")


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
    ap.add_argument("--games", type=int, default=125, help="games per iteration")
    ap.add_argument("--until-games", type=int, default=0,
                    help="stop when this many self-play games are done (overrides --iterations)")
    ap.add_argument("--until-hours", type=float, default=0,
                    help="also stop when the compute hours (without evaluations) reach this")
    ap.add_argument("--eval-every", type=int, default=5000, help="games between evaluations (0: none)")
    ap.add_argument("--eval-games", type=int, default=200)
    ap.add_argument("--eval-temp-plies", type=int, default=-1,
                    help="sample evaluation moves for this many plies, then the most visited (-1: throughout)")
    ap.add_argument("--eval-sims", type=int, default=128)
    ap.add_argument("--progress", default="", help="progress table (default az/progress_<jump_capture>.md)")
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
    ap.add_argument("--record-fast", type=int, default=1, help="record fast searches for the value")
    ap.add_argument("--ply-cap", type=int, default=1000)
    ap.add_argument("--train-steps", type=int, default=0,
                    help="0: --reuse * new positions / --train-batch, at most --samples-per-game * games")
    ap.add_argument("--reuse", type=float, default=3.0,
                    help="training samples per new recorded position (daishogi: ~2.6)")
    ap.add_argument("--samples-per-game", type=int, default=240)
    ap.add_argument("--min-train-steps", type=int, default=40)
    ap.add_argument("--value-per-game", type=int, default=16,
                    help="value rows per game over the run (0: none)")
    ap.add_argument("--train-batch", type=int, default=256)
    ap.add_argument("--lr", type=float, default=1e-3)
    ap.add_argument("--value-fraction", type=float, default=0.0,
                    help="value term also on this share of the policy rows")
    ap.add_argument("--max-games", type=int, default=15_000, help="buffer: the newest games")
    ap.add_argument("--eval-max-batch", type=int, default=256)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--resume", action="store_true")
    ap.add_argument("--stop-file", default="")
    a = ap.parse_args()

    if a.eval_every and a.eval_every % a.games:
        ap.error("--eval-every must be a multiple of --games")
    progress = Path(a.progress or ROOT / f"az/progress_{a.jump_capture}.md")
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
                   f"--mate-nodes {a.mate_nodes} --ply-cap {a.ply_cap} --record-fast {a.record_fast}")
        eval_options = (f"--sims {a.eval_sims} --batch {a.batch} --full-prob 1 --temp-plies {a.eval_temp_plies} "
                        f"--root-policy-temp 1 --noise 0 --record 0 --mate-nodes {a.mate_nodes} "
                        f"--ply-cap {a.ply_cap}")
        it0 = 0
        if a.resume:
            done = sorted(ckpt_dir.glob("iter_[0-9]*.pt"))
            it0 = int(done[-1].stem.split("_")[1]) + 1 if done else 0
        last_it = it0 + a.iterations
        if a.until_games:
            last_it = -(-a.until_games // a.games)
        say(f"[loop] {rules}, server :{port}, iterations {it0}..{last_it - 1}")
        t_start = time.time()
        clock, cclock = run / "elapsed_seconds", run / "compute_seconds"
        base = float(clock.read_text()) if clock.exists() else 0.0
        cbase = [float(cclock.read_text()) if cclock.exists() else 0.0]

        def elapsed():
            return base + time.time() - t_start

        def steps_done():
            return int(torch.load(current, map_location="cpu", weights_only=True).get("step", 0))

        def evaluate(games_done, train_line):
            out = run / "eval" / f"games_{games_done:06d}"
            if len(list(out.rglob("game_*.json"))) >= a.eval_games:
                return
            shutil.rmtree(out, ignore_errors=True)
            t0 = time.time()
            jobs = [(g, 7_000_000_007 + games_done * 1_000 + g) for g in range(a.eval_games)]
            ev = [dict(plies=p, reason=r, result=x) for p, r, x in
                  run_games(engine, port, a.workers, jobs, out, eval_options)]
            first = (games_done - a.eval_every) // a.games
            sp = [] if games_done == 0 else period_records(games_dir, max(first, 0), games_done // a.games)
            append_progress(progress, a, rules, games_done, sp, ev, train_line, steps_done(), cbase[0] / 3600)
            say(f"[loop] eval at {games_done} games: {fmt_stats(stats(ev))} ({time.time() - t0:.0f}s)")

        if a.eval_every and it0 == 0:
            evaluate(0, "")
        for it in range(it0, last_it):
            if a.stop_file and Path(a.stop_file).exists():
                say("[loop] stop file found")
                break
            if a.until_hours and cbase[0] >= a.until_hours * 3600:
                say(f"[loop] compute budget of {a.until_hours} hours reached")
                break
            t_iter = t0 = time.time()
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
            positions = sum(sum(s.get("full", True) for s in json.loads(f.read_text())["samples"])
                            for f in (games_dir / f"iter_{it:04d}").rglob("game_*.json"))
            steps = a.train_steps or max(a.min_train_steps, 1,
                                         round(min(a.reuse * positions, a.samples_per_game * n) / a.train_batch))
            value_rows = round(a.value_per_game * n / steps) if a.value_per_game else 0
            t0 = time.time()
            t = subprocess.run(trainer + ["--games-dirs", str(games_dir), "--out", str(current), "--init-from",
                                          str(current), "--steps", str(steps), "--batch",
                                          str(a.train_batch), "--lr", str(a.lr), "--value-fraction",
                                          str(a.value_fraction), "--value-rows", str(value_rows),
                                          "--max-games", str(a.max_games),
                                          "--threads", str(a.train_threads), "--seed", str(a.seed + it)],
                               capture_output=True, text=True)
            (run / f"train_{it:04d}.log").write_text(t.stdout + t.stderr)
            if t.returncode:
                say("[loop] trainer failed:\n" + t.stdout[-1500:] + t.stderr[-1500:])
                return 1
            last = [x for x in t.stdout.splitlines() if " loss " in x]
            say(f"[loop] iter {it}: trained {steps} steps (+{value_rows} value rows) on {positions} new "
                f"positions in {time.time() - t0:.0f}s; {last[-1] if last else ''}")
            shutil.copy(current, ckpt_dir / f"iter_{it:04d}.pt")
            cbase[0] += time.time() - t_iter
            cclock.write_text(f"{cbase[0]:.0f}\n")
            clock.write_text(f"{elapsed():.0f}\n")
            games_done = (it + 1) * a.games
            if a.eval_every and games_done % a.eval_every == 0:
                evaluate(games_done, last[-1] if last else "")
        say("[loop] finished")
        return 0
    finally:
        server.terminate()
        log.close()


if __name__ == "__main__":
    sys.exit(main())
