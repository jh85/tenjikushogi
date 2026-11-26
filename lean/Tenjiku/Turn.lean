/-
Turn resolution (RULES.md section 5, with 7.3, 7.4 and 9.1, 9.2).

`playMove` applies a written move to a position and returns the new
position and, if the move ended the game, its result.

Two points that v1.4 left open and v1.6 settles (FINDINGS.md F2, F4):
  * step 6 burns simultaneously across all fire demons;
  * when a capture ends the game in step 2, the seniority order is still
    brought up to date as in step 5 (captured tetrarchs dropped, the moving
    one to the end), so that the final position is a valid position.
-/
import Tenjiku.Moves

namespace Tenjiku

inductive Result where
  | senteWins | goteWins | draw
  deriving DecidableEq, Repr, Inhabited

def Result.win (c : Color) : Result := if c == .sente then .senteWins else .goteWins

def Position.removeAll (p : Position) (sqs : List Sq) : Position :=
  sqs.foldl (fun p s => p.set s none) p

/-- Keeps only order entries whose square holds a tetrarch. -/
def Position.pruneOrder (p : Position) : Position :=
  { p with order := p.order.filter fun s => match p.at s with
    | some q => q.tetrarch
    | none => false }

/-- Step 6: every unfrozen fire demon burns its enemy neighbours; all
removals at once. Returns the burned squares. -/
def activeBurnVictims (o : Options) (p : Position) : List Sq :=
  let act := if o.freeze then activeTetrarchs p else []
  (allSquares.filter fun s => match p.at s with
    | some q => q.burns && !frozenWith act p s
    | none => false).flatMap fun f =>
      match p.at f with
      | some q => (neighbours f).filter fun t => p.isColor t q.color.opp
      | none => []

def outcomeAfter (p : Position) (mover : Color) : Option Result :=
  let mine := p.royals mover
  let theirs := p.royals mover.opp
  if mine == 0 && theirs == 0 then some .draw
  else if theirs == 0 then some (.win mover)
  else if mine == 0 then some (.win mover.opp)
  else none

structure Played where
  pos : Position
  result : Option Result
  deriving Repr

def playMove (o : Options) (p : Position) (m : Move) : Played :=
  match p.at m.src with
  | none => { pos := p, result := none }
  | some q =>
    let c := q.color
    let caps := captures p m
    let movedOn := m.dst != m.src
    -- step 2: captures and movement
    let p1 := (p.removeAll caps)
    let p1 := if movedOn then (p1.set m.src none).set m.dst (some q) else p1
    let orderMoved (pp : Position) (keep : Bool) : List Sq :=
      let o1 := p.order.filter fun s => !caps.contains s && !(movedOn && s == m.src)
      let becameTetrarch := match pp.at m.dst with
        | some r => r.tetrarch && r.color == c
        | none => false
      if o.freeze && keep && becameTetrarch && (movedOn || !q.tetrarch) then o1 ++ [m.dst] else
        if o.freeze then o1 else []
    if royalsAfterRemoving p c.opp caps == 0 then
      { pos := ({ p1 with stm := c.opp, order := orderMoved p1 true } : Position).pruneOrder,
        result := some (.win c) }
    else
      -- step 3: promotion
      let q' := if m.promo then { q with kind := q.def.promotesTo.getD q.kind } else q
      let p2 := p1.set m.dst (some q')
      -- step 4: passive burn
      let burned := passivelyBurned o p m caps
      let p3 := if burned then p2.set m.dst none else p2
      -- step 5: seniority
      let p4 : Position := ({ p3 with order := orderMoved p2 (!burned) } : Position).pruneOrder
      -- step 6: active burn, then seniority once more
      let p5 := (p4.removeAll (activeBurnVictims o p4)).pruneOrder
      let p6 := { p5 with stm := c.opp }
      { pos := p6, result := outcomeAfter p6 c }

end Tenjiku
