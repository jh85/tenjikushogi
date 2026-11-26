/-
Facts about the piece table (sections 3, 8), checked by evaluation in the
kernel (`decide`), and the dead pieces of section 8.
-/
import Proofs.Lemmas

namespace Tenjiku

/-! ### The piece table -/

/-- 36 unpromoted and 30 promoted kinds (3.2, 3.3). -/
theorem kind_counts :
    (kindList.filter fun k => !k.code.startsWith "+").length = 36 ∧
    (kindList.filter fun k => k.code.startsWith "+").length = 30 := by decide +kernel

/-- Exactly KI, LH, FE, VG, GG and FI do not promote (3.2). -/
theorem non_promoting :
    (kindList.filter fun k => !k.code.startsWith "+" && k.promotesTo.isNone).map (·.code) =
      ["KI", "LH", "FE", "VG", "GG", "FI"] := by decide +kernel

/-- Every promotion leads to a promoted kind of the table, and promoted kinds
do not promote again (8: each piece promotes at most once). -/
theorem promotion_closed :
    ∀ k < numKinds, ∀ t, (kindDef k).promotesTo = some t →
      t < numKinds ∧ (kindDef t).code.startsWith "+" ∧ (kindDef t).promotesTo = none := by decide +kernel

/-- Left-right mirror of a movement component. -/
def Dir.mirror (d : Dir) : Dir := ⟨-d.u, d.v⟩

def Movement.mirror : Movement → Movement
  | .step d => .step d.mirror
  | .slide d => .slide d.mirror
  | .slide2 d => .slide2 d.mirror
  | .leap u v => .leap (-u) v
  | .lionLine d => .lionLine d.mirror
  | .jumpSlide d => .jumpSlide d.mirror
  | .tSkipSlide d => .tSkipSlide d.mirror
  | m => m

/-- Every piece moves symmetrically about its own file (a premise of the
mirror symmetry in theorem (g)). -/
theorem profiles_symmetric : ∀ k < numKinds, ∀ mv ∈ (kindDef k).profile.moves,
    mv.mirror ∈ (kindDef k).profile.moves := by decide +kernel

/-! ### Dead pieces (section 8) -/

theorem kindDef_out {k : Nat} (h : ¬ k < numKinds) : (kindDef k).code = "??" := by
  simp [kindDef, numKinds] at *
  rw [Array.getElem?_eq_none (by omega)]; rfl

theorem moves_of_code (k : Nat) :
    ((kindDef k).code = "PA" → (kindDef k).profile.moves = [.step Dir.F]) ∧
    ((kindDef k).code = "LA" → (kindDef k).profile.moves = [.slide Dir.F]) ∧
    ((kindDef k).code = "IR" → (kindDef k).profile.moves = [.step Dir.F, .step Dir.FL, .step Dir.FR]) ∧
    ((kindDef k).code = "KN" → (kindDef k).profile.moves = [.leap 1 2, .leap (-1) 2]) := by
  by_cases h : k < numKinds
  · have : ∀ k < numKinds,
      ((kindDef k).code = "PA" → (kindDef k).profile.moves = [.step Dir.F]) ∧
      ((kindDef k).code = "LA" → (kindDef k).profile.moves = [.slide Dir.F]) ∧
      ((kindDef k).code = "IR" → (kindDef k).profile.moves = [.step Dir.F, .step Dir.FL, .step Dir.FR]) ∧
      ((kindDef k).code = "KN" → (kindDef k).profile.moves = [.leap 1 2, .leap (-1) 2]) := by decide +kernel
    exact this k h
  · rw [kindDef_out h]
    refine ⟨?_, ?_, ?_, ?_⟩ <;> intro h' <;> simp at h'

