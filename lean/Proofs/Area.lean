/-
Theorem (f): the two descriptions of the tetrarch's area move (7.4, kind 2)
give the same destinations. The model generates description 1 (paths of up
to three king steps, the first through any adjacent square, the later ones
following 7.2); description 2 is the set stated as normative in v1.6.
-/
import Proofs.Geometry

namespace Tenjiku

/-- A square between two squares at distance 2. -/
theorem midpoint {s t : Sq} (hs : s < 256) (ht : t < 256) (h : dist s t = 2) :
    ∃ a, a < 256 ∧ dist s a = 1 ∧ dist a t = 1 := by
  let ax := max (sqX s - 1) (min (sqX s + 1) (sqX t))
  let ay := max (sqY s - 1) (min (sqY s + 1) (sqY t))
  have hsx : sqX s < 16 := by unfold sqX; rw [N_eq]; somega
  have hsy : sqY s < 16 := by unfold sqY; rw [N_eq]; somega
  have htx : sqX t < 16 := by unfold sqX; rw [N_eq]; somega
  have hty : sqY t < 16 := by unfold sqY; rw [N_eq]; somega
  have hax : ax < 16 := by somega
  have hay : ay < 16 := by somega
  have ex : sqX (mkSq ax ay) = ax := by unfold sqX mkSq; rw [N_eq]; somega
  have ey : sqY (mkSq ax ay) = ay := by unfold sqY mkSq; rw [N_eq]; somega
  refine ⟨mkSq ax ay, by unfold mkSq; rw [N_eq]; somega, ?_, ?_⟩
  · unfold dist at h ⊢; rw [ex, ey]; somega
  · unfold dist at h ⊢; rw [ex, ey]; somega

/-- Description 2 of 7.4 (v1.6): a square at distance 2 that is not occupied
by a friendly piece, or one at distance 3 that is not occupied by a friendly
piece and is adjacent to an empty square at distance 2. -/
def tAreaSpec (p : Position) (c : Color) (s t : Sq) : Prop :=
  t < 256 ∧ canLand p c t = true ∧
    (dist s t = 2 ∨ (dist s t = 3 ∧ ∃ b, b < 256 ∧ dist s b = 2 ∧ dist b t = 1 ∧ p.isEmpty b = true))

theorem mem_ite_nil {α : Type} {c : Prop} [Decidable c] {l : List α} {x : α} :
    x ∈ (if c then l else []) ↔ c ∧ x ∈ l := by
  split <;> simp_all

theorem tArea_equiv {p : Position} {c : Color} {s t : Sq} (hs : s < 256) :
    t ∈ tAreaDests p c s ↔ tAreaSpec p c s t := by
  unfold tAreaDests tAreaSpec
  simp only [List.mem_flatMap, List.mem_append, mem_ite_nil, List.mem_singleton, List.mem_filter,
    mem_neighbours, Bool.and_eq_true, decide_eq_true_eq, Bool.or_eq_true, beq_iff_eq]
  constructor
  · rintro ⟨a1, ⟨ha1, hd1⟩, a2, ⟨ha2, hd2⟩, h⟩
    have t2 := dist_triangle s a1 a2
    rcases h with ⟨⟨hge, hl⟩, rfl⟩ | ⟨hthr, ⟨ht, hd3⟩, hge, hl⟩
    · exact ⟨ha2, hl, Or.inl (by somega)⟩
    · refine ⟨ht, hl, ?_⟩
      have t3 := dist_triangle s a2 t
      by_cases h2 : dist s t = 2
      · exact Or.inl h2
      · right
        refine ⟨by somega, a2, ha2, by somega, hd3, ?_⟩
        rcases hthr with e | e
        · subst e; rw [dist_self] at t3; somega
        · exact e
  · rintro ⟨ht, hland, h | ⟨h3, b, hb, hsb, hbt, hbe⟩⟩
    · obtain ⟨a, ha, hsa, hat⟩ := midpoint hs ht h
      exact ⟨a, ⟨ha, hsa⟩, t, ⟨ht, hat⟩, Or.inl ⟨⟨by somega, hland⟩, rfl⟩⟩
    · obtain ⟨a, ha, hsa, hab⟩ := midpoint hs hb hsb
      exact ⟨a, ⟨ha, hsa⟩, b, ⟨hb, hab⟩, Or.inr ⟨Or.inr hbe, ⟨ht, hbt⟩, by somega, hland⟩⟩

end Tenjiku
