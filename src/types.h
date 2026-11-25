// Tenjiku dai shogi (天竺大将棋, 16x16) core types, rule options and the
// piece table. The rules are those of RULES.md (normative); section numbers
// in comments refer to it.
//
// Board coordinates (same convention as ../daishogi, extended to 16x16):
//   square index = y * 16 + x
//   x = file index   (file 1 -> 0 ... file 16 -> 15); file 1 is on Sente's
//                    right
//   y = rank index   (rank a -> 0 ... rank p -> 15); rank a is Gote's back
//                    rank (the top of the diagram)
// A square is written <file number><rank letter>, e.g. Sente's king starts
// on 9p and Gote's on 8a.
//
// Movement vectors are written from Sente's point of view: dy = -1 is
// forward (towards rank a), dx = +1 is Sente's left (towards higher file
// numbers). Gote's vectors are the point reflection (dx, dy) -> (-dx, -dy).

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace tenjiku {

enum Color : uint8_t { Sente = 0, Gote = 1 };
inline Color operator~(Color c) { return c == Sente ? Gote : Sente; }

// ---- Rule options (section 1) ----
// Process-wide, like the rule switches of ../daishogi: set once at startup
// (the binaries' --jump-capture / --tetrarch-freeze options).
enum class JumpCapture : uint8_t { Any = 0, LowerOnly = 1 };
struct Options {
  JumpCapture jumpCapture = JumpCapture::Any;
  bool tetrarchFreeze = true;
};
extern Options gOptions;
inline const Options& options() { return gOptions; }
inline void setJumpCapture(JumpCapture j) { gOptions.jumpCapture = j; }
inline void setTetrarchFreeze(bool on) { gOptions.tetrarchFreeze = on; }
bool parseJumpCapture(const std::string& s, JumpCapture& out);  // any|lower_only
bool parseOnOff(const std::string& s, bool& out);               // on|off
const char* jumpCaptureName(JumpCapture j);
std::string optionsSummary();  // "jump_capture=any tetrarch_freeze=on"

// ---- Piece kinds (section 3) ----
// 0..35 are the 36 unpromoted kinds in the order of table 3.2, 36..65 the
// promoted kinds in the same order of origin. A promoted kind remembers its
// origin: +RO (moves as a dragon king) is not DK.
enum Kind : uint8_t {
  King = 0, DrunkElephant, Gold, Silver, Copper, Iron, Leopard, BlindTiger,
  Knight, Lance, ReverseChariot, Pawn, Dog, Kirin, Phoenix, SideMover,
  VerticalMover, Bishop, Rook, DragonHorse, DragonKing, FreeKing,
  SideSoldier, VerticalSoldier, ChariotSoldier, WaterBuffalo, HornedFalcon,
  SoaringEagle, Lion, LionHawk, FreeEagle, BishopGeneral, RookGeneral,
  ViceGeneral, GreatGeneral, FireDemon,
  // promoted kinds: "+" and the origin's code in SFEN
  CrownPrince,     // +DE  royal
  PromGold,        // +GO  rook
  PromSilver,      // +SI  vertical mover
  PromCopper,      // +CO  side mover
  PromIron,        // +IR  vertical soldier
  PromLeopard,     // +FL  bishop
  FlyingStag,      // +BT
  PromKnight,      // +KN  side soldier
  WhiteHorse,      // +LA
  Whale,           // +RC
  Tokin,           // +PA  gold
  MultiGeneral,    // +DO
  PromKirin,       // +KR  lion
  PromPhoenix,     // +PH  free king
  FreeBoar,        // +SM
  FlyingOx,        // +VM
  PromBishop,      // +BI  dragon horse
  PromRook,        // +RO  dragon king
  PromHorse,       // +DH  horned falcon
  PromDragon,      // +DK  soaring eagle
  PromFreeKing,    // +FK  free eagle
  PromSideSoldier, // +SS  water buffalo
  PromVertSoldier, // +VS  chariot soldier
  Tetrarch,        // +CH  heavenly tetrarch
  PromBuffalo,     // +WB  fire demon
  PromFalcon,      // +HF  bishop general
  PromEagle,       // +SE  rook general
  PromLion,        // +LI  lion hawk
  PromBishopGen,   // +BG  vice general
  PromRookGen,     // +RG  great general
  KindCount
};
constexpr int kUnpromotedKinds = 36;

constexpr int kFiles = 16;
constexpr int kRanks = 16;
constexpr int kSquares = kFiles * kRanks;
constexpr int kNoSquare = -1;
constexpr int kPromotionRanks = 5;

inline int sqX(int sq) { return sq % kFiles; }
inline int sqY(int sq) { return sq / kFiles; }
inline int makeSq(int x, int y) { return y * kFiles + x; }
inline bool onBoard(int x, int y) {
  return 0 <= x && x < kFiles && 0 <= y && y < kRanks;
}
// Chebyshev distance.
inline int dist(int a, int b) {
  int dx = sqX(a) - sqX(b); if (dx < 0) dx = -dx;
  int dy = sqY(a) - sqY(b); if (dy < 0) dy = -dy;
  return dx > dy ? dx : dy;
}
// Promotion zone (section 8): ranks a-e for Sente, l-p for Gote.
inline bool inZone(int sq, Color c) {
  return c == Sente ? sqY(sq) < kPromotionRanks : sqY(sq) >= kRanks - kPromotionRanks;
}

// Piece id stored on the board: 0 = empty, otherwise (kind << 1 | color) + 1.
using Piece = uint8_t;
inline Piece makePiece(Kind k, Color c) {
  return static_cast<Piece>(((static_cast<int>(k) << 1) | c) + 1);
}
inline Kind kindOf(Piece p) { return static_cast<Kind>((p - 1) >> 1); }
inline Color colorOf(Piece p) { return static_cast<Color>((p - 1) & 1); }

struct Dir { int8_t dx, dy; };
// A slide; limit 0 = unlimited, 2 = slide2 (section 4).
struct Ray { int8_t dx, dy, limit; };

// Movement of a kind. A piece chooses exactly one of its movements per turn
// (section 4); the generator emits the union, each written form once.
struct Movement {
  std::vector<Dir> steps;      // steps and leaps: the target square only
  std::vector<Ray> rays;       // slides and slide2
  std::vector<Dir> jumpRays;   // jump-slides (7.1)
  std::vector<Dir> lionLines;  // lion lines (6.2)
  bool lion = false;           // lion move (6.1)
  bool eagle = false;          // diagonal double step and leaps (6.3)
  bool area = false;           // area move (7.2)
  bool tetrarch = false;       // heavenly tetrarch move (7.4)
};

struct KindInfo {
  std::string code;   // SFEN code without color, e.g. "KN", "+DH"
  std::string name;   // English name of the piece (promoted: what it moves as)
  std::string kanji;
  Movement move;
  int promotesTo = -1;  // promoted kind, or -1
  int base = -1;        // for promoted kinds: the unpromoted kind
  bool royal = false;   // king, crown prince (section 9)
  bool fire = false;    // fire demon (7.3)
  bool tetrarch = false;
  int jumpRank = 0;     // 7.1
};

const std::array<KindInfo, KindCount>& kindTable();
inline const KindInfo& info(Kind k) { return kindTable()[k]; }
inline const KindInfo& info(Piece p) { return kindTable()[kindOf(p)]; }

// A move in the written form of section 11.2: <from><to>, or
// <from><mid><to> for a lion-type capture on the first square followed by
// a second step (to == from: igui). to == from with no mid is a pass.
struct Move {
  int16_t from = kNoSquare;
  int16_t mid = kNoSquare;
  int16_t to = kNoSquare;
  bool promote = false;
  bool operator==(const Move& o) const {
    return from == o.from && mid == o.mid && to == o.to && promote == o.promote;
  }
  bool operator!=(const Move& o) const { return !(*this == o); }
  bool operator<(const Move& o) const {
    if (from != o.from) return from < o.from;
    if (mid != o.mid) return mid < o.mid;
    if (to != o.to) return to < o.to;
    return promote < o.promote;
  }
};

}  // namespace tenjiku
