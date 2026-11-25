#include "types.h"

namespace tenjiku {

Options gOptions;

bool parseJumpCapture(const std::string& s, JumpCapture& out) {
  if (s == "any") out = JumpCapture::Any;
  else if (s == "lower_only") out = JumpCapture::LowerOnly;
  else return false;
  return true;
}

bool parseOnOff(const std::string& s, bool& out) {
  if (s == "on") out = true;
  else if (s == "off") out = false;
  else return false;
  return true;
}

const char* jumpCaptureName(JumpCapture j) {
  return j == JumpCapture::LowerOnly ? "lower_only" : "any";
}

std::string optionsSummary() {
  return std::string("jump_capture=") + jumpCaptureName(options().jumpCapture) +
         " tetrarch_freeze=" + (options().tetrarchFreeze ? "on" : "off");
}

namespace {

// Directions, Sente's point of view (types.h).
constexpr Dir F{0, -1}, B{0, 1}, L{1, 0}, R{-1, 0};
constexpr Dir FL{1, -1}, FR{-1, -1}, BL{1, 1}, BR{-1, 1};
const std::vector<Dir> kAll8{F, B, L, R, FL, FR, BL, BR};
const std::vector<Dir> kOrth{F, B, L, R};
const std::vector<Dir> kDiag{FL, FR, BL, BR};

Ray ray(Dir d, int limit = 0) { return Ray{d.dx, d.dy, static_cast<int8_t>(limit)}; }
std::vector<Ray> rays(const std::vector<Dir>& ds, int limit = 0) {
  std::vector<Ray> r;
  for (Dir d : ds) r.push_back(ray(d, limit));
  return r;
}
std::vector<Dir> cat(std::vector<Dir> a, const std::vector<Dir>& b) {
  a.insert(a.end(), b.begin(), b.end());
  return a;
}
std::vector<Ray> cat(std::vector<Ray> a, const std::vector<Ray>& b) {
  a.insert(a.end(), b.begin(), b.end());
  return a;
}
Movement steps(std::vector<Dir> s) { Movement m; m.steps = std::move(s); return m; }
Movement slides(std::vector<Ray> r) { Movement m; m.rays = std::move(r); return m; }

// Movement of each unpromoted kind (table 3.2), indexed by Kind 0..35, plus
// the seven movements that occur only on promoted pieces (table 3.3).
struct Movements {
  std::array<Movement, kUnpromotedKinds> base;
  Movement multiGeneral, whiteHorse, whale, flyingStag, freeBoar, flyingOx, tetrarch;

