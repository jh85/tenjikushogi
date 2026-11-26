// AlphaZero-style MCTS (PUCT) for tenjiku shogi.
//
// Follows daishogi src/az/mcts.h (itself chushogi's): dlshogi/JHBR3
// conventions, c_init + log-scaled c_base, FPU for unvisited edges (parent
// Q minus a reduction over the visited policy mass), virtual loss for
// batched leaf collection, root Dirichlet noise for self-play.
//
// Values are win probabilities in [0, 1] (a draw counts 1/2) from the view
// of the side to move at each node. Edge statistics (n, w) are in the
// parent's view.
//
// Exact in-tree terminals, from the rules (RULES.md sections 9 and 10):
//  * the game is over: a side without a royal (9.1, 9.2; neither = draw),
//    no legal move (9.3, loss);
//  * the side to move can win at once (canWinAtOnce): win;
//  * the side to move is mated (isMated, section 10): every move loses at
//    once or lets the opponent win at once: loss;
//  * the ply cap (an engine setting): draw.
// Repetition is scored as a draw on the first recurrence inside the tree
// (daishogi's early cutoff); perpetual check is not told apart there. The
// game loop adjudicates the real game exactly (tenjiku::Game).
//
// At the root every legal move is classified first: a move after which the
// opponent is mated or has no royal (a win at once or a mate in one) is
// played without search; moves after which the opponent can win at once,
// or that lose at once, are never searched, chosen or given policy-target
// mass, unless every move is such a loss.

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <random>
#include <vector>

#include "../mate.h"
#include "../position.h"
#include "encode.h"

namespace az {

struct Evaluator {
  virtual ~Evaluator() = default;
  // Batch-evaluates canonical positions. planes: n * kNumPlanes * kBoard
  // floats; indices[i] = the policy indices wanted for position i. Fills
  // logits[i][j] for indices[i][j] and wdl (n * 3 raw logits).
  virtual void evaluate(int n, const float* planes, const std::vector<std::vector<int>>& indices,
                        std::vector<std::vector<float>>& logits, float* wdl) = 0;
};

struct MctsConfig {
  int sims = 128;
  int batchSize = 16;
  float cInit = 1.25f;
  float cBase = 19652.f;
  float cInitRoot = 1.25f;
  float cBaseRoot = 19652.f;
  float fpuReduction = 0.27f;
  float fpuReductionRoot = 0.0f;
  float dirichletEps = 0.25f;
  float dirichletAlpha = 0.05f;      // about 10 / (typical number of legal moves)
  float rootPolicyTemperature = 1.f;  // softmax(logits / T) at the root, before noise
  bool rootNoise = true;              // self-play on; matches off
  int maxPlyCap = kPlyCap;            // draw cap, plies from the game start
  // Root mate solver (src/mate.h): before searching, solve the root with
  // this node budget up to rootMatePly plies, cut so that the line ends
  // before the cap; a proven mate whose line reaches no fourth occurrence
  // is played at once. 0 = off.
  size_t rootMateNodes = 0;
  int rootMatePly = 7;
  const std::atomic<bool>* stop = nullptr;  // checked between batches
};

struct Edge {
  tenjiku::Move move;
  int32_t policyIndex = -1;  // canonical frame (the root's frame)
  int32_t child = -1;        // arena index; -1 until first visited
  float prior = 0.f;
  int32_t n = 0;
  float w = 0.f;  // backed-up value sum, parent (mover) view
  int32_t inflight = 0;
};

struct Node {
  std::vector<Edge> edges;
  int8_t terminal = -1;    // -1 none; 0 side to move loses; 1 wins; 2 draw
  bool evaluated = false;  // edges and leafValue filled
  bool excludedAtRoot = false;  // root child that loses at once (see top)
  float leafValue = 0.5f;  // net or terminal value, side to move's view
  std::array<float, 3> wdl{{0.f, 1.f, 0.f}};
  int32_t visits = 0;
};

struct SearchResult {
  tenjiku::Move bestMove;
  // Policy target over every legal root move (zeros included), so that the
  // trainer knows the legal set: (policy index, probability).
  std::vector<std::pair<int, float>> policy;
  float rootQ = 0.5f;
  float rootValue = 0.5f;
  int32_t rootVisits = 0;
  bool immediateWin = false;  // a root move wins at once or mates in one
  bool provenMate = false;    // the root mate solver found a mate
  int mateLength = 0;
  int excludedMoves = 0;      // root moves that lose at once
  bool allLose = false;       // every root move loses at once
  uint64_t mateNodes = 0;
};

class Mcts {
 public:
  explicit Mcts(MctsConfig cfg = {});

  // Runs cfg.sims playouts from `root` (canonical frame: Sente to move).
  // rootFlipped: the real game position is root.flipped(). gameHashes:
  // gameKey() of all earlier positions of the real game; gamePly: plies
  // already played.
  SearchResult search(const tenjiku::Position& root, bool rootFlipped,
                      const std::vector<uint64_t>& gameHashes, int gamePly, Evaluator& eval,
                      std::mt19937_64& rng);

  // Root moves (canonical frame) that the next search() must not search
  // or choose, as for moves that lose at once (the evaluation's mate
  // filter, selfplay.h). Ignored if it would leave no move that does not
  // lose at once.
  std::vector<tenjiku::Move> rootForbidden;

 private:
  struct Descent {
    std::vector<std::pair<int, int>> path;  // (node, edge) from the root
    tenjiku::Position pos;                  // position at the leaf
    std::vector<uint64_t> hashPath;         // in-tree keys (real frame)
    int leaf = -1;
    bool needsEval = false;
    float value = 0.5f;  // terminal value if !needsEval
  };

  int newNode();
  void fillNode(int nodeIdx, const tenjiku::Position& pos, const std::vector<tenjiku::Move>& legal,
                const std::vector<int>& indices, const std::vector<float>& logits, const float* wdl);
  Descent descend();
  void backup(const Descent& d);
  void runBatch(Evaluator& eval);
  int pickChild(int nodeIdx, bool isRoot) const;
  uint64_t realKey(const tenjiku::Position& pos) const;
  bool rootMate(tenjiku::MateAnswer& out);

  MctsConfig cfg_;
  std::unique_ptr<tenjiku::MateSolver> mate_;
  std::deque<Node> arena_;
  int root_ = -1;
  tenjiku::Position rootPos_;
  bool rootFlipped_ = false;
  uint64_t rootKey_ = 0;
  std::vector<uint64_t> gameHashes_;
  int gamePly_ = 0;
};

// Repetition key in the real game's frame: board, side to move and (with
// freezing on) the seniority order, as for rule 9.4.
inline uint64_t gameKey(const tenjiku::Position& pos) { return pos.key(); }

// Exact value of a position for the side to move, from the rules alone:
// -1 not decided; 0 loses (no royal, no legal move, mated); 1 wins (the
// opponent has no royal, or a move wins at once); 2 draw (neither side
// has a royal).
int exactResult(const tenjiku::Position& pos);

// Policy index of a move of `pos` (real frame) in the canonical frame.
inline int canonicalIndex(const tenjiku::Position& pos, const tenjiku::Move& m) {
  return moveToIndex(pos.sideToMove == tenjiku::Gote ? tenjiku::flipMove(m) : m);
}

}  // namespace az