theorem offset_none {s : Sq} {dx dy : Int} (h : (sqY s : Int) + dy < 0 ∨ (sqY s : Int) + dy ≥ 16) :
    offset s dx dy = none := by
  unfold offset onBoardI
  simp only [N]
  split
  · rename_i hc
    simp only [Bool.and_eq_true] at hc
    obtain ⟨⟨_, h3⟩, h4⟩ := hc
    have h5 : (sqY s : Int) + dy < 16 := of_decide_eq_true h4
    have h6 : 0 ≤ (sqY s : Int) + dy := of_decide_eq_true h3
    omega
  · rfl

/-- Section 8: an unpromoted pawn, lance or iron general on its last rank, or
a knight on its last two ranks. -/
def Piece.deadAt (q : Piece) (s : Sq) : Prop :=
  ((q.def.code = "PA" ∨ q.def.code = "LA" ∨ q.def.code = "IR") ∧
      ((q.color = .sente ∧ sqY s < 1) ∨ (q.color = .gote ∧ sqY s ≥ 15))) ∨
  (q.def.code = "KN" ∧ ((q.color = .sente ∧ sqY s < 2) ∨ (q.color = .gote ∧ sqY s ≥ 14)))

theorem step_none {c : Color} {s : Sq} {d : Dir} {k : Nat} (hk : 1 ≤ k) (hv : d.v = 1)
    (hy : (c = .sente ∧ sqY s < 1) ∨ (c = .gote ∧ sqY s ≥ 15)) : step c s d k = none := by
  unfold step absOf
  rcases hy with ⟨rfl, hy⟩ | ⟨rfl, hy⟩ <;> (dsimp only; apply offset_none; rw [hv]; omega)

theorem genStep_nil {o : Options} {p : Position} {c : Color} {s : Sq} {d : Dir} (hv : d.v = 1)
    (hy : (c = .sente ∧ sqY s < 1) ∨ (c = .gote ∧ sqY s ≥ 15)) :
    genComponent o p c s r (.step d) = [] := by
  simp only [genComponent, genStep]
  rw [step_none (Nat.le_refl 1) hv hy]

/-- Dead pieces have no move. -/
theorem dead_no_moves {o : Options} {p : Position} {s : Sq} {q : Piece} (hq : p.at s = some q)
    (hd : q.deadAt s) : baseMoves o p s = [] := by
  unfold baseMoves
  rw [hq]
  suffices hn : List.flatMap (genComponent o p q.color s q.rank) q.prof.moves = [] by
    simp only; rw [hn]; rfl
  rw [List.flatMap_eq_nil_iff]
  obtain ⟨hPA, hLA, hIR, hKN⟩ := moves_of_code q.kind
  intro mv hmv
  simp only [Piece.prof, Piece.def, Piece.rank] at hmv ⊢
  rcases hd with ⟨hc, hy⟩ | ⟨hc, hy⟩
  · rcases hc with hc | hc | hc
    · rw [hPA hc] at hmv; simp at hmv; subst hmv; exact genStep_nil rfl hy
    · rw [hLA hc] at hmv; simp at hmv; subst hmv
      simp only [genComponent, genSlide, ray]
      have : ((List.range N).drop 1).filterMap (fun k => step q.color s Dir.F k) = [] := by
        rw [List.filterMap_eq_nil_iff]
        intro k hk
        have : 1 ≤ k := by
          rw [List.mem_iff_getElem] at hk
          obtain ⟨i, hi, e⟩ := hk
          simp at e; omega
        exact step_none this rfl hy
      rw [this]; rfl
    · rw [hIR hc] at hmv; simp at hmv
      rcases hmv with rfl | rfl | rfl <;> exact genStep_nil rfl hy
  · rw [hKN hc] at hmv; simp at hmv
    rcases hmv with rfl | rfl <;>
    · simp only [genComponent, genLeap, absOf]
      rcases hy with ⟨hcol, hy⟩ | ⟨hcol, hy⟩ <;> rw [hcol] <;> dsimp only <;>
        rw [offset_none (by omega)]

end Tenjiku
