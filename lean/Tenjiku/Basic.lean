/-
Board geometry, sides, directions and rule options (RULES.md sections 1, 2).

Squares are numbered `y * 16 + x`, with `x = file - 1` (file 1, Sente's
right, is x = 0) and `y` the rank index (`a` = 0, Gote's back rank; `p` =
15, Sente's back rank). Nothing here is specific to tenjiku except the
board size `N`; the larger variants change `N` only.
-/
namespace Tenjiku

/-- Board size (section 2). -/
def N : Nat := 16

inductive Color where
  | sente | gote
  deriving DecidableEq, Repr, Inhabited, BEq

def Color.opp : Color → Color
  | .sente => .gote
  | .gote => .sente

@[simp] theorem Color.opp_opp (c : Color) : c.opp.opp = c := by cases c <;> rfl

inductive JumpCapture where
  | any | lowerOnly
  deriving DecidableEq, Repr, Inhabited, BEq

/-- The two switchable rules (section 1). -/
structure Options where
  jump : JumpCapture := .any
  freeze : Bool := true
  deriving DecidableEq, Repr, Inhabited, BEq

abbrev Sq := Nat

def sqX (s : Sq) : Nat := s % N
def sqY (s : Sq) : Nat := s / N
def mkSq (x y : Nat) : Sq := y * N + x

def onBoardI (x y : Int) : Bool := 0 ≤ x && x < N && 0 ≤ y && y < N

/-- The square at offset (dx, dy) from s, if on the board. -/
def offset (s : Sq) (dx dy : Int) : Option Sq :=
  let x : Int := sqX s + dx
  let y : Int := sqY s + dy
  if onBoardI x y then some (mkSq x.toNat y.toNat) else none

def allSquares : List Sq := List.range (N * N)

/-- Chebyshev distance (section 2). -/
def dist (a b : Sq) : Nat :=
  let dx := (Int.ofNat (sqX a) - sqX b).natAbs
  let dy := (Int.ofNat (sqY a) - sqY b).natAbs
  max dx dy

def adjacent (a b : Sq) : Bool := dist a b == 1

/-- The eight neighbours of a square that are on the board. -/
def neighbours (s : Sq) : List Sq :=
  [(-1, -1), (0, -1), (1, -1), (-1, 0), (1, 0), (-1, 1), (0, 1), (1, 1)].filterMap
    fun (d : Int × Int) => offset s d.1 d.2

/-- A direction from the mover's point of view: `u` > 0 is to the mover's
left, `v` > 0 is forward. -/
structure Dir where
  u : Int
  v : Int
  deriving DecidableEq, Repr, BEq

namespace Dir
def F : Dir := ⟨0, 1⟩
def B : Dir := ⟨0, -1⟩
def L : Dir := ⟨1, 0⟩
def R : Dir := ⟨-1, 0⟩
def FL : Dir := ⟨1, 1⟩
def FR : Dir := ⟨-1, 1⟩
def BL : Dir := ⟨1, -1⟩
def BR : Dir := ⟨-1, -1⟩
def all8 : List Dir := [F, B, L, R, FL, FR, BL, BR]
def orth : List Dir := [F, B, L, R]
def diag : List Dir := [FL, FR, BL, BR]
end Dir

/-- Board offset of a relative direction (or relative vector) for a side.
Sente faces rank `a` (decreasing y) and its left is file 16 (increasing x). -/
def absOf (c : Color) (u v : Int) : Int × Int :=
  match c with
  | .sente => (u, -v)
  | .gote => (-u, v)

def step (c : Color) (s : Sq) (d : Dir) (k : Nat := 1) : Option Sq :=
  let a := absOf c (d.u * k) (d.v * k)
  offset s a.1 a.2

/-- 180° rotation and left-right mirror of a square. -/
def rotSq (s : Sq) : Sq := mkSq (N - 1 - sqX s) (N - 1 - sqY s)
def mirSq (s : Sq) : Sq := mkSq (N - 1 - sqX s) (sqY s)

/-- Promotion zone (section 8): the five ranks farthest from the player. -/
def inZone (c : Color) (s : Sq) : Bool :=
  match c with
  | .sente => sqY s < 5
  | .gote => sqY s ≥ N - 5

end Tenjiku
