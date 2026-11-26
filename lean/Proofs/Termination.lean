/-
Theorem (i): every game terminates. A game reached by legal moves from a
well-formed set-up position has at most 3·|U| + 1 positions, where U is a
fixed finite list of positions; the reason is rule 9.4 (a fourth occurrence
ends the game) and the finiteness of the position space.
-/
import Proofs.Order
import Proofs.Results
import Proofs.Tables

namespace Tenjiku

/-! ### Pieces after a move come from the old board, or are the promoted mover -/

def FromBoard (p : Position) (q' : Piece) (P : Position) : Prop :=
  ∀ t r, P.at t = some r → (∃ t', p.at t' = some r) ∨ r = q'

theorem fb_base (p : Position) (q' : Piece) : FromBoard p q' p := fun t _ h => Or.inl ⟨t, h⟩

theorem fb_mk {p P : Position} {q' : Piece} (c : Color) (o' : List Sq) (h : FromBoard p q' P) :
    FromBoard p q' ({ board := P.board, stm := c, order := o' } : Position) := h

theorem fb_prune {p P : Position} {q' : Piece} (h : FromBoard p q' P) : FromBoard p q' P.pruneOrder := h

theorem fb_set_none {p P : Position} {q' : Piece} (s : Sq) (h : FromBoard p q' P) :
    FromBoard p q' (P.set s none) := by
  intro t r hr
  rw [Position.at_set] at hr
  split at hr
  · cases hr
  · exact h t r hr

theorem fb_set_some {p P : Position} {q' x : Piece} (s : Sq) (h : FromBoard p q' P)
    (hx : (∃ t', p.at t' = some x) ∨ x = q') : FromBoard p q' (P.set s (some x)) := by
  intro t r hr
  rw [Position.at_set] at hr
  split at hr
  · cases hr; exact hx
  · exact h t r hr

theorem fb_removeAll {p P : Position} {q' : Piece} (l : List Sq) (h : FromBoard p q' P) :
    FromBoard p q' (P.removeAll l) := by
  intro t r hr
  rw [Position.at_removeAll] at hr
  split at hr
  · cases hr
  · exact h t r hr

theorem playMove_pieces {o : Options} {p : Position} {m : Move} {q : Piece} (hq : p.at m.src = some q) :
    FromBoard p (if m.promo then { q with kind := q.def.promotesTo.getD q.kind } else q) (playMove o p m).pos := by
  have hq0 : ∃ t', p.at t' = some q := ⟨m.src, hq⟩
  unfold playMove
  rw [hq]
  dsimp only
  generalize (if m.promo = true then ({ color := q.color, kind := q.def.promotesTo.getD q.kind } : Piece)
    else q) = q'
  have hP1 : FromBoard p q'
      (if (m.dst != m.src) = true then ((p.removeAll (captures p m)).set m.src none).set m.dst (some q)
        else p.removeAll (captures p m)) := by
    split
    · exact fb_set_some _ (fb_set_none _ (fb_removeAll _ (fb_base _ _))) (Or.inl hq0)
    · exact fb_removeAll _ (fb_base _ _)
  generalize (if (m.dst != m.src) = true then ((p.removeAll (captures p m)).set m.src none).set m.dst (some q)
        else p.removeAll (captures p m)) = P1 at hP1 ⊢
  split
  · exact fb_prune (fb_mk _ _ hP1)
  · dsimp only
    apply fb_mk
    apply fb_prune
    apply fb_removeAll
    apply fb_prune
    apply fb_mk
    have h2 := fb_set_some (x := q') m.dst hP1 (Or.inr rfl)
    split
    · exact fb_set_none _ h2
    · exact h2

/-! ### Well-formed positions -/

def KindsOK (P : Position) : Prop := ∀ t r, P.at t = some r → r.kind < numKinds

def WF (o : Options) (P : Position) : Prop :=
  P.board.size = 256 ∧ KindsOK P ∧ (o.freeze = true → OrderValid P) ∧ (o.freeze = false → P.order = [])

theorem order_off {o : Options} {p : Position} {m : Move} {q : Piece} (hq : p.at m.src = some q)
    (hf : o.freeze = false) : (playMove o p m).pos.order = [] := by
  unfold playMove
  rw [hq]
  dsimp only
  rw [hf]
  split <;> simp [Position.pruneOrder, Position.order_removeAll]

theorem wf_play {o : Options} {p : Position} {m : Move} (hw : WF o p) (hm : m ∈ legalMoves o p) :
    WF o (playMove o p m).pos := by
  obtain ⟨hs, hk, hov, hoff⟩ := hw
  obtain ⟨_, q, hq, _, _⟩ := mem_legalMoves hm
  refine ⟨by rw [playMove_size]; exact hs, ?_, fun hf => order_valid hf hs (hov hf) hm,
    fun hf => order_off hq hf⟩
  intro t r hr
  rcases playMove_pieces hq t r hr with ⟨t', ht'⟩ | e
  · exact hk t' r ht'
  · have hqk := hk _ _ hq
    subst e
    split
    · simp only [Piece.def]
      cases hpt : (kindDef q.kind).promotesTo with
      | none => simpa using hqk
      | some t2 => simpa using (promotion_closed q.kind hqk t2 hpt).1
    · exact hqk

theorem Reachable.wf {o : Options} {g : Game} (h : Reachable o g) (hw : WF o g.start) :
    ∀ P ∈ g.history, WF o P := by
  induction h with
  | start p => intro P hP; simp [Game.history] at hP; subst hP; exact hw
  | play g m _ hs hm ih =>
    rw [Game.start_play] at hw
    intro P hP
    rw [Game.history_play] at hP
    simp only [List.mem_append, List.mem_singleton] at hP
    rcases hP with hP | rfl
    · exact ih hw P hP
    · exact wf_play (ih hw _ (by rw [Game.history_eq g]; simp)) hm

/-! ### Rule 9.4: no position occurs four times in a game that goes on -/

theorem Game.play_result_none {o : Options} {g : Game} {m : Move} (h : (g.play o m).result = none) :
    g.result = none ∧ (g.history ++ [(playMove o g.current m).pos]).count (playMove o g.current m).pos < 4 := by
  unfold Game.play at h
  dsimp only at h
  split at h
  · cases h
  · rename_i hr
    split at h
    · cases h
    · rename_i hocc
      refine ⟨h, ?_⟩
      have : ({ g with after := g.after ++ [(playMove o g.current m).pos] } : Game).history
        = g.history ++ [(playMove o g.current m).pos] := by simp [Game.history]
      rw [this] at hocc
      simp only [List.count] at *
      somega

theorem Reachable.count_le {o : Options} {g : Game} (h : Reachable o g) (hr : g.result = none) :
    ∀ P, g.history.count P ≤ 3 := by
  induction h with
  | start p => intro P; simp [Game.history, List.count_singleton]; split <;> somega
  | play g m _ _ _ ih =>
    obtain ⟨hg, hc⟩ := Game.play_result_none hr
    intro P
    rw [Game.history_play]
    by_cases e : P = (playMove o g.current m).pos
    · subst e; somega
    · rw [List.count_append]
      have := ih hg P
      simp [List.count_singleton, Ne.symm e]
      somega

/-! ### Pigeonhole -/

theorem length_le_mul {α : Type} [DecidableEq α] (U : List α) (k : Nat) :
    ∀ (l : List α), (∀ x ∈ l, x ∈ U) → (∀ x, l.count x ≤ k) → l.length ≤ k * U.length := by
  induction U with
  | nil => intro l hU _; cases l with
    | nil => simp
    | cons x _ => exact absurd (hU x (by simp)) (by simp)
  | cons u U ih =>
    intro l hU hc
    rw [List.length_eq_countP_add_countP (· == u)]
    have h1 : l.countP (· == u) ≤ k := hc u
    have h2 : l.countP (fun a => ¬(a == u) = true) ≤ k * U.length := by
      rw [List.countP_eq_length_filter]
      apply ih
      · intro x hx
        rw [List.mem_filter] at hx
        have := hU x hx.1
        simp only [List.mem_cons] at this
        rcases this with e | e
        · subst e; simp at hx
        · exact e
      · intro x
        exact Nat.le_trans (List.Sublist.count_le _ (List.filter_sublist)) (hc x)
    simp only [List.length_cons, Nat.mul_succ]
    somega

/-! ### A finite list containing every well-formed position -/

def pieceOpts : List (Option Piece) :=
  none :: (List.range numKinds).flatMap fun k => [some ⟨.sente, k⟩, some ⟨.gote, k⟩]

def vecs : Nat → List (List (Option Piece))
  | 0 => [[]]
  | n + 1 => (vecs n).flatMap fun v => pieceOpts.map (· :: v)

def seqs : Nat → List (List Sq)
  | 0 => [[]]
  | n + 1 => [] :: (seqs n).flatMap fun v => (List.range 256).map (· :: v)

/-- All positions with a 256-square board of known pieces and an order of at
most 256 squares. Never evaluated; only its length matters. -/
def allPositions : List Position :=
  (vecs 256).flatMap fun v => [Color.sente, Color.gote].flatMap fun c =>
    (seqs 256).map fun ord => ({ board := ⟨v⟩, stm := c, order := ord } : Position)

theorem mem_vecs : ∀ (n : Nat) (v : List (Option Piece)), v.length = n → (∀ x ∈ v, x ∈ pieceOpts) → v ∈ vecs n := by
  intro n
  induction n with
  | zero => intro v hv _; cases v with
    | nil => simp [vecs]
    | cons _ _ => simp at hv
  | succ n ih =>
    intro v hv hx
    cases v with
    | nil => simp at hv
    | cons x v =>
      simp only [vecs, List.mem_flatMap, List.mem_map]
      exact ⟨v, ih v (by simpa using hv) (fun y hy => hx y (by simp [hy])), x, hx x (by simp), rfl⟩

theorem mem_seqs : ∀ (n : Nat) (l : List Sq), l.length ≤ n → (∀ x ∈ l, x < 256) → l ∈ seqs n := by
  intro n
  induction n with
  | zero => intro l hl _; cases l with
    | nil => simp [seqs]
    | cons _ _ => simp at hl
  | succ n ih =>
    intro l hl hx
    cases l with
    | nil => simp [seqs]
    | cons x l =>
      simp only [seqs, List.mem_cons, List.mem_flatMap, List.mem_map, List.mem_range]
      right
      exact ⟨l, ih l (by simp at hl; somega) (fun y hy => hx y (by simp [hy])), x, hx x (by simp), rfl⟩

theorem mem_allPositions {o : Options} {P : Position} (hw : WF o P) : P ∈ allPositions := by
  obtain ⟨hs, hk, hov, hoff⟩ := hw
  -- the board
  have hb : P.board.toList ∈ vecs 256 := by
    apply mem_vecs
    · simpa using hs
    · intro x hx
      cases x with
      | none => simp [pieceOpts]
      | some r =>
        obtain ⟨i, hi, e⟩ := List.mem_iff_getElem.mp hx
        have hat : P.at i = some r := by
          simp only [Position.at, Array.getElem?_eq_getElem (by simpa using hi)]
          simp only [Array.getElem_toList] at e
          simp [e]
        have := hk i r hat
        simp only [pieceOpts, List.mem_cons, List.mem_flatMap, List.mem_range]
        right
        refine ⟨r.kind, this, ?_⟩
        cases r with
        | mk c k => cases c <;> simp
  -- the order
  have ho : P.order ∈ seqs 256 := by
    have hlt : ∀ x ∈ P.order, x < 256 := by
      intro x hx
      cases hf : o.freeze
      · rw [hoff hf] at hx; simp at hx
      · obtain ⟨r, hr, _⟩ := ((hov hf).2 x).mp hx
        apply Classical.byContradiction; intro hn
        rw [Position.at_out P x (by somega)] at hr; cases hr
    apply mem_seqs _ _ _ hlt
    cases hf : o.freeze
    · rw [hoff hf]; simp
    · have := List.Nodup.length_le_of_subset (hov hf).1 (l₂ := List.range 256)
        (fun x hx => List.mem_range.mpr (hlt x hx))
      simpa using this
  simp only [allPositions, List.mem_flatMap, List.mem_map]
  refine ⟨P.board.toList, hb, P.stm, by cases P.stm <;> simp, P.order, ho, rfl⟩

/-- Theorem (i). Every game reached by legal moves from a well-formed set-up
position (a SFEN position: 256 squares, known pieces, and with freezing on
a valid seniority order) has at most `3 * allPositions.length + 1`
positions, so at most `3 * allPositions.length` moves: no infinite game. -/
theorem game_terminates {o : Options} {g : Game} (h : Reachable o g) (hw : WF o g.start) :
    g.history.length ≤ 3 * allPositions.length + 1 := by
  have hU : ∀ (g : Game), Reachable o g → WF o g.start → g.result = none →
      g.history.length ≤ 3 * allPositions.length := fun g h hw hr =>
    length_le_mul allPositions 3 g.history (fun P hP => mem_allPositions (h.wf hw P hP)) (h.count_le hr)
  cases h with
  | start p => simp [Game.history]
  | play g0 m h0 hs hm =>
    rw [Game.history_play, List.length_append]
    rw [Game.start_play] at hw
    have := hU g0 h0 hw (Game.result_of_status hs)
    simp only [List.length_singleton]
    somega

end Tenjiku
