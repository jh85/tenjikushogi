/-
Theorem (g): legal moves and their results commute with 180° rotation plus
colour swap, and with left-right mirroring.

Status: NOT PROVED (`sorry`). Tested instead: `symcheck` in tenjiku-lean
checks both statements exactly (equality of positions, including the
seniority order, and of results) on all 7,652 sample positions under all
four option combinations (`symcheck.py`, `results/symcheck.txt`).
Proved ingredients: every piece profile is left-right symmetric
(`profiles_symmetric`), and the geometry lemmas of `Proofs/Geometry.lean`.
A proof would have to go through every movement generator once per map.
-/
import Proofs.Tables

namespace Tenjiku

theorem symmetry_rot (o : Options) (p : Position) (m : Move) (hsize : p.board.size = 256)
    (hm : m ∈ legalMoves o p) :
    m.mapSq rotSq ∈ legalMoves o p.rot ∧
    (playMove o p.rot (m.mapSq rotSq)).pos = (playMove o p m).pos.rot ∧
    (playMove o p.rot (m.mapSq rotSq)).result = (playMove o p m).result.map Result.swap := by
  sorry

theorem symmetry_rot_onto (o : Options) (p : Position) (hsize : p.board.size = 256) :
    ∀ m' ∈ legalMoves o p.rot, ∃ m ∈ legalMoves o p, m' = m.mapSq rotSq := by
  sorry

theorem symmetry_mir (o : Options) (p : Position) (m : Move) (hsize : p.board.size = 256)
    (hm : m ∈ legalMoves o p) :
    m.mapSq mirSq ∈ legalMoves o p.mir ∧
    (playMove o p.mir (m.mapSq mirSq)).pos = (playMove o p m).pos.mir ∧
    (playMove o p.mir (m.mapSq mirSq)).result = (playMove o p m).result := by
  sorry

theorem symmetry_mir_onto (o : Options) (p : Position) (hsize : p.board.size = 256) :
    ∀ m' ∈ legalMoves o p.mir, ∃ m ∈ legalMoves o p, m' = m.mapSq mirSq := by
  sorry

end Tenjiku
