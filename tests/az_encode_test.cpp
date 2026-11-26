// Stage 4 encoding and search checks (src/az):
//   - every legal move along random games maps to a policy index in range,
//     distinct within the legal set, and back to the same move;
//   - the canonical index of a Gote move is that of the flipped move;
//   - encodePlanes of the mirrored position is the file-reversed encoding,
//     and the mirrored move has the file-reversed index (left-right
//     augmentation in az/buffer.py relies on both);
//   - flipping a Gote position gives Sente to move and the same royals;
//   - packPlanes keeps every binary plane bit and returns the progress plane;
//   - exactResult agrees with the rules on terminal positions of random
//     games, and MCTS with a uniform net returns a policy over all legal
//     moves that sums to 1, plays an at-once win when one exists, and never
//     chooses or gives mass to a forbidden root move (Mcts::rootForbidden).
// Run under both jump_capture settings (tetrarch_freeze on and off).

#include <algorithm>
#include <cstdio>
#include <random>
#include <set>
#include <vector>

#include "az/encode.h"
#include "az/mcts.h"
#include "az/selfplay.h"
#include "check.h"
#include "game.h"
#include "mate.h"
#include "movegen.h"
#include "notation.h"

using namespace tenjiku;

namespace {

int withOrder = 0;  // positions with two or more tetrarchs
int forbidden = 0;  // searches with forbidden root moves

int mirrorDir(int d) {
  static const int dx[8] = {-1, 0, 1, -1, 1, -1, 0, 1}, dy[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
  for (int j = 0; j < 8; ++j)
    if (dx[j] == -dx[d] && dy[j] == dy[d]) return j;
  return -1;
}

// The mirror of a policy index, computed from the layout (as az/model.py).
int mirrorIndex(int idx) {
  if (idx < az::kDoubleBase) {
    const int base = idx >= az::kPolicyMove ? az::kPolicyMove : 0, j = idx - base;
    return base + mirrorSquare(j / az::kBoard) * az::kBoard + mirrorSquare(j % az::kBoard);
  }
  const int d0 = idx - az::kDoubleBase;
  const int base = d0 >= az::kPolicyDouble ? az::kPolicyDouble : 0, d = d0 - base;
  return az::kDoubleBase + base + mirrorSquare(d / 64) * 64 + mirrorDir((d % 64) / 8) * 8 + mirrorDir(d % 8);
}

void checkPosition(const Position& pos, int ply) {
  const std::vector<Move> legal = generateLegal(pos);
  std::set<int> seen;
  for (const Move& m : legal) {
    const int idx = az::moveToIndex(m);
    CHECK(idx >= 0 && idx < az::kPolicySize);
    CHECK(az::indexToMove(idx) == m);
    CHECK(seen.insert(idx).second);
    const int c = az::canonicalIndex(pos, m);
    CHECK(c == (pos.sideToMove == Gote ? az::moveToIndex(flipMove(m)) : idx));
    CHECK(az::moveToIndex(mirrorMove(m)) == mirrorIndex(idx));
  }
  // Planes of the mirrored position = file-reversed planes.
  std::vector<float> a(az::kNumPlanes * az::kBoard), b(a.size());
  const int reps = ply % 3;
  az::encodePlanes(pos, reps, ply, a.data());
  az::encodePlanes(pos.mirrored(), reps, ply, b.data());
  bool same = true;
  for (int p = 0; p < az::kNumPlanes; ++p)
    for (int s = 0; s < az::kBoard; ++s) same &= a[p * az::kBoard + s] == b[p * az::kBoard + mirrorSquare(s)];
  CHECK(same);
  // The mirrored position has the mirrored legal moves.
  std::set<int> mirrored;
  for (const Move& m : generateLegal(pos.mirrored())) mirrored.insert(az::moveToIndex(m));
  std::set<int> expect;
  for (int i : seen) expect.insert(mirrorIndex(i));
  CHECK(mirrored == expect);
  // Packing.
  std::vector<uint8_t> packed(az::kPackedBytes);
  const float progress = az::packPlanes(a.data(), packed.data());
  CHECK(progress == a[az::kBinaryPlanes * az::kBoard]);
  bool bits = true;
  for (int i = 0; i < az::kBinaryPlanes * az::kBoard; ++i)
    bits &= ((packed[i / 8] >> (7 - i % 8)) & 1) == (a[i] != 0.f);
  CHECK(bits);
  // Rule planes.
  CHECK(a[az::kJumpAnyPlane * az::kBoard] == (options().jumpCapture == JumpCapture::Any ? 1.f : 0.f));
  CHECK(a[az::kFreezeOnPlane * az::kBoard] == (options().tetrarchFreeze ? 1.f : 0.f));
  // Seniority planes: exactly the order, rank by rank; every tetrarch on
  // the board is in it (freezing on), and nothing is set with freezing off.
  {
    int tetrarchs = 0;
    for (int s = 0; s < az::kBoard; ++s) tetrarchs += pos.board[s] && kindOf(pos.board[s]) == Kind::Tetrarch;
    CHECK(pos.orderLen <= az::kSeniorityRanks);
    CHECK(pos.orderLen == (options().tetrarchFreeze ? tetrarchs : 0));
    bool exact = true;
    int set = 0;
    for (int r = 0; r < az::kSeniorityRanks; ++r)
      for (int s = 0; s < az::kBoard; ++s) {
        const bool on = a[(az::kSeniorityPlane + r) * az::kBoard + s] != 0.f;
        set += on;
        exact &= on == (r < pos.orderLen && pos.order[r] == s);
      }
    CHECK(exact && set == pos.orderLen);
    if (pos.orderLen >= 2) {
      // Two positions that differ only in seniority encode differently.
      Position q = pos;
      std::swap(q.order[0], q.order[1]);
      az::encodePlanes(q, reps, ply, b.data());
      CHECK(a != b);
      ++withOrder;
    }
  }
  // Canonical frame.
  if (pos.sideToMove == Gote) {
    const Position f = pos.flipped();
    CHECK(f.sideToMove == Sente);
    CHECK(f.royals(Sente) == pos.royals(Gote) && f.royals(Gote) == pos.royals(Sente));
    std::vector<float> e(a.size());
    az::encodePosition(pos, reps, ply, e.data());
    az::encodePlanes(f, reps, ply, b.data());
    CHECK(e == b);
  }
}

}  // namespace

int main() {
  int positions = 0, terminals = 0, wins = 0;
  for (int opt = 0; opt < 4; ++opt) {
    setJumpCapture(opt & 1 ? JumpCapture::LowerOnly : JumpCapture::Any);
    setTetrarchFreeze(!(opt & 2));
    std::mt19937_64 rng(100 + opt);
    for (int g = 0; g < 12; ++g) {
      Position start;
      parseSfen(kStartSfen, start);
      Game game(start);
      for (int ply = 0; ply < 400; ++ply) {
        const Position& pos = game.current();
        if (ply % 7 == 0 || ply < 4) {
          checkPosition(pos, ply);
          ++positions;
        }
        // exactResult against the game's adjudication.
        const Status st = game.status();
        const int t = az::exactResult(pos);
        if (st.outcome != Outcome::Ongoing) {
          ++terminals;
          const bool moverWon = (st.outcome == Outcome::SenteWins) == (pos.sideToMove == Sente);
          if (st.outcome == Outcome::Draw) CHECK(t == 2 || t == -1);  // repetition draws are not exact
          else CHECK(t == (moverWon ? 1 : 0));
          break;
        }
        CHECK(t != 2);
        if (t == 1) CHECK(canWinAtOnce(pos));
        if (t == 0) CHECK(generateLegal(pos).empty() || isMated(pos));
        // A uniform MCTS on the canonical position.
        if (ply % 25 == 3) {
          const bool flip = pos.sideToMove == Gote;
          az::MctsConfig cfg;
          cfg.sims = 32;
          cfg.batchSize = 8;
          az::Mcts mcts(cfg);
          az::UniformEval ev;
          const az::SearchResult r = mcts.search(flip ? pos.flipped() : pos, flip, {}, ply, ev, rng);
          const Position canon = flip ? pos.flipped() : pos;
          const std::vector<Move> legal = generateLegal(canon);
          CHECK(r.policy.size() == legal.size());
          float sum = 0.f;
          for (size_t i = 0; i < legal.size(); ++i) {
            CHECK(r.policy[i].first == az::moveToIndex(legal[i]));
            sum += r.policy[i].second;
          }
          CHECK(sum > 0.999f && sum < 1.001f);
          CHECK(std::find(legal.begin(), legal.end(), r.bestMove) != legal.end());
          // Forbidden root moves are neither chosen nor given target mass.
          if (!r.immediateWin && !r.allLose && legal.size() > 2) {
            az::Mcts m2(cfg);
            std::vector<Move> forbid;
            size_t notLosing = 0;  // the search keeps one of these
            for (const Move& m : legal) {
              Position c = canon;
              c.apply(m);
              notLosing += az::exactResult(c) != 1;
            }
            for (size_t i = 0; i < legal.size() && forbid.size() + 1 < notLosing && forbid.size() < legal.size() / 2;
                 i += 2) {
              Position c = canon;
              c.apply(legal[i]);
              if (az::exactResult(c) < 0) forbid.push_back(legal[i]);
            }
            m2.rootForbidden = forbid;
            const az::SearchResult f = m2.search(canon, flip, {}, ply, ev, rng);
            CHECK(std::find(forbid.begin(), forbid.end(), f.bestMove) == forbid.end());
            for (size_t i = 0; i < legal.size(); ++i)
              if (std::find(forbid.begin(), forbid.end(), legal[i]) != forbid.end()) CHECK(f.policy[i].second == 0.f);
            ++forbidden;
          }
          if (canWinAtOnce(canon)) {
            ++wins;
            CHECK(r.immediateWin);
            Position c = canon;
            c.apply(r.bestMove);
            CHECK(c.royals(Gote) == 0 || az::exactResult(c) == 0);
          }
        }
        const std::vector<Move> legal = generateLegal(pos);
        game.playUnchecked(legal[rng() % legal.size()]);
      }
    }
  }
  std::printf("az_encode_test: %d positions (%d with 2+ tetrarchs), %d terminals, %d at-once wins, "
              "%d searches with forbidden moves, %d checks, %d failures\n",
              positions, withOrder, terminals, wins, forbidden, test::checks, test::failures);
  return test::failures ? 1 : 0;
}
