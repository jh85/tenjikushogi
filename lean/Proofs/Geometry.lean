/-
Board geometry: offsets, Chebyshev distance and neighbours.
-/
import Proofs.Lemmas

namespace Tenjiku

theorem N_eq : N = 16 := rfl

theorem offset_some {f t : Sq} {dx dy : Int} (h : offset f dx dy = some t) :
    t < 256 ∧ (sqX t : Int) = sqX f + dx ∧ (sqY t : Int) = sqY f + dy := by
  unfold offset onBoardI at h
  dsimp only at h
  split at h
  · rename_i hc
    simp only [Bool.and_eq_true] at hc
    obtain ⟨⟨⟨h1, h2⟩, h3⟩, h4⟩ := hc
    have h1 : 0 ≤ (sqX f : Int) + dx := of_decide_eq_true h1
    have h2 : (sqX f : Int) + dx < 16 := of_decide_eq_true h2
    have h3 : 0 ≤ (sqY f : Int) + dy := of_decide_eq_true h3
    have h4 : (sqY f : Int) + dy < 16 := of_decide_eq_true h4
    simp only [Option.some.injEq] at h
    subst h
    simp only [mkSq, sqX, sqY, N_eq] at *
    somega
  · simp at h

theorem offset_of {f t : Sq} (ht : t < 256) :
    offset f ((sqX t : Int) - sqX f) ((sqY t : Int) - sqY f) = some t := by
  unfold offset onBoardI
  dsimp only
  have hx : sqX t < 16 := by unfold sqX; rw [N_eq]; somega
  have hy : sqY t < 16 := by unfold sqY; rw [N_eq]; somega
  have e1 : (sqX f : Int) + ((sqX t : Int) - sqX f) = sqX t := by somega
  have e2 : (sqY f : Int) + ((sqY t : Int) - sqY f) = sqY t := by somega
  rw [e1, e2]
  have hc : (decide (0 ≤ (sqX t : Int)) && decide ((sqX t : Int) < (N : Int)) && decide (0 ≤ (sqY t : Int)) &&
      decide ((sqY t : Int) < (N : Int))) = true := by
    simp only [N_eq]; simp
    exact ⟨decide_eq_true (by somega), decide_eq_true (by somega)⟩
  rw [if_pos hc]
  simp only [Option.some.injEq, Int.toNat_natCast, mkSq, sqX, sqY, N_eq] at *
  somega

theorem dist_comm (a b : Sq) : dist a b = dist b a := by
  simp only [dist]; somega

theorem dist_self (a : Sq) : dist a a = 0 := by simp [dist]

/-- Triangle inequality. -/
theorem dist_triangle (a b c : Sq) : dist a c ≤ dist a b + dist b c := by
  simp only [dist]; somega

theorem mem_neighbours {f t : Sq} : t ∈ neighbours f ↔ t < 256 ∧ dist f t = 1 := by
  constructor
  · intro h
    simp only [neighbours, List.mem_filterMap, List.mem_cons, List.not_mem_nil, or_false] at h
    obtain ⟨d, hd, ho⟩ := h
    obtain ⟨ht, hx, hy⟩ := offset_some ho
    refine ⟨ht, ?_⟩
    simp only [dist]
    rcases hd with rfl | rfl | rfl | rfl | rfl | rfl | rfl | rfl <;> (simp at hx hy; somega)
  · rintro ⟨ht, hd⟩
    simp only [neighbours, List.mem_filterMap, List.mem_cons, List.not_mem_nil, or_false]
    refine ⟨((sqX t : Int) - sqX f, (sqY t : Int) - sqY f), ?_, offset_of ht⟩
    simp only [dist] at hd
    simp only [Prod.mk.injEq]
    somega

theorem adjacent_iff {a b : Sq} : adjacent a b = true ↔ dist a b = 1 := by
  simp [adjacent]

theorem adjacent_comm (a b : Sq) : adjacent a b = adjacent b a := by
  simp [adjacent, dist_comm]

theorem mem_ite_nil' {α : Type} {c : Prop} [Decidable c] {l : List α} {x : α} :
    x ∈ (if c then l else []) ↔ c ∧ x ∈ l := by
  split <;> simp_all

end Tenjiku
