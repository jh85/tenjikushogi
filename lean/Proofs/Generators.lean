/-
What every generated move satisfies: it starts on its piece's square, its
squares are on the board, it never ends on a friendly piece (unless it
returns to its start), and its first-step capture square holds an enemy.
-/
import Proofs.Geometry

namespace Tenjiku

def MoveOK (p : Position) (c : Color) (s : Sq) (m : Move) : Prop :=
  m.src = s ∧ m.dst < 256 ∧ (m.dst = s ∨ canLand p c m.dst = true) ∧
    ∀ t, m.mid = some t → t < 256 ∧ isEnemy p c t = true

theorem canLand_of_enemy {p : Position} {c : Color} {t : Sq} (h : isEnemy p c t = true) :
    canLand p c t = true := by
  unfold isEnemy at h; unfold canLand
  unfold Position.isColor at *
  split at h
  · rename_i q _; simp only [beq_iff_eq] at h; rw [h]; cases c <;> rfl
  · simp at h

theorem canLand_of_empty {p : Position} {c : Color} {t : Sq} (h : p.isEmpty t = true) :
    canLand p c t = true := by
  unfold Position.isEmpty at h; unfold canLand Position.isColor
  split
  · rename_i q hq; rw [hq] at h; simp at h
  · rfl

theorem step_lt {c : Color} {s t : Sq} {d : Dir} {k : Nat} (h : step c s d k = some t) : t < 256 :=
  (offset_some h).1

theorem mem_ray_lt {c : Color} {s : Sq} {d : Dir} {k t : Nat} (h : t ∈ ray c s d k) : t < 256 := by
  unfold ray at h
  simp only [List.mem_filterMap] at h
  obtain ⟨_, _, h⟩ := h
  exact step_lt h

theorem base_ok {p : Position} {c : Color} {s t : Sq} (ht : t < 256) (hl : canLand p c t = true) :
    MoveOK p c s (base s t) := ⟨rfl, ht, Or.inr hl, by simp [base]⟩

theorem pass_ok {p : Position} {c : Color} {s : Sq} (hs : s < 256) : MoveOK p c s (base s s) :=
  ⟨rfl, hs, Or.inl rfl, by simp [base]⟩

theorem slideOver_ok {p : Position} {c : Color} {s : Sq} {l : List Sq} (hl : ∀ t ∈ l, t < 256)
    {m : Move} (h : m ∈ slideOver p c s l) : MoveOK p c s m := by
  induction l with
  | nil => simp [slideOver] at h
  | cons t ts ih =>
    simp only [slideOver] at h
    split at h
    · rename_i he
      simp only [List.mem_cons] at h
      rcases h with rfl | h
      · exact base_ok (hl t (by simp)) (canLand_of_empty he)
      · exact ih (fun x hx => hl x (by simp [hx])) h
    · split at h
      · rename_i he
        simp only [List.mem_singleton] at h; subst h
        exact base_ok (hl t (by simp)) (canLand_of_enemy he)
      · simp at h

