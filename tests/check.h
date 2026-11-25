// Minimal test helpers shared by the test programs.

#pragma once

#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "movegen.h"
#include "notation.h"

namespace tenjiku::test {

inline int failures = 0;
inline int checks = 0;

#define CHECK(cond)                                                \
  do {                                                             \
    ++::tenjiku::test::checks;                                     \
    if (!(cond)) {                                                 \
      ++::tenjiku::test::failures;                                 \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                              \
  } while (0)

inline std::set<std::string> moveSet(const std::vector<Move>& moves) {
  std::set<std::string> out;
  for (const Move& m : moves) out.insert(moveToUsi(m));
  return out;
}

// "a b c" for the moves in `a` that are not in `b`.
inline std::string missing(const std::set<std::string>& a, const std::set<std::string>& b) {
  std::string s;
  for (const std::string& m : a)
    if (!b.count(m)) s += (s.empty() ? "" : " ") + m;
  return s;
}

}  // namespace tenjiku::test
