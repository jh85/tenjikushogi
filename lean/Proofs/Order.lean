/-
Theorem (c): with tetrarch_freeze = on, the seniority order lists each
tetrarch on the board exactly once, and nothing else, in every position
reached by a legal move from a position where it does (7.4, 11.1, and 5
step 2 as amended in v1.6 for game-ending captures).
-/
import Proofs.Generators
import Proofs.Freeze

namespace Tenjiku

def isTetrarchAt (P : Position) (s : Sq) : Prop := ∃ r, P.at s = some r ∧ r.tetrarch = true

def OrderValid (P : Position) : Prop :=
  P.order.Nodup ∧ ∀ s, s ∈ P.order ↔ isTetrarchAt P s

theorem tetBool_iff (P : Position) (s : Sq) :
    (match P.at s with | some q => q.tetrarch | none => false) = true ↔ isTetrarchAt P s := by
  unfold isTetrarchAt; split <;> simp_all

/-- Pruning a candidate list that has no duplicates and contains every
tetrarch gives a valid order. -/
theorem prune_valid (B : Position) (L : List Sq) (hL : L.Nodup) (hc : ∀ s, isTetrarchAt B s → s ∈ L) :
    OrderValid ({ B with order := L } : Position).pruneOrder := by
  refine ⟨hL.filter _, fun s => ?_⟩
  simp only [Position.pruneOrder, List.mem_filter]
  constructor
  · intro ⟨_, h⟩; exact (tetBool_iff _ s).mp h
  · intro h; exact ⟨hc s h, (tetBool_iff _ s).mpr h⟩

