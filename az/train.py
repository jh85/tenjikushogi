#!/usr/bin/env python3
"""AZ trainer (follows daishogi's az/train.py).

Each step draws --batch policy rows (full-search positions) and
--value-rows value rows (a game uniformly, then any of its positions; see
buffer.py), in one forward pass. Loss = soft cross-entropy of the
visit-count policy target on the policy rows, with the softmax over each
position's legal moves only, + value_weight * the WDL cross-entropy
against z summed over the value rows, both divided by --batch (so a value
row weighs as much as a policy row). run_loop.py sets --value-rows so that
every game gets a fixed number of value rows: fewer value rows per game
than positions is daishogi's remedy for the value head memorizing games.
--value-fraction f adds the value term on a random share f of the policy
rows (the earlier scheme; 0 by default). Half of all rows are mirrored
left-right (the rules are symmetric).

A checkpoint records the network size, the training step and the rule
options it was trained under ("rules"). Training continues a checkpoint
only under its own options, and only on records played under them.
Checkpoints are published atomically (write + rename) for the eval
server's --watch.
"""

import argparse
import os
import time

import numpy as np
import torch
import torch.nn.functional as F

import buffer as B
import model as M


def policy_loss(logits, bi, target, batch):
    """Soft cross-entropy with the softmax over each row's legal indices."""
    mx = torch.full((batch,), -1e30, dtype=logits.dtype, device=logits.device)
    mx = mx.scatter_reduce(0, bi, logits.detach(), reduce="amax")
    e = torch.exp(logits - mx[bi])
    s = torch.zeros(batch, dtype=logits.dtype, device=logits.device).index_add(0, bi, e)
    logp = logits - (mx + torch.log(s))[bi]
    return -(target * logp).sum() / batch


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--games-dirs", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--init-from", default="")
    ap.add_argument("--jump-capture", choices=["any", "lower_only"], default="any",
                    help="rule options of a new net (a checkpoint keeps its own)")
    ap.add_argument("--tetrarch-freeze", choices=["on", "off"], default="on")
    ap.add_argument("--channels", type=int, default=96)
    ap.add_argument("--blocks", type=int, default=8)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--steps", type=int, default=100)
    ap.add_argument("--batch", type=int, default=256)
    ap.add_argument("--lr", type=float, default=1e-3)
    ap.add_argument("--wd", type=float, default=1e-4)
    ap.add_argument("--warmup-steps", type=int, default=200)
    ap.add_argument("--value-weight", type=float, default=1.0)
    ap.add_argument("--value-fraction", type=float, default=0.0)
    ap.add_argument("--value-rows", type=int, default=0, help="value rows per step")
    ap.add_argument("--max-games", type=int, default=15_000, help="buffer: the newest games")
    ap.add_argument("--amp", choices=["bf16", "off"], default="bf16")
    ap.add_argument("--threads", type=int, default=0)
    ap.add_argument("--log-every", type=int, default=25)
    ap.add_argument("--init-only", action="store_true", help="write the initial net and stop")
    a = ap.parse_args()
    if a.threads:
        torch.set_num_threads(a.threads)
    torch.manual_seed(a.seed)
    device = "cuda" if torch.cuda.is_available() else "cpu"

    state = {}
    rules = {"jump_capture": a.jump_capture, "tetrarch_freeze": a.tetrarch_freeze}
    config = dict(channels=a.channels, blocks=a.blocks)
    if a.init_from and os.path.exists(a.init_from):
        state = torch.load(a.init_from, map_location="cpu", weights_only=True)
        rules, config = M.rules_of(state), M.net_config(state)
        if not rules:
            raise SystemExit(f"{a.init_from} records no rule options")
    net = M.TenjikuNet(**config).to(device)
    step0 = 0
    opt = torch.optim.AdamW(net.parameters(), lr=a.lr, weight_decay=a.wd)
    if state:
        net.load_state_dict(state["model"])
        if "optimizer" in state:
            opt.load_state_dict(state["optimizer"])
        step0 = int(state.get("step", 0))
    print(f"[train] {config}, rules {rules}, start at step {step0}", flush=True)

    def save(step):
        tmp = a.out + ".tmp"
        torch.save({"model": net.state_dict(), "optimizer": opt.state_dict(), "step": step,
                    "config": config, "rules": rules, "planes": M.NUM_PLANES}, tmp)
        os.replace(tmp, a.out)

    if a.init_only:
        save(step0)
        return 0

    buf = B.Buffer(a.games_dirs, rules, a.max_games)
    print(f"[train] buffer: {buf.games} games, {len(buf)} policy positions, "
          f"{buf.value_positions} value positions", flush=True)
    if len(buf) < 1:
        print("[train] no data", flush=True)
        return 1

    def lr_at(step):
        return a.lr * min(1.0, (step + 1) / max(a.warmup_steps, 1))

    rng = np.random.default_rng(a.seed + step0)
    net.train()
    t0 = time.time()
    for step in range(step0, step0 + a.steps):
        for g in opt.param_groups:
            g["lr"] = lr_at(step)
        rows = rng.choice(len(buf), size=a.batch, replace=len(buf) < a.batch)
        planes, bi, idx, tp, tv = buf.batch(rows, rng.random(a.batch) < 0.5)
        vmask = (rng.random(a.batch) < a.value_fraction).astype(np.float32)
        if a.value_rows:
            gs, rs = buf.value_rows(a.value_rows, rng)
            vplanes, vtv = buf.value_batch(gs, rs, rng.random(a.value_rows) < 0.5)
            planes = torch.cat([planes, vplanes])
            tv = np.concatenate([tv, vtv])
            vmask = np.concatenate([vmask, np.ones(a.value_rows, np.float32)])
        planes = planes.to(device)
        bi_t = torch.from_numpy(bi).to(device)
        idx_t = torch.from_numpy(idx).to(device)
        with torch.autocast(device, dtype=torch.bfloat16, enabled=a.amp == "bf16"):
            logits, wdl = net(planes, bi_t, idx_t)
        loss_p = policy_loss(logits.float(), bi_t, torch.from_numpy(tp).to(device), a.batch)
        vrows = torch.from_numpy(vmask).to(device)
        per_v = -(torch.from_numpy(tv).to(device) * F.log_softmax(wdl.float(), dim=1)).sum(1) * vrows
        loss_v = per_v.sum() / a.batch
        loss = loss_p + a.value_weight * loss_v
        if not torch.isfinite(loss):
            raise RuntimeError(f"nonfinite loss at step {step}")
        opt.zero_grad(set_to_none=True)
        loss.backward()
        torch.nn.utils.clip_grad_norm_(net.parameters(), 1.0)
        opt.step()
        if step % a.log_every == 0 or step + 1 == step0 + a.steps:
            v_mean = per_v.sum().item() / max(vrows.sum().item(), 1)
            print(f"[train] step {step} loss {loss.item():.4f} (p {loss_p.item():.4f} v {v_mean:.4f}) "
                  f"lr {lr_at(step):.2e} ({(time.time() - t0) / (step - step0 + 1):.2f}s/step)", flush=True)
    save(step0 + a.steps)
    print("[train] done", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
