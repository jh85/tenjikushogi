/-
Regression tests: the positions of `results/special.txt` (the stage 5
findings), the 7.1 example table, the v1.6 SFEN rejections and the two
repetition sequences, each with the behaviour RULES.md v1.6 prescribes.
The same cases are in `tests/unit_tests.cpp` (`testFindingsV16`).
Checked when this file is built (`./build.sh Tests`).
-/
import Tenjiku

namespace Tenjiku.Tests

def onOpt : Options := {}
def offOpt : Options := { freeze := false }
def lowerOpt : Options := { jump := .lowerOnly }

/-- The game from a SFEN after the given moves, if all of them are legal. -/
def gameOf (o : Options) (sfen : String) (moves : List String := []) : Option Game := do
  let p ← (parseSfen o sfen).toOption
  moves.foldlM (fun g mv => ((g.legal o).find? (·.toUsi == mv)).map (g.play o)) { start := p }

def sfenAfter (o : Options) (sfen : String) (moves : List String) : String :=
  match gameOf o sfen moves with
  | some g => g.current.sfen3
  | none => "illegal"

def outcome (o : Options) (sfen : String) (moves : List String := []) : String :=
  match gameOf o sfen moves with
  | none => "illegal"
  | some g => match g.status o with
    | none => "ongoing"
    | some (.senteWins, _) => "sente"
    | some (.goteWins, _) => "gote"
    | some (.draw, _) => "draw"

def legalSet (o : Options) (sfen : String) : List String :=
  match gameOf o sfen with
  | some g => (g.legal o).map Move.toUsi
  | none => ["illegal"]

def sameSet (a b : List String) : Bool := a.length == b.length && a.all b.contains

def accepts (o : Options) (sfen : String) : Bool := (parseSfen o sfen).toOption.isSome

def burn2 := "8ki7/16/16/16/16/16/16/6+CHfiFI+ch6/16/16/16/16/16/16/16/7KI8 b 7h,10h 1"
def frozenfd := "8ki7/16/16/16/16/16/16/6+CHfi8/16/8FI7/16/16/16/16/16/7KI8 b 10h 1"
def chain := "8ki7/16/16/16/16/16/16/6+CH+ch+CH7/16/16/16/16/16/16/16/7KI8 b 10h,9h,8h 1"
def chain2 := "8ki7/16/16/16/16/16/16/6+CH+ch+CHpa6/16/16/16/16/16/16/16/7KI8 w 10h,9h,8h 1"
def tetking := "8ki7/16/8+CH7/16/16/16/16/16/16/16/16/16/16/16/16/7KI8 b 8c 1"
def noroyal := "16/16/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8 w - 1"
def noroyal2 := "16/16/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8 b - 1"
def noroyals := "16/16/16/16/16/16/16/16/16/16/16/16/16/16/16/16 b - 1"
def kings := "8ki7/16/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8"

