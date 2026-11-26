"""Replay buffer for tenjiku AZ self-play records (follows daishogi's
az/buffer.py).

Reads the newest game records (JSON written by tenjiku-az selfplay), at
most max_games of them. A record's samples are its full-search positions,
which carry the policy target over all legal moves (the legal set is the
list of indices), and, if the game was played with --record-fast 1, its
fast-search positions, which carry only z ("full": false).

Two kinds of rows are drawn:
  * policy rows: uniformly over the full-search positions (batch());
  * value rows: a game uniformly, then one of its positions uniformly
    (value_batch()), so that every game gets the same number of value rows
    whatever its length.
Every record must have been played under the expected rule options.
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


CACHE_KEYS = {"rules", "packed", "progress", "ply", "full", "counts", "idx", "p", "z", "rootq"}


def parse_record(f):
    """A record's samples as arrays (cached next to it as .npz; parsing
    the JSON costs ~80 us per position, the cache ~1 us)."""
    cache = f.with_suffix(".npz")
    try:
        if cache.stat().st_mtime_ns >= f.stat().st_mtime_ns:
            with np.load(cache) as c:
                if CACHE_KEYS <= set(c.files):
                    return {k: c[k] for k in c.files}
    except (OSError, ValueError, EOFError):
        pass
    rec = json.loads(f.read_text())
    smp = rec["samples"]
    pol = [x for s in smp for x in s["policy"]]
    out = {
        "rules": np.array(json.dumps(rec.get("rules"), sort_keys=True)),
        "packed": np.array([np.frombuffer(base64.b64decode(s["planes"]), dtype=np.uint8) for s in smp],
                           dtype=np.uint8).reshape(len(smp), M.PACKED_BYTES),
        "progress": np.array([s["progress"] for s in smp], dtype=np.float32),
        "ply": np.array([s["ply"] for s in smp], dtype=np.int32),
        "full": np.array([s.get("full", True) for s in smp], dtype=bool),
        "counts": np.array([len(s["policy"]) for s in smp], dtype=np.int64),
        "idx": np.array([i for i, _ in pol], dtype=np.int32),
        "p": np.array([x for _, x in pol], dtype=np.float32),
        "z": np.array([s["z"] for s in smp], dtype=np.float32),
        "rootq": np.array([s["rootq"] for s in smp], dtype=np.float32),
    }
    tmp = cache.with_name(cache.name + ".tmp.npz")
    try:
        np.savez(tmp, **out)
        tmp.replace(cache)
    except OSError:
        pass
    return out


def wdl_targets(z):
    """z -> WDL targets (B, 3): win 1, draw 1/2, loss 0."""
    out = np.zeros((len(z), 3), dtype=np.float32)
    out[z > 0.75, 0] = 1
    out[(z >= 0.25) & (z <= 0.75), 1] = 1
    out[z < 0.25, 2] = 1
    return out


class Buffer:
    def __init__(self, games_dirs, rules, max_games=15_000):
        self.packed, self.progress, self.z, self.starts, self.idx, self.p = [], [], [], [], [], []
        pg, pr = [], []
        want = json.dumps(rules, sort_keys=True)
        for f in game_files(games_dirs):
            try:
                rec = parse_record(f)
            except (json.JSONDecodeError, OSError, KeyError):
                continue
            if str(rec["rules"]) != want:
                raise RuleMismatch(f"{f} was played under {rec['rules']}, expected {rules}")
            if len(rec["z"]) == 0:
                continue
            g = len(self.packed)
            self.packed.append(rec["packed"])
            self.progress.append(rec["progress"])
            self.z.append(rec["z"])
            self.starts.append(np.concatenate([[0], np.cumsum(rec["counts"])]))
            self.idx.append(rec["idx"].astype(np.int64))
            self.p.append(rec["p"])
            full = np.flatnonzero(rec["full"] & (rec["counts"] > 0))
            pg.append(np.full(len(full), g, dtype=np.int64))
            pr.append(full)
            if len(self.packed) >= max_games:
                break
        self.games = len(self.packed)
        self.pg = np.concatenate(pg) if pg else np.zeros(0, np.int64)
        self.pr = np.concatenate(pr) if pr else np.zeros(0, np.int64)
        self.lengths = np.array([len(z) for z in self.z], dtype=np.int64)
        self.value_positions = int(self.lengths.sum())

    def __len__(self):
        """Number of policy rows (full-search positions)."""
        return len(self.pg)

    def _planes(self, gs, rs, mirror):
        packed = np.stack([self.packed[g][r] for g, r in zip(gs, rs)])
        planes = M.unpack(packed, np.array([self.progress[g][r] for g, r in zip(gs, rs)], dtype=np.float32))
        if mirror.any():
            m = np.flatnonzero(mirror)
            planes[m] = planes[m].flip(-1)
        return planes

    def batch(self, rows, mirror):
        """Policy rows -> planes tensor, flat batch ids, flat indices, flat
        target probs, WDL targets. mirror: bool array, mirror those rows
        left-right."""
        gs, rs = self.pg[rows], self.pr[rows]
        planes = self._planes(gs, rs, mirror)
        idx, p = [], []
        for k, (g, r) in enumerate(zip(gs, rs)):
            a, b = self.starts[g][r], self.starts[g][r + 1]
            idx.append(M.MIRROR_INDEX[self.idx[g][a:b]] if mirror[k] else self.idx[g][a:b])
            q = self.p[g][a:b]
            p.append(q / max(q.sum(), 1e-9))
        bi = np.repeat(np.arange(len(rows)), [len(x) for x in idx])
        z = np.array([self.z[g][r] for g, r in zip(gs, rs)], dtype=np.float32)
        return planes, bi, np.concatenate(idx), np.concatenate(p), wdl_targets(z)

    def value_rows(self, n, rng):
        """n value rows: (game, position) pairs, a game uniformly, then one of
        its positions uniformly."""
        gs = rng.integers(0, self.games, size=n)
        rs = (rng.random(n) * self.lengths[gs]).astype(np.int64)
        return gs, rs

    def value_batch(self, gs, rs, mirror):
        """-> planes tensor, WDL targets."""
        z = np.array([self.z[g][r] for g, r in zip(gs, rs)], dtype=np.float32)
        return self._planes(gs, rs, mirror), wdl_targets(z)
