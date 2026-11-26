/-
Basic lemmas about the model: board updates, the origin of legal moves,
and the side to move after a move.
-/
import Tenjiku

namespace Tenjiku

/-- `omega` after unfolding the square type `Sq := Nat`, which `omega`
does not see through. -/
macro "somega" : tactic => `(tactic| ((try simp only [Sq, Int.ofNat_eq_natCast] at *) <;> omega))

/-! ### Board updates -/

theorem Position.size_set (p : Position) (s : Sq) (x : Option Piece) :
    (p.set s x).board.size = p.board.size := by
  simp [Position.set]

theorem Position.at_set (p : Position) (s t : Sq) (x : Option Piece) :
    (p.set s x).at t = if s = t ∧ s < p.board.size then x else p.at t := by
  simp only [Position.at, Position.set]
  by_cases h : s = t
  · subst h
    by_cases hs : s < p.board.size
    · simp [hs, Array.set!]
    · simp [hs, Array.set!, Array.setIfInBounds]
  · simp [h, Array.set!]

theorem Position.at_out (p : Position) (t : Sq) (h : ¬ t < p.board.size) : p.at t = none := by
  simp [Position.at, Array.getElem?_eq_none (Nat.le_of_not_lt h)]

theorem Position.size_removeAll (p : Position) (l : List Sq) :
    (p.removeAll l).board.size = p.board.size := by
  induction l generalizing p with
  | nil => rfl
  | cons a l ih =>
    simp only [Position.removeAll, List.foldl_cons] at *
    rw [ih]; exact Position.size_set _ _ _

theorem Position.at_removeAll (p : Position) (l : List Sq) (t : Sq) :
    (p.removeAll l).at t = if t ∈ l then none else p.at t := by
  induction l generalizing p with
  | nil => simp [Position.removeAll]
  | cons a l ih =>
    have : (p.removeAll (a :: l)) = (p.set a none).removeAll l := rfl
    rw [this, ih, Position.at_set]
    by_cases h1 : t ∈ l
    · simp [h1]
    · by_cases h2 : a = t
      · subst h2
        by_cases h3 : a < p.board.size
        · simp [h1, h3]
        · simp [h1, h3, Position.at_out p a h3]
      · simp [h1, h2, Ne.symm h2]

@[simp] theorem Position.at_with_stm (p : Position) (c : Color) (o : List Sq) (t : Sq) :
    ({ p with stm := c, order := o } : Position).at t = p.at t := rfl

@[simp] theorem Position.at_with_stm' (p : Position) (c : Color) (t : Sq) :
    ({ p with stm := c } : Position).at t = p.at t := rfl

@[simp] theorem Position.order_removeAll (p : Position) (l : List Sq) :
    (p.removeAll l).order = p.order := by
  induction l generalizing p with
  | nil => rfl
  | cons a l ih => exact ih (p.set a none)

@[simp] theorem Position.at_pruneOrder (p : Position) (t : Sq) : p.pruneOrder.at t = p.at t := rfl

@[simp] theorem Position.stm_pruneOrder (p : Position) : p.pruneOrder.stm = p.stm := rfl

@[simp] theorem Position.stm_set (p : Position) (s : Sq) (x : Option Piece) :
    (p.set s x).stm = p.stm := rfl

@[simp] theorem Position.stm_removeAll (p : Position) (l : List Sq) :
    (p.removeAll l).stm = p.stm := by
  induction l generalizing p with
  | nil => rfl
  | cons a l ih => exact ih (p.set a none)

/-! ### Where legal moves come from -/

theorem mem_slideOver {p : Position} {c : Color} {s : Sq} {l : List Sq} {m : Move}
    (h : m ∈ slideOver p c s l) : m.src = s := by
  induction l with
  | nil => simp [slideOver] at h
  | cons t ts ih =>
    simp only [slideOver] at h
    split at h
    · simp at h; rcases h with h | h
      · subst h; rfl
      · exact ih h
    · split at h <;> simp_all [base]

theorem mem_genJumpSlide_go {o : Options} {p : Position} {c : Color} {s : Sq} {own : Nat}
    (l : List Sq) (j : Nat) {m : Move} (h : m ∈ genJumpSlide.go o p c s own l j) : m.src = s := by
  induction l generalizing j with
  | nil => simp [genJumpSlide.go] at h
  | cons t ts ih =>
    simp only [genJumpSlide.go] at h
    split at h
    · simp at h; rcases h with ⟨_, h⟩ | h
      · subst h; rfl
      · exact ih _ h
    · simp at h; rcases h with ⟨_, h⟩ | ⟨_, h⟩
      · subst h; rfl
      · exact ih _ h

theorem mem_genComponent {o : Options} {p : Position} {c : Color} {s : Sq} {own : Nat}
    {mv : Movement} {m : Move} (h : m ∈ genComponent o p c s own mv) : m.src = s := by
  cases mv with
  | step d =>
    simp only [genComponent, genStep] at h; split at h <;> (try split at h) <;> simp_all [base]
  | slide d => exact mem_slideOver h
  | slide2 d => exact mem_slideOver h
  | leap u v =>
    simp only [genComponent, genLeap] at h; split at h <;> (try split at h) <;> simp_all [base]
  | lion =>
    simp only [genComponent, genLion] at h
    simp [base] at h
    rcases h with ⟨_, _, h⟩ | ⟨_, _, h⟩ | ⟨_, _, _, _, h⟩ | ⟨_, h⟩ <;> (subst h; rfl)
  | lionLine d =>
    simp only [genComponent, genLionLine] at h
    split at h
    · simp at h
    · simp only [List.mem_append] at h
      rcases h with ((h | h) | h) | h
      · split at h <;> simp_all [base]
      · split at h
        · split at h <;> simp_all [base]
        · simp at h
      · split at h
        · simp only [List.mem_append] at h
          rcases h with h | h
          · split at h
            · split at h <;> simp_all
            · simp at h
          · simp at h; subst h; rfl
        · simp at h
      · split at h <;> simp_all [base]
  | diagDouble =>
    simp only [genComponent, genDiagDouble] at h
    simp [base] at h
    rcases h with ⟨_, _, h⟩ | ⟨_, _, _, _, h⟩ | ⟨_, h⟩ <;> (subst h; rfl)
  | jumpSlide d => exact mem_genJumpSlide_go _ _ h
  | area =>
    simp only [genComponent, genArea] at h
    simp [base] at h
    obtain ⟨_, _, h⟩ := h; subst h; rfl
  | tSkipSlide d => exact mem_slideOver h
  | tArea =>
    simp only [genComponent, genTArea] at h
    simp [base] at h
    obtain ⟨_, _, h⟩ := h; subst h; rfl
  | tIgui =>
    simp only [genComponent, genTIgui] at h
    simp at h
    obtain ⟨_, _, h⟩ := h; subst h; rfl

theorem mem_baseMoves {o : Options} {p : Position} {s : Sq} {m : Move}
    (h : m ∈ baseMoves o p s) : m.src = s ∧ ∃ q, p.at s = some q := by
  unfold baseMoves at h
  split at h
  · simp at h
  · rename_i q hq
    simp [List.mem_eraseDups] at h
    obtain ⟨mv, _, h⟩ := h
    exact ⟨mem_genComponent h, q, hq⟩

theorem mem_writtenForms {o : Options} {p : Position} {m m' : Move}
    (h : m' ∈ writtenForms o p m) : m'.src = m.src ∧ m'.mid = m.mid ∧ m'.dst = m.dst := by
  unfold writtenForms at h
  split at h
  · simp at h
  · dsimp only at h
    have key : m' = m ∨ m' = { m with promo := true } := by
      repeat' split at h
      all_goals simp at h
      all_goals first | exact Or.inl h | exact h | skip
    rcases key with h | h <;> (subst h; simp)

/-- A legal move starts on a square that holds an unfrozen piece of the side
to move, and both sides have a royal piece. -/
theorem mem_legalMoves {o : Options} {p : Position} {m : Move} (h : m ∈ legalMoves o p) :
    bothHaveRoyals p = true ∧ ∃ q, p.at m.src = some q ∧ q.color = p.stm ∧ frozen o p m.src = false := by
  unfold legalMoves at h
  split at h
  · simp at h
  · rename_i hb
    simp at hb
    refine ⟨hb, ?_⟩
    simp at h
    obtain ⟨s, _, ⟨hs, hf⟩, b, hb, hw⟩ := h
    obtain ⟨h1, _⟩ := mem_writtenForms hw
    obtain ⟨h2, q, hq⟩ := mem_baseMoves hb
    rw [h1, h2]
    refine ⟨q, hq, ?_, hf⟩
    simp [Position.isColor, hq] at hs; exact hs

theorem legalMoves_nil {o : Options} {p : Position} (h : bothHaveRoyals p = false) :
    legalMoves o p = [] := by
  simp [legalMoves, h]

/-! ### The side to move after a move -/

theorem playMove_stm {o : Options} {p : Position} {m : Move} {q : Piece} (hq : p.at m.src = some q) :
    (playMove o p m).pos.stm = q.color.opp := by
  unfold playMove
  rw [hq]
  simp only
  split <;> simp

theorem playMove_stm_legal {o : Options} {p : Position} {m : Move} (h : m ∈ legalMoves o p) :
    (playMove o p m).pos.stm = p.stm.opp := by
  obtain ⟨_, q, hq, hc, _⟩ := mem_legalMoves h
  rw [playMove_stm hq, hc]

end Tenjiku
