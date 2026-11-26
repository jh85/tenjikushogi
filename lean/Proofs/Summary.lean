/-
Stage 5, step 3: the theorems and their status. Building this file prints
the axioms each theorem depends on; `sorryAx` marks an unproved statement.
Only the symmetry statements (g) use it.
-/
import Proofs.Resolution
import Proofs.Freeze
import Proofs.Order
import Proofs.Results
import Proofs.Mate
import Proofs.Area
import Proofs.Symmetry
import Proofs.Notation
import Proofs.Termination
import Proofs.Tables

open Tenjiku

-- (a) total and deterministic
#print axioms resolution_total_det
#print axioms removal_order_irrelevant
#print axioms legal_has_mover
-- (b) no piece next to an unfrozen enemy fire demon after a move that continues the game
#print axioms fire_demon_invariant
#print axioms playMove_size
#print axioms active_not_frozen
-- (c) seniority order lists exactly the tetrarchs, each once
#print axioms order_valid
-- (d) one of four outcomes; the rules of section 9 never compete
#print axioms Game.outcome_spec
#print axioms section9_no_conflict
-- (e) mate is sound
#print axioms mate_sound
-- (f) the two descriptions of the tetrarch area move agree
#print axioms tArea_equiv
-- (g) symmetry: NOT PROVED (tested)
#print axioms symmetry_rot
#print axioms symmetry_mir
-- (h) written moves are unambiguous
#print axioms toUsi_injective
#print axioms legal_toUsi_injective
-- (i) every game terminates
#print axioms game_terminates
-- extras
#print axioms kind_counts
#print axioms non_promoting
#print axioms promotion_closed
#print axioms profiles_symmetric
#print axioms dead_no_moves
