/-
Freezing (7.4) and burning (7.3): active tetrarchs are never frozen, and
theorem (b), the fire-demon invariant of 7.3 / section 12.
-/
import Proofs.Geometry

namespace Tenjiku

/-- One step of the seniority procedure of 7.4. -/
def actStep (p : Position) (act : List Sq) (t : Sq) : List Sq :=
  match p.at t with
  | some q =>
    if q.tetrarch && !(act.any fun a => adjacent a t && p.isColor a q.color.opp) then act ++ [t] else act
  | none => act

theorem activeTetrarchs_eq (p : Position) : activeTetrarchs p = p.order.foldl (actStep p) [] := rfl

theorem actStep_cases (p : Position) (act : List Sq) (t : Sq) :
    actStep p act t = act ∨ actStep p act t = act ++ [t] := by
  unfold actStep; split
  · split <;> simp
  · simp

theorem foldl_actStep_sub (p : Position) (L acc : List Sq) : ∀ x ∈ acc, x ∈ L.foldl (actStep p) acc := by
  induction L generalizing acc with
  | nil => simp
  | cons t L ih =>
    intro x hx
    apply ih
    rcases actStep_cases p acc t with h | h <;> rw [h] <;> simp [hx]

theorem isColor_iff {p : Position} {a : Sq} {c : Color} :
    p.isColor a c = true ↔ ∃ A, p.at a = some A ∧ A.color = c := by
  unfold Position.isColor; split <;> simp_all

theorem color_ne_opp (c : Color) : c ≠ c.opp := by cases c <;> simp [Color.opp]

theorem color_eq_of_ne_opp {a b : Color} (h : a ≠ b.opp) : a = b := by
  cases a <;> cases b <;> simp_all [Color.opp]

/-- No two active tetrarchs of opposite colours are adjacent. -/
def NoAdjacentEnemies (p : Position) (act : List Sq) : Prop :=
  ∀ a ∈ act, ∀ b ∈ act, adjacent a b = true → ∀ A B, p.at a = some A → p.at b = some B → A.color = B.color

theorem noAdj_foldl (p : Position) (L acc : List Sq) (h : NoAdjacentEnemies p acc) :
    NoAdjacentEnemies p (L.foldl (actStep p) acc) := by
  induction L generalizing acc with
  | nil => exact h
  | cons t L ih =>
    apply ih
    unfold actStep
    split
    · rename_i Q hQ
      split
      · rename_i hc
        simp only [Bool.and_eq_true, Bool.not_eq_true', List.any_eq_false, Bool.and_eq_true,
          not_and] at hc
        obtain ⟨_, hc⟩ := hc
        intro a ha b hb hab A B hA hB
        simp only [List.mem_append, List.mem_singleton] at ha hb
        rcases ha with ha | rfl <;> rcases hb with hb | rfl
        · exact h a ha b hb hab A B hA hB
        · rw [hQ] at hB; cases hB
          have := hc a ha hab
          rw [isColor_iff] at this
          exact color_eq_of_ne_opp (fun e => this ⟨A, hA, e⟩)
        · rw [hQ] at hA; cases hA
          rw [adjacent_comm] at hab
          have := hc b hb hab
          rw [isColor_iff] at this
          exact (color_eq_of_ne_opp (fun e => this ⟨B, hB, e⟩)).symm
        · rw [hA] at hB; cases hB; rfl
      · exact h
    · exact h

/-- An active tetrarch is never frozen (7.4). -/
theorem active_not_frozen {p : Position} {s : Sq} (h : s ∈ activeTetrarchs p) :
    frozenWith (activeTetrarchs p) p s = false := by
  have hn := noAdj_foldl p p.order [] (by intro a ha; simp at ha)
  rw [← activeTetrarchs_eq] at hn
  unfold frozenWith
  split
  · rename_i Q hQ
    rw [List.any_eq_false]
    intro a ha hc
    simp only [Bool.and_eq_true] at hc
    obtain ⟨hadj, hcol⟩ := hc
    obtain ⟨A, hA, hAc⟩ := isColor_iff.mp hcol
    have := hn a ha s h hadj A Q hA hQ
    rw [hAc] at this
    exact color_ne_opp Q.color this.symm
  · rfl

/-! ### Removing pieces that are not active tetrarchs -/

theorem any_congr_mem {l : List Sq} {f g : Sq → Bool} (h : ∀ a ∈ l, f a = g a) : l.any f = l.any g := by
  induction l with
  | nil => rfl
  | cons a l ih =>
    simp only [List.any_cons]
    rw [h a (by simp), ih (fun b hb => h b (by simp [hb]))]

