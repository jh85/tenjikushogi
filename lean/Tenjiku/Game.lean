/-
End of the game (RULES.md section 9) and check and mate (section 10).

A game is a start position and the positions after each move, with the
result if a move ended it. Rule 9.3 applies to the side to move of the
current position; rule 9.4 to the position just reached.
-/
import Tenjiku.Turn

namespace Tenjiku

/-- The repetition key (9.4): board, side to move and, with freezing on,
the seniority order (empty with freezing off). -/
def Position.key (p : Position) : Position := p

/-- Section 10: c is in check if the opponent, were it its turn, would have
a legal move that wins at once under 9.1 or 9.2. -/
def winsAtOnce (o : Options) (p : Position) (m : Move) : Bool :=
  (playMove o p m).result == some (.win p.stm)

def inCheck (o : Options) (p : Position) (c : Color) : Bool :=
  let q := { p with stm := c.opp }
  (legalMoves o q).any (winsAtOnce o q)

structure Game where
  start : Position
  /-- positions after each move, oldest first -/
  after : List Position := []
  result : Option (Result × String) := none
  deriving Repr

def Game.current (g : Game) : Position := g.after.getLast?.getD g.start
def Game.history (g : Game) : List Position := g.start :: g.after

/-- Section 9 (v1.6, v1.7): a position in which a side has no royal piece is
finished; the side with a royal has won, a draw if neither has one. -/
def staticResult (p : Position) : Option (Result × String) :=
  match outcomeAfter p p.stm.opp with
  | some r => some (r, "noroyal")
  | none => none

/-- The current position: the no-royal paragraph of section 9 first, and
9.3 only while both sides have a royal piece (v1.7). -/
def Game.status (o : Options) (g : Game) : Option (Result × String) :=
  match g.result with
  | some r => some r
  | none =>
    let p := g.current
    match staticResult p with
    | some r => some r
    | none => if (legalMoves o p).isEmpty then some (.win p.stm.opp, "nomoves") else none

/-- Rule 9.4, for a history whose last position occurs for the fourth time.
`seg`: the positions from the first of the four occurrences to the last. -/
def repetitionResult (o : Options) (seg : List Position) : Result × String :=
  let last := seg.getLast!
  let checkedThroughout (c : Color) :=
    seg.all fun q => q.stm != c || inCheck o q c
  let s := checkedThroughout .sente
  let g := checkedThroughout .gote
  if s && g then (.win last.stm, "perpetual")
  else if s then (.senteWins, "perpetual")
  else if g then (.goteWins, "perpetual")
  else (.draw, "repetition")

def Game.play (o : Options) (g : Game) (m : Move) : Game :=
  let pl := playMove o g.current m
  let g' := { g with after := g.after ++ [pl.pos] }
  match pl.result with
  | some r => { g' with result := some (r, "royal") }
  | none =>
    let hist := g'.history
    let occ := hist.countP (· == pl.pos)
    if occ ≥ 4 then
      let firstIdx := hist.findIdx (· == pl.pos)
      { g' with result := some (repetitionResult o (hist.drop firstIdx)) }
    else g'

/-- Legal moves in a game: none once it is over. -/
def Game.legal (o : Options) (g : Game) : List Move :=
  if (g.status o).isSome then [] else legalMoves o g.current

/-- Section 10: mated (in a game, so that repetition escapes count). -/
def Game.mated (o : Options) (g : Game) : Bool :=
  let p := g.current
  let c := p.stm
  (g.status o).isNone && inCheck o p c &&
    (legalMoves o p).all fun m =>
      let g' := g.play o m
      match g'.result with
      | some (r, _) => r == .win c.opp
      | none => inCheck o g'.current c

/-- Perft: legal moves counted to a depth; finished games are not expanded. -/
def perft (o : Options) (p : Position) : Nat → Nat
  | 0 => 1
  | d + 1 =>
    (legalMoves o p).foldl (fun acc m =>
      if d == 0 then acc + 1 else
      let pl := playMove o p m
      if pl.result.isSome then acc else acc + perft o pl.pos d) 0

end Tenjiku