theorem jumpSlide_ok {o : Options} {p : Position} {c : Color} {s : Sq} {own : Nat} (l : List Sq) (j : Nat)
    (hl : ∀ t ∈ l, t < 256) {m : Move} (h : m ∈ genJumpSlide.go o p c s own l j) : MoveOK p c s m := by
  induction l generalizing j with
  | nil => simp [genJumpSlide.go] at h
  | cons t ts ih =>
    have ht := hl t (by simp)
    have hts : ∀ x ∈ ts, x < 256 := fun x hx => hl x (by simp [hx])
    simp only [genJumpSlide.go] at h
    split at h
    · rename_i hn
      simp only [List.mem_append, mem_ite_nil', List.mem_singleton] at h
      rcases h with ⟨_, rfl⟩ | h
      · exact base_ok ht (canLand_of_empty (by simp [Position.isEmpty, hn]))
      · exact ih _ hts h
    · rename_i q hq
      simp only [List.mem_append, mem_ite_nil', List.mem_singleton] at h
      rcases h with ⟨hc, rfl⟩ | ⟨_, h⟩
      · refine base_ok ht ?_
        simp only [Bool.and_eq_true, bne_iff_ne, ne_eq] at hc
        unfold canLand Position.isColor; rw [hq]; simp [hc.1]
      · exact ih _ hts h

theorem areaVisit_ok {p : Position} {c : Color} {s : Sq} (ns : List Sq) (hn : ∀ x ∈ ns, x < 256)
    (acc : List Sq × List Sq) (hacc : ∀ t ∈ acc.1, t < 256 ∧ (t = s ∨ canLand p c t = true)) :
    ∀ t ∈ (ns.foldl (areaVisit p c s) acc).1, t < 256 ∧ (t = s ∨ canLand p c t = true) := by
  induction ns generalizing acc with
  | nil => exact hacc
  | cons t ts ih =>
    simp only [List.foldl_cons]
    apply ih (fun x hx => hn x (by simp [hx]))
    have ht := hn t (by simp)
    unfold areaVisit
    split
    · rename_i hc
      intro x hx
      simp only [List.mem_append, List.mem_singleton] at hx
      rcases hx with hx | rfl
      · exact hacc x hx
      · simp only [Bool.or_eq_true, beq_iff_eq] at hc
        rcases hc with rfl | he
        · exact ⟨ht, Or.inl rfl⟩
        · exact ⟨ht, Or.inr (canLand_of_empty he)⟩
    · split
      · rename_i he
        intro x hx
        simp only [List.mem_append, List.mem_singleton] at hx
        rcases hx with hx | rfl
        · exact hacc x hx
        · exact ⟨ht, Or.inr (canLand_of_enemy he)⟩
      · exact hacc

theorem areaStep_ok {p : Position} {c : Color} {s : Sq} (fr : List Sq) :
    ∀ t ∈ (areaStep p c s fr).1, t < 256 ∧ (t = s ∨ canLand p c t = true) := by
  unfold areaStep
  suffices H : ∀ (fr : List Sq) (acc : List Sq × List Sq), (∀ t ∈ acc.1, t < 256 ∧ (t = s ∨ canLand p c t = true)) →
      ∀ t ∈ (fr.foldl (fun acc f => (neighbours f).foldl (areaVisit p c s) acc) acc).1,
        t < 256 ∧ (t = s ∨ canLand p c t = true) from
    H fr ([], []) (by simp)
  intro fr
  induction fr with
  | nil => intro acc h; exact h
  | cons f fs ih =>
    intro acc hacc
    exact ih _ (areaVisit_ok _ (fun x hx => (mem_neighbours.mp hx).1) acc hacc)

theorem mem_diagNeighbours_lt {t u : Sq} (h : u ∈ diagNeighbours t) : u < 256 := by
  unfold diagNeighbours at h
  simp only [List.mem_filterMap] at h
  obtain ⟨_, _, h⟩ := h
  exact (offset_some h).1

theorem genComponent_ok {o : Options} {p : Position} {c : Color} {s : Sq} {own : Nat} (hs : s < 256)
    {mv : Movement} {m : Move} (h : m ∈ genComponent o p c s own mv) : MoveOK p c s m := by
  cases mv with
  | step d =>
    simp only [genComponent, genStep] at h
    split at h
    · rename_i t ht
      split at h
      · rename_i hl; simp at h; subst h; exact base_ok (step_lt ht) hl
      · simp at h
    · simp at h
  | slide d => exact slideOver_ok (fun t ht => mem_ray_lt (List.mem_of_mem_take ht)) h
  | slide2 d => exact slideOver_ok (fun t ht => mem_ray_lt (List.mem_of_mem_take ht)) h
  | leap u v =>
    simp only [genComponent, genLeap] at h
    split at h
    · rename_i t ht
      split at h
      · rename_i hl; simp at h; subst h; exact base_ok (offset_some ht).1 hl
      · simp at h
    · simp at h
  | lion =>
    simp only [genComponent, genLion] at h
    simp only [List.mem_append, List.mem_map, List.mem_filter, List.mem_flatMap, mem_ite_nil',
      List.mem_singleton] at h
    rcases h with ((⟨t, ⟨ht, hl⟩, rfl⟩ | ⟨t, ⟨ht, hl⟩, rfl⟩) | ⟨t1, ⟨ht1, he⟩, t2, ⟨ht2, hl⟩, rfl⟩) | ⟨_, rfl⟩
    · exact base_ok (mem_neighbours.mp ht).1 hl
    · refine base_ok ?_ hl
      simp [squaresAtDist, allSquares, N_eq] at ht; exact ht.1
    · refine ⟨rfl, (mem_neighbours.mp ht2).1, ?_, ?_⟩
      · simp only [Bool.or_eq_true, beq_iff_eq] at hl; exact hl
      · intro t e; simp at e; subst e; exact ⟨(mem_neighbours.mp ht1).1, he⟩
    · exact pass_ok hs
  | lionLine d =>
    simp only [genComponent, genLionLine] at h
    split at h
    · simp at h
    · rename_i t1 h1
      simp only [List.mem_append] at h
      rcases h with ((h | h) | h) | h
      · simp only [mem_ite_nil', List.mem_singleton] at h
        obtain ⟨hl, rfl⟩ := h; exact base_ok (step_lt h1) hl
      · split at h
        · rename_i t h2
          simp only [mem_ite_nil', List.mem_singleton] at h
          obtain ⟨hl, rfl⟩ := h; exact base_ok (step_lt h2) hl
        · simp at h
      · simp only [mem_ite_nil'] at h
        obtain ⟨he, h⟩ := h
        simp only [List.mem_append, List.mem_singleton] at h
        rcases h with h | rfl
        · split at h
          · rename_i t h2
            simp only [mem_ite_nil', List.mem_singleton] at h
            obtain ⟨hl, rfl⟩ := h
            refine ⟨rfl, step_lt h2, Or.inr hl, ?_⟩
            intro t e; simp at e; subst e; exact ⟨step_lt h1, he⟩
          · simp at h
        · refine ⟨rfl, hs, Or.inl rfl, ?_⟩
          intro t e; simp at e; subst e; exact ⟨step_lt h1, he⟩
      · simp only [mem_ite_nil', List.mem_singleton] at h
        obtain ⟨_, rfl⟩ := h; exact pass_ok hs
  | diagDouble =>
    simp only [genComponent, genDiagDouble] at h
    simp only [List.mem_append] at h
    rcases h with (h | h) | h
    · simp only [List.mem_map, List.mem_filter, List.mem_filterMap] at h
      obtain ⟨t, ⟨⟨d, _, hd⟩, hl⟩, rfl⟩ := h
      exact base_ok (offset_some hd).1 hl
    · simp only [List.mem_map, List.mem_filter, List.mem_flatMap] at h
      obtain ⟨t1, ⟨ht1, he⟩, t2, ⟨ht2, hl⟩, rfl⟩ := h
      refine ⟨rfl, mem_diagNeighbours_lt ht2, ?_, ?_⟩
      · simp only [Bool.or_eq_true, beq_iff_eq] at hl; exact hl
      · intro t e; simp at e; subst e; exact ⟨mem_diagNeighbours_lt ht1, he⟩
    · split at h
      · simp at h; subst h; exact pass_ok hs
      · simp at h
  | jumpSlide d => exact jumpSlide_ok _ _ (fun t ht => mem_ray_lt ht) h
  | area =>
    simp only [genComponent, genArea] at h
    simp only [List.mem_map, List.mem_eraseDups, List.mem_append] at h
    obtain ⟨t, ht, rfl⟩ := h
    have := match ht with
      | Or.inl (Or.inl h) => areaStep_ok _ t h
      | Or.inl (Or.inr h) => areaStep_ok _ t h
      | Or.inr h => areaStep_ok _ t h
    exact ⟨rfl, this.1, this.2, by simp [base]⟩
  | tSkipSlide d => exact slideOver_ok (fun t ht => mem_ray_lt ht) h
  | tArea =>
    simp only [genComponent, genTArea] at h
    simp only [List.mem_map, List.mem_eraseDups] at h
    obtain ⟨t, ht, rfl⟩ := h
    unfold tAreaDests at ht
    simp only [List.mem_flatMap, List.mem_append, mem_ite_nil', List.mem_singleton, List.mem_filter,
      Bool.and_eq_true] at ht
    obtain ⟨a1, _, a2, ha2, h⟩ := ht
    rcases h with ⟨⟨_, hl⟩, rfl⟩ | ⟨_, ht, _, hl⟩
    · exact base_ok (mem_neighbours.mp ha2).1 hl
    · exact base_ok (mem_neighbours.mp ht).1 hl
  | tIgui =>
    simp only [genComponent, genTIgui] at h
    simp only [List.mem_map, List.mem_filter] at h
    obtain ⟨t, ⟨ht, he⟩, rfl⟩ := h
    refine ⟨rfl, hs, Or.inl rfl, ?_⟩
    intro t' e; simp at e; subst e; exact ⟨(mem_neighbours.mp ht).1, he⟩

/-- Every legal move of a 256-square position is a well-formed move of the
side to move. -/
theorem legal_ok {o : Options} {p : Position} {m : Move} (hsize : p.board.size = 256)
    (h : m ∈ legalMoves o p) : MoveOK p p.stm m.src m := by
  unfold legalMoves at h
  split at h
  · simp at h
  · simp only [List.mem_flatMap, mem_ite_nil', Bool.and_eq_true, Bool.not_eq_true'] at h
    obtain ⟨s, _, ⟨hs, _⟩, b, hb, hw⟩ := h
    obtain ⟨e1, e2, e3⟩ := mem_writtenForms hw
    unfold baseMoves at hb
    split at hb
    · simp at hb
    · rename_i q hq
      have hs256 : s < 256 := by
        apply Classical.byContradiction; intro hn
        rw [Position.at_out p s (by somega)] at hq; cases hq
      have hc : q.color = p.stm := by simp [Position.isColor, hq] at hs; exact hs
      simp only [List.mem_eraseDups, List.mem_flatMap] at hb
      obtain ⟨mv, _, hmv⟩ := hb
      have := genComponent_ok hs256 hmv
      rw [hc] at this
      obtain ⟨h1, h2, h3, h4⟩ := this
      refine ⟨rfl, by rw [e3]; exact h2, ?_, ?_⟩
      · rw [e3, e1, h1]; exact h3
      · rw [e2]; exact h4

end Tenjiku
