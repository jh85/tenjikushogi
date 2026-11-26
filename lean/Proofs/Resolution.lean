/-
Theorem (a): move resolution is total and deterministic.

In the model this holds largely by construction: `playMove` is a total
function of the options, the position and the written move (Lean accepts it
without `partial`, so it terminates on every input), so every move has
exactly one outcome. The statements below record that, and the two places
where determinism is a property of the rules rather than of the encoding.
-/
import Proofs.Results

namespace Tenjiku

/-- Every (position, written move) has exactly one outcome. -/
theorem resolution_total_det (o : Options) (p : Position) (m : Move) :
    ∃ r : Played, playMove o p m = r ∧ ∀ r', playMove o p m = r' → r' = r :=
  ⟨_, rfl, fun _ h => h.symm⟩

/-- Removals (step 2 captures, step 6 burns) depend only on the set of
squares removed, not on the order in which they are listed: the burns of
step 6 are simultaneous (5 step 6, v1.6). -/
theorem removal_order_irrelevant (p : Position) (l1 l2 : List Sq) (h : ∀ t, t ∈ l1 ↔ t ∈ l2) (t : Sq) :
    (p.removeAll l1).at t = (p.removeAll l2).at t := by
  rw [Position.at_removeAll, Position.at_removeAll]
  by_cases h1 : t ∈ l1
  · simp [h1, (h t).mp h1]
  · simp [h1, show t ∉ l2 from fun h2 => h1 ((h t).mpr h2)]

/-- The fallback branch of `playMove` (no piece on the start square) is
never taken by a legal move. -/
theorem legal_has_mover {o : Options} {p : Position} {m : Move} (h : m ∈ legalMoves o p) :
    p.at m.src ≠ none := by
  obtain ⟨_, q, hq, _, _⟩ := mem_legalMoves h
  rw [hq]; simp

end Tenjiku
