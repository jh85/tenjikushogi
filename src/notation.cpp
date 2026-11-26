#include "notation.h"

#include <cctype>
#include <sstream>
#include <vector>

namespace tenjiku {

const char* const kStartSfen =
    "laknflircosigodekigosicoirflknla/rc1chch1btphfklikrbt1chch1rc/"
    "ssvsbidhdkwbfifelhfiwbdkdhbivsss/smvmrohfsebgrgvgggrgbgsehfrovmsm/"
    "papapapapapapapapapapapapapapapa/4do6do4/16/16/16/16/4DO6DO4/"
    "PAPAPAPAPAPAPAPAPAPAPAPAPAPAPAPA/SMVMROHFSEBGRGGGVGRGBGSEHFROVMSM/"
    "SSVSBIDHDKWBFILHFEFIWBDKDHBIVSSS/RC1CHCH1BTKRLIFKPHBT1CHCH1RC/"
    "LAKNFLIRCOSIGOKIDEGOSICOIRFLKNLA b - 1";

namespace {

bool fail(std::string* error, const std::string& msg) {
  if (error) *error = msg;
  return false;
}

std::vector<std::string> split(const std::string& s, char sep = 0) {
  std::vector<std::string> out;
  if (sep) {
    std::string cur;
    for (char c : s) {
      if (c == sep) {
        out.push_back(cur);
        cur.clear();
      } else {
        cur += c;
      }
    }
    out.push_back(cur);
    return out;
  }
  std::istringstream in(s);
  std::string t;
  while (in >> t) out.push_back(t);
  return out;
}

}  // namespace

int kindFromCode(const std::string& code) {
  for (int k = 0; k < KindCount; ++k)
    if (info(static_cast<Kind>(k)).code == code) return k;
  return -1;
}

std::string pieceCode(Piece p) {
  std::string code = info(p).code;
  if (colorOf(p) == Gote)
    for (char& c : code) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return code;
}

std::string squareName(int sq) {
  std::string s = std::to_string(sqX(sq) + 1);
  s += static_cast<char>('a' + sqY(sq));
  return s;
}

bool parseSquare(const std::string& s, int& out) {
  size_t i = 0;
  int file = 0;
  while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) {
    file = file * 10 + (s[i] - '0');
    if (file > kFiles) return false;
    ++i;
  }
  if (i == 0 || s[0] == '0' || i + 1 != s.size()) return false;
  const char r = s[i];
  if (file < 1 || r < 'a' || r >= 'a' + kRanks) return false;
  out = makeSq(file - 1, r - 'a');
  return true;
}

std::string moveToUsi(const Move& m) {
  std::string s = squareName(m.from);
  if (m.mid != kNoSquare) s += squareName(m.mid);
  s += squareName(m.to);
  if (m.promote) s += '+';
  return s;
}

bool parseUsi(const std::string& token, Move& out) {
  std::string body = token;
  bool promote = false;
  if (!body.empty() && body.back() == '+') {
    promote = true;
    body.pop_back();
  }
  std::vector<int> squares;
  size_t i = 0;
  while (i < body.size()) {
    const size_t start = i;
    while (i < body.size() && std::isdigit(static_cast<unsigned char>(body[i]))) ++i;
    if (i == start || i >= body.size()) return false;
    int sq;
    if (!parseSquare(body.substr(start, i - start + 1), sq)) return false;
    squares.push_back(sq);
    ++i;
  }
  if (squares.size() != 2 && squares.size() != 3) return false;
  Move m;
  m.from = static_cast<int16_t>(squares[0]);
  if (squares.size() == 3) {
    m.mid = static_cast<int16_t>(squares[1]);
    m.to = static_cast<int16_t>(squares[2]);
  } else {
    m.to = static_cast<int16_t>(squares[1]);
  }
  m.promote = promote;
  out = m;
  return true;
}