-- F2 (5 step 6): two adjacent enemy fire demons unfrozen by one move burn each other.
#guard sfenAfter onOpt burn2 ["10h7h"] == "8ki7/16/16/16/16/16/16/9+CH6/16/16/16/16/16/16/16/7KI8 w 7h"
-- F1 (7.3): next to a frozen enemy fire demon the mover survives and burns it.
#guard sfenAfter onOpt frozenfd ["8j8i"] == "8ki7/16/16/16/16/16/16/6+CH9/8FI7/16/16/16/16/16/16/7KI8 w 10h"
-- F3 (7.4): in a chain of three the newcomer (8h) is active and freezes the pawn.
#guard sameSet (legalSet onOpt chain2) ["8a7a", "8a9a", "8a7b", "8a8b", "8a9b"]
#guard (legalSet onOpt chain).any (·.startsWith "8h") && (legalSet onOpt chain).any (·.startsWith "10h")
#guard !(legalSet onOpt chain).any (·.startsWith "9h")
-- F4 (5 step 2): a game-ending capture by a tetrarch brings the order up to date.
#guard sfenAfter onOpt tetking ["8c8a"] == "8+CH7/16/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8 w 8a"
#guard outcome onOpt tetking ["8c8a"] == "sente"
-- F5 (9): a set-up position without a royal is finished and has no legal moves.
#guard outcome onOpt noroyal == "sente" && outcome onOpt noroyal2 == "sente" && outcome onOpt noroyals == "draw"
#guard legalSet onOpt noroyal2 == [] && (parseSfen onOpt noroyal2).toOption.map (perft onOpt · 1) == some 0
#guard (parseSfen onOpt noroyals).toOption.map (perft onOpt · 2) == some 0
-- F6, F7 (11.1): the order lists exactly the tetrarchs; "-" with tetrarchs is rejected.
def burn2Board := "8ki7/16/16/16/16/16/16/6+CHfiFI+ch6/16/16/16/16/16/16/16/7KI8"
#guard !accepts onOpt (burn2Board ++ " b 7h,10h,3c 1") && !accepts onOpt (burn2Board ++ " b - 1")
#guard !accepts onOpt burn2Board && !accepts onOpt (burn2Board ++ " b") && accepts onOpt (burn2Board ++ " b 10h,7h")
#guard accepts offOpt burn2Board && accepts offOpt (burn2Board ++ " b 7h,10h 1")
#guard !accepts offOpt (burn2Board ++ " b 7h,10h,3c 1")
-- F13 (11.1, v1.6): the extended rejection list.
#guard accepts onOpt (kings ++ " b - 1") && accepts onOpt kings && accepts onOpt (kings ++ " w")
#guard !accepts onOpt ("0ki15/16/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8 b - 1")
#guard !accepts onOpt ("08ki7/16/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8 b - 1")
#guard !accepts onOpt ("8ki7/016/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8 b - 1")
#guard !accepts onOpt ("8ki7/88/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8 b - 1")
#guard !accepts onOpt ("8ki7/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8 b - 1")
#guard !accepts onOpt ("8ki7/16/16/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8 b - 1")
#guard ["x", "B"].all fun s => !accepts onOpt (kings ++ " " ++ s ++ " - 1")
#guard ["0", "-1", "+1", "abc"].all fun n => !accepts onOpt (kings ++ " b - " ++ n)
#guard ["01", "00", "010"].all fun n => !accepts onOpt (kings ++ " b - " ++ n)  -- v1.7
#guard ["1", "10", "27", "1000", "999999999"].all fun n => accepts onOpt (kings ++ " b - " ++ n)
#guard ["1000000000", "1234567890", "99999999999"].all fun n => !accepts onOpt (kings ++ " b - " ++ n)  -- v1.8
#guard !accepts onOpt (kings ++ " b - 1 7") && !accepts onOpt (kings ++ " b 1")
#guard accepts onOpt ("PA15/16/16/16/16/16/16/16/8ki7/16/16/16/16/16/16/7KI8 w - 1")  -- dead pawn
-- 7.1: the example table (RG on 8m; pawn, empty, bishop, VG, FK above it on file 8).
def ex71 := "8ki7/16/16/16/16/16/16/8fk7/8vg7/8bi7/16/8pa7/8RG7/16/16/7KI8 b - 1"
/-- Moves of the rook general on 8m forward along file 8 (ranks a-l). -/
def forward71 (o : Options) : List String :=
  (legalSet o ex71).filter fun m => m.length == 4 && m.startsWith "8m8" && m.back < 'm'
#guard sameSet (forward71 onOpt) ["8m8i", "8m8j", "8m8l"]
#guard sameSet (forward71 lowerOpt) ["8m8j", "8m8l"]
-- 9.4: a plain repetition is a draw at the fourth occurrence ...
def lions := "8li7/16/16/16/8ki7/16/16/16/16/16/16/8KI7/16/16/8LI7/16 b - 1"
#guard outcome onOpt lions ["8o8o", "8a8a", "8o8o", "8a8a", "8o8o"] == "ongoing"
#guard outcome onOpt lions ["8o8o", "8a8a", "8o8o", "8a8a", "8o8o", "8a8a"] == "draw"
-- ... and under perpetual check the checked side (Gote) wins.
def rook := "15ki/16/16/16/16/16/16/14RO1/16/16/16/16/16/16/16/7KI8 b - 1"
def rookLoop := (List.replicate 3 ["2h1h", "1a2a", "1h2h", "2a1a"]).flatten
#guard outcome onOpt rook (rookLoop.take 11) == "ongoing"
#guard outcome onOpt rook rookLoop == "gote"

end Tenjiku.Tests
