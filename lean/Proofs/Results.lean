/-
Theorem (d): the game result is exactly one of Sente wins, Gote wins, draw,
ongoing, and the rules of section 9 never compete in a game reached by
legal moves.
-/
import Proofs.Lemmas

namespace Tenjiku

/-! ### (d), part 1: the four outcomes -/

/-- The four outcomes; `Game.status` returns exactly one of them (the
string is the reason, which does not affect the outcome). -/
inductive Outcome | senteWins | goteWins | draw | ongoing
  deriving DecidableEq

def Game.outcome (o : Options) (g : Game) : Outcome :=
  match g.status o with
  | none => .ongoing
  | some (.senteWins, _) => .senteWins
  | some (.goteWins, _) => .goteWins
  | some (.draw, _) => .draw

theorem Game.outcome_spec (o : Options) (g : Game) :
    (g.outcome o = .ongoing ↔ g.status o = none) ∧
    (g.outcome o = .senteWins ↔ ∃ s, g.status o = some (.senteWins, s)) ∧
    (g.outcome o = .goteWins ↔ ∃ s, g.status o = some (.goteWins, s)) ∧
    (g.outcome o = .draw ↔ ∃ s, g.status o = some (.draw, s)) := by
  unfold Game.outcome
  split <;> simp_all

/-! ### Royal counts -/

theorem bothHaveRoyals_iff (p : Position) :
    bothHaveRoyals p = true ↔ p.royals .sente ≠ 0 ∧ p.royals .gote ≠ 0 := by
  simp [bothHaveRoyals]; omega

theorem outcomeAfter_none_iff (p : Position) (c : Color) :
    outcomeAfter p c = none ↔ bothHaveRoyals p = true := by
  rw [bothHaveRoyals_iff]
  unfold outcomeAfter
  cases c <;> simp [Color.opp] <;> split <;> simp_all <;> split <;> simp_all <;> split <;> simp_all
    <;> omega

theorem staticResult_none_iff (p : Position) : staticResult p = none ↔ bothHaveRoyals p = true := by
  unfold staticResult
  split <;> simp_all [← outcomeAfter_none_iff p p.stm.opp]

/-- In the branch of rule 9.1 the opponent has no royal piece left. -/
theorem royals_after_capture (p : Position) (q : Piece) (caps : List Sq) (src dst : Sq) (b : Bool)
    (hq : q.color = c) (h0 : royalsAfterRemoving p c.opp caps = 0) :
    (if b then ((p.removeAll caps).set src none).set dst (some q) else p.removeAll caps).royals c.opp = 0 := by
  have hle : ∀ (p' : Position), (∀ t, p'.at t = none ∨ p'.at t = some q ∨ (t ∉ caps ∧ p'.at t = p.at t)) →
      p'.royals c.opp = 0 := by
    intro p' hp
    apply Nat.eq_zero_of_le_zero
    rw [← h0]
    apply List.countP_mono_left
    intro t _ ht
    rcases hp t with h | h | ⟨hc, h⟩
    · simp [h] at ht
    · simp [h, hq] at ht; cases c <;> simp [Color.opp] at ht
    · rw [h] at ht; simp [hc]; exact ht
  apply hle
  intro t
  split
  · rw [Position.at_set, Position.at_set, Position.at_removeAll]
    split
    · right; left; rfl
    · split
      · left; rfl
      · split
        · left; rfl
        · right; right; simp_all
  · rw [Position.at_removeAll]
    split
    · left; rfl
    · right; right; simp_all

