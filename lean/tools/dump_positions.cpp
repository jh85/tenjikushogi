// Sample positions for the stage 5 cross-check: the dense generators of
// tests/positions.h (scatter, sparse, mateNet, burnNet) and positions from
// random games. Only the engine's position generators and SFEN writer are
// used; the moves are checked by both programs.
//
// Usage: dump_positions any|lower_only on|off SEED COUNT  -> "<kind> <sfen>" lines
#include <cstdio>
#include <cstdlib>
#include <string>

#include "game.h"
#include "notation.h"
#include "../../tests/positions.h"

using namespace tenjiku;

int main(int argc, char** argv) {
  if (argc != 5) return 2;
  setJumpCapture(std::string(argv[1]) == "any" ? JumpCapture::Any : JumpCapture::LowerOnly);
  setTetrarchFreeze(std::string(argv[2]) == "on");
  Rng rng(std::strtoull(argv[3], nullptr, 10));
  const int count = std::atoi(argv[4]);
  for (int i = 0; i < count; ++i) {
    std::printf("scatter %s\n", toSfen(test::scatter(rng)).c_str());
    std::printf("sparse %s\n", toSfen(test::sparse(rng)).c_str());
    std::printf("matenet %s\n", toSfen(test::mateNet(rng)).c_str());
    if (options().tetrarchFreeze) std::printf("burnnet %s\n", toSfen(test::burnNet(rng)).c_str());
  }
  // Random games from the initial position: every 10th position.
  Position start;
  parseSfen(kStartSfen, start);
  for (int g = 0; g < count / 4 + 1; ++g) {
    Game game(start);
    for (int ply = 0; ply < 600; ++ply) {
      if (ply % 10 == 0) std::printf("game %s\n", toSfen(game.current()).c_str());
      const auto& legal = game.legalMoves();
      if (legal.empty()) {
        std::printf("final %s\n", toSfen(game.current()).c_str());
        break;
      }
      game.playUnchecked(legal[rng.below(legal.size())]);
    }
  }
}
