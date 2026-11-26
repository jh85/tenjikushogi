// tenjiku-az: the AlphaZero self-play worker and match player (line
// protocol on stdin). Follows daishogi src/az/main.cpp.
//
// Usage: tenjiku-az [--jump-capture any|lower_only] [--tetrarch-freeze on|off]
// then commands, one per line:
//
//   selfplay --games N --out DIR [--seed K] [--sims S] [--batch B]
//            [--temp-plies T] [--root-policy-temp X] [--alpha A]
//            [--full-prob F --fast-sims N] [--mate-nodes N] [--ply-cap N]
//            [--eval uniform|pipe] [--port P] [--noise 0|1] [--record 0|1]
//            [--record-fast 0|1] [--mate-filter-nodes N [--mate-filter-ply P]]
//            -> "game <i>: <plies> plies, <reason>, result <r>" per game
//   position startpos | position sfen <4 fields> [moves <usi>...]  -> "ok"
//   seed <n>                                  reseed the match RNG -> "ok"
//   eval-server --port N                      connect -> "ok"
//   go az [--sims N] [--batch B] [--eval uniform|pipe] [--mate-nodes N]
//         [--print-policy 1]                  -> "bestmove <usi>" | "bestmove none";
//                                             with --print-policy first "policy <usi> <visit share> ..." 
//   encode                                    the 148 planes of the position
//   legal-index                               legal moves as canonical indices
//   move-index <usi>...                       canonical move -> index
//   index-move <idx>...                       index -> canonical move
//   quit

#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "../game.h"
#include "../notation.h"
#include "encode.h"
#include "eval_client.h"
#include "selfplay.h"

using namespace tenjiku;

namespace {

[[noreturn]] void fatal(const std::string& msg) {
  std::fprintf(stderr, "error: %s\n", msg.c_str());
  std::exit(1);
}

}  // namespace

int run(int argc, char** argv);

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {
    fatal(e.what());
  }
}