/-- A move whose result is "ongoing" leaves both sides a royal piece; a move
that ends the game leaves a side without one. -/
theorem playMove_result_iff {o : Options} {p : Position} {m : Move} (hm : m ∈ legalMoves o p) :
    (playMove o p m).result = none ↔ bothHaveRoyals (playMove o p m).pos = true := by
  obtain ⟨_, q, hq, _, _⟩ := mem_legalMoves hm
  unfold playMove
  rw [hq]
  dsimp only
  split
  · rename_i h0
    simp only [reduceCtorEq, false_iff, Bool.not_eq_true]
    have hz := royals_after_capture (c := q.color) p q (captures p m) m.src m.dst (m.dst != m.src) rfl
      (by simpa using h0)
    revert hz
    generalize (if (m.dst != m.src) = true then ((p.removeAll (captures p m)).set m.src none).set m.dst (some q)
      else p.removeAll (captures p m)) = p1
    intro hz
    have e : ∀ c (o' : List Sq), (({ p1 with stm := q.color.opp, order := o' } : Position).pruneOrder).royals c
        = p1.royals c := fun _ _ => rfl
    cases h : bothHaveRoyals _
    · rfl
    · rw [bothHaveRoyals_iff, e, e] at h
      cases hc : q.color
      · rw [hc] at hz; exact absurd hz h.2
      · rw [hc] at hz; exact absurd hz h.1
  · exact outcomeAfter_none_iff _ _

/-! ### Games -/

theorem Game.after_play (o : Options) (g : Game) (m : Move) :
    (g.play o m).after = g.after ++ [(playMove o g.current m).pos] := by
  unfold Game.play; dsimp only; split <;> (try split) <;> rfl

theorem Game.start_play (o : Options) (g : Game) (m : Move) : (g.play o m).start = g.start := by
  unfold Game.play; dsimp only; split <;> (try split) <;> rfl

theorem Game.current_play (o : Options) (g : Game) (m : Move) :
    (g.play o m).current = (playMove o g.current m).pos := by
  simp [Game.current, Game.after_play]

theorem Game.history_play (o : Options) (g : Game) (m : Move) :
    (g.play o m).history = g.history ++ [(playMove o g.current m).pos] := by
  simp [Game.history, Game.after_play, Game.start_play]

theorem Game.history_eq (g : Game) : g.history = g.history.dropLast ++ [g.current] := by
  rcases List.eq_nil_or_concat g.after with h | ⟨L, x, h⟩
  · simp [Game.history, Game.current, h]
  · simp [Game.history, Game.current, h]
    rw [List.dropLast_cons_of_ne_nil (by simp)]
    simp

theorem Game.mem_history {g : Game} {P : Position} (h : P ∈ g.history) :
    P ∈ g.history.dropLast ∨ P = g.current := by
  rw [Game.history_eq g] at h
  simpa using h

theorem Game.result_play_some (o : Options) (g : Game) (m : Move) {r : Result}
    (h : (playMove o g.current m).result = some r) : (g.play o m).result = some (r, "royal") := by
  unfold Game.play; simp only; rw [h]

theorem Game.result_play_none (o : Options) (g : Game) (m : Move)
    (h : (playMove o g.current m).result = none) (hg : g.result = none)
    (hn : (playMove o g.current m).pos ∉ g.history) : (g.play o m).result = none := by
  unfold Game.play; simp only; rw [h]; simp only
  have : (g.history ++ [(playMove o g.current m).pos]).countP (· == (playMove o g.current m).pos) = 1 := by
    rw [List.countP_append]
    have : g.history.countP (· == (playMove o g.current m).pos) = 0 := by
      rw [List.countP_eq_zero]; intro a ha; simp; intro e; subst e; exact hn ha
    simp [this]
  have e2 : ({ g with after := g.after ++ [(playMove o g.current m).pos] } : Game).history
      = g.history ++ [(playMove o g.current m).pos] := by simp [Game.history]
  rw [e2, this]; simpa using hg

theorem Game.legal_eq (o : Options) (g : Game) (h : g.status o = none) : g.legal o = legalMoves o g.current := by
  simp [Game.legal, h]

theorem Game.result_of_status {o : Options} {g : Game} (h : g.status o = none) : g.result = none := by
  unfold Game.status at h; split at h <;> simp_all

/-- Games reached from a set-up position by legal moves, each played while
the game was not over. -/
inductive Reachable (o : Options) : Game → Prop
  | start (p : Position) : Reachable o { start := p }
  | play (g : Game) (m : Move) : Reachable o g → g.status o = none → m ∈ legalMoves o g.current →
      Reachable o (g.play o m)

