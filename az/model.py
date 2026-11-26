"""AlphaZero network for tenjiku shogi (PyTorch).

A residual CNN over the 16x16 board, sized for CPU inference (az/README.md,
"Design"). Inputs: the 148 planes of src/az/encode.h. Outputs:

  policy: logits for requested policy indices only (the legal moves). The
    from x to blocks are bilinear, q(from) . k(to) / 8, with separate q and
    k projections for normal and promoting moves; the two-step blocks are
    a 1x1 convolution with 128 channels (64 direction pairs, x2 for
    promotion), read at the from square.
  value: 3 WDL logits (win, draw, loss for the side to move).

Policy layout (163,840), as in src/az/encode.cpp:
  [0, 65536) from*256+to | [65536, 131072) the same, promoting |
  [131072, 147456) from*64+midDir*8+toDir | [147456, 163840) promoting.
"""

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F

FILES = RANKS = 16
BOARD = 256
NUM_PLANES = 148
BINARY_PLANES = NUM_PLANES - 1
PACKED_BYTES = (BINARY_PLANES * BOARD + 7) // 8      # 4,704
POLICY_MOVE = BOARD * BOARD                          # 65,536
POLICY_DOUBLE = BOARD * 64                           # 16,384
DOUBLE_BASE = 2 * POLICY_MOVE
POLICY_SIZE = 2 * POLICY_MOVE + 2 * POLICY_DOUBLE    # 163,840
KEY_DIM = 64
RULE_KEYS = ("jump_capture", "tetrarch_freeze")


class ResBlock(nn.Module):
    def __init__(self, c):
        super().__init__()
        self.c1 = nn.Conv2d(c, c, 3, padding=1, bias=False)
        self.b1 = nn.BatchNorm2d(c)
        self.c2 = nn.Conv2d(c, c, 3, padding=1, bias=False)
        self.b2 = nn.BatchNorm2d(c)

    def forward(self, x):
        return F.relu(x + self.b2(self.c2(F.relu(self.b1(self.c1(x))))))


class TenjikuNet(nn.Module):
    def __init__(self, channels=96, blocks=8):
        super().__init__()
        c = channels
        self.stem = nn.Sequential(nn.Conv2d(NUM_PLANES, c, 3, padding=1, bias=False),
                                  nn.BatchNorm2d(c), nn.ReLU())
        self.trunk = nn.Sequential(*[ResBlock(c) for _ in range(blocks)])
        self.q = nn.Conv2d(c, 2 * KEY_DIM, 1)
        self.k = nn.Conv2d(c, 2 * KEY_DIM, 1)
        self.dbl = nn.Sequential(nn.Conv2d(c, c, 1), nn.ReLU(), nn.Conv2d(c, 128, 1))
        self.v_conv = nn.Sequential(nn.Conv2d(c, 8, 1, bias=False), nn.BatchNorm2d(8), nn.ReLU())
        self.v_fc = nn.Sequential(nn.Linear(8 * BOARD, 128), nn.ReLU(), nn.Linear(128, 3))

    def forward(self, planes, batch_ids, indices):
        """planes (B, NUM_PLANES, 16, 16); batch_ids, indices: 1-D int64 tensors of
        the same length (a policy index of position batch_ids[j]).
        -> (logits for those indices, (B, 3) WDL logits)."""
        b = planes.shape[0]
        x = self.trunk(self.stem(planes))
        q = self.q(x).reshape(b, 2, KEY_DIM, BOARD)
        k = self.k(x).reshape(b, 2, KEY_DIM, BOARD)
        dbl = self.dbl(x).reshape(b, 128, BOARD)
        logits = torch.empty(indices.shape[0], dtype=q.dtype, device=q.device)
        single = indices < DOUBLE_BASE
        if single.any():
            i = indices[single]
            bi = batch_ids[single]
            promo = (i >= POLICY_MOVE).long()
            j = i % POLICY_MOVE
            qf = q[bi, promo, :, j // BOARD]
            kt = k[bi, promo, :, j % BOARD]
            logits[single] = (qf * kt).sum(-1) / 8.0
        double = ~single
        if double.any():
            d = indices[double] - DOUBLE_BASE
            bi = batch_ids[double]
            promo = (d >= POLICY_DOUBLE).long()
            d = d % POLICY_DOUBLE
            logits[double] = dbl[bi, promo * 64 + d % 64, d // 64]
        v = self.v_fc(self.v_conv(x).reshape(b, 8 * BOARD))
        return logits, v


def net_config(state):
    cfg = state.get("config", {}) if isinstance(state, dict) else {}
    return dict(channels=cfg.get("channels", 96), blocks=cfg.get("blocks", 8))


def rules_of(state):
    """The rule options a checkpoint was trained under ({} if none)."""
    return dict(state.get("rules", {})) if isinstance(state, dict) else {}


def unpack(packed, progress):
    """packed: uint8 array (B, PACKED_BYTES); progress: (B,) -> float32
    tensor (B, NUM_PLANES, 16, 16)."""
    rows = np.asarray(packed, dtype=np.uint8).reshape(-1, PACKED_BYTES)
    b = rows.shape[0]
    bits = np.unpackbits(rows, axis=1)[:, :BINARY_PLANES * BOARD]
    planes = np.empty((b, NUM_PLANES, RANKS, FILES), dtype=np.float32)
    planes[:, :BINARY_PLANES] = bits.reshape(b, BINARY_PLANES, RANKS, FILES)
    planes[:, BINARY_PLANES] = np.asarray(progress, dtype=np.float32)[:, None, None]
    return torch.from_numpy(planes)


# ---- left-right mirror (all piece moves are left-right symmetric) ----

_DX = [-1, 0, 1, -1, 1, -1, 0, 1]
_DY = [-1, -1, -1, 0, 0, 1, 1, 1]
_MIRROR_DIR = [[(-_DX[i], _DY[i]) == (_DX[j], _DY[j]) for j in range(8)].index(True) for i in range(8)]


def mirror_square(s):
    return (s // FILES) * FILES + (FILES - 1 - s % FILES)


def _mirror_table():
    sq = np.array([mirror_square(s) for s in range(BOARD)], dtype=np.int64)
    t = np.empty(POLICY_SIZE, dtype=np.int64)
    i = np.arange(POLICY_MOVE)
    for base in (0, POLICY_MOVE):
        t[base + i] = base + sq[i // BOARD] * BOARD + sq[i % BOARD]
    d = np.arange(POLICY_DOUBLE)
    md, td = (d % 64) // 8, d % 8
    mdir = np.array(_MIRROR_DIR)
    for base in (DOUBLE_BASE, DOUBLE_BASE + POLICY_DOUBLE):
        t[base + d] = base + sq[d // 64] * 64 + mdir[md] * 8 + mdir[td]
    return t


MIRROR_INDEX = _mirror_table()
