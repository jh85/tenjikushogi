/-
Theorem (e): mate is sound. If the player to move is mated (section 10, on
a game with its history), then whatever legal move they play, the game is
lost at once, or the opponent has a legal move that wins at once.
-/
import Proofs.Results

namespace Tenjiku

theorem Position.with_stm_self (P : Position) : ({ P with stm := P.stm } : Position) = P := by
  cases P; rfl

/-- A position with a legal move is not finished. -/
theorem Game.status_none_of_moves {o : Options} {g : Game} (hr : g.result = none)
    (hl : legalMoves o g.current ≠ []) : g.status o = none := by
  unfold Game.status
  rw [hr]; dsimp only
  have : staticResult g.current = none := (staticResult_none_iff _).mpr (mem_legal_both hl)
  rw [this]; dsimp only
  simp [List.isEmpty_iff, hl]

theorem mate_sound {o : Options} {g : Game} (hmate : g.mated o = true) {m : Move} (hm : m ∈ g.legal o) :
    (∃ s, (g.play o m).result = some (.win g.current.stm.opp, s)) ∨
    (∃ w ∈ (g.play o m).legal o, ∃ s, ((g.play o m).play o w).result = some (.win g.current.stm.opp, s)) := by
  unfold Game.mated at hmate
  simp only [Bool.and_eq_true, Option.isNone_iff_eq_none, List.all_eq_true] at hmate
  obtain ⟨⟨hs, _⟩, hall⟩ := hmate
  rw [Game.legal_eq o g hs] at hm
  have hf := hall m hm
  revert hf
  rcases hr : (g.play o m).result with _ | ⟨r, s⟩
  · -- the game goes on: the mover is still in check
    simp only
    intro hc
    right
    unfold inCheck at hc
    have hstm : (g.play o m).current.stm = g.current.stm.opp := by
      rw [Game.current_play]; exact playMove_stm_legal hm
    have e : ({ (g.play o m).current with stm := g.current.stm.opp } : Position) = (g.play o m).current := by
      rw [← hstm]
    dsimp only at hc
    rw [e] at hc
    simp only [List.any_eq_true] at hc
    obtain ⟨w, hw, hwin⟩ := hc
    unfold winsAtOnce at hwin
    simp only [beq_iff_eq] at hwin
    have hst : (g.play o m).status o = none := Game.status_none_of_moves hr (List.ne_nil_of_mem hw)
    refine ⟨w, by rw [Game.legal_eq o _ hst]; exact hw, "royal", ?_⟩
    rw [Game.result_play_some o _ w hwin, hstm]
  · simp only [beq_iff_eq]
    intro e
    left; exact ⟨s, by rw [e]⟩

end Tenjiku
