/-
Theorem (h): written moves are unambiguous. Two moves with the same written
form (11.2) are the same move, for all moves whose squares are on the
board, so in particular among the legal moves of a position; and since the
effect of a move is a function of the move (`playMove`), each written form
has exactly one effect (11.3).
-/
import Proofs.Generators

namespace Tenjiku

def tok (s : Sq) : List Char := (sqName s).toList

/-- Decoding a square name: the digits give the file, the letter the rank. -/
def decTok (l : List Char) : Nat :=
  let n := l.dropLast.foldl (fun a c => 10 * a + (c.toNat - 48)) 0
  let y := (l.getLast?.getD 'a').toNat - 97
  y * 16 + (n - 1)

/-- Square names: one or more digits, then a letter; and they decode back.
Checked for the 256 squares by evaluation in the kernel. -/
theorem tok_facts : ∀ s < 256, (tok s).dropLast.all Char.isDigit = true ∧
    (tok s).getLast?.map Char.isDigit = some false ∧ decTok (tok s) = s := by decide +kernel

theorem tok_peel {x y : Sq} (hx : x < 256) (hy : y < 256) {r1 r2 : List Char}
    (h : tok x ++ r1 = tok y ++ r2) : x = y ∧ r1 = r2 := by
  obtain ⟨dx, lx, ex⟩ := tok_facts x hx
  obtain ⟨dy, ly, ey⟩ := tok_facts y hy
  have nex : tok x ≠ [] := by intro e; rw [e] at lx; simp at lx
  have ney : tok y ≠ [] := by intro e; rw [e] at ly; simp at ly
  have sx := List.dropLast_concat_getLast nex
  have sy := List.dropLast_concat_getLast ney
  have gx : ((tok x).getLast nex).isDigit = false := by
    rw [List.getLast?_eq_getLast nex] at lx; simpa using lx
  have gy : ((tok y).getLast ney).isDigit = false := by
    rw [List.getLast?_eq_getLast ney] at ly; simpa using ly
  rw [← sx, ← sy] at h
  simp only [List.append_assoc, List.singleton_append] at h
  have hdx : ∀ a ∈ (tok x).dropLast, a.isDigit = true := fun a ha => List.all_eq_true.mp dx a ha
  have hdy : ∀ a ∈ (tok y).dropLast, a.isDigit = true := fun a ha => List.all_eq_true.mp dy a ha
  have t1 := congrArg (List.takeWhile Char.isDigit) h
  have t2 := congrArg (List.dropWhile Char.isDigit) h
  rw [List.takeWhile_append_of_pos hdx, List.takeWhile_append_of_pos hdy,
    List.takeWhile_cons_of_neg (by simp [gx]), List.takeWhile_cons_of_neg (by simp [gy])] at t1
  rw [List.dropWhile_append_of_pos hdx, List.dropWhile_append_of_pos hdy,
    List.dropWhile_cons_of_neg (by simp [gx]), List.dropWhile_cons_of_neg (by simp [gy])] at t2
  simp only [List.append_nil] at t1
  simp only [List.cons.injEq] at t2
  have e : tok x = tok y := by rw [← sx, ← sy, t1, t2.1]
  refine ⟨?_, t2.2⟩
  rw [← ex, ← ey, e]

theorem tok_length {x : Sq} (hx : x < 256) : 2 ≤ (tok x).length := by
  have : ∀ s < 256, 2 ≤ (tok s).length := by decide +kernel
  exact this x hx

def usiChars (m : Move) : List Char :=
  tok m.src ++ ((match m.mid with | some t => tok t | none => []) ++ (tok m.dst ++ (if m.promo then ['+'] else [])))

theorem toUsi_toList (m : Move) : m.toUsi.toList = usiChars m := by
  rcases m with ⟨s, mid, d, pr⟩
  unfold Move.toUsi usiChars tok
  cases mid <;> cases pr <;> simp [String.toList_append, String.toList_empty] <;> rfl

def Move.onBoard (m : Move) : Prop := m.src < 256 ∧ m.dst < 256 ∧ ∀ t, m.mid = some t → t < 256

/-- Theorem (h): the written form determines the move. -/
theorem toUsi_injective {m1 m2 : Move} (h1 : m1.onBoard) (h2 : m2.onBoard) (e : m1.toUsi = m2.toUsi) :
    m1 = m2 := by
  have e' := congrArg String.toList e
  rw [toUsi_toList, toUsi_toList] at e'
  unfold usiChars at e'
  obtain ⟨hs, hr⟩ := tok_peel h1.1 h2.1 e'
  have hp : ∀ (a b : Bool), (if a then ['+'] else []) = (if b then ['+'] else []) → a = b := by
    intro a b; cases a <;> cases b <;> simp
  have hlen : ∀ (b : Bool), (if b then ['+'] else []).length ≤ 1 := by intro b; cases b <;> simp
  cases m1 with
  | mk s1 mid1 d1 p1 =>
  cases m2 with
  | mk s2 mid2 d2 p2 =>
  simp only at hs hr h1 h2 ⊢
  subst hs
  cases mid1 with
  | none =>
    cases mid2 with
    | none =>
      simp only [List.nil_append] at hr
      obtain ⟨hd, hpr⟩ := tok_peel h1.2.1 h2.2.1 hr
      subst hd; rw [hp _ _ hpr]
    | some t2 =>
      simp only [List.nil_append] at hr
      obtain ⟨_, hr2⟩ := tok_peel h1.2.1 (h2.2.2 t2 rfl) hr
      have := congrArg List.length hr2
      simp only [List.length_append] at this
      have := tok_length h2.2.1; have := hlen p1; somega
  | some t1 =>
    cases mid2 with
    | none =>
      simp only [List.nil_append] at hr
      obtain ⟨_, hr2⟩ := tok_peel (h1.2.2 t1 rfl) h2.2.1 hr
      have := congrArg List.length hr2
      simp only [List.length_append] at this
      have := tok_length h1.2.1; have := hlen p2; somega
    | some t2 =>
      simp only [List.append_assoc] at hr
      obtain ⟨ht, hr2⟩ := tok_peel (h1.2.2 t1 rfl) (h2.2.2 t2 rfl) hr
      obtain ⟨hd, hpr⟩ := tok_peel h1.2.1 h2.2.1 hr2
      subst ht; subst hd; rw [hp _ _ hpr]

/-- Among the legal moves of a 256-square position, different moves have
different written forms. -/
theorem legal_toUsi_injective {o : Options} {p : Position} (hsize : p.board.size = 256) {m1 m2 : Move}
    (h1 : m1 ∈ legalMoves o p) (h2 : m2 ∈ legalMoves o p) (e : m1.toUsi = m2.toUsi) : m1 = m2 := by
  have onb : ∀ m, m ∈ legalMoves o p → m.onBoard := by
    intro m hm
    obtain ⟨_, q, hq, _, _⟩ := mem_legalMoves hm
    obtain ⟨_, hd, _, hmid⟩ := legal_ok hsize hm
    refine ⟨?_, hd, fun t ht => (hmid t ht).1⟩
    apply Classical.byContradiction; intro hn
    rw [Position.at_out p _ (by somega)] at hq; cases hq
  exact toUsi_injective (onb m1 h1) (onb m2 h2) e

end Tenjiku
