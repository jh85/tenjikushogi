CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic

SRC := src/types.cpp src/position.cpp src/notation.cpp src/movegen.cpp src/game.cpp src/mate.cpp
HDR := src/types.h src/position.h src/notation.h src/movegen.h src/game.h src/mate.h
BIN := tenjiku
UNIT := tests/unit_tests
SELF := tests/selfcheck
GAMECHECK := tests/gamecheck
MATETEST := tests/mate_test
AZTEST := tests/az_encode_test
SURVEY := tools/mate_survey
AZBIN := tenjiku-az
AZSRC := src/az/encode.cpp src/az/mcts.cpp src/az/selfplay.cpp src/az/eval_client.cpp
AZHDR := src/az/encode.h src/az/mcts.h src/az/selfplay.h src/az/eval_client.h
AZPY ?= .venv/bin/python
TESTLIB := tests/slow_movegen.cpp
TESTHDR := tests/slow_movegen.h tests/check.h tests/positions.h

all: $(BIN)

$(BIN): $(SRC) src/main.cpp $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC) src/main.cpp

$(UNIT): $(SRC) $(TESTLIB) tests/unit_tests.cpp $(HDR) $(TESTHDR)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ $(SRC) $(TESTLIB) tests/unit_tests.cpp

$(SELF): $(SRC) $(TESTLIB) tests/selfcheck.cpp $(HDR) $(TESTHDR)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ $(SRC) $(TESTLIB) tests/selfcheck.cpp

$(GAMECHECK): $(SRC) $(TESTLIB) tests/gamecheck.cpp $(HDR) $(TESTHDR)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ $(SRC) $(TESTLIB) tests/gamecheck.cpp

$(MATETEST): $(SRC) $(TESTLIB) tests/mate_test.cpp $(HDR) $(TESTHDR)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ $(SRC) $(TESTLIB) tests/mate_test.cpp

$(AZBIN): $(SRC) $(AZSRC) src/az/main.cpp $(HDR) $(AZHDR)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC) $(AZSRC) src/az/main.cpp

$(AZTEST): $(SRC) $(AZSRC) $(TESTLIB) tests/az_encode_test.cpp $(HDR) $(AZHDR) $(TESTHDR)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ $(SRC) $(AZSRC) $(TESTLIB) tests/az_encode_test.cpp

aztest: $(BIN) $(AZBIN) $(AZTEST)
	./$(AZTEST)
	$(AZPY) tests/az_test.py

$(SURVEY): $(SRC) tools/mate_survey.cpp $(HDR)
	$(CXX) $(CXXFLAGS) -pthread -Isrc -o $@ $(SRC) tools/mate_survey.cpp

# Unit tests (rule examples, section 12 values, notation) and the
# self-consistency checks (perft, random games, independent generator).
test: $(BIN) $(UNIT) $(SELF) $(GAMECHECK) $(MATETEST)
	./$(UNIT)
	./$(SELF)
	./$(GAMECHECK)
	./$(MATETEST)

# Longer self-consistency run. Usage: make selfcheck-long SEED=7
SEED ?= 1
selfcheck-long: $(SELF)
	./$(SELF) --seed $(SEED) --games 200 --scatter 20000 --perft 3

# Longer game-rule run. Usage: make gamecheck-long SEED=7
gamecheck-long: $(GAMECHECK)
	./$(GAMECHECK) --seed $(SEED) --games 300

# Longer mate solver run. Usage: make mate-test SEED=7
mate-test: $(MATETEST)
	./$(MATETEST) --seed $(SEED) --games 30 --positions 1500 --deep 60

# Mate survey near the initial position (both jump_capture settings,
# freezing on). Usage: make survey WALKS=20000
WALKS ?= 20000
survey: $(SURVEY)
	./$(SURVEY) --jump-capture any --walks $(WALKS) --exhaustive 3
	./$(SURVEY) --jump-capture lower_only --walks $(WALKS) --exhaustive 3

# Random games. Usage: make play SEED=42 GAMES=3
GAMES ?= 1
play: $(BIN)
	./$(BIN) play --seed $(SEED) --games $(GAMES)

clean:
	rm -f $(BIN) $(UNIT) $(SELF) $(GAMECHECK) $(MATETEST) $(SURVEY) $(AZBIN) $(AZTEST)

.PHONY: all test selfcheck-long gamecheck-long mate-test survey play clean aztest
