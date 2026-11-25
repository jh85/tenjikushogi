#include "game.h"

#include <algorithm>

namespace tenjiku {

namespace {

const char* colorName(Color c) { return c == Sente ? "sente" : "gote"; }

Outcome winner(Color c) { return c == Sente ? Outcome::SenteWins : Outcome::GoteWins; }

const char* reasonToken(EndReason r) {
  switch (r) {
    case EndReason::RoyalCaptured: return "royal";
    case EndReason::RoyalBurned: return "burn";
    case EndReason::NoRoyals: return "noroyals";
    case EndReason::NoLegalMoves: return "nomoves";
    case EndReason::Repetition: return "repetition";
    case EndReason::PerpetualCheck: return "perpetual";
    case EndReason::None: break;
  }
  return "none";
}

}  // namespace

std::string describe(const Status& s) {
  const bool sente = s.outcome == Outcome::SenteWins;
  const std::string w = sente ? "sente" : "gote", l = sente ? "gote" : "sente";
  switch (s.reason) {
    case EndReason::None: return "ongoing";
    case EndReason::RoyalCaptured: return w + " wins (" + l + "'s last royal captured)";
    case EndReason::RoyalBurned: return w + " wins (" + l + " has no royal after burning)";
    case EndReason::NoRoyals: return "draw (neither side has a royal after burning)";
    case EndReason::NoLegalMoves: return w + " wins (" + l + " has no legal move)";
    case EndReason::Repetition: return "draw (fourfold repetition)";
    case EndReason::PerpetualCheck: return w + " wins (" + l + " gave perpetual check)";
  }
  return "?";
}

std::string statusToken(const Status& s) {
  if (s.outcome == Outcome::Ongoing) return "ongoing";
  if (s.outcome == Outcome::Draw) return std::string("draw ") + reasonToken(s.reason);
  return std::string("win ") + colorName(s.outcome == Outcome::SenteWins ? Sente : Gote) + " " +
         reasonToken(s.reason);
}

Game::Game(const Position& start) {
  history_.push_back(start);
  checked_.push_back(-1);
  seen_[start.key()].push_back(0);
}

bool Game::checkedAt(size_t i) const {
  if (checked_[i] < 0) checked_[i] = inCheck(history_[i], history_[i].sideToMove);
  return checked_[i] != 0;
}

Status Game::computeStatus() const {
  const Position& p = current();
  const int sente = p.royals(Sente), gote = p.royals(Gote);
  if (sente == 0 || gote == 0) {
    if (sente == 0 && gote == 0) return {Outcome::Draw, EndReason::NoRoyals};
    const Color w = sente ? Sente : Gote;
    // 9.1 if the last move's step 2 took the loser's last royal (the start
    // position of a game is counted as such); 9.2 otherwise.
    EndReason r = EndReason::RoyalCaptured;
    if (!moves_.empty()) {
      const Position& before = history_[history_.size() - 2];
      const Move& m = moves_.back();
      const Color loser = ~w;
      int taken = 0;
      if (m.to != m.from && before.board[m.to] && colorOf(before.board[m.to]) == loser &&
          info(before.board[m.to]).royal)
        ++taken;
      if (m.mid != kNoSquare && info(before.board[m.mid]).royal) ++taken;
      if (before.sideToMove != w || taken < before.royals(loser)) r = EndReason::RoyalBurned;
    }
    return {winner(w), r};
  }

  // 9.4: the current position occurs for the fourth time.
  const auto it = seen_.find(p.key());
  std::vector<size_t> occ;
  if (it != seen_.end())
    for (uint32_t i : it->second)
      if (history_[i].sameState(p)) occ.push_back(i);
  if (occ.size() >= 4) {
    const size_t first = occ[occ.size() - 4], last = history_.size() - 1;
    bool perpetual[2];
    for (Color c : {Sente, Gote}) {
      bool all = true;
      for (size_t i = first; i <= last && all; ++i)
        if (history_[i].sideToMove == c && !checkedAt(i)) all = false;
      perpetual[c] = all;
    }
    if (perpetual[Sente] && perpetual[Gote]) return {winner(p.sideToMove), EndReason::PerpetualCheck};
    if (perpetual[Sente]) return {winner(Sente), EndReason::PerpetualCheck};
    if (perpetual[Gote]) return {winner(Gote), EndReason::PerpetualCheck};
    return {Outcome::Draw, EndReason::Repetition};
  }

  // 9.3.
  if (rawLegal().empty()) return {winner(~p.sideToMove), EndReason::NoLegalMoves};
  return {};
}

Status Game::status() const {
  if (!statusValid_) {
    status_ = computeStatus();
    statusValid_ = true;
  }
  return status_;
}

const std::vector<Move>& Game::rawLegal() const {
  if (!legalValid_) {
    legal_ = generateLegal(current());
    legalValid_ = true;
  }
  return legal_;
}

const std::vector<Move>& Game::legalMoves() const {
  static const std::vector<Move> none;
  return status().outcome == Outcome::Ongoing ? rawLegal() : none;
}

bool Game::play(const Move& m) {
  if (status().outcome != Outcome::Ongoing) return false;
  const std::vector<Move>& legal = legalMoves();
  if (!std::binary_search(legal.begin(), legal.end(), m)) return false;
  playUnchecked(m);
  return true;
}

void Game::playUnchecked(const Move& m) {
  Position next = current();
  next.apply(m);
  seen_[next.key()].push_back(static_cast<uint32_t>(history_.size()));
  history_.push_back(next);
  checked_.push_back(-1);
  moves_.push_back(m);
  statusValid_ = legalValid_ = false;
}

Game playRandomGame(const Position& start, uint64_t seed, long maxPlies, bool& cutoff) {
  Rng derive(seed);
  RandomPlayer players[2] = {RandomPlayer(derive.next()), RandomPlayer(derive.next())};
  Game game(start);
  cutoff = false;
  while (game.status().outcome == Outcome::Ongoing) {
    if (maxPlies > 0 && static_cast<long>(game.plies()) >= maxPlies) {
      cutoff = true;
      break;
    }
    game.playUnchecked(players[game.current().sideToMove].choose(game.legalMoves()));
  }
  return game;
}

}  // namespace tenjiku