  Movements() {
    base[King] = steps(kAll8);
    base[DrunkElephant] = steps({F, L, R, FL, FR, BL, BR});
    base[Gold] = steps({F, B, L, R, FL, FR});
    base[Silver] = steps({F, FL, FR, BL, BR});
    base[Copper] = steps({F, FL, FR, B});
    base[Iron] = steps({F, FL, FR});
    base[Leopard] = steps({F, B, FL, FR, BL, BR});
    base[BlindTiger] = steps({B, L, R, FL, FR, BL, BR});
    base[Knight] = steps({{1, -2}, {-1, -2}});
    base[Lance] = slides({ray(F)});
    base[ReverseChariot] = slides({ray(F), ray(B)});
    base[Pawn] = steps({F});
    base[Dog] = steps({F, BL, BR});
    base[Kirin] = steps(cat(kDiag, {{0, -2}, {0, 2}, {2, 0}, {-2, 0}}));
    base[Phoenix] = steps(cat(kOrth, {{2, -2}, {-2, -2}, {2, 2}, {-2, 2}}));
    base[SideMover] = slides({ray(L), ray(R)});
    base[SideMover].steps = {F, B};
    base[VerticalMover] = slides({ray(F), ray(B)});
    base[VerticalMover].steps = {L, R};
    base[Bishop] = slides(rays(kDiag));
    base[Rook] = slides(rays(kOrth));
    base[DragonHorse] = slides(rays(kDiag));
    base[DragonHorse].steps = kOrth;
    base[DragonKing] = slides(rays(kOrth));
    base[DragonKing].steps = kDiag;
    base[FreeKing] = slides(rays(kAll8));
    base[SideSoldier] = slides({ray(L), ray(R), ray(F, 2)});
    base[SideSoldier].steps = {B};
    base[VerticalSoldier] = slides({ray(F), ray(L, 2), ray(R, 2)});
    base[VerticalSoldier].steps = {B};
    base[ChariotSoldier] = slides(cat(rays({F, B}), cat(rays(kDiag), {ray(L, 2), ray(R, 2)})));
    base[WaterBuffalo] = slides(cat(rays({L, R}), cat(rays(kDiag), {ray(F, 2), ray(B, 2)})));
    base[HornedFalcon] = slides(rays({B, L, R, FL, FR, BL, BR}));
    base[HornedFalcon].lionLines = {F};
    base[SoaringEagle] = slides(rays({F, B, L, R, BL, BR}));
    base[SoaringEagle].lionLines = {FL, FR};
    base[Lion].lion = true;
    base[LionHawk].lion = true;
    base[LionHawk].rays = rays(kDiag);
    base[FreeEagle] = slides(rays(kAll8));
    base[FreeEagle].eagle = true;
    base[BishopGeneral].jumpRays = kDiag;
    base[RookGeneral].jumpRays = kOrth;
    base[ViceGeneral].jumpRays = kDiag;
    base[ViceGeneral].area = true;
    base[GreatGeneral].jumpRays = kAll8;
    base[FireDemon] = slides(rays({L, R, FL, FR, BL, BR}));
    base[FireDemon].area = true;

    multiGeneral = slides(rays({F, BL, BR}));
    whiteHorse = slides(rays({F, B, FL, FR}));
    whale = slides(rays({F, B, BL, BR}));
    flyingStag = slides(rays({F, B}));
    flyingStag.steps = {L, R, FL, FR, BL, BR};
    freeBoar = slides(rays({L, R, FL, FR, BL, BR}));
    flyingOx = slides(rays({F, B, FL, FR, BL, BR}));
    tetrarch.tetrarch = true;
  }
};

std::array<KindInfo, KindCount> buildTable() {
  const Movements mv;
  std::array<KindInfo, KindCount> t;
  // code, name, kanji, promoted kind, promoted name, promoted kanji, and the
  // promoted piece's movement as an unpromoted kind (-1: own movement).
  struct Row {
    Kind kind; const char* code; const char* name; const char* kanji;
    int promoted; const char* pname; const char* pkanji; int pmoves;
  };
  constexpr int none = -1;
  const Row rows[] = {
      {King, "KI", "king", "玉将", none, "", "", none},
      {DrunkElephant, "DE", "drunk elephant", "酔象", CrownPrince, "crown prince", "太子", King},
      {Gold, "GO", "gold general", "金将", PromGold, "rook", "飛車", Rook},
      {Silver, "SI", "silver general", "銀将", PromSilver, "vertical mover", "竪行", VerticalMover},
      {Copper, "CO", "copper general", "銅将", PromCopper, "side mover", "横行", SideMover},
      {Iron, "IR", "iron general", "鉄将", PromIron, "vertical soldier", "竪兵", VerticalSoldier},
      {Leopard, "FL", "ferocious leopard", "猛豹", PromLeopard, "bishop", "角行", Bishop},
      {BlindTiger, "BT", "blind tiger", "盲虎", FlyingStag, "flying stag", "飛鹿", none},
      {Knight, "KN", "knight", "桂馬", PromKnight, "side soldier", "横兵", SideSoldier},
      {Lance, "LA", "lance", "香車", WhiteHorse, "white horse", "白駒", none},
      {ReverseChariot, "RC", "reverse chariot", "反車", Whale, "whale", "鯨鯢", none},
      {Pawn, "PA", "pawn", "歩兵", Tokin, "gold general", "と金", Gold},
      {Dog, "DO", "dog", "犬", MultiGeneral, "multi general", "雑将", none},
      {Kirin, "KR", "kirin", "麒麟", PromKirin, "lion", "獅子", Lion},
      {Phoenix, "PH", "phoenix", "鳳凰", PromPhoenix, "free king", "奔王", FreeKing},
      {SideMover, "SM", "side mover", "横行", FreeBoar, "free boar", "奔猪", none},
      {VerticalMover, "VM", "vertical mover", "竪行", FlyingOx, "flying ox", "飛牛", none},
      {Bishop, "BI", "bishop", "角行", PromBishop, "dragon horse", "龍馬", DragonHorse},
      {Rook, "RO", "rook", "飛車", PromRook, "dragon king", "龍王", DragonKing},
      {DragonHorse, "DH", "dragon horse", "龍馬", PromHorse, "horned falcon", "角鷹", HornedFalcon},
      {DragonKing, "DK", "dragon king", "龍王", PromDragon, "soaring eagle", "飛鷲", SoaringEagle},
      {FreeKing, "FK", "free king", "奔王", PromFreeKing, "free eagle", "奔鷲", FreeEagle},
      {SideSoldier, "SS", "side soldier", "横兵", PromSideSoldier, "water buffalo", "水牛", WaterBuffalo},
      {VerticalSoldier, "VS", "vertical soldier", "竪兵", PromVertSoldier, "chariot soldier", "車兵", ChariotSoldier},
      {ChariotSoldier, "CH", "chariot soldier", "車兵", Tetrarch, "heavenly tetrarch", "四天王", none},
      {WaterBuffalo, "WB", "water buffalo", "水牛", PromBuffalo, "fire demon", "火鬼", FireDemon},
      {HornedFalcon, "HF", "horned falcon", "角鷹", PromFalcon, "bishop general", "角将", BishopGeneral},
      {SoaringEagle, "SE", "soaring eagle", "飛鷲", PromEagle, "rook general", "飛将", RookGeneral},
      {Lion, "LI", "lion", "獅子", PromLion, "lion hawk", "獅鷹", LionHawk},
      {LionHawk, "LH", "lion hawk", "獅鷹", none, "", "", none},
      {FreeEagle, "FE", "free eagle", "奔鷲", none, "", "", none},
      {BishopGeneral, "BG", "bishop general", "角将", PromBishopGen, "vice general", "副将", ViceGeneral},
      {RookGeneral, "RG", "rook general", "飛将", PromRookGen, "great general", "大将", GreatGeneral},
      {ViceGeneral, "VG", "vice general", "副将", none, "", "", none},
      {GreatGeneral, "GG", "great general", "大将", none, "", "", none},
      {FireDemon, "FI", "fire demon", "火鬼", none, "", "", none},
  };
  auto special = [&](Kind k) -> const Movement& {
    switch (k) {
      case MultiGeneral: return mv.multiGeneral;
      case WhiteHorse: return mv.whiteHorse;
      case Whale: return mv.whale;
      case FlyingStag: return mv.flyingStag;
      case FreeBoar: return mv.freeBoar;
      case FlyingOx: return mv.flyingOx;
      default: return mv.tetrarch;
    }
  };
  // Special properties follow the movement (3.3): royalty, jump rank,
  // burning, freezing.
  auto properties = [](KindInfo& i, int movesAs) {
    i.royal = movesAs == King;
    i.fire = movesAs == FireDemon;
    i.jumpRank = movesAs == King ? 4
               : movesAs == GreatGeneral ? 3
               : movesAs == ViceGeneral ? 2
               : (movesAs == RookGeneral || movesAs == BishopGeneral) ? 1 : 0;
  };
  for (const Row& r : rows) {
    KindInfo& i = t[r.kind];
    i.code = r.code;
    i.name = r.name;
    i.kanji = r.kanji;
    i.move = mv.base[r.kind];
    i.promotesTo = r.promoted;
    properties(i, r.kind);
    if (r.kind == King) i.royal = true;  // (also set by properties)
    if (r.promoted < 0) continue;
    KindInfo& p = t[r.promoted];
    p.code = std::string("+") + r.code;
    p.name = r.pname;
    p.kanji = r.pkanji;
    p.base = r.kind;
    if (r.pmoves >= 0) {
      p.move = mv.base[r.pmoves];
      properties(p, r.pmoves);
    } else {
      p.move = special(static_cast<Kind>(r.promoted));
      p.tetrarch = r.promoted == Tetrarch;
    }
  }
  return t;
}

}  // namespace

const std::array<KindInfo, KindCount>& kindTable() {
  static const std::array<KindInfo, KindCount> table = buildTable();
  return table;
}

}  // namespace tenjiku
