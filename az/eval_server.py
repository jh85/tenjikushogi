#!/usr/bin/env python3
"""Eval server for AZ self-play and matches: receives bit-packed positions
from tenjiku-az over TCP and returns the policy logits of the requested
(legal) moves and the WDL logits. Follows daishogi's az/eval_server.py.

Rule options. A checkpoint records the options it was trained under
(model.rules_of). The server serves one rule set: that of its checkpoint,
or for a new run (no checkpoint yet) the one given by --jump-capture and
--tetrarch-freeze. Each client's hello names its options; a client with
other options is refused. When --watch reloads a checkpoint trained under
other options, the server exits.

Wire format: see src/az/eval_client.h.

CPU or CUDA: bf16 weights on either (on this project's CPU, bf16 is about
2.5x faster than fp32; az/README.md).
"""

import argparse
import os
import socket
import socketserver
import struct
import sys
import threading
import time

import numpy as np
import torch

import model as M
from inference_batcher import InferenceBatcher

MAGIC = 0x5A414A54


class Server:
    def __init__(self, checkpoint, rules, device, dtype, channels, blocks):
        self.device, self.dtype, self.checkpoint = device, dtype, checkpoint
        self.lock = threading.Lock()
        self.rules = rules
        self.config = dict(channels=channels, blocks=blocks)
        self.net = self.place(M.TenjikuNet(**self.config))
        self.mtime = None
        self.reload(force=True)

    def place(self, net):
        return net.to(self.device).eval().to(self.dtype)

    def reload(self, force=False):
        if not self.checkpoint or not os.path.exists(self.checkpoint):
            return
        mt = os.path.getmtime(self.checkpoint)
        if not force and mt == self.mtime:
            return
        state = torch.load(self.checkpoint, map_location="cpu", weights_only=True)
        rules = M.rules_of(state)
        if rules != self.rules:
            print(f"[eval] checkpoint {self.checkpoint} was trained under {rules}, "
                  f"the server serves {self.rules}", flush=True)
            os._exit(3)
        config = M.net_config(state)
        if config != self.config:
            self.net = self.place(M.TenjikuNet(**config))
            self.config = config
        self.net.load_state_dict(state["model"])
        self.mtime = mt
        print(f"[eval] loaded {self.checkpoint} (step {state.get('step', '?')}, {self.config})", flush=True)

    def eval(self, packed, progress, indices):
        planes = M.unpack(np.frombuffer(packed, dtype=np.uint8), progress).to(self.device, self.dtype)
        counts = [len(r) for r in indices]
        bi = torch.from_numpy(np.repeat(np.arange(len(indices)), counts)).to(self.device)
        ii = torch.from_numpy(np.concatenate(indices).astype(np.int64)).to(self.device)
        with torch.inference_mode():
            logits, wdl = self.net(planes, bi, ii)
        flat = logits.float().cpu().numpy().astype(np.float16)
        rows = np.split(flat, np.cumsum(counts)[:-1])
        return rows, wdl.float().cpu().numpy().astype(np.float16)


def read_exact(conn, n):
    buf = bytearray()
    while len(buf) < n:
        chunk = conn.recv(n - len(buf))
        if not chunk:
            raise ConnectionError("closed")
        buf.extend(chunk)
    return bytes(buf)


def rules_from_hello(jump_any, freeze_on):
    return {"jump_capture": "any" if jump_any else "lower_only",
            "tetrarch_freeze": "on" if freeze_on else "off"}


