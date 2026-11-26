// Hand-written rule tests: notation, the initial position, the values of
// RULES.md section 12 and one or more examples for every movement and
// turn-sequence rule. Every position is also checked against the slow
// generator (tests/slow_movegen.cpp).

#include <algorithm>
#include <map>

#include "check.h"
#include "game.h"
#include "mate.h"
#include "slow_movegen.h"

using namespace tenjiku;
using namespace tenjiku::test;

namespace {

int sq(const std::string& name) {
  int s = -1;
  if (!parseSquare(name, s)) {
    std::printf("bad test square %s\n", name.c_str());
    ++failures;
  }
  return s;
}

Position fromSfen(const std::string& s) {
  Position p;
  std::string err;
  if (!parseSfen(s, p, &err)) {
    std::printf("bad test SFEN (%s): %s\n", err.c_str(), s.c_str());
    ++failures;
  }
  return p;
}

// A position from (square, code) pairs. Unless `kings` is false, Sente's
// king is added on 15p and Gote's on 2a. Tetrarchs enter the seniority
// order (tetrarch_freeze = on) in the order given by `order`, or else in
// the order listed. The kings stand off every line through 8h.
Position make(const std::vector<std::pair<std::string, std::string>>& pieces, Color side = Sente,
              const std::vector<std::string>& order = {}, bool kings = true) {
  Position p;
  p.board.fill(0);
  auto put = [&](const std::string& s, const std::string& code) {
    std::string up = code;
    for (char& c : up) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    const int k = kindFromCode(up);
    if (k < 0) {
      std::printf("bad test code %s\n", code.c_str());
      ++failures;
      return;
    }
    const bool gote = std::islower(static_cast<unsigned char>(code.back()));
    p.board[sq(s)] = makePiece(static_cast<Kind>(k), gote ? Gote : Sente);
    if (order.empty() && options().tetrarchFreeze && info(static_cast<Kind>(k)).tetrarch)
      p.order[p.orderLen++] = static_cast<uint8_t>(sq(s));
  };
  if (kings) {
    put("15p", "KI");
    put("2a", "ki");
  }
  for (const auto& [s, c] : pieces) put(s, c);
  if (options().tetrarchFreeze)
    for (const std::string& s : order) p.order[p.orderLen++] = static_cast<uint8_t>(sq(s));
  p.sideToMove = side;
  return p;
}

std::set<std::string> legal(const Position& p) {
  const std::vector<Move> fast = generateLegal(p);
  const std::vector<Move> slow = slowGenerateLegal(p);
  if (fast != slow) {
    const auto a = moveSet(fast), b = moveSet(slow);
    std::printf("FAIL engine/slow generator differ in %s\n  engine only: %s\n  slow only: %s\n",
                toSfen(p).c_str(), missing(a, b).c_str(), missing(b, a).c_str());
    ++failures;
  }
  return moveSet(fast);
}

std::set<std::string> movesFrom(const Position& p, const std::string& from) {
  std::set<std::string> out;
  for (const std::string& m : legal(p))
    if (m.compare(0, from.size(), from) == 0) out.insert(m);  // squares end in a letter
  return out;
}

bool has(const std::set<std::string>& s, const std::string& m) { return s.count(m) > 0; }

// Plays a move that must be legal.
Position after(const Position& p, const std::string& usi) {
  Move m;
  const bool ok = parseUsi(usi, m) && isLegal(p, m);
  if (!ok) {
    std::printf("FAIL test move %s is not legal in %s\n", usi.c_str(), toSfen(p).c_str());
    ++failures;
    return p;
  }
  Position q = p;
  q.apply(m);
  return q;
}

std::string at(const Position& p, const std::string& s) {
  const Piece x = p.board[sq(s)];
  return x ? pieceCode(x) : ".";
}

std::string orderOf(const Position& p) {
  std::string s;
  for (int i = 0; i < p.orderLen; ++i) s += (i ? "," : "") + squareName(p.order[i]);
  return s.empty() ? "-" : s;
}

struct OptionScope {
  Options saved = gOptions;
  OptionScope(JumpCapture j, bool freeze) {
    setJumpCapture(j);
    setTetrarchFreeze(freeze);
  }
  ~OptionScope() { gOptions = saved; }
};

const std::string kEmpty = "16/16/16/16/16/16/16/16/16/16/16/16/16/16/16/16";

// ---------------------------------------------------------------------------

void testNotation() {
  for (int k = 0; k < KindCount; ++k)
    for (Color c : {Sente, Gote}) {
      Position p = fromSfen(kEmpty);
      p.board[makeSq(7, 7)] = makePiece(static_cast<Kind>(k), c);
      if (info(static_cast<Kind>(k)).tetrarch) p.order[p.orderLen++] = static_cast<uint8_t>(makeSq(7, 7));
      Position q;
      CHECK(parseSfen(toSfen(p), q));
      CHECK(q.sameState(p));
    }
  // Codes: 36 unpromoted, 30 promoted; links both ways.
  int promoted = 0;
  for (int k = 0; k < KindCount; ++k) {
    const KindInfo& i = info(static_cast<Kind>(k));
    CHECK(i.code.size() == (k < kUnpromotedKinds ? 2u : 3u));
    if (i.promotesTo >= 0) {
      ++promoted;
      CHECK(info(static_cast<Kind>(i.promotesTo)).base == k);
      CHECK(info(static_cast<Kind>(i.promotesTo)).code == "+" + i.code);
    }
  }
  CHECK(promoted == 30);
  for (const char* c : {"KI", "LH", "FE", "VG", "GG", "FI"})
    CHECK(info(static_cast<Kind>(kindFromCode(c))).promotesTo < 0);
  CHECK(kindFromCode("HT") < 0 && kindFromCode("MG") < 0);

  int s;
  CHECK(parseSquare("16p", s) && s == makeSq(15, 15));
  CHECK(parseSquare("1a", s) && s == 0);
  CHECK(parseSquare("9p", s) && squareName(s) == "9p");
  CHECK(!parseSquare("17a", s));
  CHECK(!parseSquare("0a", s));
  CHECK(!parseSquare("1q", s));
  CHECK(!parseSquare("01a", s));
  Move m;
  CHECK(parseUsi("8m14g", m) && m.from == sq("8m") && m.to == sq("14g") && m.mid == kNoSquare);
  CHECK(parseUsi("10m10e+", m) && m.promote && moveToUsi(m) == "10m10e+");
  CHECK(parseUsi("9o8n7m", m) && m.mid == sq("8n") && m.to == sq("7m"));
  CHECK(parseUsi("9o8n9o", m) && m.to == m.from);
  CHECK(parseUsi("9o9o", m) && m.to == m.from && m.mid == kNoSquare);
  CHECK(parseUsi("16p16a", m) && moveToUsi(m) == "16p16a");
  CHECK(!parseUsi("8m", m));
  CHECK(!parseUsi("8m8l8k8j", m));
  CHECK(!parseUsi("17a1a", m));

  // SFEN rejections (11.1).
  Position p;
  const std::string rest = "/16/16/16/16/16/16/16/16/16/16/16/16/16/16/16 b - 1";
  CHECK(parseSfen("KI15" + rest, p));
  CHECK(!parseSfen("K15" + rest, p));             // single letter
  CHECK(!parseSfen("Ki14" + rest, p));            // mixed case
  CHECK(!parseSfen("kI14" + rest, p));
  CHECK(!parseSfen("ZZ14" + rest, p));            // unknown
  CHECK(!parseSfen("HT14" + rest, p));            // reserved, not used here
  CHECK(!parseSfen("MG14" + rest, p));
  for (const char* c : {"+KI", "+LH", "+FE", "+VG", "+GG", "+FI", "+ki", "++PA", "+"})
    CHECK(!parseSfen(std::string(c) + "14" + rest, p));
  CHECK(parseSfen("+PA15" + rest, p) && at(p, "16a") == "+PA");
  CHECK(parseSfen("+pa15" + rest, p) && at(p, "16a") == "+pa");
  CHECK(!parseSfen("KI14" + rest, p));            // 15 squares
  CHECK(!parseSfen("KI16" + rest, p));            // 17 squares
  CHECK(!parseSfen("17" + rest, p));
  CHECK(!parseSfen("16/16/16 b - 1", p));         // too few ranks
  CHECK(!parseSfen(kEmpty + "/16 b - 1", p));     // too many ranks
  CHECK(!parseSfen(kEmpty + " x - 1", p));
  CHECK(!parseSfen(kEmpty + " b - 0", p));
  // v1.6 additions to the rejection list.
  CHECK(!parseSfen("0KI15" + rest, p));           // count 0
  CHECK(!parseSfen("08KI7" + rest, p));           // leading zero
  CHECK(!parseSfen("016" + rest, p));
  CHECK(!parseSfen("88" + rest, p));              // one token, 88
  CHECK(!parseSfen(kEmpty + " B - 1", p));
  CHECK(!parseSfen(kEmpty + " b - -1", p));
  CHECK(!parseSfen(kEmpty + " b - +1", p));
  CHECK(!parseSfen(kEmpty + " b - 01", p));        // v1.7: no leading zero
  CHECK(!parseSfen(kEmpty + " b - 00", p));
  CHECK(!parseSfen(kEmpty + " b - 010", p));
  CHECK(parseSfen(kEmpty + " b - 10", p) && p.moveNumber == 10);
  CHECK(parseSfen(kEmpty + " b - 27", p) && p.moveNumber == 27);
  CHECK(parseSfen(kEmpty + " b - 999999999", p) && p.moveNumber == 999999999);  // v1.8: at most 9 digits
  CHECK(!parseSfen(kEmpty + " b - 1000000000", p));
  CHECK(!parseSfen(kEmpty + " b - 1234567890", p));
  CHECK(!parseSfen(kEmpty + " b - x", p));
  CHECK(!parseSfen(kEmpty + " b - 1 7", p));      // five fields
  CHECK(!parseSfen(kEmpty + " b 1", p));          // only from the right: "1" is the order
  CHECK(parseSfen(kEmpty, p) && p.sideToMove == Sente && p.moveNumber == 1 && p.orderLen == 0);
  CHECK(parseSfen(kEmpty + " w", p) && p.sideToMove == Gote);
  // Dead pieces are accepted (section 8).
  CHECK(parseSfen("PA15" + rest, p));
  CHECK(parseSfen("16/KN15/16/16/16/16/16/16/16/16/16/16/16/16/16/16 b - 1", p));
  CHECK(parseSfen("16/16/16/16/16/16/16/16/16/16/16/16/16/16/16/15pa b - 1", p));
  CHECK(parseSfen("IR15/LA15/16/16/16/16/16/16/16/16/16/16/16/16/16/16 b - 1", p));
  // Tetrarch order.
  const std::string two = "16/16/16/16/16/16/7+CH8/16/7+ch8/16/16/16/16/16/16/16";
  CHECK(parseSfen(two + " b 9g,9i 1", p) && p.orderLen == 2 && toSfen(p) == two + " b 9g,9i 1");
  CHECK(parseSfen(two + " b 9i,9g 1", p) && p.order[0] == sq("9i"));
  CHECK(!parseSfen(two + " b 9g 1", p));          // not every tetrarch
  CHECK(!parseSfen(two + " b 9g,9i,9g 1", p));    // twice
  CHECK(!parseSfen(two + " b 9g,9i,8g 1", p));    // no tetrarch on 8g
  CHECK(!parseSfen(two + " b 9g,9g 1", p));
  CHECK(!parseSfen(two + " b - 1", p));           // freeze on: order required
  CHECK(!parseSfen(two, p));
  CHECK(!parseSfen(two + " b 9g;9i 1", p));
  CHECK(!parseSfen(kEmpty + " b 9g 1", p));
  {
    OptionScope o(JumpCapture::Any, false);
    CHECK(parseSfen(two + " b - 1", p) && p.orderLen == 0);
    CHECK(parseSfen(two + " b 9g,9i 1", p) && p.orderLen == 0 && toSfen(p) == two + " b - 1");
    CHECK(!parseSfen(two + " b 9g 1", p));
  }
}

void testStartPosition() {
  const Position p = fromSfen(kStartSfen);
  CHECK(toSfen(p) == kStartSfen);
  CHECK(at(p, "9p") == "KI" && at(p, "8a") == "ki");
  CHECK(at(p, "1a") == "la" && at(p, "16p") == "LA");
  // Counts per side (table 3.2, column #).
  const std::map<std::string, int> expected = {
      {"KI", 1}, {"DE", 1}, {"GO", 2}, {"SI", 2}, {"CO", 2}, {"IR", 2}, {"FL", 2}, {"BT", 2},
      {"KN", 2}, {"LA", 2}, {"RC", 2}, {"PA", 16}, {"DO", 2}, {"KR", 1}, {"PH", 1}, {"SM", 2},
      {"VM", 2}, {"BI", 2}, {"RO", 2}, {"DH", 2}, {"DK", 2}, {"FK", 1}, {"SS", 2}, {"VS", 2},
      {"CH", 4}, {"WB", 2}, {"HF", 2}, {"SE", 2}, {"LI", 1}, {"LH", 1}, {"FE", 1}, {"BG", 2},
      {"RG", 2}, {"VG", 1}, {"GG", 1}, {"FI", 2}};
  for (Color c : {Sente, Gote}) {
    std::map<std::string, int> count;
    for (Piece x : p.board)
      if (x && colorOf(x) == c) ++count[info(x).code];
    CHECK(count == expected);
  }
  // Gote's set-up is Sente's rotated by 180 degrees.
  CHECK(p.flipped().board == p.board);
}

// Section 12 (RULES.md v1.1). Prints the per-piece difference on failure.
void testSection12() {
  const std::map<std::string, int> spec = {
      {"PA", 14}, {"DO", 2}, {"HF", 2}, {"SE", 4}, {"KR", 1}, {"BT", 2}, {"FL", 2},
      {"IR", 2},  {"CO", 2}, {"SI", 2}, {"CH", 4}, {"VS", 2}, {"BI", 2}, {"DH", 2},
      {"DK", 2},  {"WB", 2}, {"GG", 6}, {"VG", 1}, {"RG", 6}, {"BG", 12}};
  for (JumpCapture jc : {JumpCapture::Any, JumpCapture::LowerOnly})
    for (bool freeze : {true, false}) {
      OptionScope o(jc, freeze);
      const Position p = fromSfen(kStartSfen);
      std::map<std::string, int> spec2 = spec;
      // lower_only: each rook general loses 10m10d / 7m7d (1 move each;
      // its promoting form is already excluded by the passive burn).
      if (jc == JumpCapture::LowerOnly) spec2["RG"] -= 2;
      const int specTotal = jc == JumpCapture::Any ? 72 : 70;
      std::map<std::string, int> got;
      const std::vector<Move> moves = generateLegal(p);
      for (const Move& m : moves) ++got[info(p.board[m.from]).code];
      legal(p);  // cross-check with the slow generator
      std::string diff;
      for (const auto& [k, v] : spec2)
        if (got[k] != v) diff += " " + k + " spec " + std::to_string(v) + " engine " + std::to_string(got[k]);
      for (const auto& [k, v] : got)
        if (!spec2.count(k)) diff += " " + k + " spec 0 engine " + std::to_string(v);
      CHECK(static_cast<int>(moves.size()) == specTotal && diff.empty());
      if (!diff.empty() || static_cast<int>(moves.size()) != specTotal)
        std::printf("  section 12 [%s]: spec %d, engine %zu:%s\n", optionsSummary().c_str(), specTotal,
                    moves.size(), diff.c_str());
      // The rook general's capture next to the fire demon: non-promoting only.
      const std::set<std::string> rg = movesFrom(p, "10m");
      CHECK(has(rg, "10m10d") == (jc == JumpCapture::Any) && !has(rg, "10m10d+"));
      CHECK(has(rg, "10m10e") && has(rg, "10m10e+"));
    }
}

// 7.1 and the example table.
void testJumpingGenerals() {
  for (JumpCapture jc : {JumpCapture::Any, JumpCapture::LowerOnly}) {
    OptionScope o(jc, true);
    const bool any = jc == JumpCapture::Any;
    // Rook general on 1p; up the file: pawn, empty, bishop, VG, free king.
    Position p = make({{"1p", "RG"}, {"1o", "pa"}, {"1m", "bi"}, {"1l", "vg"}, {"1k", "fk"}});
    std::set<std::string> m = movesFrom(p, "1p");
    CHECK(has(m, "1p1o"));
    CHECK(!has(m, "1p1n"));
    CHECK(has(m, "1p1m"));
    CHECK(has(m, "1p1l") == any);
    CHECK(!has(m, "1p1k"));
    CHECK(has(m, "1p2p") && has(m, "1p14p") && !has(m, "1p15p"));

    // Great general (rank 3) over its own rook general and an enemy vice
    // general; a king (rank 4) blocks.
    p = make({{"8h", "GG"}, {"8g", "RG"}, {"8f", "vg"}, {"8e", "ki"}, {"8d", "pa"}, {"8i", "PA"}, {"8j", "gg"}},
             Sente, {}, false);
    p.board[sq("16p")] = makePiece(King, Sente);
    m = movesFrom(p, "8h");
    CHECK(has(m, "8h8f"));
    CHECK(has(m, "8h8e") == any);  // jump-capture of the king
    CHECK(!has(m, "8h8d"));        // cannot jump a king
    CHECK(has(m, "8h8j") == any);  // equal rank target after jumping a pawn
    // Equal rank blocks, whichever side.
    p = make({{"8h", "RG"}, {"8g", "BG"}, {"8f", "pa"}, {"8j", "bg"}, {"8k", "pa"}});
    m = movesFrom(p, "8h");
    CHECK(!has(m, "8h8f") && !has(m, "8h8g"));
    CHECK(has(m, "8h8j") && !has(m, "8h8k"));
    // No jump without capture; any number of lower pieces may be jumped.
    p = make({{"8h", "BG"}, {"9g", "pa"}, {"10f", "PA"}, {"11e", "GO"}, {"12d", "pa"}, {"14b", "ro"}});
    m = movesFrom(p, "8h");
    CHECK(has(m, "8h9g") && !has(m, "8h10f") && has(m, "8h12d") && !has(m, "8h13c") && has(m, "8h14b"));
    // A king blocks even an own general.
    p = make({{"8h", "GG"}, {"8g", "KI"}, {"8f", "pa"}}, Sente, {}, false);
    p.board[sq("1a")] = makePiece(King, Gote);
    CHECK(!has(movesFrom(p, "8h"), "8h8f"));
    // Promoted generals: +HF jumps as a bishop general, +RG as a great
    // general, +BG as a vice general (with the area move).
    p = make({{"8h", "+HF"}, {"9g", "pa"}, {"10f", "pa"}});
    CHECK(has(movesFrom(p, "8h"), "8h10f"));
    p = make({{"8h", "+RG"}, {"8g", "vg"}, {"8f", "pa"}});
    CHECK(has(movesFrom(p, "8h"), "8h8f"));
    p = make({{"8h", "+BG"}, {"9g", "rg"}, {"10f", "pa"}});
    m = movesFrom(p, "8h");
    CHECK(has(m, "8h10f") && has(m, "8h6e") && has(m, "8h8h"));
  }
}

// 6.1.
void testLion() {
  Position p = make({{"8h", "LI"}, {"8g", "pa"}});
  std::set<std::string> m = movesFrom(p, "8h");
  CHECK(m.size() == 8 + 16 + 8 + 1);
  CHECK(has(m, "8h8g8h") && has(m, "8h8g8f") && has(m, "8h8g7h") && has(m, "8h8h") && has(m, "8h8f"));
  CHECK(!has(m, "8h9h8g"));  // first square empty: not a capture-and-continue
  // Double capture.
  p = make({{"8h", "LI"}, {"8g", "pa"}, {"8f", "go"}});
  Position q = after(p, "8h8g8f");
  CHECK(at(q, "8g") == "." && at(q, "8f") == "LI" && at(q, "8h") == ".");
  q = after(p, "8h8g8h");  // igui
  CHECK(at(q, "8g") == "." && at(q, "8h") == "LI");
  // No pass without an empty adjacent square; own pieces are never entered.
  p = make({{"8h", "LI"}, {"9g", "GO"}, {"8g", "GO"}, {"7g", "GO"}, {"9h", "GO"}, {"7h", "GO"},
            {"9i", "GO"}, {"8i", "GO"}, {"7i", "pa"}});
  m = movesFrom(p, "8h");
  CHECK(!has(m, "8h8h") && has(m, "8h7i") && has(m, "8h7i8h") && !has(m, "8h7i8i") && has(m, "8h7i7j"));
  // Promotion: igui from inside the zone, a leap into the zone, no pass.
  p = make({{"8c", "LI"}, {"8b", "pa"}});
  m = movesFrom(p, "8c");
  CHECK(has(m, "8c8b8c+") && has(m, "8c8b8c") && has(m, "8c8c") && !has(m, "8c8c+") && !has(m, "8c7c+"));
  p = make({{"8g", "LI"}});
  m = movesFrom(p, "8g");
  CHECK(has(m, "8g8e+") && !has(m, "8g8f+"));
  // +KR moves as a lion and does not promote; LH adds the bishop slide and
  // its diagonal steps are written once.
  p = make({{"8c", "+KR"}, {"8b", "pa"}});
  CHECK(!has(movesFrom(p, "8c"), "8c8b8c+") && has(movesFrom(p, "8c"), "8c8b8c"));
  p = make({{"8h", "LH"}});
  m = movesFrom(p, "8h");
  CHECK(m.size() == 8 + 16 + 1 + 5 + 5 + 6 + 5);  // steps, leaps, pass, diagonals beyond 2
  CHECK(has(m, "8h4d") && !has(m, "8h8d"));
}

// 6.2.
void testLionLines() {
  Position p = make({{"8h", "HF"}, {"8g", "pa"}});
  std::set<std::string> m = movesFrom(p, "8h");
  CHECK(has(m, "8h8g") && has(m, "8h8f") && has(m, "8h8g8f") && has(m, "8h8g8h"));
  CHECK(!has(m, "8h8h") && !has(m, "8h8e") && !has(m, "8h8g9f"));
  CHECK(has(m, "8h8p") && has(m, "8h16h") && has(m, "8h1a") && has(m, "8h2b"));
  p = make({{"8h", "HF"}});
  m = movesFrom(p, "8h");
  CHECK(has(m, "8h8g") && has(m, "8h8f") && has(m, "8h8h") && !has(m, "8h8e"));
  // +DH moves as a horned falcon.
  p = make({{"8h", "+DH"}, {"8g", "pa"}});
  CHECK(has(movesFrom(p, "8h"), "8h8g8f"));
  // Soaring eagle: two independent lines.
  p = make({{"8h", "SE"}, {"9g", "pa"}, {"7g", "pa"}, {"10f", "go"}});
  m = movesFrom(p, "8h");
  CHECK(has(m, "8h9g10f") && has(m, "8h9g8h") && has(m, "8h7g6f") && has(m, "8h7g8h"));
  CHECK(!has(m, "8h9g8f") && !has(m, "8h9g9f") && !has(m, "8h8h") && !has(m, "8h11e"));
  CHECK(has(m, "8h10f") && has(m, "8h8a"));
  CHECK(has(m, "8h8b") && has(m, "8h8p") && has(m, "8h1h"));
  p = make({{"8h", "SE"}, {"9g", "pa"}});
  CHECK(has(movesFrom(p, "8h"), "8h8h"));
  // Gote's lines point the other way.
  p = make({{"8h", "se"}, {"7i", "PA"}}, Gote);
  m = movesFrom(p, "8h");
  CHECK(has(m, "8h7i6j") && has(m, "8h9i") && has(m, "8h10j") && !has(m, "8h11k"));
}

// 6.3.
void testFreeEagle() {
  Position p = make({{"8h", "FE"}, {"8g", "pa"}, {"9g", "pa"}});
  std::set<std::string> m = movesFrom(p, "8h");
  CHECK(has(m, "8h8g") && has(m, "8h8f") && !has(m, "8h8g8f") && !has(m, "8h8g8h"));
  CHECK(has(m, "8h9g10f") && has(m, "8h9g8h") && has(m, "8h9g8f") && has(m, "8h9g10h"));
  CHECK(!has(m, "8h9g9f") && has(m, "8h8h") && !has(m, "8h8e"));
  // Leaps over pieces in all 8 directions.
  p = make({{"8h", "FE"}, {"8i", "GO"}, {"9h", "GO"}, {"7i", "GO"}});
  m = movesFrom(p, "8h");
  CHECK(has(m, "8h8j") && has(m, "8h10h") && has(m, "8h6j") && !has(m, "8h8k"));
  // No pass unless a diagonal neighbour is empty.
  p = make({{"8h", "FE"}, {"9g", "GO"}, {"7g", "GO"}, {"9i", "GO"}, {"7i", "GO"}});
  CHECK(!has(movesFrom(p, "8h"), "8h8h"));
  // +FK moves as a free eagle.
  p = make({{"8h", "+FK"}, {"9g", "pa"}});
  CHECK(has(movesFrom(p, "8h"), "8h9g10f"));
}

// 7.2.
void testAreaMove() {
  Position p = make({{"8h", "VG"}, {"9g", "GO"}, {"8g", "GO"}, {"7g", "GO"}, {"9h", "GO"},
                     {"9i", "GO"}, {"8i", "GO"}, {"7i", "GO"}});
  std::set<std::string> m = movesFrom(p, "8h");
  const std::set<std::string> want = {"8h7h", "8h6g", "8h6h", "8h6i", "8h5f", "8h6f", "8h7f",
                                      "8h5g", "8h5h", "8h5i", "8h5j", "8h6j", "8h7j", "8h8h"};
  CHECK(m == want);
  // A capture ends the move; no pass without an empty neighbour.
  p.board[sq("7h")] = makePiece(Pawn, Gote);
  CHECK(movesFrom(p, "8h") == std::set<std::string>{"8h7h"});
  // Fire demon: same area move, slides sideways and diagonally only.
  p = make({{"8h", "FI"}});
  m = movesFrom(p, "8h");
  CHECK(has(m, "8h8e") && !has(m, "8h8d") && !has(m, "8h8c") && has(m, "8h1h") && has(m, "8h16h"));
  CHECK(has(m, "8h1a") && has(m, "8h2b") && has(m, "8h8k") && !has(m, "8h8l") && has(m, "8h8h"));
  // 48 squares within 3, pass, slides beyond: L 5, R 4, FL 4, FR 4, BL 5, BR 4.
  CHECK(m.size() == 48 + 1 + 5 + 4 + 4 + 4 + 5 + 4);
}

// 7.3 and section 5 steps 4 and 6.
void testFireDemon() {
  for (bool freeze : {true, false}) {
    OptionScope o(JumpCapture::Any, freeze);
    // Passive burn.
    Position p = make({{"8h", "GO"}, {"8f", "fi"}});
    Position q = after(p, "8h8g");
    CHECK(at(q, "8g") == "." && at(q, "8f") == "fi");
    // Active burn of every adjacent enemy, own pieces untouched.
    p = make({{"8j", "FI"}, {"7g", "pa"}, {"9g", "go"}, {"8g", "PA"}, {"6h", "pa"}});
    q = after(p, "8j8h");
    CHECK(at(q, "8h") == "FI" && at(q, "7g") == "." && at(q, "9g") == "." && at(q, "8g") == "PA" &&
          at(q, "6h") == "pa");
    // Passive burn has priority.
    p = make({{"8j", "FI"}, {"7g", "pa"}, {"9f", "fi"}});
    q = after(p, "8j8h");  // 8h... not adjacent to 9f
    CHECK(at(q, "8h") == "FI" && at(q, "7g") == ".");
    p = make({{"8j", "FI"}, {"7g", "pa"}, {"9g", "fi"}});
    q = after(p, "8j8h");
    CHECK(at(q, "8h") == "." && at(q, "7g") == "pa" && at(q, "9g") == "fi");
    // Capturing a fire demon is harmless, unless next to a second one.
    p = make({{"8h", "GO"}, {"8g", "fi"}});
    q = after(p, "8h8g");
    CHECK(at(q, "8g") == "GO");
    p = make({{"8h", "GO"}, {"8g", "fi"}, {"9f", "fi"}});
    q = after(p, "8h8g");
    CHECK(at(q, "8g") == "." && at(q, "9f") == "fi");
    // Water buffalo promoting burns at once; without promotion it does not.
    p = make({{"8g", "WB"}, {"7d", "pa"}});
    q = after(p, "8g8e+");
    CHECK(at(q, "8e") == "+WB" && at(q, "7d") == ".");
    q = after(p, "8g8e");
    CHECK(at(q, "8e") == "WB" && at(q, "7d") == "pa");
    // A piece that will be burned has no promoting form (11.3).
    p = make({{"8g", "WB"}, {"7d", "fi"}});
    CHECK(has(movesFrom(p, "8g"), "8g8e") && !has(movesFrom(p, "8g"), "8g8e+"));
    // ... unless the move captures that fire demon.
    p = make({{"8g", "LI"}, {"8f", "fi"}, {"8e", "pa"}});
    CHECK(has(movesFrom(p, "8g"), "8g8f8e+"));
    // A king may step next to an enemy fire demon and is burned.
    p = make({{"8h", "+DE"}, {"8f", "fi"}}, Sente, {}, false);
    p.board[sq("1a")] = makePiece(King, Gote);
    q = after(p, "8h8g");
    CHECK(at(q, "8g") == "." && q.royals(Sente) == 0 && generateLegal(q).empty());
    // Capturing the last royal ends the game before burning (9.1).
    p = make({{"8h", "KI"}, {"8g", "ki"}, {"9f", "fi"}}, Sente, {}, false);
    q = after(p, "8h8g");
    CHECK(at(q, "8g") == "KI" && q.royals(Gote) == 0);
    // A fire demon burns only enemy pieces; a promoted water buffalo burns.
    p = make({{"8j", "+WB"}, {"8g", "PA"}, {"7g", "pa"}});
    q = after(p, "8j8h");
    CHECK(at(q, "8g") == "PA" && at(q, "7g") == ".");
  }
  // Section 12: the rook generals' capture next to the fire demon.
  const Position s = fromSfen(kStartSfen);
  const std::set<std::string> m = movesFrom(s, "10m");
  CHECK(m == (std::set<std::string>{"10m10d", "10m10e", "10m10e+"}));
  const Position q = after(s, "10m10d");
  CHECK(at(q, "10d") == "." && at(q, "10c") == "fi");
}

// 7.4: movement.
void testTetrarchMoves() {
  Position p = make({{"8h", "+CH"}});
  std::set<std::string> m = movesFrom(p, "8h");
  CHECK(!has(m, "8h8g") && !has(m, "8h7g") && !has(m, "8h8h"));
  CHECK(has(m, "8h8f") && has(m, "8h6h") && has(m, "8h5h") && !has(m, "8h4h") && !has(m, "8h12h"));
  CHECK(has(m, "8h8a") && has(m, "8h8p") && has(m, "8h1a") && has(m, "8h2b") && has(m, "8h15o"));
  CHECK(has(m, "8h5e") && has(m, "8h6k") && has(m, "8h4d") && !has(m, "8h4e"));
  // 16 + 24 squares at distance 2 and 3, and the skip-slides beyond:
  // F 4, B 5, FL 4, FR 4, BL 5, BR 4.
  CHECK(m.size() == 16 + 24 + 4 + 5 + 4 + 4 + 5 + 4);
  // The first square is ignored whatever it contains; then an ordinary slide.
  p = make({{"8h", "+CH"}, {"8g", "KI"}, {"8f", "pa"}, {"9g", "go"}, {"10f", "GO"}}, Sente, {}, false);
  p.board[sq("1a")] = makePiece(King, Gote);
  m = movesFrom(p, "8h");
  CHECK(has(m, "8h8f") && !has(m, "8h8d") && !has(m, "8h10f") && has(m, "8h9g8h") && !has(m, "8h11e"));
  CHECK(has(m, "8h8e"));  // not by the slide (8f blocks) but as an area move via 9f
  // Distance 3 needs an empty square at distance 2 next to it.
  p = make({{"8h", "+CH"}, {"10f", "pa"}, {"9f", "pa"}, {"8f", "pa"}, {"7f", "pa"}, {"6f", "pa"}});
  m = movesFrom(p, "8h");
  CHECK(has(m, "8h10f") && has(m, "8h8f") && has(m, "8h6f") && has(m, "8h11g") && has(m, "8h5g"));
  for (const char* t : {"8h11e", "8h10e", "8h9e", "8h8e", "8h7e", "8h6e", "8h5e"}) CHECK(!has(m, t));
  // Igui on every adjacent enemy; never a pass.
  p = make({{"8h", "+CH"}, {"9g", "pa"}, {"7i", "pa"}, {"8i", "PA"}});
  m = movesFrom(p, "8h");
  CHECK(has(m, "8h9g8h") && has(m, "8h7i8h") && !has(m, "8h8i8h") && !has(m, "8h8h"));
  CHECK(!has(m, "8h9g") && !has(m, "8h7i"));
}

// 7.4: freezing and seniority.
void testFreezing() {
  // An active tetrarch freezes adjacent enemy pieces.
  Position p = make({{"8h", "+CH"}, {"8g", "go"}, {"9g", "fi"}, {"5f", "pa"}}, Gote);
  CHECK(movesFrom(p, "8g").empty() && movesFrom(p, "9g").empty() && !movesFrom(p, "5f").empty());
  // A frozen fire demon does not burn; a piece next to it is not burned.
  p = make({{"8h", "+CH"}, {"9g", "fi"}, {"10i", "GO"}});
  Position q = after(p, "10i10h");
  CHECK(at(q, "10h") == "GO" && at(q, "9g") == "fi");
  // A fire demon that moves next to an active enemy tetrarch burns nothing.
  p = make({{"8h", "+ch"}, {"7j", "FI"}, {"8j", "pa"}});
  q = after(p, "7j7i");
  CHECK(at(q, "7i") == "FI" && at(q, "8h") == "+ch" && at(q, "8j") == "pa");
  // A tetrarch that moves next to an unfrozen enemy fire demon is burned.
  p = make({{"8j", "+CH"}, {"8g", "fi"}});
  q = after(p, "8j8h");
  CHECK(at(q, "8h") == "." && at(q, "8g") == "fi" && q.orderLen == 0);
  // When the freezing tetrarch moves away, the freed fire demon burns.
  p = make({{"8h", "+CH"}, {"8g", "fi"}, {"9h", "GO"}, {"7g", "PA"}});
  q = after(p, "8h8j");
  CHECK(at(q, "8g") == "fi" && at(q, "9h") == "." && at(q, "7g") == "." && at(q, "8j") == "+CH");
  // ... and when it is captured.
  p = make({{"8h", "+ch"}, {"8g", "FI"}, {"9h", "pa"}, {"8j", "LI"}});
  CHECK(movesFrom(p, "8g").empty());
  q = after(p, "8j8h");
  CHECK(at(q, "8h") == "LI" && at(q, "9h") == ".");
  // Seniority: of two adjacent enemy tetrarchs the senior one is active.
  p = make({{"8h", "+CH"}, {"8g", "+ch"}, {"8e", "pa"}}, Gote, {"8h", "8g"});
  CHECK(movesFrom(p, "8g").empty());
  p = make({{"8h", "+CH"}, {"8g", "+ch"}, {"8e", "pa"}}, Gote, {"8g", "8h"});
  CHECK(!movesFrom(p, "8g").empty());
  p.sideToMove = Sente;
  CHECK(movesFrom(p, "8h").empty());
  // An inactive tetrarch freezes nothing.
  p = make({{"8h", "+CH"}, {"8g", "+ch"}, {"9i", "go"}}, Gote, {"8g", "8h"});
  CHECK(!movesFrom(p, "9i").empty());
  // Order updates: a move goes to the end, igui keeps its place, a chariot
  // soldier that promotes goes to the end; captured tetrarchs leave.
  p = make({{"8h", "+CH"}, {"8d", "+ch"}, {"12l", "+CH"}, {"13f", "CH"}, {"12k", "pa"}},
           Sente, {"8h", "8d", "12l"});
  q = after(p, "8h8f");
  CHECK(orderOf(q) == "8d,12l,8f");
  q = after(p, "12l12k12l");
  CHECK(orderOf(q) == "8h,8d,12l");
  q = after(p, "13f13e+");
  CHECK(orderOf(q) == "8h,8d,12l,13e");
  q = after(p, "8h8d");  // skip-slide capture of the enemy tetrarch
  CHECK(orderOf(q) == "12l,8d");
  // A freshly arrived tetrarch is junior: here it is inactive and frozen.
  p = make({{"8j", "+CH"}, {"8f", "+ch"}, {"8e", "pa"}}, Sente, {"8f", "8j"});
  q = after(p, "8j8g");
  CHECK(orderOf(q) == "8f,8g" && movesFrom(q, "8f").size() > 0);
  q.sideToMove = Sente;
  CHECK(movesFrom(q, "8g").empty());
  // With freezing off nothing is frozen and there is no order.
  {
    OptionScope o(JumpCapture::Any, false);
    p = make({{"8h", "+CH"}, {"8g", "go"}}, Gote);
    CHECK(!movesFrom(p, "8g").empty() && p.orderLen == 0);
    q = after(make({{"8j", "+CH"}, {"13f", "CH"}}), "13f13e+");
    CHECK(q.orderLen == 0 && toSfen(q).find(" w - ") != std::string::npos);
  }
}

// Section 8.
void testPromotion() {
  Position p = make({{"8f", "PA"}, {"7e", "PA"}, {"6e", "PA"}, {"6d", "pa"}, {"9c", "RO"}});
  std::set<std::string> m = legal(p);
  CHECK(has(m, "8f8e") && has(m, "8f8e+"));
  CHECK(has(m, "7e7d") && !has(m, "7e7d+"));
  CHECK(has(m, "6e6d") && has(m, "6e6d+"));
  CHECK(has(m, "9c9h") && !has(m, "9c9h+") && has(m, "9c9a") && !has(m, "9c9a+"));
  // Gote's zone is ranks l-p.
  p = make({{"8k", "pa"}, {"9l", "pa"}}, Gote);
  m = legal(p);
  CHECK(has(m, "8k8l+") && has(m, "9l9m") && !has(m, "9l9m+"));
  // Dead pieces stay and have no move.
  p = make({{"8a", "PA"}, {"7b", "KN"}, {"6a", "LA"}, {"5a", "IR"}, {"4a", "KN"}});
  CHECK(movesFrom(p, "8a").empty() && movesFrom(p, "7b").empty() && movesFrom(p, "6a").empty() &&
        movesFrom(p, "5a").empty() && movesFrom(p, "4a").empty());
  // Promoted pieces do not promote again; non-promoting kinds never do.
  p = make({{"8f", "+PA"}, {"7f", "GG"}});
  CHECK(!has(legal(p), "8f8e+") && has(legal(p), "8f8e") && !has(legal(p), "7f7e+"));
  // Capturing the last royal: only the non-promoting form.
  p = make({{"8h", "RO"}, {"8d", "ki"}}, Sente, {}, false);
  p.board[sq("16p")] = makePiece(King, Sente);
  CHECK(has(legal(p), "8h8d") && !has(legal(p), "8h8d+"));
  p.board[sq("1a")] = makePiece(CrownPrince, Gote);
  CHECK(has(legal(p), "8h8d") && has(legal(p), "8h8d+"));
  // Promotion chosen: the piece changes kind.
  p = make({{"8f", "CH"}});
  Position q = after(p, "8f8e+");
  CHECK(at(q, "8e") == "+CH" && orderOf(q) == "8e");
}

// Section 9: royals; generation stops when a side has none.
Game playAll(const Position& start, const std::vector<std::string>& moves);

void testRoyals() {
  Position p = make({{"8h", "RO"}, {"8d", "ki"}, {"3c", "+de"}}, Sente, {}, false);
  p.board[sq("16p")] = makePiece(King, Sente);
  Position q = after(p, "8h8d");
  CHECK(q.royals(Gote) == 1 && !generateLegal(q).empty());
  q = after(q, "3c3d");
  q = after(q, "8d3d");
  CHECK(q.royals(Gote) == 0 && generateLegal(q).empty());
  // 11.3: a lion-type capture of the last royal on the first square ends
  // the move there: no continuation, no igui, no promotion.
  for (const char* lion : {"LI", "LH", "+KR", "+LI"}) {
    p = make({{"8c", lion}, {"8b", "ki"}, {"7b", "pa"}, {"9c", "pa"}}, Sente, {}, false);
    p.board[sq("16p")] = makePiece(King, Sente);
    std::set<std::string> m = movesFrom(p, "8c");
    CHECK(has(m, "8c8b") && !has(m, "8c8b+") && !has(m, "8c8b8c") && !has(m, "8c8b7b") &&
          !has(m, "8c8b8a") && !has(m, "8c8b9c"));
    CHECK(has(m, "8c9c8c") && has(m, "8c9c8b"));  // other first squares continue
    // With a second royal the king is not the last one.
    p.board[sq("1a")] = makePiece(CrownPrince, Gote);
    m = movesFrom(p, "8c");
    CHECK(has(m, "8c8b8c") && has(m, "8c8b7b") && has(m, "8c8b8a") && has(m, "8c8b+") == (info(p.board[sq("8c")]).promotesTo >= 0));
    // Double capture of both royals: no promotion.
    p.board[sq("1a")] = 0;
    p.board[sq("8a")] = makePiece(CrownPrince, Gote);
    m = movesFrom(p, "8c");
    CHECK(has(m, "8c8b8a") && !has(m, "8c8b8a+"));
    Position q = after(p, "8c8b8a");
    CHECK(q.royals(Gote) == 0 && at(q, "8a").substr(0, 1) != "." && generateLegal(q).empty());
  }
  // Lion lines and the free eagle.
  p = make({{"8h", "HF"}, {"8g", "ki"}}, Sente, {}, false);
  p.board[sq("16p")] = makePiece(King, Sente);
  std::set<std::string> m = movesFrom(p, "8h");
  CHECK(has(m, "8h8g") && !has(m, "8h8g8f") && !has(m, "8h8g8h") && has(m, "8h8f"));  // the leap stays
  p = make({{"8h", "SE"}, {"9g", "ki"}}, Sente, {}, false);
  p.board[sq("16p")] = makePiece(King, Sente);
  m = movesFrom(p, "8h");
  CHECK(has(m, "8h9g") && !has(m, "8h9g10f") && !has(m, "8h9g8h"));
  p = make({{"8h", "FE"}, {"9g", "ki"}}, Sente, {}, false);
  p.board[sq("16p")] = makePiece(King, Sente);
  m = movesFrom(p, "8h");
  CHECK(has(m, "8h9g") && !has(m, "8h9g10f") && !has(m, "8h9g8h") && !has(m, "8h9g8f"));
  // 11.3: the tetrarch takes the last royal by igui, written
  // <from><royal><from>; it does not move.
  p = make({{"8h", "+CH"}, {"8g", "ki"}}, Sente, {}, false);
  p.board[sq("16p")] = makePiece(King, Sente);
  m = movesFrom(p, "8h");
  CHECK(has(m, "8h8g8h") && !has(m, "8h8g"));
  {
    const Game g = playAll(p, {"8h8g8h"});
    CHECK(g.status() == (Status{Outcome::SenteWins, EndReason::RoyalCaptured}) && at(g.current(), "8h") == "+CH" &&
          at(g.current(), "8g") == ".");
  }
  // The drunk elephant is not royal; its promotion is.
  CHECK(!info(DrunkElephant).royal && info(CrownPrince).royal && info(King).royal);
  CHECK(info(CrownPrince).jumpRank == 4 && info(PromRookGen).jumpRank == 3 &&
        info(PromBishopGen).jumpRank == 2 && info(PromFalcon).jumpRank == 1 &&
        info(PromEagle).jumpRank == 1 && info(Tetrarch).jumpRank == 0);
  CHECK(info(PromBuffalo).fire && info(FireDemon).fire && !info(WaterBuffalo).fire);
}

// Perft from the initial position under each option.
void testPerft() {
  for (JumpCapture jc : {JumpCapture::Any, JumpCapture::LowerOnly})
    for (bool freeze : {true, false}) {
      OptionScope o(jc, freeze);
      const Position p = fromSfen(kStartSfen);
      const bool any = jc == JumpCapture::Any;
      CHECK(perft(p, 1) == (any ? 72u : 70u));
      CHECK(perft(p, 2) == (any ? 5255u : 4963u));  // regression values (this engine)
    }
}

// ---------------------------------------------------------------------------
// Stage 2: section 9 (end of the game) and section 10 (check).

// Plays the moves (each must be legal in an ongoing game) and returns the
// game.
Game playAll(const Position& start, const std::vector<std::string>& moves) {
  Game g(start);
  for (const std::string& u : moves) {
    Move m;
    if (!parseUsi(u, m) || !g.play(m)) {
      std::printf("FAIL game move %s refused in %s (%s)\n", u.c_str(), toSfen(g.current()).c_str(),
                  statusToken(g.status()).c_str());
      ++failures;
      break;
    }
  }
  return g;
}

bool ended(const Game& g, Outcome o, EndReason r) {
  const Status s = g.status();
  if (s.outcome == o && s.reason == r && g.legalMoves().empty()) return true;
  std::printf("  got %s after %zu plies\n", statusToken(s).c_str(), g.plies());
  return false;
}
bool ongoing(const Game& g) { return g.status().outcome == Outcome::Ongoing && !g.legalMoves().empty(); }

std::vector<std::string> repeatMoves(const std::vector<std::string>& cycle, int times) {
  std::vector<std::string> r;
  for (int i = 0; i < times; ++i) r.insert(r.end(), cycle.begin(), cycle.end());
  return r;
}

// 9.1 and 9.2.
void testRoyalEndings() {
  for (bool freeze : {true, false}) {
    OptionScope o(JumpCapture::Any, freeze);
    // 9.1: the capture wins although the king lands next to the enemy fire
    // demon; the game is over (no further moves accepted).
    Position p = make({{"8h", "KI"}, {"8g", "ki"}, {"7f", "fi"}}, Sente, {}, false);
    Game g = playAll(p, {"8h8g"});
    CHECK(ended(g, Outcome::SenteWins, EndReason::RoyalCaptured));
    CHECK(at(g.current(), "8g") == "KI");
    Move m;
    CHECK(parseUsi("7f7g", m) && !g.play(m) && g.plies() == 1);
    // The crown prince is royal: capturing the king alone does not end it.
    p = make({{"8h", "KI"}, {"8g", "ki"}, {"1a", "+de"}}, Sente, {}, false);
    g = playAll(p, {"8h8g"});
    CHECK(ongoing(g));
    g = playAll(p, {"8h8g", "1a1b", "8g8f"});
    CHECK(ongoing(g));
    // A lion's double capture of both royals.
    p = make({{"8h", "LI"}, {"8g", "ki"}, {"8f", "+de"}, {"16p", "KI"}}, Sente, {}, false);
    g = playAll(p, {"8h8g8f"});
    CHECK(ended(g, Outcome::SenteWins, EndReason::RoyalCaptured));
    // 9.2: moving the last king next to an enemy fire demon is legal and
    // loses.
    p = make({{"8h", "KI"}, {"8f", "fi"}, {"2a", "ki"}}, Sente, {}, false);
    g = playAll(p, {"8h8g"});
    CHECK(ended(g, Outcome::GoteWins, EndReason::RoyalBurned));
    // A fire demon burns the last enemy royal.
    p = make({{"8h", "FI"}, {"8e", "ki"}, {"15p", "KI"}}, Sente, {}, false);
    g = playAll(p, {"8h8f"});
    CHECK(ended(g, Outcome::SenteWins, EndReason::RoyalBurned));
    // Gote's turn: the result is the same with colors swapped.
    g = playAll(p.flipped(), {squareName(flipSquare(sq("8h"))) + squareName(flipSquare(sq("8f")))});
    CHECK(ended(g, Outcome::GoteWins, EndReason::RoyalBurned));
  }
  // Neither side has a royal after burning: draw. Each fire demon is frozen
  // by an enemy tetrarch next to the other side's king; the Sente tetrarch
  // captures the Gote tetrarch, which frees both demons in step 6.
  OptionScope o(JumpCapture::Any, true);
  Position p = make({{"12l", "+CH"}, {"12k", "fi"}, {"11j", "KI"}, {"12f", "+ch"}, {"12e", "FI"}, {"13d", "ki"}},
                    Sente, {"12l", "12f"}, false);
  Game g = playAll(p, {"12l12f"});
  CHECK(ended(g, Outcome::Draw, EndReason::NoRoyals));
  CHECK(at(g.current(), "11j") == "." && at(g.current(), "13d") == "." && at(g.current(), "12f") == "+CH");
}

// 9.3.
void testNoLegalMove() {
  for (bool freeze : {true, false}) {
    OptionScope o(JumpCapture::Any, freeze);
    // The king is boxed in by its own dead pieces.
    Position p = make({{"16a", "KI"}, {"15a", "PA"}, {"16b", "KN"}, {"15b", "KN"}, {"1p", "ki"}}, Sente, {}, false);
    CHECK(generateLegal(p).empty());
    CHECK(ended(Game(p), Outcome::GoteWins, EndReason::NoLegalMoves));
    // The only piece is frozen by an enemy tetrarch.
    p = make({{"15p", "KI"}, {"14o", "+ch"}, {"2a", "ki"}}, Sente, {}, false);
    if (freeze) CHECK(ended(Game(p), Outcome::GoteWins, EndReason::NoLegalMoves));
    else CHECK(ongoing(Game(p)));
  }
}

// 9.4.
void testRepetition() {
  for (bool freeze : {true, false}) {
    OptionScope o(JumpCapture::Any, freeze);
    // Lion passes leave the board unchanged: the start position occurs for
    // the fourth time after 6 plies.
    Position p = make({{"8h", "LI"}, {"8c", "li"}});
    const std::vector<std::string> passes = repeatMoves({"8h8h", "8c8c"}, 3);
    CHECK(ongoing(playAll(p, std::vector<std::string>(passes.begin(), passes.end() - 1))));
    CHECK(ended(playAll(p, passes), Outcome::Draw, EndReason::Repetition));
    // Perpetual check: the rook checks on every move, the king steps aside.
    // The position after 5c5a occurs at plies 1, 5, 9 and 13; Gote was in
    // check in every one of its positions in between: Gote wins.
    p = make({{"5c", "RO"}, {"1a", "ki"}, {"16p", "KI"}}, Sente, {}, false);
    std::vector<std::string> mv = {"5c5a"};
    for (const std::string& u : repeatMoves({"1a1b", "5a5b", "1b1a", "5b5a"}, 3)) mv.push_back(u);
    CHECK(ongoing(playAll(p, std::vector<std::string>(mv.begin(), mv.end() - 1))));
    Game g = playAll(p, mv);
    CHECK(ended(g, Outcome::GoteWins, EndReason::PerpetualCheck));
    CHECK(g.checkedAt(1) && g.checkedAt(3) && !g.checkedAt(2));
    // Only the positions from the first of the four occurrences count: a
    // prelude in which Gote is not in check does not matter.
    p = make({{"5c", "RO"}, {"1a", "ki"}, {"16p", "KI"}, {"8h", "li"}}, Sente, {}, false);
    mv = {"16p16o", "8h8h", "5c5a"};
    for (const std::string& u : repeatMoves({"1a1b", "5a5b", "1b1a", "5b5a"}, 3)) mv.push_back(u);
    g = playAll(p, mv);
    CHECK(!g.checkedAt(1) && ended(g, Outcome::GoteWins, EndReason::PerpetualCheck));
    // A cycle in which one Gote position (king on 2b, rook on 5c) is not in
    // check: the start position recurs at ply 12 and it is a draw.
    p = make({{"5c", "RO"}, {"1a", "ki"}, {"16p", "KI"}}, Sente, {}, false);
    mv = repeatMoves({"5c5a", "1a2b", "5a5c", "2b1a"}, 3);
    CHECK(ongoing(playAll(p, std::vector<std::string>(mv.begin(), mv.end() - 1))));
    g = playAll(p, mv);
    CHECK(ended(g, Outcome::Draw, EndReason::Repetition));
    CHECK(g.checkedAt(1) && !g.checkedAt(3));
    // Both sides in check in every position: the player to move in the
    // repeated position (Sente) wins.
    p = make({{"5a", "RO"}, {"1a", "ki"}, {"5p", "ro"}, {"1p", "KI"}}, Sente, {}, false);
    const std::vector<std::string> both = repeatMoves({"5a6a", "5p6p", "6a5a", "6p5p"}, 3);
    g = playAll(p, both);
    CHECK(ended(g, Outcome::SenteWins, EndReason::PerpetualCheck));
    g = playAll(p.flipped(), [&] {
      std::vector<std::string> f;
      for (const std::string& u : both) {
        Move m;
        parseUsi(u, m);
        f.push_back(moveToUsi(flipMove(m)));
      }
      return f;
    }());
    CHECK(ended(g, Outcome::GoteWins, EndReason::PerpetualCheck));
    // The seniority order is part of the position with freezing on: the
    // tetrarch that moves away and back goes behind the other one, so the
    // start position (order 8h,3h) never recurs; the position after ply 1
    // (order 3h,8f) recurs at plies 5, 9 and 13. With freezing off the
    // start position recurs at ply 12.
    p = make({{"8h", "+CH"}, {"3h", "+CH"}, {"8c", "li"}}, Sente, {"8h", "3h"});
    const std::vector<std::string> cyc = repeatMoves({"8h8f", "8c8c", "8f8h", "8c8c"}, 4);
    if (freeze) {
      CHECK(ongoing(playAll(p, std::vector<std::string>(cyc.begin(), cyc.begin() + 12))));
      CHECK(ended(playAll(p, std::vector<std::string>(cyc.begin(), cyc.begin() + 13)), Outcome::Draw,
                  EndReason::Repetition));
      CHECK(orderOf(playAll(p, std::vector<std::string>(cyc.begin(), cyc.begin() + 4)).current()) == "3h,8h");
    } else {
      CHECK(ended(playAll(p, std::vector<std::string>(cyc.begin(), cyc.begin() + 12)), Outcome::Draw,
                  EndReason::Repetition));
    }
  }
}

// Section 10.
void testCheck() {
  for (JumpCapture jc : {JumpCapture::Any, JumpCapture::LowerOnly})
    for (bool freeze : {true, false}) {
      OptionScope o(jc, freeze);
      // A lion leap; independent of whose turn it is.
      Position p = make({{"8e", "LI"}, {"8c", "ki"}, {"15p", "KI"}}, Sente, {}, false);
      CHECK(inCheck(p, Gote) && !inCheck(p, Sente));
      p.sideToMove = Gote;
      CHECK(inCheck(p, Gote));
      // Two royals (v1.3): in check only if one move removes both. The
      // lion leap removes only the king.
      p.board[sq("1a")] = makePiece(CrownPrince, Gote);
      CHECK(!inCheck(p, Gote));
      // A lion double capture of the king and the prince wins by 9.1 (step
      // 2), so it gives check.
      p = make({{"8d", "LI"}, {"8c", "ki"}, {"8b", "+de"}, {"15p", "KI"}}, Sente, {}, false);
      CHECK(inCheck(p, Gote) && isLegal(p, Move{static_cast<int16_t>(sq("8d")), static_cast<int16_t>(sq("8c")),
                                                  static_cast<int16_t>(sq("8b")), false}));
      // A fire demon that can end next to both royals burns both: check.
      // With the prince out of its reach, no single move removes both.
      p = make({{"8g", "FI"}, {"8c", "ki"}, {"9c", "+de"}, {"15p", "KI"}}, Sente, {}, false);
      CHECK(inCheck(p, Gote));
      p.board[sq("9c")] = 0;
      p.board[sq("12c")] = makePiece(CrownPrince, Gote);
      CHECK(!inCheck(p, Gote));
      // A move that burns both sides' last royals (the draw of 9.2) does
      // not give check (the position of testRoyalEndings).
      if (freeze) {
        p = make({{"12l", "+CH"}, {"12k", "fi"}, {"11j", "KI"}, {"12f", "+ch"}, {"12e", "FI"}, {"13d", "ki"}}, Sente,
                 {"12l", "12f"}, false);
        CHECK(!inCheck(p, Gote) && ended(playAll(p, {"12l12f"}), Outcome::Draw, EndReason::NoRoyals));
      }
      // A fire demon that can move next to the king gives check (burn).
      p = make({{"8g", "FI"}, {"8c", "ki"}, {"15p", "KI"}}, Sente, {}, false);
      CHECK(inCheck(p, Gote));
      p = make({{"8h", "FI"}, {"8c", "ki"}, {"15p", "KI"}}, Sente, {}, false);
      CHECK(!inCheck(p, Gote));
      // A great general's jump-capture of the king: only with `any`;
      // interposing a lower piece does not help.
      p = make({{"8h", "GG"}, {"8f", "pa"}, {"8c", "ki"}, {"15p", "KI"}}, Sente, {}, false);
      CHECK(inCheck(p, Gote) == (jc == JumpCapture::Any));
      // A frozen piece gives no check.
      p = make({{"8e", "LI"}, {"9f", "+ch"}, {"8c", "ki"}, {"15p", "KI"}}, Sente, {}, false);
      CHECK(inCheck(p, Gote) == !freeze);
    }
}

// The random player: reproducible, and games end with a result.
void testRandomGames() {
  for (bool freeze : {true, false}) {
    OptionScope o(JumpCapture::Any, freeze);
    const Position start = fromSfen(kStartSfen);
    for (uint64_t seed = 1; seed <= 3; ++seed) {
      bool c1 = false, c2 = false;
      const Game a = playRandomGame(start, seed, 0, c1), b = playRandomGame(start, seed, 0, c2);
      CHECK(!c1 && a.moves() == b.moves() && a.status() == b.status());
      CHECK(a.status().outcome != Outcome::Ongoing && a.legalMoves().empty());
      // Replaying the record through Game::play gives the same game.
      Game r(start);
      bool ok = true;
      for (const Move& m : a.moves()) ok = ok && r.play(m);
      CHECK(ok && r.status() == a.status() && r.current().sameState(a.current()));
      bool cut = false;
      const Game c = playRandomGame(start, seed, 10, cut);
      CHECK(cut && c.plies() == 10 && c.status().outcome == Outcome::Ongoing &&
            std::equal(c.moves().begin(), c.moves().end(), a.moves().begin()));
    }
    // Regression values of this engine with the default options
    // (`tenjiku play --seed 1 --games 2`): a seed must keep reproducing the
    // same game.
    if (!freeze) continue;
    bool cut = false;
    Game a = playRandomGame(start, 1, 0, cut);
    CHECK(a.plies() == 148 && statusToken(a.status()) == "win gote royal" &&
          moveToUsi(a.moves()[0]) == "11m1c" && moveToUsi(a.moves()[1]) == "12c12b" &&
          moveToUsi(a.moves()[2]) == "12n11m");
    a = playRandomGame(start, 2, 0, cut);
    CHECK(a.plies() == 771 && statusToken(a.status()) == "win sente royal");
  }
}

// ---------------------------------------------------------------------------
// Stage 3: the mate solver on hand-made positions (RULES.md section 10).

MateAnswer mate(const Position& p, int maxPly, bool pndn = false) {
  MateSolver s(4);
  s.setMaxPly(maxPly);
  s.setPnDnArithmetic(pndn);
  return s.solve(p, 2000000);
}

std::string pvOf(const MateAnswer& a) {
  std::string r;
  for (const Move& m : a.pv) r += (r.empty() ? "" : " ") + moveToUsi(m);
  return r;
}

void testMate() {
  for (JumpCapture jc : {JumpCapture::Any, JumpCapture::LowerOnly})
    for (bool freeze : {true, false}) {
      OptionScope o(jc, freeze);
      for (bool pndn : {false, true}) {
        // The rook checks on the back rank; the king is boxed in by its
        // own pawns.
        Position p = make({{"5c", "RO"}, {"1a", "ki"}, {"1b", "pa"}, {"2b", "pa"}, {"16p", "KI"}}, Sente, {}, false);
        MateAnswer a = mate(p, 3, pndn);
        CHECK(a.result == MateResult::kMate && pvOf(a) == "5c5a");
        Position q = after(p, "5c5a");
        CHECK(fastInCheck(q, Gote) && isMated(q) && !isMated(p));
        // An escape that takes the attacker's last royal refutes it.
        p.board[sq("16a")] = makePiece(Rook, Gote);
        CHECK(mate(p, 3, pndn).result != MateResult::kMate);
        p.board[sq("16a")] = 0;
        // So does an escape to a second royal: the drunk elephant promotes
        // to a crown prince, and no Sente move removes both royals.
        p.board[sq("8k")] = makePiece(DrunkElephant, Gote);
        q = after(p, "5c5a");
        CHECK(!isMated(q) && fastInCheck(q, Gote));
        CHECK(!fastInCheck(after(q, "8k8l+"), Gote) && after(q, "8k8l+").royals(Gote) == 2);
        CHECK(mate(p, 3, pndn).result != MateResult::kMate);
        // A defender with two royals: the lion takes the prince and checks
        // the king from 3a.
        p = make({{"5c", "LI"}, {"4b", "+de"}, {"1a", "ki"}, {"1b", "pa"}, {"2b", "pa"}, {"16p", "KI"}}, Sente, {},
                 false);
        CHECK(!fastInCheck(p, Gote) && !canWinAtOnce(p));
        a = mate(p, 3, pndn);
        CHECK(a.result == MateResult::kMate && a.pv.size() == 1 && a.pv[0].mid == sq("4b"));
        // Nothing to mate with.
        p = make({{"5c", "RO"}, {"1a", "ki"}, {"16p", "KI"}}, Sente, {}, false);
        CHECK(mate(p, 9, pndn).result == MateResult::kNoMate);
        // Freezing: after 5b2b the frozen king can neither move nor take
        // the tetrarch (tetrarch_freeze = on); otherwise it takes it.
        p = make({{"5b", "+CH"}, {"1a", "ki"}, {"16e", "pa"}, {"16p", "KI"}}, Sente, {"5b"}, false);
        CHECK(!canWinAtOnce(p));
        CHECK(mate(p, 3, pndn).result == MateResult::kMate);  // several tetrarch mates
        q = after(p, "5b2b");
        CHECK(fastInCheck(q, Gote) && isMated(q) == freeze);
        // A check by burning: the fire demon threatens to move next to the
        // king; the king is boxed in. Gote to move is mated.
        p = make({{"1a", "ki"}, {"1b", "pa"}, {"2b", "pa"}, {"2a", "pa"}, {"6a", "FI"}, {"16p", "KI"}}, Gote, {}, false);
        CHECK(fastInCheck(p, Gote) && inCheck(p, Gote) && isMated(p));
        // Check by a water buffalo that promotes to a fire demon next to the
        // king (6g6e+ burns 5d); it cannot take the king otherwise.
        p = make({{"6g", "WB"}, {"5d", "ki"}, {"16p", "KI"}}, Sente, {}, false);
        CHECK(canWinAtOnce(p) && fastInCheck(p, Gote) && inCheck(p, Gote) && isLegal(p, [&] {
                Move m;
                parseUsi("6g6e+", m);
                return m;
              }()));
        // A frozen fire demon next to the king is freed when another piece
        // takes the freezing tetrarch (tetrarch_freeze = on); with freezing
        // off the demon would have burned the king already, and any move
        // burns it.
        p = make({{"8d", "FI"}, {"8c", "ki"}, {"9e", "+ch"}, {"9p", "RO"}, {"16p", "KI"}}, Sente, {"9e"}, false);
        CHECK(canWinAtOnce(p) && fastInCheck(p, Gote) && inCheck(p, Gote));
        // v1.3, consequence 1: a move that ends the game as a draw is an
        // escape. Sente is in check (the Gote tetrarch on 10i can take the
        // frozen king by igui); every Sente move but 12l12f moves the
        // tetrarch away from 12k and frees the Gote demon, which burns the
        // king; 12l12f also frees the Sente demon, which burns the Gote
        // king: a draw, so Sente is not mated. Gote's 10c10i is therefore
        // not a mate, and nothing mates within 3 plies.
        if (freeze) {
          p = make({{"12l", "+CH"}, {"12k", "fi"}, {"11j", "KI"}, {"12f", "+ch"}, {"12e", "FI"}, {"13d", "ki"},
                    {"10c", "+ch"}},
                   Gote, {"12l", "12f", "10c"}, false);
          q = after(p, "10c10i");
          CHECK(fastInCheck(q, Sente) && inCheck(q, Sente) && !isMated(q));
          {
            int draws = 0, others = 0;
            for (const Move& m : generateLegal(q)) {
              Position c = q;
              c.apply(m);
              if (c.royals(Sente) == 0 && c.royals(Gote) == 0) ++draws;
              else if (!(c.royals(Sente) == 0 || inCheck(c, Sente))) ++others;
            }
            CHECK(draws == 1 && others == 0);
            MateSolver s(4);
            s.setMaxPly(3);
            s.setPnDnArithmetic(pndn);
            CHECK(s.solveAndInternal(q, 100000).result != MateResult::kMate);
          }
          CHECK(mate(p, 3, pndn).result != MateResult::kMate);
        }
        // v1.3, consequence 2: a defender with two royals is in check when
        // one move would burn both. The demon threatens to take 1b and burn
        // the king and the prince; Gote cannot stop it. From 1f, 1f5b is a
        // one-move mate of a two-royal defender.
        p = make({{"1a", "ki"}, {"2a", "+de"}, {"1b", "pa"}, {"2b", "pa"}, {"3a", "pa"}, {"3b", "pa"}, {"1e", "FI"},
                  {"16p", "KI"}},
                 Gote, {}, false);
        CHECK(p.royals(Gote) == 2 && fastInCheck(p, Gote) && inCheck(p, Gote) && isMated(p));
        {
          MateSolver s(4);
          s.setMaxPly(3);
          s.setPnDnArithmetic(pndn);
          CHECK(s.solveAndInternal(p, 100000).result == MateResult::kMate);
        }
        p = make({{"1a", "ki"}, {"2a", "+de"}, {"1b", "pa"}, {"2b", "pa"}, {"3a", "pa"}, {"3b", "pa"}, {"1f", "FI"},
                  {"16p", "KI"}},
                 Sente, {}, false);
        CHECK(!fastInCheck(p, Gote) && !canWinAtOnce(p));
        a = mate(p, 3, pndn);
        CHECK(a.result == MateResult::kMate && pvOf(a) == "1f5b" && after(p, "1f5b").royals(Gote) == 2 &&
              isMated(after(p, "1f5b")));
        // Zugzwang is not mate: Gote is not in check, though every move
        // walks into check.
        p = make({{"1a", "ki"}, {"2p", "RO"}, {"16b", "RO"}, {"16p", "KI"}}, Gote, {}, false);
        {
          bool allIntoCheck = true;
          for (const Move& m : generateLegal(p)) {
            Position c = p;
            c.apply(m);
            allIntoCheck = allIntoCheck && inCheck(c, Gote);
          }
          CHECK(allIntoCheck && !fastInCheck(p, Gote) && !isMated(p));
        }
        // The fire demon checks from 3b (burning the pawn on 2b); the king's
        // only flight squares are next to the demon, so moving there loses
        // the king: no escape, mate.
        p = make({{"6c", "FI"}, {"1a", "ki"}, {"1b", "pa"}, {"2b", "pa"}, {"16p", "KI"}}, Sente, {}, false);
        CHECK(!canWinAtOnce(p));
        q = after(p, "6c3b");
        CHECK(at(q, "2b") == "." && fastInCheck(q, Gote) && isMated(q));
        CHECK(mate(p, 3, pndn).result == MateResult::kMate);
        {
          MateSolver s(4);
          s.setMaxPly(3);
          s.setPnDnArithmetic(pndn);
          CHECK(s.solveAndInternal(q, 100000).result == MateResult::kMate);
        }
        // A mate that needs ply limit 5: two soaring eagles and a promoted
        // dragon king against the lone Sente king (found by search).
        p = fromSfen("5ki10/16/16/16/16/16/16/16/16/16/3se12/16/1se14/6KI9/16/9dk6 w");
        CHECK(mate(p, 3, pndn).result != MateResult::kMate);
        a = mate(p, 5, pndn);
        CHECK(a.result == MateResult::kMate && a.pv.size() == 3);
        CHECK(mate(p, 4, pndn).result == MateResult::kMate);  // the defender's node at ply 3 is searched
        // The root's side must have a royal on both sides to search.
        p = make({{"5c", "RO"}, {"16p", "KI"}}, Sente, {}, false);
        CHECK(mate(p, 3, pndn).result == MateResult::kUnknown);
      }
    }
}

}  // namespace

