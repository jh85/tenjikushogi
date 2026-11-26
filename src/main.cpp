// tenjiku: tenjiku dai shogi legal move generator, perft and random games.
//
//   tenjiku moves  [SFEN|startpos] [moves...] [--by-piece]   list legal moves
//   tenjiku perft  DEPTH [SFEN|startpos] [moves...] [--divide]
//   tenjiku show   [SFEN|startpos] [moves...]                 print a diagram
//   tenjiku play   [--seed N] [--games N] [--max-plies N] [--sfen SFEN]
//                  [--quiet] [--show]                         random vs random
//   tenjiku mate   [SFEN|startpos] [moves...] [--ply N] [--nodes N] [--pndn]
//                                                             mate search (BNS)
//   tenjiku batch                                             line protocol on stdin
//
// Any command also takes the rule options of RULES.md section 1:
//   --jump-capture any|lower_only   (default any)
//   --tetrarch-freeze on|off        (default on)
//
// See README.md and docs/FORMAT.md.

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "game.h"
#include "mate.h"
#include "notation.h"

using namespace tenjiku;

namespace {

[[noreturn]] void die(const std::string& msg) {
  std::cerr << "error: " << msg << "\n";
  std::exit(1);
}

Position parsePositionArg(const std::string& arg) {
  Position pos;
  std::string err;
  if (!parseSfen(arg == "startpos" ? kStartSfen : arg, pos, &err)) die("bad SFEN: " + err);
  return pos;
}

// Plays the moves from `start`, validating each; returns false with `err`.
bool playMoves(Position& pos, const std::vector<std::string>& moves, std::string& err) {
  for (const std::string& t : moves) {
    Move m;
    if (!parseUsi(t, m)) {
      err = "unparsable move " + t;
      return false;
    }
    if (!isLegal(pos, m)) {
      err = "illegal move " + t + " in " + toSfen(pos);
      return false;
    }
    pos.apply(m);
  }
  return true;
}

// Splits "SFEN|startpos [moves...]" style arguments. A SFEN given as one
// shell argument may contain spaces; it may also be split over up to four
// arguments if they look like SFEN fields.
void positionAndMoves(const std::vector<std::string>& args, size_t i, Position& pos,
                      std::vector<std::string>& moves) {
  std::string sfen = "startpos";
  if (i < args.size()) {
    sfen = args[i++];
    if (sfen != "startpos" && sfen.find(' ') == std::string::npos) {
      for (int f = 0; f < 3 && i < args.size(); ++f) {
        const std::string& a = args[i];
        Move m;
        if (f == 0 && a != "b" && a != "w") break;
        if (f > 0 && parseUsi(a, m)) break;
        sfen += " " + a;
        ++i;
      }
    }
  }
  pos = parsePositionArg(sfen);
  moves.assign(args.begin() + static_cast<long>(i), args.end());
}

Position positionFromArgs(const std::vector<std::string>& args, size_t i) {
  Position pos;
  std::vector<std::string> moves;
  positionAndMoves(args, i, pos, moves);
  std::string err;
  if (!playMoves(pos, moves, err)) die(err);
  return pos;
}

int cmdMoves(std::vector<std::string> args) {
  bool byPiece = false;
  for (auto it = args.begin(); it != args.end();) {
    if (*it == "--by-piece") {
      byPiece = true;
      it = args.erase(it);
    } else {
      ++it;
    }
  }
  const Position pos = positionFromArgs(args, 1);
  const std::vector<Move> legal = generateLegal(pos);
  std::cout << legal.size() << " legal moves (" << optionsSummary() << ")\n";
  if (byPiece) {
    std::map<std::string, int> count;
    for (const Move& m : legal) {
      const KindInfo& ki = info(pos.board[m.from]);
      ++count[ki.code + " " + ki.name];
    }
    for (const auto& [k, v] : count) std::cout << "  " << k << ": " << v << "\n";
    return 0;
  }
  for (const Move& m : legal) std::cout << moveToUsi(m) << "\n";
  return 0;
}

int cmdShow(const std::vector<std::string>& args) {
  const Position pos = positionFromArgs(args, 1);
  std::cout << diagram(pos) << "sfen " << toSfen(pos) << "\n"
            << generateLegal(pos).size() << " legal moves (" << optionsSummary() << ")\n";
  return 0;
}

int cmdPerft(const std::vector<std::string>& args) {
  if (args.size() < 2) die("usage: tenjiku perft DEPTH [SFEN|startpos] [moves...] [--divide]");
  const int depth = std::atoi(args[1].c_str());
  bool divide = false;
  std::vector<std::string> rest{"perft"};
  for (size_t i = 2; i < args.size(); ++i) {
    if (args[i] == "--divide") divide = true;
    else rest.push_back(args[i]);
  }
  const Position pos = positionFromArgs(rest, 1);
  const auto t0 = std::chrono::steady_clock::now();
  uint64_t total = 0;
  if (divide && depth >= 1) {
    for (const Move& m : generateLegal(pos)) {
      Position next = pos;
      next.apply(m);
      const uint64_t n = perft(next, depth - 1);
      std::cout << moveToUsi(m) << ": " << n << "\n";
      total += n;
    }
  } else {
    total = perft(pos, depth);
  }
  const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::cout << "perft " << depth << " = " << total << "  (" << optionsSummary() << ", " << sec
            << " s, " << static_cast<uint64_t>(total / (sec > 0 ? sec : 1e-9)) << " nodes/s)\n";
  return 0;
}

std::string joinMoves(const std::vector<Move>& moves) {
  std::string s;
  for (const Move& m : moves) s += (s.empty() ? "" : " ") + moveToUsi(m);
  return s;
}

// Random against random (stage 2). Game i of a run uses seed + i - 1.
int cmdPlay(const std::vector<std::string>& args) {
  uint64_t seed = 1;
  int games = 1;
  long maxPlies = 0;  // 0 = no limit
  bool quiet = false, show = false;
  std::string sfen = kStartSfen;
  for (size_t i = 1; i < args.size(); ++i) {
    const std::string& a = args[i];
    auto value = [&]() -> std::string {
      if (i + 1 >= args.size()) die("missing value for " + a);
      return args[++i];
    };
    if (a == "--seed") seed = std::strtoull(value().c_str(), nullptr, 10);
    else if (a == "--games") games = std::atoi(value().c_str());
    else if (a == "--max-plies") maxPlies = std::atol(value().c_str());
    else if (a == "--sfen") sfen = value();
    else if (a == "--quiet") quiet = true;
    else if (a == "--show") show = true;
    else die("unknown option " + a);
  }
  const Position start = parsePositionArg(sfen);
  std::map<std::string, int> tally;
  long totalPlies = 0;
  const auto t0 = std::chrono::steady_clock::now();
  for (int g = 0; g < games; ++g) {
    const uint64_t gameSeed = seed + static_cast<uint64_t>(g);
    bool cutoff = false;
    const Game game = playRandomGame(start, gameSeed, maxPlies, cutoff);
    const Status st = game.status();
    totalPlies += static_cast<long>(game.plies());
    ++tally[cutoff ? "cutoff" : statusToken(st)];
    std::cout << "game " << g + 1 << " seed " << gameSeed << ": "
              << (cutoff ? "cutoff (ply limit reached; an engine setting, not a game result)" : describe(st))
              << " after " << game.plies() << " plies\n";
    if (!quiet) {
      std::cout << "sfen " << toSfen(game.initial()) << "\n"
                << "moves " << joinMoves(game.moves()) << "\n"
                << "final " << toSfen(game.current()) << "\n";
    }
    if (show) std::cout << diagram(game.current());
  }
  if (games > 1) {
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::cout << "summary (" << optionsSummary() << "):";
    for (const auto& [k, v] : tally) std::cout << " [" << k << "] " << v;
    std::cout << "\n" << games << " games, " << totalPlies << " plies, " << sec << " s\n";
  }
  return 0;
}

const char* mateResultName(MateResult r) {
  return r == MateResult::kMate ? "mate" : r == MateResult::kNoMate ? "nomate" : "unknown";
}

// Why a result is kUnknown: "nodes" (node limit), "ply" (the search
// finished: no mate within the ply limit) or "over" (a side has no royal).
const char* unknownReason(const Position& pos, const MateAnswer& ans) {
  if (pos.royals(Sente) == 0 || pos.royals(Gote) == 0) return "over";
  return ans.nodeLimitReached ? "nodes" : "ply";
}

// Mate search (stage 3): the side to move attacks.
int cmdMate(const std::vector<std::string>& args) {
  int maxPly = 41;
  size_t nodes = 2000000;
  bool pndn = false;
  std::vector<std::string> rest{"mate"};
  for (size_t i = 1; i < args.size(); ++i) {
    const std::string& a = args[i];
    auto value = [&]() -> std::string {
      if (i + 1 >= args.size()) die("missing value for " + a);
      return args[++i];
    };
    if (a == "--ply") maxPly = std::atoi(value().c_str());
    else if (a == "--nodes") nodes = std::strtoull(value().c_str(), nullptr, 10);
    else if (a == "--pndn") pndn = true;
    else rest.push_back(a);
  }
  const Position pos = positionFromArgs(rest, 1);
  MateSolver solver;
  solver.setMaxPly(maxPly);
  solver.setPnDnArithmetic(pndn);
  const auto t0 = std::chrono::steady_clock::now();
  const MateAnswer ans = solver.solve(pos, nodes);
  const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::cout << mateResultName(ans.result);
  if (ans.result == MateResult::kMate) std::cout << " in " << ans.matePly << " plies: " << joinMoves(ans.pv);
  if (ans.result == MateResult::kUnknown) {
    const std::string why = unknownReason(pos, ans);
    std::cout << (why == "nodes"  ? " (node limit reached)"
                  : why == "ply" ? " (no mate within the ply limit; a longer one is not excluded)"
                                 : " (the game is over)");
  }
  std::cout << "\n(" << ans.nodes << " nodes, " << sec << " s, ply limit " << maxPly << ", "
            << (pndn ? "pn/dn" : "bns") << ", " << optionsSummary() << ")\n";
  return 0;
}

// Builds a game from a start position and moves, validating each move.
bool buildGame(const Position& start, const std::vector<std::string>& moves, Game& game,
               std::string& err) {
  Game g(start);
  for (const std::string& t : moves) {
    Move m;
    if (!parseUsi(t, m)) {
      err = "unparsable move " + t;
      return false;
    }
    if (!g.play(m)) {
      err = "illegal move " + t + " in " + toSfen(g.current()) +
            (g.status().outcome != Outcome::Ongoing ? " (game over)" : "");
      return false;
    }
  }
  game = std::move(g);
  return true;
}

// Line protocol for scripted use (tests, tools). One command per line:
//   position startpos [moves m1 m2 ...]
//   position sfen <board> [<b|w> [<order|-> [<n>]]] [moves m1 m2 ...]
//   legal        -> "legal m1 m2 ..."  (none once the game is over)
//   transitions  -> one "<move> <sfen after the move>" line per legal move,
//                   then "end"
//   sfen         -> "sfen <current position>"
//   status       -> "status ongoing|win <sente|gote> <reason>|draw <reason>"
//   move <move>  -> "ok" (or "error ...")
//   perft <d>    -> "perft <nodes>"
//   seed <n>     -> "ok"; seeds "go random"
//   go random    -> "bestmove <move>" or "bestmove none"
//   mate <ply> <nodes> -> "mate mate <pv...>", "mate nomate" or
//                         "mate unknown nodes|ply|over" (side to move attacks)
//   display      -> diagram
//   quit
int cmdBatch() {
  Game game(parsePositionArg("startpos"));
  Rng rng(1);
  std::string line;
  while (std::getline(std::cin, line)) {
    std::istringstream in(line);
    std::vector<std::string> tok;
    std::string t;
    while (in >> t) tok.push_back(t);
    if (tok.empty()) continue;
    const std::string& cmd = tok[0];
    if (cmd == "quit") break;
    if (cmd == "position") {
      size_t i = 1;
      std::string sfen;
      if (i < tok.size() && tok[i] == "startpos") {
        sfen = kStartSfen;
        ++i;
      } else if (i < tok.size() && tok[i] == "sfen") {
        ++i;
        while (i < tok.size() && tok[i] != "moves") sfen += (sfen.empty() ? "" : " ") + tok[i++];
      } else {
        std::cout << "error expected startpos or sfen" << std::endl;
        continue;
      }
      std::vector<std::string> moves;
      if (i < tok.size() && tok[i] == "moves")
        moves.assign(tok.begin() + static_cast<long>(i) + 1, tok.end());
      Position p;
      std::string err;
      if (!parseSfen(sfen, p, &err)) {
        std::cout << "error bad sfen: " << err << std::endl;
        continue;
      }
      if (!buildGame(p, moves, game, err)) std::cout << "error " << err << std::endl;
    } else if (cmd == "legal") {
      std::cout << "legal" << (game.legalMoves().empty() ? "" : " ") << joinMoves(game.legalMoves())
                << std::endl;
    } else if (cmd == "transitions") {
      std::string s;
      for (const Move& m : game.legalMoves()) {
        Position next = game.current();
        next.apply(m);
        s += moveToUsi(m) + " " + toSfen(next) + "\n";
      }
      std::cout << s << "end" << std::endl;
    } else if (cmd == "sfen") {
      std::cout << "sfen " << toSfen(game.current()) << std::endl;
    } else if (cmd == "status") {
      std::cout << "status " << statusToken(game.status()) << std::endl;
    } else if (cmd == "move" && tok.size() == 2) {
      Move m;
      if (!parseUsi(tok[1], m)) std::cout << "error unparsable move" << std::endl;
      else if (!game.play(m)) std::cout << "error illegal move" << std::endl;
      else std::cout << "ok" << std::endl;
    } else if (cmd == "perft" && tok.size() == 2) {
      std::cout << "perft " << perft(game.current(), std::atoi(tok[1].c_str())) << std::endl;
    } else if (cmd == "seed" && tok.size() == 2) {
      rng = Rng(std::strtoull(tok[1].c_str(), nullptr, 10));
      std::cout << "ok" << std::endl;
    } else if (cmd == "go" && tok.size() == 2 && tok[1] == "random") {
      const std::vector<Move>& legal = game.legalMoves();
      if (legal.empty()) std::cout << "bestmove none" << std::endl;
      else std::cout << "bestmove " << moveToUsi(legal[rng.below(legal.size())]) << std::endl;
    } else if (cmd == "mate" && tok.size() == 3) {
      MateSolver solver;
      solver.setMaxPly(std::atoi(tok[1].c_str()));
      const MateAnswer ans = solver.solve(game.current(), std::strtoull(tok[2].c_str(), nullptr, 10));
      std::cout << "mate " << mateResultName(ans.result) << (ans.pv.empty() ? "" : " ") << joinMoves(ans.pv)
                << (ans.result == MateResult::kUnknown ? std::string(" ") + unknownReason(game.current(), ans) : "")
                << std::endl;
    } else if (cmd == "display") {
      std::cout << diagram(game.current()) << std::flush;
    } else {
      std::cout << "error unknown command" << std::endl;
    }
  }
  return 0;
}

void usage() {
  std::cerr << "usage:\n"
               "  tenjiku moves  [SFEN|startpos] [moves...] [--by-piece]\n"
               "  tenjiku perft  DEPTH [SFEN|startpos] [moves...] [--divide]\n"
               "  tenjiku show   [SFEN|startpos] [moves...]\n"
               "  tenjiku play   [--seed N] [--games N] [--max-plies N] [--sfen SFEN] [--quiet] [--show]\n"
               "  tenjiku mate   [SFEN|startpos] [moves...] [--ply N] [--nodes N] [--pndn]\n"
               "  tenjiku batch  (line protocol on stdin, see docs/FORMAT.md)\n"
               "options: --jump-capture any|lower_only  --tetrarch-freeze on|off\n";
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> args;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--jump-capture") {
      JumpCapture j;
      if (i + 1 >= argc || !parseJumpCapture(argv[i + 1], j)) {
        std::cerr << "--jump-capture must be any or lower_only\n";
        return 2;
      }
      setJumpCapture(j);
      ++i;
      continue;
    }
    if (a == "--tetrarch-freeze") {
      bool on;
      if (i + 1 >= argc || !parseOnOff(argv[i + 1], on)) {
        std::cerr << "--tetrarch-freeze must be on or off\n";
        return 2;
      }
      setTetrarchFreeze(on);
      ++i;
      continue;
    }
    args.push_back(a);
  }
  if (args.empty()) {
    usage();
    return 2;
  }
  const std::string& cmd = args[0];
  if (cmd == "moves") return cmdMoves(args);
  if (cmd == "perft") return cmdPerft(args);
  if (cmd == "show") return cmdShow(args);
  if (cmd == "play") return cmdPlay(args);
  if (cmd == "mate") return cmdMate(args);
  if (cmd == "batch") return cmdBatch();
  usage();
  return 2;
}
