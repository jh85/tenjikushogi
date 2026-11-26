// AlphaZero self-play game loop and record writing.
//
// Follows daishogi src/az/selfplay.h. A game is played from an initial
// SFEN; each ply runs MCTS on the canonical position and plays a move
// sampled from the visit distribution (for the first `tempPlies` plies, or
// throughout with tempPlies = -1; the most visited move otherwise). With
// playout cap randomization only a share of the moves get the full search
// and get a policy target; the others are recorded for the value only
// (recordFast). The game is adjudicated by tenjiku::Game (sections 9 and
// 10) plus the engine's ply cap (a draw).
//
// Records are JSON: the rule options, the settings, the initial SFEN, the
// USI moves, the result and the samples (packed planes, the policy target
// over all legal moves or none for a fast search ("full": false), the root
// value, z).
//
// Mate filter (evaluation only, mateFilterNodes > 0): a chosen move after
// which the opponent has a mate within mateFilterPly plies (src/mate.h,
// proven within the node budget) is forbidden and the search is run again
// without it, until the chosen move is not proven to allow a mate. If every
// move that does not lose at once allows one, the first choice is played.

#pragma once

#include <string>
#include <vector>

#include "../position.h"
#include "mcts.h"

namespace az {

struct Sample {
  int ply = 0;
  int stm = 0;                        // 0 = Sente, 1 = Gote (real frame)
  std::vector<uint8_t> packedPlanes;  // binary planes
  float progress = 0.f;
  bool full = true;  // full search: the policy target is valid
  std::vector<std::pair<int32_t, float>> policy;  // empty unless full
  float rootQ = 0.5f;
  float z = 0.5f;  // result from stm's view, filled at the end
};

struct SelfplayConfig {
  int sims = 128;
  int batchSize = 16;
  int tempPlies = -1;  // -1: sample throughout
  float fullSearchProb = 1.f;
  int fastSims = 32;
  uint64_t seed = 1;
  bool recordSamples = true;  // false for evaluation games
  bool recordFast = true;     // also record fast-search positions (value only)
  size_t mateFilterNodes = 0;  // 0: off
  int mateFilterPly = 3;
  MctsConfig mcts;
};

struct GameRecord {
  SelfplayConfig cfg;
  std::string initialSfen, finalSfen;
  std::vector<std::string> moves;  // USI, real frame
  std::vector<Sample> samples;
  int result = 0;      // 1 Sente wins, -1 Gote wins, 0 draw
  std::string reason;  // royal | burn | noroyals | nomoves | repetition | perpetual | plycap
  int immediateWins = 0, rootMates = 0;
  uint64_t mateNodes = 0;
  // Mate filter: moves checked, moves where the first choice was forbidden,
  // moves where every candidate allowed a mate.
  int filterChecks = 0, filterChanged = 0, filterAllUnsafe = 0;
};

tenjiku::Move selectSelfplayMove(const SearchResult& search, int tempPlies, int ply, std::mt19937_64& rng);

GameRecord playGame(const std::string& initialSfen, const SelfplayConfig& cfg, Evaluator& eval);

void writeGameRecord(const GameRecord& rec, const std::string& path);

// Uniform policy, even value (tests and smoke runs without a net).
struct UniformEval : Evaluator {
  void evaluate(int n, const float* planes, const std::vector<std::vector<int>>& indices,
                std::vector<std::vector<float>>& logits, float* wdl) override;
};

}  // namespace az