int run(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--jump-capture" && i + 1 < argc) {
      JumpCapture j;
      if (!parseJumpCapture(argv[++i], j)) fatal("--jump-capture must be any or lower_only");
      setJumpCapture(j);
    } else if (a == "--tetrarch-freeze" && i + 1 < argc) {
      const std::string v = argv[++i];
      if (v != "on" && v != "off") fatal("--tetrarch-freeze must be on or off");
      setTetrarchFreeze(v == "on");
    } else {
      fatal("unknown argument " + a + " (only --jump-capture, --tetrarch-freeze)");
    }
  }
  Position start;
  parseSfen(kStartSfen, start);
  Game game(start);
  std::vector<uint64_t> hashes;  // keys of the positions before the current one
  std::unique_ptr<az::PipeEval> pipe;
  std::mt19937_64 rng(0xC0FFEE);
  std::string line;
  while (std::getline(std::cin, line)) {
    std::istringstream iss(line);
    std::vector<std::string> tok;
    for (std::string t; iss >> t;) tok.push_back(t);
    if (tok.empty()) continue;
    const Position& pos = game.current();
    if (tok[0] == "quit") break;
    if (tok[0] == "selfplay") {
      int games = 1, port = 51589;
      std::string evalKind = "uniform", out = "az/data/games";
      az::SelfplayConfig cfg;
      for (size_t i = 1; i + 1 < tok.size(); i += 2) {
        const std::string& k = tok[i];
        const std::string& v = tok[i + 1];
        if (k == "--games") games = std::stoi(v);
        else if (k == "--sims") cfg.sims = std::stoi(v);
        else if (k == "--batch") cfg.batchSize = std::stoi(v);
        else if (k == "--temp-plies") cfg.tempPlies = std::stoi(v);
        else if (k == "--seed") cfg.seed = std::stoull(v);
        else if (k == "--out") out = v;
        else if (k == "--eval") evalKind = v;
        else if (k == "--port") port = std::stoi(v);
        else if (k == "--root-policy-temp") cfg.mcts.rootPolicyTemperature = std::stof(v);
        else if (k == "--alpha") cfg.mcts.dirichletAlpha = std::stof(v);
        else if (k == "--full-prob") cfg.fullSearchProb = std::stof(v);
        else if (k == "--fast-sims") cfg.fastSims = std::stoi(v);
        else if (k == "--mate-nodes") cfg.mcts.rootMateNodes = std::stoull(v);
        else if (k == "--ply-cap") cfg.mcts.maxPlyCap = std::stoi(v);
        else if (k == "--noise") cfg.mcts.rootNoise = v != "0";
        else if (k == "--record") cfg.recordSamples = v != "0";
        else if (k == "--record-fast") cfg.recordFast = v != "0";
        else if (k == "--mate-filter-nodes") cfg.mateFilterNodes = std::stoull(v);
        else if (k == "--mate-filter-ply") cfg.mateFilterPly = std::stoi(v);
        else fatal("unknown selfplay option " + k);
      }
      if (cfg.tempPlies < -1) fatal("--temp-plies must be -1 or nonnegative");
      if (cfg.sims <= 0 || cfg.batchSize <= 0 || cfg.fastSims <= 0) fatal("sims and batch must be positive");
      if (!(cfg.fullSearchProb > 0.f && cfg.fullSearchProb <= 1.f)) fatal("--full-prob must be in (0, 1]");
      if (cfg.mcts.maxPlyCap <= 0 || cfg.mcts.maxPlyCap > az::kPlyCap) fatal("--ply-cap must be in 1..1000");
      cfg.mcts.sims = cfg.sims;
      cfg.mcts.batchSize = cfg.batchSize;
      if (std::system(("mkdir -p '" + out + "'").c_str()) != 0) fatal("mkdir failed");
      az::UniformEval uniform;
      std::unique_ptr<az::PipeEval> sp;
      if (evalKind == "pipe") sp = std::make_unique<az::PipeEval>(static_cast<uint16_t>(port));
      else if (evalKind != "uniform") fatal("--eval must be uniform or pipe");
      az::Evaluator& ev = sp ? static_cast<az::Evaluator&>(*sp) : uniform;
      for (int g = 0; g < games; ++g) {
        az::SelfplayConfig gc = cfg;
        gc.seed = cfg.seed + static_cast<uint64_t>(g);
        const az::GameRecord rec = az::playGame(kStartSfen, gc, ev);
        char name[512];
        std::snprintf(name, sizeof(name), "%s/game_%ld_%04d.json", out.c_str(), static_cast<long>(::getpid()), g);
        az::writeGameRecord(rec, name);
        std::cout << "game " << g << ": " << rec.moves.size() << " plies, " << rec.reason << ", result "
                  << rec.result << "\n"
                  << std::flush;
      }
    } else if (tok[0] == "position") {
      size_t i = 1;
      std::string sfen;
      if (i < tok.size() && tok[i] == "startpos") {
        sfen = kStartSfen;
        ++i;
      } else if (i < tok.size() && tok[i] == "sfen") {
        for (++i; i < tok.size() && tok[i] != "moves"; ++i) sfen += (sfen.empty() ? "" : " ") + tok[i];
      } else {
        fatal("expected: position startpos|sfen ...");
      }
      Position p;
      std::string err;
      if (!parseSfen(sfen, p, &err)) fatal("bad SFEN: " + err);
      game = Game(p);
      hashes.clear();
      if (i < tok.size()) {
        if (tok[i] != "moves") fatal("expected: moves");
        for (++i; i < tok.size(); ++i) {
          Move m;
          if (!parseUsi(tok[i], m)) fatal("bad move " + tok[i]);
          hashes.push_back(az::gameKey(game.current()));
          if (!game.play(m)) fatal("illegal move " + tok[i]);
        }
      }
      std::cout << "ok\n" << std::flush;
    } else if (tok[0] == "seed") {
      if (tok.size() != 2) fatal("expected: seed <n>");
      rng.seed(std::stoull(tok[1]));
      std::cout << "ok\n" << std::flush;
    } else if (tok[0] == "eval-server") {
      int port = 51589;
      for (size_t i = 1; i + 1 < tok.size(); i += 2)
        if (tok[i] == "--port") port = std::stoi(tok[i + 1]);
      pipe = std::make_unique<az::PipeEval>(static_cast<uint16_t>(port));
      std::cout << "ok\n" << std::flush;
    } else if (tok[0] == "go") {
      if (tok.size() < 2 || tok[1] != "az") fatal("expected: go az ...");
      az::MctsConfig mc;
      mc.rootNoise = false;
      std::string evalKind = "pipe";
      bool printPolicy = false;
      for (size_t i = 2; i + 1 < tok.size(); i += 2) {
        if (tok[i] == "--sims") mc.sims = std::stoi(tok[i + 1]);
        else if (tok[i] == "--batch") mc.batchSize = std::stoi(tok[i + 1]);
        else if (tok[i] == "--eval") evalKind = tok[i + 1];
        else if (tok[i] == "--mate-nodes") mc.rootMateNodes = std::stoull(tok[i + 1]);
        else if (tok[i] == "--print-policy") printPolicy = tok[i + 1] != "0";
        else fatal("unknown go option " + tok[i]);
      }
      az::UniformEval uniform;
      if (evalKind == "pipe" && !pipe) fatal("go az needs eval-server first");
      az::Evaluator& ev = evalKind == "uniform" ? static_cast<az::Evaluator&>(uniform) : *pipe;
      if (game.status().outcome != Outcome::Ongoing) {
        std::cout << "bestmove none\n" << std::flush;
        continue;
      }
      const bool flip = pos.sideToMove == Gote;
      az::Mcts mcts(mc);
      const az::SearchResult res =
          mcts.search(flip ? pos.flipped() : pos, flip, hashes, static_cast<int>(game.plies()), ev, rng);
      if (res.policy.empty()) {
        std::cout << "bestmove none\n" << std::flush;
        continue;
      }
      if (printPolicy) {
        std::cout << "policy";
        for (const auto& kv : res.policy) {
          const Move m = az::indexToMove(kv.first);
          std::cout << ' ' << moveToUsi(flip ? flipMove(m) : m) << ' ' << kv.second;
        }
        std::cout << "\n";
      }
      std::cout << "bestmove " << moveToUsi(flip ? flipMove(res.bestMove) : res.bestMove) << "\n" << std::flush;
    } else if (tok[0] == "encode") {
      std::vector<float> planes(az::kNumPlanes * az::kBoard);
      const int reps = static_cast<int>(std::count(hashes.begin(), hashes.end(), az::gameKey(pos)));
      az::encodePosition(pos, reps, static_cast<int>(game.plies()), planes.data());
      std::cout << "planes";
      for (float v : planes) std::cout << ' ' << v;
      std::cout << "\n" << std::flush;
    } else if (tok[0] == "legal-index") {
      std::cout << "legal-index";
      for (const Move& m : generateLegal(pos)) std::cout << ' ' << az::canonicalIndex(pos, m);
      std::cout << "\n" << std::flush;
    } else if (tok[0] == "move-index") {
      std::cout << "move-index";
      for (size_t i = 1; i < tok.size(); ++i) {
        Move m;
        if (!parseUsi(tok[i], m)) fatal("bad move " + tok[i]);
        std::cout << ' ' << az::moveToIndex(m);
      }
      std::cout << "\n" << std::flush;
    } else if (tok[0] == "index-move") {
      std::cout << "index-move";
      for (size_t i = 1; i < tok.size(); ++i) {
        const int idx = std::stoi(tok[i]);
        if (idx < 0 || idx >= az::kPolicySize) fatal("bad index");
        std::cout << ' ' << moveToUsi(az::indexToMove(idx));
      }
      std::cout << "\n" << std::flush;
    } else {
      fatal("unknown command " + tok[0]);
    }
  }
  return 0;
}