class Handler(socketserver.BaseRequestHandler):
    def handle(self):
        self.request.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        srv = self.server.srv
        try:
            magic, jump_any, freeze_on, planes = struct.unpack("<IBBH", read_exact(self.request, 8))
        except ConnectionError:
            return
        ok = magic == MAGIC and planes == M.NUM_PLANES and rules_from_hello(jump_any, freeze_on) == srv.rules
        self.request.sendall(struct.pack("<I", 0 if ok else 1))
        if not ok:
            print(f"[eval] refused a client with {rules_from_hello(jump_any, freeze_on)}", flush=True)
            return
        while True:
            try:
                (n,) = struct.unpack("<I", read_exact(self.request, 4))
                if not 1 <= n <= 1024:
                    return
                packed = read_exact(self.request, n * M.PACKED_BYTES)
                prog = np.frombuffer(read_exact(self.request, n * 2), dtype=np.float16).astype(np.float32)
                counts = np.frombuffer(read_exact(self.request, n * 2), dtype="<u2")
                flat = np.frombuffer(read_exact(self.request, int(counts.sum()) * 4), dtype="<u4")
                if np.any(flat >= M.POLICY_SIZE):
                    return
                indices = np.split(flat, np.cumsum(counts, dtype=np.int64)[:-1])
            except ConnectionError:
                return
            if self.server.batcher is not None:
                rows, wdl = self.server.batcher.submit(packed, prog, indices).result()
            else:
                rows, wdl = evaluate_locked(srv, packed, prog, indices)
            self.request.sendall(struct.pack("<I", n) + b"".join(r.tobytes() for r in rows) + wdl.tobytes())


def evaluate_locked(srv, packed, progress, indices):
    with srv.lock:
        if srv.watch:
            srv.reload()
        return srv.eval(packed, progress, indices)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--checkpoint", default="")
    ap.add_argument("--port", type=int, default=51589)
    ap.add_argument("--jump-capture", choices=["any", "lower_only"], default="any",
                    help="rule options served before a checkpoint exists")
    ap.add_argument("--tetrarch-freeze", choices=["on", "off"], default="on")
    ap.add_argument("--channels", type=int, default=96, help="size of a new (untrained) net")
    ap.add_argument("--blocks", type=int, default=8)
    ap.add_argument("--seed", type=int, default=1, help="initialization of a new net")
    ap.add_argument("--cpu", action="store_true")
    ap.add_argument("--threads", type=int, default=0, help="torch threads (0 = default)")
    ap.add_argument("--watch", action="store_true", help="reload the checkpoint when it changes")
    ap.add_argument("--max-batch", type=int, default=256)
    ap.add_argument("--batch-wait-ms", type=float, default=2.0)
    ap.add_argument("--stats-interval", type=float, default=60.0)
    a = ap.parse_args()
    if a.threads:
        torch.set_num_threads(a.threads)
    torch.manual_seed(a.seed)
    device = "cpu" if a.cpu or not torch.cuda.is_available() else "cuda"
    rules = {"jump_capture": a.jump_capture, "tetrarch_freeze": a.tetrarch_freeze}
    if a.checkpoint and os.path.exists(a.checkpoint):
        rules = M.rules_of(torch.load(a.checkpoint, map_location="cpu", weights_only=True))
        if not rules:
            sys.exit(f"{a.checkpoint} records no rule options")
    srv = Server(a.checkpoint, rules, device, torch.bfloat16, a.channels, a.blocks)
    srv.watch = a.watch

    class TCPServer(socketserver.ThreadingTCPServer):
        allow_reuse_address = True
        daemon_threads = True

    with TCPServer(("127.0.0.1", a.port), Handler) as httpd:
        httpd.srv = srv
        httpd.batcher = (InferenceBatcher(lambda p, g, i=None: evaluate_locked(srv, p, g, i), a.max_batch,
                                          a.batch_wait_ms) if a.max_batch else None)
        if httpd.batcher is not None and a.stats_interval > 0:
            def stats():
                while True:
                    time.sleep(a.stats_interval)
                    print(f"[eval] batching {httpd.batcher.stats}", flush=True)
            threading.Thread(target=stats, daemon=True).start()
        print(f"[eval] serving on 127.0.0.1:{a.port} ({device}, {rules}, {srv.config})", flush=True)
        try:
            httpd.serve_forever()
        finally:
            if httpd.batcher is not None:
                httpd.batcher.close()


if __name__ == "__main__":
    main()