/-- Every position of a game before the current one had a legal move. -/
theorem Reachable.history_legal {o : Options} {g : Game} (h : Reachable o g) :
    ∀ P ∈ g.history.dropLast, legalMoves o P ≠ [] := by
  induction h with
  | start p => simp [Game.history]
  | play g m _ _ hm ih =>
    rw [Game.history_play, List.dropLast_concat]
    intro P hP
    rcases Game.mem_history hP with h | h
    · exact ih P h
    · subst h; exact List.ne_nil_of_mem hm

theorem mem_legal_both {o : Options} {P : Position} (h : legalMoves o P ≠ []) : bothHaveRoyals P = true := by
  cases hb : bothHaveRoyals P
  · exact absurd (legalMoves_nil hb) h
  · rfl

/-- (d), part 2a. A move that ends the game under 9.1 or 9.2 leads to a
position that has not occurred before, so rule 9.4 cannot also apply. -/
theorem end_not_repetition {o : Options} {g : Game} {m : Move} (h : Reachable o g)
    (hm : m ∈ legalMoves o g.current) (hr : (playMove o g.current m).result ≠ none) :
    (playMove o g.current m).pos ∉ g.history := by
  intro hP
  have hb : bothHaveRoyals (playMove o g.current m).pos = true := by
    rcases Game.mem_history hP with h' | h'
    · exact mem_legal_both (h.history_legal _ h')
    · rw [h']; exact mem_legal_both (List.ne_nil_of_mem hm)
  exact hr ((playMove_result_iff hm).mpr hb)

/-- (d), part 2b. When a move repeats an earlier position (in particular at a
fourth occurrence), the side to move there has a legal move, so rule 9.3
cannot also apply. -/
theorem repetition_has_moves {o : Options} {g : Game} {m : Move} (h : Reachable o g)
    (hm : m ∈ legalMoves o g.current) (hP : (playMove o g.current m).pos ∈ g.history) :
    legalMoves o (playMove o g.current m).pos ≠ [] := by
  rcases Game.mem_history hP with h' | h'
  · exact h.history_legal _ h'
  · have := playMove_stm_legal hm
    rw [h'] at this
    cases hc : g.current.stm <;> rw [hc] at this <;> simp [Color.opp] at this

/-- (d), part 2c. The set-up rule of section 9 (a position without a royal
is finished) only ever applies to the set-up position itself: after a move,
a position without a royal has already been given its result by 9.1 or
9.2. -/
theorem static_only_at_start {o : Options} {g : Game} (h : Reachable o g) (ha : g.after ≠ [])
    (hr : g.result = none) : staticResult g.current = none := by
  induction h with
  | start p => simp at ha
  | play g m hg hs hm _ =>
    rw [Game.current_play, staticResult_none_iff]
    rcases hpr : (playMove o g.current m).result with _ | r
    · exact (playMove_result_iff hm).mp hpr
    · rw [Game.result_play_some o g m hpr] at hr; simp at hr

/-- (d), part 2d. In a game reached by legal moves, the outcome given by the
model does not depend on the order in which it tests the rules of section
9 after a move: when 9.1/9.2 applies, 9.4 does not; when 9.4 applies, 9.3
does not; and the no-royal rule of section 9 does not compete with 9.3
except in a set-up position (FINDINGS.md F16). -/
theorem section9_no_conflict {o : Options} {g : Game} {m : Move} (h : Reachable o g)
    (hs : g.status o = none) (hm : m ∈ g.legal o) :
    ((playMove o g.current m).result ≠ none → (playMove o g.current m).pos ∉ g.history) ∧
    ((playMove o g.current m).pos ∈ g.history → legalMoves o (playMove o g.current m).pos ≠ []) ∧
    ((g.play o m).result = none → staticResult (g.play o m).current = none) := by
  rw [Game.legal_eq o g hs] at hm
  refine ⟨end_not_repetition h hm, repetition_has_moves h hm, fun hr => ?_⟩
  exact static_only_at_start (h.play g m hs hm) (by simp [Game.after_play]) hr

end Tenjiku
