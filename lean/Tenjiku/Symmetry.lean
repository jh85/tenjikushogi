/-
Board symmetries for theorem (g): 180° rotation with colours swapped, and
left-right mirroring. Used by the `symcheck` command of tenjiku-lean, which
tests that legal moves and their results commute with both maps.
-/
import Tenjiku.Game

namespace Tenjiku

def Piece.swap (q : Piece) : Piece := { q with color := q.color.opp }

/-- Rotate by 180° and swap colours: Sente's pieces become Gote's. -/
def Position.rot (p : Position) : Position :=
  { board := (List.range (N * N)).toArray.map fun t => (p.at (rotSq t)).map Piece.swap
    stm := p.stm.opp
    order := p.order.map rotSq }

/-- Mirror left-right (files 1 and 16 exchange); colours unchanged. -/
def Position.mir (p : Position) : Position :=
  { board := (List.range (N * N)).toArray.map fun t => p.at (mirSq t)
    stm := p.stm
    order := p.order.map mirSq }

def Move.mapSq (f : Sq → Sq) (m : Move) : Move :=
  { m with src := f m.src, mid := m.mid.map f, dst := f m.dst }

def Result.swap : Result → Result
  | .senteWins => .goteWins
  | .goteWins => .senteWins
  | .draw => .draw

/-- Empty if the position passes; otherwise a description of the first
failure. Checks: the legal moves of the image are the images of the legal
moves, and each image move leads to the image of the position after the
move, with the corresponding result. -/
def symFailures (o : Options) (p : Position) : List String :=
  let ms := legalMoves o p
  let check (name : String) (img : Position → Position) (f : Sq → Sq) (res : Result → Result) : List String :=
    let q := img p
    let ims := ms.map (Move.mapSq f)
    let qms := legalMoves o q
    let setOk := ims.all qms.contains && qms.all ims.contains && ims.length == qms.length
    if !setOk then [s!"{name}: legal moves differ"] else
    ms.filterMap fun m =>
      let a := playMove o p m
      let b := playMove o q (m.mapSq f)
      if b.pos == img a.pos && b.result == a.result.map res then none
      else some s!"{name}: {m.toUsi} differs"
  (check "rot" Position.rot rotSq Result.swap ++ check "mir" Position.mir mirSq id).take 3

end Tenjiku
