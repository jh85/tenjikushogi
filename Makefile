CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic

SRC := src/types.cpp src/position.cpp src/notation.cpp src/movegen.cpp src/game.cpp
HDR := src/types.h src/position.h src/notation.h src/movegen.h src/game.h
BIN := tenjiku
UNIT := tests/unit_tests
SELF := tests/selfcheck
GAMECHECK := tests/gamecheck
TESTLIB := tests/slow_movegen.cpp
TESTHDR := tests/slow_movegen.h tests/check.h

all: $(BIN)

$(BIN): $(SRC) src/main.cpp $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC) src/main.cpp

$(UNIT): $(SRC) $(TESTLIB) tests/unit_tests.cpp $(HDR) $(TESTHDR)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ $(SRC) $(TESTLIB) tests/unit_tests.cpp

$(SELF): $(SRC) $(TESTLIB) tests/selfcheck.cpp $(HDR) $(TESTHDR)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ $(SRC) $(TESTLIB) tests/selfcheck.cpp

$(GAMECHECK): $(SRC) $(TESTLIB) tests/gamecheck.cpp $(HDR) $(TESTHDR)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ $(SRC) $(TESTLIB) tests/gamecheck.cpp

# Unit tests (rule examples, section 12 values, notation) and the
# self-consistency checks (perft, random games, independent generator).
test: $(BIN) $(UNIT) $(SELF) $(GAMECHECK)
	./$(UNIT)
	./$(SELF)
	./$(GAMECHECK)

# Longer self-consistency run. Usage: make selfcheck-long SEED=7
SEED ?= 1
selfcheck-long: $(SELF)
	./$(SELF) --seed $(SEED) --games 200 --scatter 20000 --perft 3

# Longer game-rule run. Usage: make gamecheck-long SEED=7
gamecheck-long: $(GAMECHECK)
	./$(GAMECHECK) --seed $(SEED) --games 300

# Random games. Usage: make play SEED=42 GAMES=3
GAMES ?= 1
play: $(BIN)
	./$(BIN) play --seed $(SEED) --games $(GAMES)

clean:
	rm -f $(BIN) $(UNIT) $(SELF) $(GAMECHECK)

.PHONY: all test selfcheck-long gamecheck-long play clean