theorem foldl_actStep_remove (p p' : Position) (R : List Sq) (g : Sq → Bool)
    (hat : ∀ s, p'.at s = if s ∈ R then none else p.at s)
    (hg : ∀ s q, s ∉ R → p.at s = some q → q.tetrarch = true → g s = true) :
    ∀ (L acc : List Sq), (∀ x ∈ L.foldl (actStep p) acc, x ∉ R) →
      L.foldl (actStep p) acc = (L.filter g).foldl (actStep p') acc := by
  intro L
  induction L with
  | nil => intro acc _; rfl
  | cons t L ih =>
    intro acc hfin
    have hacc : ∀ a ∈ acc, a ∉ R := fun a ha => hfin a (foldl_actStep_sub p (t :: L) acc a ha)
    -- the step on t agrees, or t is dropped by the filter and not added either
    have hsame : t ∉ R → actStep p' acc t = actStep p acc t := by
      intro htR
      unfold actStep
      rw [hat t, if_neg htR]
      split
      · rename_i Q _
        have : (acc.any fun a => adjacent a t && p'.isColor a Q.color.opp) =
            (acc.any fun a => adjacent a t && p.isColor a Q.color.opp) := by
          apply any_congr_mem
          intro a ha
          simp only [Position.isColor, hat a, if_neg (hacc a ha)]
        rw [this]
      · rfl
    simp only [List.foldl_cons, List.filter_cons]
    rcases actStep_cases p acc t with h | h
    · -- t is not added under p
      have hp' : g t = true → actStep p' acc t = acc := by
        intro _
        by_cases htR : t ∈ R
        · unfold actStep; rw [hat t, if_pos htR]
        · rw [hsame htR, h]
      split
      · simp only [List.foldl_cons]
        rw [hp' (by assumption), h]
        exact ih acc (by rw [← h]; exact hfin)
      · rw [h]; exact ih acc (by rw [← h]; exact hfin)
    · -- t is added: it is a tetrarch and not removed
      have htR : t ∉ R := hfin t (foldl_actStep_sub p L _ t (by rw [h]; simp))
      have hgt : g t = true := by
        unfold actStep at h
        split at h
        · rename_i Q hQ
          split at h
          · rename_i hc
            simp only [Bool.and_eq_true] at hc
            exact hg t Q htR hQ hc.1
          · simp at h
        · simp at h
      rw [if_pos hgt, List.foldl_cons, hsame htR]
      exact ih _ hfin

/-! ### Step 6 -/

theorem mem_activeBurnVictims {o : Options} {p : Position} {t : Sq} :
    t ∈ activeBurnVictims o p ↔ ∃ f F, f < 256 ∧ p.at f = some F ∧ F.burns = true ∧
      frozenWith (if o.freeze then activeTetrarchs p else []) p f = false ∧
      t ∈ neighbours f ∧ p.isColor t F.color.opp = true := by
  unfold activeBurnVictims
  simp only [List.mem_flatMap, List.mem_filter]
  constructor
  · rintro ⟨f, ⟨hfa, hf⟩, ht⟩
    split at hf
    · rename_i F hF
      rw [hF] at ht
      simp only [List.mem_filter] at ht
      simp only [Bool.and_eq_true, Bool.not_eq_true'] at hf
      simp only [allSquares, List.mem_range, N_eq] at hfa
      exact ⟨f, F, hfa, hF, hf.1, hf.2, ht.1, ht.2⟩
    · simp at hf
  · rintro ⟨f, F, hf, hF, hb, hfr, hn, hc⟩
    refine ⟨f, ⟨?_, ?_⟩, ?_⟩
    · simp only [allSquares, List.mem_range, N_eq]; exact hf
    · rw [hF]; simp [hb, hfr]
    · rw [hF]; simp [hn, hc]

/-! ### Theorem (b) -/

/-- The shape of the position after a move with which the game goes on:
steps 1-5 give some position `p4` (with the same board size), and step 6
burns from it. -/
theorem playMove_cont {o : Options} {p : Position} {m : Move} {q : Piece} (hq : p.at m.src = some q)
    (hr : (playMove o p m).result = none) :
    ∃ p4 : Position, p4.board.size = p.board.size ∧
      (playMove o p m).pos = { (p4.removeAll (activeBurnVictims o p4)).pruneOrder with stm := q.color.opp } := by
  unfold playMove at hr ⊢
  rw [hq] at hr ⊢
  dsimp only at hr ⊢
  split
  · rename_i h0; rw [if_pos h0] at hr; simp at hr
  · refine ⟨_, ?_, rfl⟩
    simp only [Position.pruneOrder]
    split <;> split <;> simp [Position.size_set, Position.size_removeAll]

theorem frozenWith_congr {A : List Sq} {P Q : Position} {f : Sq} (hf : P.at f = Q.at f)
    (ha : ∀ a ∈ A, P.at a = Q.at a) : frozenWith A P f = frozenWith A Q f := by
  unfold frozenWith
  rw [hf]
  split
  · apply any_congr_mem
    intro a h
    simp only [Position.isColor, ha a h]
  · rfl

/-- Theorem (b), 7.3 and section 12 (v1.6): in every position reached by a
move after which the game continues, no piece stands adjacent to an
unfrozen enemy fire demon. (`hsize`: the board has 256 squares, as every
position parsed from a SFEN has; moves keep the size.) -/
theorem fire_demon_invariant {o : Options} {p : Position} {m : Move} (hsize : p.board.size = 256)
    (hm : m ∈ legalMoves o p) (hr : (playMove o p m).result = none) {f t : Sq} {F X : Piece}
    (hF : (playMove o p m).pos.at f = some F) (hb : F.burns = true)
    (hfz : frozen o (playMove o p m).pos f = false)
    (hX : (playMove o p m).pos.at t = some X) (hc : X.color = F.color.opp) : adjacent f t = false := by
  obtain ⟨_, q, hq, _, _⟩ := mem_legalMoves hm
  obtain ⟨p4, hs4, hP⟩ := playMove_cont hq hr
  rw [hP] at hF hX hfz
  generalize hV : activeBurnVictims o p4 = V at hF hX hfz
  have hat : ∀ s, ({ (p4.removeAll V).pruneOrder with stm := q.color.opp } : Position).at s =
      if s ∈ V then none else p4.at s := fun s => by simp [Position.at_removeAll]
  have hsz : ∀ s, ({ (p4.removeAll V).pruneOrder with stm := q.color.opp } : Position).at s ≠ none → s < 256 := by
    intro s hs
    apply Classical.byContradiction
    intro hn
    apply hs
    apply Position.at_out
    simp [Position.pruneOrder, Position.size_removeAll, hs4, hsize]; somega
  have hf256 := hsz f (by rw [hF]; simp)
  have ht256 := hsz t (by rw [hX]; simp)
  rw [hat] at hF hX
  have hfV : f ∉ V := by intro h; rw [if_pos h] at hF; simp at hF
  have htV : t ∉ V := by intro h; rw [if_pos h] at hX; simp at hX
  rw [if_neg hfV] at hF
  rw [if_neg htV] at hX
  -- f burns in step 6
  have hfr : frozenWith (if o.freeze then activeTetrarchs p4 else []) p4 f = false := by
    cases hfo : o.freeze
    · simp only [Bool.false_eq_true, ↓reduceIte]
      unfold frozenWith; split <;> rfl
    · simp only [↓reduceIte]
      -- active tetrarchs are never burned in step 6
      have hfin : ∀ a ∈ activeTetrarchs p4, a ∉ V := by
        intro a ha haV
        rw [← hV, mem_activeBurnVictims] at haV
        obtain ⟨f', F', _, hF', _, hfr', hn', hc'⟩ := haV
        rw [hfo] at hfr'
        simp only [↓reduceIte] at hfr'
        unfold frozenWith at hfr'
        rw [hF'] at hfr'
        simp only [List.any_eq_false, Bool.and_eq_true, not_and] at hfr'
        apply hfr' a ha _ hc'
        rw [adjacent_iff, dist_comm]
        exact (mem_neighbours.mp hn').2
      -- and the active set is the same after step 6
      have hA : activeTetrarchs ({ (p4.removeAll V).pruneOrder with stm := q.color.opp } : Position)
          = activeTetrarchs p4 := by
        rw [activeTetrarchs_eq, activeTetrarchs_eq]
        have ho : ({ (p4.removeAll V).pruneOrder with stm := q.color.opp } : Position).order =
            p4.order.filter (fun s => match (p4.removeAll V).at s with | some q => q.tetrarch | none => false) := by
          simp only [Position.pruneOrder, Position.order_removeAll]; rfl
        rw [ho]
        symm
        exact foldl_actStep_remove p4 _ V _ hat
          (fun s q' hs hq' ht => by simp [Position.at_removeAll, hs, hq', ht]) p4.order []
          (by rw [← activeTetrarchs_eq]; exact hfin)
      unfold frozen at hfz
      rw [hfo, hA] at hfz
      simp only [Bool.true_and] at hfz
      rw [← hfz]
      symm
      apply frozenWith_congr
      · rw [hat, if_neg hfV]
      · intro a ha; rw [hat, if_neg (hfin a ha)]
  cases hadj : adjacent f t
  · rfl
  exfalso
  apply htV
  rw [← hV, mem_activeBurnVictims]
  exact ⟨f, F, hf256, hF, hb, hfr, mem_neighbours.mpr ⟨ht256, adjacent_iff.mp hadj⟩,
    isColor_iff.mpr ⟨X, hX, hc⟩⟩

/-- Moves keep the board size, so the hypothesis of theorem (b) holds in
every position of a game that starts from a 256-square board. -/
theorem playMove_size (o : Options) (p : Position) (m : Move) :
    (playMove o p m).pos.board.size = p.board.size := by
  unfold playMove
  split
  · rfl
  · dsimp only
    split <;> simp only [Position.pruneOrder] <;> split <;> (try split) <;>
      simp [Position.size_set, Position.size_removeAll]

end Tenjiku
