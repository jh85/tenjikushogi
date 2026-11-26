"""Replay buffer for tenjiku AZ self-play records (follows daishogi's
az/buffer.py).

Reads the newest game records (JSON written by tenjiku-az selfplay) up to a
position limit. Each sample has its packed planes, the policy target over
all legal moves (the legal set is the list of indices), the root value and
z. Every record must have been played under the expected rule options.
"""

import base64
import json
from pathlib import Path

import numpy as np

import model as M


class RuleMismatch(ValueError):
    pass


def game_files(dirs):
    files = []
    for d in dirs:
        files.extend(Path(d).rglob("game_*.json"))
    files.sort(key=lambda p: (p.stat().st_mtime_ns, str(p)), reverse=True)  # newest first
    return files


class Buffer:
    def __init__(self, games_dirs, rules, max_positions=1_000_000, skip_plies=0):
        self.packed, self.progress, self.idx, self.p, self.z, self.rootq = [], [], [], [], [], []
        self.games = 0
        for f in game_files(games_dirs):
            try:
                rec = json.loads(f.read_text())
            except (json.JSONDecodeError, OSError):
                continue
            if rec.get("rules") != rules:
                raise RuleMismatch(f"{f} was played under {rec.get('rules')}, expected {rules}")
            self.games += 1
            for smp in reversed(rec["samples"]):
                if smp["ply"] < skip_plies:
                    continue
                self.packed.append(np.frombuffer(base64.b64decode(smp["planes"]), dtype=np.uint8))
                self.progress.append(smp["progress"])
                pol = smp["policy"]
                self.idx.append(np.array([i for i, _ in pol], dtype=np.int64))
                p = np.array([x for _, x in pol], dtype=np.float32)
                self.p.append(p / max(p.sum(), 1e-9))
                self.z.append(smp["z"])
                self.rootq.append(smp["rootq"])
                if len(self.packed) >= max_positions:
                    break
            if len(self.packed) >= max_positions:
                break
        self.progress = np.asarray(self.progress, dtype=np.float32)
        self.z = np.asarray(self.z, dtype=np.float32)
        self.rootq = np.asarray(self.rootq, dtype=np.float32)

    def __len__(self):
        return len(self.packed)

    def value_targets(self, rows):
        """z -> WDL targets (B, 3): win 1, draw 1/2, loss 0."""
        z = self.z[rows]
        out = np.zeros((len(rows), 3), dtype=np.float32)
        out[z > 0.75, 0] = 1
        out[(z >= 0.25) & (z <= 0.75), 1] = 1
        out[z < 0.25, 2] = 1
        return out

    def batch(self, rows, mirror):
        """-> planes tensor, flat batch ids, flat indices, flat target probs,
        WDL targets. mirror: bool array, mirror those rows left-right."""
        packed = np.stack([self.packed[i] for i in rows])
        planes = M.unpack(packed, self.progress[rows])
        if mirror.any():
            m = np.flatnonzero(mirror)
            planes[m] = planes[m].flip(-1)
        idx = [M.MIRROR_INDEX[self.idx[i]] if mirror[k] else self.idx[i] for k, i in enumerate(rows)]
        counts = [len(x) for x in idx]
        bi = np.repeat(np.arange(len(rows)), counts)
        return (planes, bi, np.concatenate(idx), np.concatenate([self.p[i] for i in rows]),
                self.value_targets(rows))