bool parseSfen(const std::string& sfen, Position& out, std::string* error) {
  const std::vector<std::string> f = split(sfen);
  if (f.empty() || f.size() > 4) return fail(error, "expected 1-4 space-separated fields");
  Position pos;
  pos.board.fill(0);

  const std::string& b = f[0];
  int x = kFiles - 1, y = 0;
  size_t i = 0;
  auto rankName = [&] { return std::string(1, static_cast<char>('a' + y)); };
  while (i < b.size()) {
    const char c = b[i];
    if (c == '/') {
      if (x != -1) return fail(error, "rank " + rankName() + " does not have 16 squares");
      ++y;
      x = kFiles - 1;
      if (y >= kRanks) return fail(error, "too many ranks");
      ++i;
      continue;
    }
    if (std::isdigit(static_cast<unsigned char>(c))) {
      // A run of digits is one token (11.1): 1-16, no leading zero.
      if (c == '0' && i + 1 < b.size() && std::isdigit(static_cast<unsigned char>(b[i + 1])))
        return fail(error, "empty-square count with a leading zero");
      int n = 0;
      while (i < b.size() && std::isdigit(static_cast<unsigned char>(b[i]))) {
        n = n * 10 + (b[i++] - '0');
        if (n > kFiles) return fail(error, "bad empty-square count");
      }
      if (n < 1) return fail(error, "bad empty-square count");
      if (x - n < -1) return fail(error, "rank " + rankName() + " has more than 16 squares");
      x -= n;
      continue;
    }
    std::string code;
    if (c == '+') {
      code += '+';
      ++i;
    }
    // Exactly two letters of the same case: upper for Sente, lower for Gote.
    if (i + 1 >= b.size() || !std::isalpha(static_cast<unsigned char>(b[i])) ||
        !std::isalpha(static_cast<unsigned char>(b[i + 1])))
      return fail(error, "expected a two-letter piece code");
    const bool upper = std::isupper(static_cast<unsigned char>(b[i]));
    if (upper != static_cast<bool>(std::isupper(static_cast<unsigned char>(b[i + 1]))))
      return fail(error, "mixed-case piece code '" + b.substr(i, 2) + "'");
    for (int k = 0; k < 2; ++k)
      code += static_cast<char>(std::toupper(static_cast<unsigned char>(b[i++])));
    const int k = kindFromCode(code);
    if (k < 0) {
      if (code[0] == '+' && kindFromCode(code.substr(1)) >= 0)
        return fail(error, "'" + code.substr(1) + "' cannot promote");
      return fail(error, "unknown piece code '" + code + "'");
    }
    if (x < 0) return fail(error, "rank " + rankName() + " has more than 16 squares");
    pos.board[makeSq(x, y)] = makePiece(static_cast<Kind>(k), upper ? Sente : Gote);
    --x;
  }
  if (x != -1) return fail(error, "rank " + rankName() + " does not have 16 squares");
  if (y != kRanks - 1) return fail(error, "board must have 16 ranks");

  if (f.size() > 1) {
    if (f[1] == "b") pos.sideToMove = Sente;
    else if (f[1] == "w") pos.sideToMove = Gote;
    else return fail(error, "side to move must be 'b' or 'w'");
  }

  // Tetrarch order: every tetrarch exactly once, most senior first.
  const std::string order = f.size() > 2 ? f[2] : "-";
  int tetrarchs = 0;
  for (Piece p : pos.board)
    if (p && info(p).tetrarch) ++tetrarchs;
  if (order != "-") {
    SquareSet seen;
    int n = 0;
    for (const std::string& t : split(order, ',')) {
      int sq;
      if (!parseSquare(t, sq)) return fail(error, "bad square '" + t + "' in tetrarch order");
      if (!pos.board[sq] || !info(pos.board[sq]).tetrarch)
        return fail(error, "tetrarch order lists " + t + ", which holds no tetrarch");
      if (seen[sq]) return fail(error, "tetrarch order lists " + t + " twice");
      seen.set(sq);
      pos.order[n++] = static_cast<uint8_t>(sq);
    }
    if (n != tetrarchs) return fail(error, "tetrarch order does not list every tetrarch");
    pos.orderLen = n;
  } else if (tetrarchs > 0 && options().tetrarchFreeze) {
    return fail(error, "tetrarch order '-' but the board has tetrarchs (tetrarch_freeze = on)");
  }
  // With tetrarch_freeze = off there is no seniority order; a complete,
  // valid order is accepted and ignored.
  if (!options().tetrarchFreeze) pos.orderLen = 0;

  if (f.size() > 3) {
    const std::string& n = f[3];
    if (n.empty() || n.size() > 9) return fail(error, "bad move number");
    for (char c : n)
      if (!std::isdigit(static_cast<unsigned char>(c))) return fail(error, "bad move number");
    // 11.1 (v1.7): no sign and no leading zero, so "0" and "01" are rejected
    if (n[0] == '0') return fail(error, "bad move number (leading zero)");
    pos.moveNumber = std::stoi(n);
    if (pos.moveNumber < 1) return fail(error, "bad move number");
  }
  out = pos;
  return true;
}

std::string toSfen(const Position& pos) {
  std::string s;
  for (int y = 0; y < kRanks; ++y) {
    int run = 0;
    for (int x = kFiles - 1; x >= 0; --x) {
      const Piece p = pos.board[makeSq(x, y)];
      if (!p) {
        ++run;
        continue;
      }
      if (run) s += std::to_string(run);
      run = 0;
      s += pieceCode(p);
    }
    if (run) s += std::to_string(run);
    if (y < kRanks - 1) s += '/';
  }
  s += pos.sideToMove == Sente ? " b " : " w ";
  if (pos.orderLen == 0) {
    s += '-';
  } else {
    for (int i = 0; i < pos.orderLen; ++i) {
      if (i) s += ',';
      s += squareName(pos.order[i]);
    }
  }
  s += ' ';
  s += std::to_string(pos.moveNumber);
  return s;
}

std::string diagram(const Position& pos) {
  std::string s = "   ";
  for (int x = kFiles - 1; x >= 0; --x) {
    const std::string n = std::to_string(x + 1);
    s += std::string(4 - n.size(), ' ') + n;
  }
  s += '\n';
  for (int y = 0; y < kRanks; ++y) {
    s += "  |";
    for (int x = kFiles - 1; x >= 0; --x) {
      const Piece p = pos.board[makeSq(x, y)];
      const std::string c = p ? pieceCode(p) : ".";
      s += std::string(4 - c.size(), ' ') + c;
    }
    s += "  | ";
    s += static_cast<char>('a' + y);
    s += '\n';
  }
  s += pos.sideToMove == Sente ? "Sente (uppercase) to move" : "Gote (lowercase) to move";
  if (pos.orderLen > 0) {
    s += "; tetrarch seniority";
    for (int i = 0; i < pos.orderLen; ++i) s += (i ? "," : " ") + squareName(pos.order[i]);
  }
  s += '\n';
  return s;
}

}  // namespace tenjiku