theorem capt_sub {p : Position} {m : Move} {t : Sq} (h : t ∈ captures p m) :
    m.mid = some t ∨ (t = m.dst ∧ m.dst ≠ m.src) := by
  unfold captures at h
  split at h
  · simp at h
  · dsimp only at h
    split at h
    · rename_i t1 h1
      simp only [List.mem_append, List.mem_singleton, mem_ite_nil', Bool.and_eq_true, bne_iff_ne] at h
      rcases h with rfl | ⟨⟨⟨h2, _⟩, _⟩, rfl⟩
      · exact Or.inl h1
      · exact Or.inr ⟨rfl, h2⟩
    · simp only [mem_ite_nil', List.mem_singleton, Bool.and_eq_true, bne_iff_ne] at h
      exact Or.inr ⟨h.2, h.1.1⟩

theorem capt_dst {p : Position} {m : Move} {q : Piece} (hq : p.at m.src = some q) (hne : m.dst ≠ m.src)
    (he : p.isColor m.dst q.color.opp = true) : m.dst ∈ captures p m := by
  unfold captures
  rw [hq]
  dsimp only
  split
  · rename_i t1 h1
    by_cases e : m.dst = t1
    · simp [e]
    · simp [hne, e, he]
  · simp [hne, he]

theorem OrderValid_of_eq {P Q : Position} (ho : P.order = Q.order) (ha : ∀ s, P.at s = Q.at s)
    (h : OrderValid Q) : OrderValid P := by
  refine ⟨ho ▸ h.1, fun s => ?_⟩
  rw [ho, h.2 s]
  unfold isTetrarchAt; rw [ha s]

/-- The candidate list of step 5 (and of step 2 for a game-ending capture):
the old order without captured squares and the start of a move, plus the
destination if a tetrarch arrives there. If every tetrarch of the board `B`
is either the arrival or an old tetrarch that stayed, the candidate list has
no duplicates and contains every tetrarch of `B`. -/
theorem candidate_ok {p : Position} {m : Move} {q : Piece} (hsize : p.board.size = 256) (hv : OrderValid p)
    (hq : p.at m.src = some q) (hland : m.dst = m.src ∨ canLand p q.color m.dst = true)
    (hsrc_nc : m.src ∉ captures p m) (B pp : Position) (keep : Bool)
    (hB : ∀ t r, B.at t = some r → r.tetrarch = true →
      (t = m.dst ∧ pp.at m.dst = some r ∧ r.color = q.color ∧ keep = true) ∨
      (t ∉ captures p m ∧ (m.dst ≠ m.src → t ≠ m.src) ∧ p.at t = some r)) :
    let o1 := p.order.filter fun s => !(captures p m).contains s && !((m.dst != m.src) && s == m.src)
    let becameTetrarch := match pp.at m.dst with
      | some r => r.tetrarch && r.color == q.color
      | none => false
    let L := if keep && becameTetrarch && ((m.dst != m.src) || !q.tetrarch) then o1 ++ [m.dst] else o1
    L.Nodup ∧ ∀ s, isTetrarchAt B s → s ∈ L := by
  intro o1 becameTetrarch L
  have ho1 : ∀ s, s ∈ o1 ↔ s ∈ p.order ∧ s ∉ captures p m ∧ (m.dst = m.src ∨ s ≠ m.src) := by
    intro s; simp [o1, List.mem_filter]
  have hn1 : o1.Nodup := hv.1.filter _
  have hsub : ∀ s, s ∈ o1 → s ∈ L := by
    intro s h; simp only [L]; split <;> simp [h]
  constructor
  · simp only [L]
    split
    · rename_i hc
      simp only [Bool.and_eq_true, Bool.or_eq_true, bne_iff_ne, ne_eq, Bool.not_eq_true'] at hc
      apply List.nodup_append.mpr
      refine ⟨hn1, List.nodup_cons.mpr ⟨by simp, List.nodup_nil⟩, ?_⟩
      intro a ha b hb e
      simp at hb; subst hb; subst e
      obtain ⟨hpo, hnc, _⟩ := (ho1 _).mp ha
      obtain ⟨r, hr, ht⟩ := (hv.2 _).mp hpo
      by_cases hmo : m.dst = m.src
      · -- igui or pass: the piece was not a tetrarch, so its square was not listed
        rcases hc.2 with h | hnt
        · exact h hmo
        · rw [hmo, hq] at hr; cases hr; simp_all
      · -- a move to a new square: a tetrarch there is an enemy, so it is captured
        rcases hland with e | hl
        · exact hmo e
        · apply hnc
          apply capt_dst hq hmo
          unfold canLand Position.isColor at hl; rw [hr] at hl
          rw [isColor_iff]; refine ⟨r, hr, ?_⟩
          simp at hl
          cases hrc : r.color <;> cases hqc : q.color <;> simp_all [Color.opp]
    · exact hn1
  · intro s ⟨r, hr, ht⟩
    rcases hB s r hr ht with ⟨rfl, hpp, hrc, hk⟩ | ⟨hnc, hns, hpr⟩
    · by_cases hmo : m.dst ≠ m.src
      · simp only [L, becameTetrarch, hpp, hk, ht, hrc, beq_self_eq_true, bne_iff_ne, ne_eq]
        simp [hmo]
      · simp only [ne_eq, Classical.not_not] at hmo
        by_cases hqt : q.tetrarch = true
        · apply hsub
          rw [ho1]
          refine ⟨(hv.2 _).mpr ⟨q, hmo ▸ hq, hqt⟩, hmo ▸ hsrc_nc, Or.inl hmo⟩
        · simp only [L, becameTetrarch, hpp, hk, ht, hrc, beq_self_eq_true, bne_iff_ne, ne_eq]
          simp [hqt]
    · apply hsub
      rw [ho1]
      refine ⟨(hv.2 _).mpr ⟨r, hpr, ht⟩, hnc, ?_⟩
      by_cases e : m.dst = m.src
      · exact Or.inl e
      · exact Or.inr (hns e)

/-- Steps 5 (pruning) and 6 (burning, pruning again) keep a valid
candidate list valid. -/
theorem step6_valid (o : Options) (P3 : Position) (L : List Sq) (hnd : L.Nodup)
    (hcomp : ∀ s, isTetrarchAt P3 s → s ∈ L) (c' : Color) :
    OrderValid ({ ((({ P3 with order := L } : Position).pruneOrder).removeAll
        (activeBurnVictims o ({ P3 with order := L } : Position).pruneOrder)).pruneOrder with stm := c' } : Position) := by
  generalize hP4 : ({ P3 with order := L } : Position).pruneOrder = P4
  generalize hV : activeBurnVictims o P4 = V
  have h4o : P4.order = L.filter (fun s => match P3.at s with | some q => q.tetrarch | none => false) := by
    rw [← hP4]; rfl
  have h4a : ∀ s, P4.at s = P3.at s := by intro s; rw [← hP4]; rfl
  apply OrderValid_of_eq (Q := ({ (P4.removeAll V) with order := P4.order } : Position).pruneOrder)
  · simp only [Position.pruneOrder, Position.order_removeAll]; rfl
  · intro s; rfl
  · apply prune_valid
    · rw [h4o]; exact hnd.filter _
    · intro s ⟨r, hr, ht⟩
      rw [Position.at_removeAll] at hr
      split at hr
      · cases hr
      · rw [h4o, List.mem_filter]
        rw [h4a] at hr
        exact ⟨hcomp s ⟨r, hr, ht⟩, (tetBool_iff P3 s).mpr ⟨r, hr, ht⟩⟩

theorem order_valid {o : Options} {p : Position} {m : Move} (hf : o.freeze = true)
    (hsize : p.board.size = 256) (hv : OrderValid p) (hm : m ∈ legalMoves o p) :
    OrderValid (playMove o p m).pos := by
  obtain ⟨_, q, hq, hqc, _⟩ := mem_legalMoves hm
  obtain ⟨_, hdst, hland, hmid⟩ := legal_ok hsize hm
  have hsrc : m.src < 256 := by
    apply Classical.byContradiction; intro hn
    rw [Position.at_out p _ (by somega)] at hq; cases hq
  rw [← hqc] at hland hmid
  have hsrc_nc : m.src ∉ captures p m := by
    intro h
    rcases capt_sub h with e | ⟨e, h1⟩
    · have := (hmid _ e).2
      unfold isEnemy Position.isColor at this; rw [hq] at this
      simp at this; exact color_ne_opp _ this
    · exact h1 e.symm
  have hdst' : m.dst < p.board.size := by somega
  have hsrc' : m.src < p.board.size := by somega
  -- the board after step 2
  have hP1 : ∀ t r, (if (m.dst != m.src) = true then ((p.removeAll (captures p m)).set m.src none).set m.dst (some q)
      else p.removeAll (captures p m)).at t = some r →
      (t = m.dst ∧ r = q) ∨ (t ∉ captures p m ∧ (m.dst ≠ m.src → t ≠ m.src) ∧ p.at t = some r) := by
    intro t r h
    split at h
    · rename_i hmo
      simp only [bne_iff_ne, ne_eq] at hmo
      rw [Position.at_set, Position.at_set, Position.at_removeAll] at h
      simp only [Position.size_set, Position.size_removeAll] at h
      by_cases e1 : m.dst = t
      · subst e1
        simp [hdst'] at h
        exact Or.inl ⟨rfl, h.symm⟩
      · by_cases e2 : m.src = t
        · subst e2; simp [e1, hsrc'] at h
        · by_cases e3 : t ∈ captures p m
          · simp [e1, e2, e3] at h
          · simp only [e1, false_and, ↓reduceIte, e2, e3] at h
            exact Or.inr ⟨e3, fun _ => Ne.symm e2, h⟩
    · rename_i hmo
      simp only [bne_iff_ne, ne_eq, Classical.not_not] at hmo
      rw [Position.at_removeAll] at h
      by_cases e3 : t ∈ captures p m
      · simp [e3] at h
      · simp only [e3, ↓reduceIte] at h
        exact Or.inr ⟨e3, fun h' => absurd hmo h', h⟩
  unfold playMove
  rw [hq]
  dsimp only
  rw [hf]
  split
  · -- rule 9.1: the order is brought up to date as in step 5
    generalize hB : (if (m.dst != m.src) = true then ((p.removeAll (captures p m)).set m.src none).set m.dst (some q)
      else p.removeAll (captures p m)) = P1 at hP1 ⊢
    obtain ⟨hnd, hcomp⟩ := candidate_ok hsize hv hq hland hsrc_nc
      ({ P1 with stm := q.color.opp } : Position) P1 true (by
        intro t r h _
        rcases hP1 t r h with ⟨rfl, rfl⟩ | h'
        · exact Or.inl ⟨rfl, h, rfl, rfl⟩
        · exact Or.inr h')
    exact prune_valid ({ P1 with stm := q.color.opp } : Position) _ hnd hcomp
  · -- steps 3-6
    generalize hP1e : (if (m.dst != m.src) = true then ((p.removeAll (captures p m)).set m.src none).set m.dst (some q)
      else p.removeAll (captures p m)) = P1 at hP1 ⊢
    generalize hq'e : (if m.promo = true then ({ color := q.color, kind := q.def.promotesTo.getD q.kind } : Piece)
      else q) = q'
    have hq'c : q'.color = q.color := by rw [← hq'e]; split <;> rfl
    generalize hbu : passivelyBurned o p m (captures p m) = burned
    have hsz1 : P1.board.size = 256 := by
      rw [← hP1e]; split <;> simp [Position.size_set, Position.size_removeAll, hsize]
    have hP3 : ∀ t r, (if burned = true then (P1.set m.dst (some q')).set m.dst none else P1.set m.dst (some q')).at t
        = some r → r.tetrarch = true →
        (t = m.dst ∧ (P1.set m.dst (some q')).at m.dst = some r ∧ r.color = q.color ∧ (!burned) = true) ∨
        (t ∉ captures p m ∧ (m.dst ≠ m.src → t ≠ m.src) ∧ p.at t = some r) := by
      intro t r h _
      have hd : m.dst < P1.board.size := by somega
      have h2 : (P1.set m.dst (some q')).at m.dst = some q' := by rw [Position.at_set]; simp [hd]
      by_cases e : t = m.dst
      · subst e
        cases hb : burned
        · simp only [hb, Bool.false_eq_true, ↓reduceIte] at h
          rw [h2] at h; cases h
          exact Or.inl ⟨rfl, h2, hq'c, rfl⟩
        · simp only [hb, ↓reduceIte, Position.at_set, Position.size_set] at h
          simp [hd] at h
      · have : (if burned = true then (P1.set m.dst (some q')).set m.dst none else P1.set m.dst (some q')).at t
            = P1.at t := by
          split <;> simp [Position.at_set, Position.size_set, Ne.symm e]
        rw [this] at h
        rcases hP1 t r h with ⟨e', _⟩ | h'
        · exact absurd e' e
        · exact Or.inr h'
    obtain ⟨hnd, hcomp⟩ := candidate_ok hsize hv hq hland hsrc_nc _ _ _ hP3
    exact step6_valid o _ _ hnd hcomp _

end Tenjiku