// Regression positions of the stage 5 findings (lean/results/special.txt),
// each with the behaviour RULES.md v1.6 prescribes.
void testFindingsV16() {
  OptionScope o(JumpCapture::Any, true);
  // F2 (5 step 6): two adjacent enemy fire demons unfrozen by one move burn
  // each other.
  Position p = fromSfen("8ki7/16/16/16/16/16/16/6+CHfiFI+ch6/16/16/16/16/16/16/16/7KI8 b 7h,10h 1");
  Position q = after(p, "10h7h");
  CHECK(at(q, "8h") == "." && at(q, "9h") == "." && at(q, "7h") == "+CH" && orderOf(q) == "7h");
  // F1 (7.3): a fire demon that moves next to a frozen enemy fire demon
  // survives and burns it.
  p = fromSfen("8ki7/16/16/16/16/16/16/6+CHfi8/16/8FI7/16/16/16/16/16/7KI8 b 10h 1");
  q = after(p, "8j8i");
  CHECK(at(q, "8i") == "FI" && at(q, "9h") == "." && at(q, "10h") == "+CH");
  // F3 (7.4): in a chain of three the newcomer next to an inactive enemy
  // tetrarch is active; it freezes the Gote pawn.
  p = fromSfen("8ki7/16/16/16/16/16/16/6+CH+ch+CHpa6/16/16/16/16/16/16/16/7KI8 w 10h,9h,8h 1");
  CHECK(movesFrom(p, "9h").empty() && movesFrom(p, "7h").empty() && !movesFrom(p, "8a").empty());
  p = fromSfen("8ki7/16/16/16/16/16/16/6+CH+ch+CH7/16/16/16/16/16/16/16/7KI8 b 10h,9h,8h 1");
  CHECK(!movesFrom(p, "10h").empty() && !movesFrom(p, "8h").empty());
  // F4 (5 step 2): a game-ending capture by a tetrarch updates the order.
  p = fromSfen("8ki7/16/8+CH7/16/16/16/16/16/16/16/16/16/16/16/16/7KI8 b 8c 1");
  Game g(p);
  Move m;
  CHECK(parseUsi("8c8a", m) && g.play(m));
  CHECK(ended(g, Outcome::SenteWins, EndReason::RoyalCaptured) && toSfen(g.current()) == "8+CH7/16/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8 w 8a 2");
  // F5 (9): a set-up position without a royal is finished: no legal moves,
  // the side with a royal has won, a draw if neither has one.
  for (const char* side : {" b - 1", " w - 1"}) {
    p = fromSfen(std::string("16/16/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8") + side);
    CHECK(Game(p).legalMoves().empty() && Game(p).status().outcome == Outcome::SenteWins && perft(p, 1) == 0);
  }
  p = fromSfen("16/16/16/16/16/16/16/16/16/16/16/16/16/16/16/16 b - 1");
  CHECK(Game(p).legalMoves().empty() && Game(p).status().outcome == Outcome::Draw && perft(p, 2) == 0);
  // F6, F7 (11.1): the order lists exactly the tetrarchs; "-" with
  // tetrarchs is rejected, written or by omission.
  const std::string b2 = "8ki7/16/16/16/16/16/16/6+CHfiFI+ch6/16/16/16/16/16/16/16/7KI8";
  CHECK(!parseSfen(b2 + " b 7h,10h,3c 1", p) && !parseSfen(b2 + " b - 1", p) && !parseSfen(b2, p) &&
        !parseSfen(b2 + " b", p) && parseSfen(b2 + " b 10h,7h", p));
  {
    OptionScope off(JumpCapture::Any, false);
    CHECK(parseSfen(b2, p) && parseSfen(b2 + " b 7h,10h 1", p) && p.orderLen == 0 &&
          !parseSfen(b2 + " b 7h,10h,3c 1", p));
  }
}

int main() {
  testNotation();
  testStartPosition();
  testSection12();
  testJumpingGenerals();
  testLion();
  testLionLines();
  testFreeEagle();
  testAreaMove();
  testFireDemon();
  testTetrarchMoves();
  testFreezing();
  testPromotion();
  testRoyals();
  testPerft();
  testRoyalEndings();
  testNoLegalMove();
  testRepetition();
  testCheck();
  testRandomGames();
  testMate();
  testFindingsV16();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
