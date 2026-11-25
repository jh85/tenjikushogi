// Tenjiku dai shogi SFEN and move notation (RULES.md section 11). See
// docs/FORMAT.md.

#pragma once

#include <string>

#include "position.h"

namespace tenjiku {

extern const char* const kStartSfen;

// Parses "<board> <b|w> <tetrarch order|-> <move number>"; fields 2-4 are
// optional (defaults "b - 1"). Returns false and sets `error` on malformed
// input. The tetrarch order is validated against the board under the
// current tetrarch_freeze option.
bool parseSfen(const std::string& sfen, Position& out, std::string* error = nullptr);
std::string toSfen(const Position& pos);

std::string squareName(int sq);                  // e.g. "9p", "16a"
bool parseSquare(const std::string& s, int& out);

std::string moveToUsi(const Move& m);            // "8m14g", "9o8n7m", "10m10e+"
bool parseUsi(const std::string& token, Move& out);

// Piece code with color applied: "+DH" for Sente, "+dh" for Gote.
std::string pieceCode(Piece p);
int kindFromCode(const std::string& upperCode);  // "+DH" -> kind, or -1

// Human-readable diagram (ASCII), as in RULES.md 3.4.
std::string diagram(const Position& pos);

}  // namespace tenjiku
