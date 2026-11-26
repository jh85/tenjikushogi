// Random test positions shared by the self-consistency programs.

#pragma once

#include <vector>

#include "game.h"

namespace tenjiku::test {

// A random dense position: a window of 5x5 to 12x12 squares packed with
// pieces, half of them tetrarchs, fire demons, generals and lion-types;
// 0-2 royals per side; a random seniority order.
inline Position scatter(Rng& rng) {
  static const Kind special[] = {Tetrarch, Tetrarch, ChariotSoldier, FireDemon, FireDemon,
                                 PromBuffalo, WaterBuffalo, ViceGeneral, GreatGeneral,
                                 BishopGeneral, RookGeneral, PromFalcon, PromEagle,
                                 PromBishopGen, PromRookGen, Lion, LionHawk, PromKirin,
                                 PromLion, FreeEagle, PromFreeKing, HornedFalcon, SoaringEagle,
                                 PromHorse, PromDragon, Kirin, Phoenix, Knight, Pawn, King,
                                 CrownPrince, DrunkElephant};
  Position p;
  p.board.fill(0);
  const int w = 5 + static_cast<int>(rng.below(8));  // window width/height
  const int x0 = static_cast<int>(rng.below(kFiles - w + 1)), y0 = static_cast<int>(rng.below(kRanks - w + 1));
  auto randomSquare = [&](bool window) {
    while (true) {
      const int s = window ? makeSq(x0 + static_cast<int>(rng.below(w)), y0 + static_cast<int>(rng.below(w)))
                           : static_cast<int>(rng.below(kSquares));
      if (!p.board[s]) return s;
    }
  };
  for (Color c : {Sente, Gote}) {
    const int r = static_cast<int>(rng.below(4));
    if (r != 3) p.board[randomSquare(rng.below(2))] = makePiece(King, c);
    if (r >= 2) p.board[randomSquare(rng.below(2))] = makePiece(CrownPrince, c);
  }
  const int n = 4 + static_cast<int>(rng.below(w * w * 3 / 4));
  for (int i = 0; i < n; ++i) {
    const Kind k = rng.below(2) ? special[rng.below(sizeof special / sizeof special[0])]
                                : static_cast<Kind>(rng.below(KindCount));
    p.board[randomSquare(true)] = makePiece(k, rng.below(2) ? Sente : Gote);
  }
  p.sideToMove = rng.below(2) ? Sente : Gote;
  if (options().tetrarchFreeze) {
    std::vector<int> t;
    for (int s = 0; s < kSquares; ++s)
      if (p.board[s] && info(p.board[s]).tetrarch) t.push_back(s);
    for (size_t i = t.size(); i > 1; --i) std::swap(t[i - 1], t[rng.below(i)]);
    for (int s : t) p.order[p.orderLen++] = static_cast<uint8_t>(s);
  }
  return p;
}

// A sparse random position: one or two royals per side and a few strong
// pieces, placed anywhere.
inline Position sparse(Rng& rng) {
  static const Kind kinds[] = {Lion,       Rook,       FireDemon,  Tetrarch,  GreatGeneral, HornedFalcon,
                               FreeEagle,  ViceGeneral, Pawn,      Dog,       BishopGeneral, RookGeneral,
                               LionHawk,   SoaringEagle, WaterBuffalo, Knight, Lance,       Iron};
  Position p;
  p.board.fill(0);
  auto place = [&](Kind k, Color c) {
    for (;;) {
      const int s = static_cast<int>(rng.below(kSquares));
      if (p.board[s]) continue;
      p.board[s] = makePiece(k, c);
      return s;
    }
  };
  std::vector<int> tetrarchs;
  for (Color c : {Sente, Gote}) {
    place(King, c);
    if (rng.below(4) == 0) place(CrownPrince, c);
    const int n = 1 + static_cast<int>(rng.below(4));
    for (int i = 0; i < n; ++i) {
      const Kind k = kinds[rng.below(sizeof kinds / sizeof kinds[0])];
      const int s = place(k, c);
      if (info(k).tetrarch) tetrarchs.push_back(s);
    }
  }
  if (options().tetrarchFreeze) {
    for (size_t i = tetrarchs.size(); i > 1; --i) std::swap(tetrarchs[i - 1], tetrarchs[rng.below(i)]);
    for (int s : tetrarchs) p.order[p.orderLen++] = static_cast<uint8_t>(s);
  }
  p.sideToMove = rng.below(2) ? Gote : Sente;
  return p;
}

// A random mating net: the defender's king on or near an edge with a few
// of its own pieces around it (sometimes a crown prince), two to four strong attacking pieces within
// five squares, the attacker's king far away. The attacker is to move and
// cannot take the king at once (the caller checks that if it matters).
inline Position mateNet(Rng& rng) {
  static const Kind attackers[] = {Rook,        Lion,         FireDemon,   Tetrarch,     GreatGeneral,
                                   ViceGeneral, RookGeneral,  BishopGeneral, PromDragon, PromHorse,
                                   FreeEagle,   LionHawk,     HornedFalcon,  SoaringEagle, Gold,
                                   Silver,      PromBuffalo,  DragonKing,   Phoenix,      Kirin};
  static const Kind defenders[] = {Pawn, Gold, Silver, Copper, Iron, Leopard, BlindTiger, Dog,
                                   Rook, Bishop, DrunkElephant, FireDemon, Lion};
  Position p;
  p.board.fill(0);
  const Color a = rng.below(2) ? Gote : Sente, d = ~a;
  // The defender's king within two ranks of its own back rank or a side edge.
  int kx = static_cast<int>(rng.below(kFiles)), ky = static_cast<int>(rng.below(3));
  if (rng.below(2)) {
    kx = rng.below(2) ? static_cast<int>(rng.below(2)) : kFiles - 1 - static_cast<int>(rng.below(2));
    ky = static_cast<int>(rng.below(kRanks / 2));
  }
  if (d == Sente) ky = kRanks - 1 - ky;  // Sente's back rank is p
  const int king = makeSq(kx, ky);
  p.board[king] = makePiece(King, d);
  auto near = [&](int radius) {
    for (;;) {
      const int x = kx + static_cast<int>(rng.below(2 * radius + 1)) - radius;
      const int y = ky + static_cast<int>(rng.below(2 * radius + 1)) - radius;
      if (!onBoard(x, y) || p.board[makeSq(x, y)]) continue;
      return makeSq(x, y);
    }
  };
  std::vector<int> tetrarchs;
  const int nd = static_cast<int>(rng.below(5));
  for (int i = 0; i < nd; ++i) {
    const Kind k = defenders[rng.below(sizeof defenders / sizeof defenders[0])];
    const int s = near(rng.below(3) ? 1 : 3);
    p.board[s] = makePiece(k, d);
  }
  // Sometimes a second royal (section 10: in check only if one move would
  // remove both).
  if (rng.below(4) == 0) p.board[near(2)] = makePiece(CrownPrince, d);
  const int na = 2 + static_cast<int>(rng.below(3));
  for (int i = 0; i < na; ++i) {
    const Kind k = attackers[rng.below(sizeof attackers / sizeof attackers[0])];
    const int s = near(5);
    p.board[s] = makePiece(k, a);
    if (info(k).tetrarch) tetrarchs.push_back(s);
  }
  // The attacker's king: on the far side of the board.
  for (;;) {
    const int s = static_cast<int>(rng.below(kSquares));
    if (p.board[s] || dist(s, king) < 9) continue;
    p.board[s] = makePiece(King, a);
    break;
  }
  if (options().tetrarchFreeze)
    for (int s : tetrarchs) p.order[p.orderLen++] = static_cast<uint8_t>(s);
  p.sideToMove = a;
  return p;
}

// A random burning net (for tetrarch_freeze = on): each king stands next to
// an enemy fire demon that the king's own tetrarch freezes, so that moving
// or taking a tetrarch can burn one king or both (the draw of 9.2); a few
// more pieces, sometimes a crown prince next to a king, in a 10x10 window.
inline Position burnNet(Rng& rng) {
  static const Kind extras[] = {Tetrarch, FireDemon, ChariotSoldier, Rook,        Lion,   Pawn,
                                Gold,     PromBuffalo, ViceGeneral,  Bishop,      Silver, CrownPrince};
  Position p;
  p.board.fill(0);
  const int x0 = static_cast<int>(rng.below(kFiles - 9)), y0 = static_cast<int>(rng.below(kRanks - 9));
  auto inWindow = [&]() {
    for (;;) {
      const int s = makeSq(x0 + static_cast<int>(rng.below(10)), y0 + static_cast<int>(rng.below(10)));
      if (!p.board[s]) return s;
    }
  };
  auto nextTo = [&](int s) {  // a random empty neighbour, or -1
    std::vector<int> e;
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx) {
        const int x = sqX(s) + dx, y = sqY(s) + dy;
        if ((dx || dy) && onBoard(x, y) && !p.board[makeSq(x, y)]) e.push_back(makeSq(x, y));
      }
    return e.empty() ? -1 : e[rng.below(e.size())];
  };
  for (Color c : {Sente, Gote}) {
    const int k = inWindow();
    p.board[k] = makePiece(King, c);
    if (rng.below(3) == 0) {
      const int cp = nextTo(k);
      if (cp >= 0) p.board[cp] = makePiece(CrownPrince, c);
    }
    const int f = nextTo(k);
    if (f < 0) continue;
    p.board[f] = makePiece(FireDemon, ~c);
    const int t = nextTo(f);
    if (t >= 0) p.board[t] = makePiece(Tetrarch, c);
  }
  const int n = 1 + static_cast<int>(rng.below(4));
  for (int i = 0; i < n; ++i)
    p.board[inWindow()] = makePiece(extras[rng.below(sizeof extras / sizeof extras[0])], rng.below(2) ? Sente : Gote);
  p.sideToMove = rng.below(2) ? Sente : Gote;
  if (options().tetrarchFreeze) {
    std::vector<int> t;
    for (int s = 0; s < kSquares; ++s)
      if (p.board[s] && info(p.board[s]).tetrarch) t.push_back(s);
    for (size_t i = t.size(); i > 1; --i) std::swap(t[i - 1], t[rng.below(i)]);
    for (int s : t) p.order[p.orderLen++] = static_cast<uint8_t>(s);
  }
  return p;
}

}  // namespace tenjiku::test
