/-
Written moves and their generation (RULES.md sections 4, 6, 7, 8, 11.2, 11.3).

A move is its written form (11.3: two moves are the same iff their written
forms are equal): the start square, an optional first-step square (the
square of a lion-type first capture, or the igui victim), the final square
and the promotion mark. The effect of a move (`captures`, `Turn.lean`) is a
function of the written form and the position alone.

Each movement component generates candidate base moves (no promotion
mark); the candidates of all components are merged (`eraseDups`), then
section 8 and 11.3 decide the written forms.
-/
import Tenjiku.Position

namespace Tenjiku

structure Move where
  src : Sq
  mid : Option Sq := none
  dst : Sq
  promo : Bool := false
  deriving DecidableEq, Repr, Inhabited, Hashable

def Move.toUsi (m : Move) : String :=
  sqName m.src ++ (match m.mid with | some t => sqName t | none => "") ++ sqName m.dst ++
    (if m.promo then "+" else "")

/-! ### Freezing (7.4) -/

/-- Active tetrarchs: through the order from most senior; a tetrarch is
active unless adjacent to an enemy tetrarch already found active. -/
def activeTetrarchs (p : Position) : List Sq :=
  p.order.foldl (fun act t =>
    match p.at t with
    | some q =>
      if q.tetrarch && !(act.any fun a => adjacent a t && p.isColor a q.color.opp) then act ++ [t] else act
    | none => act) []

/-- Frozen squares: pieces adjacent to an active enemy tetrarch. -/
def frozenWith (act : List Sq) (p : Position) (s : Sq) : Bool :=
  match p.at s with
  | some q => act.any fun a => adjacent a s && p.isColor a q.color.opp
  | none => false

def frozen (o : Options) (p : Position) (s : Sq) : Bool :=
  o.freeze && frozenWith (activeTetrarchs p) p s

/-- Fire demons of colour c that are on the board and not frozen. -/
def liveFireDemons (o : Options) (p : Position) (c : Color) : List Sq :=
  let act := if o.freeze then activeTetrarchs p else []
  allSquares.filter fun s => match p.at s with
    | some q => q.color == c && q.burns && !frozenWith act p s
    | none => false

/-! ### Candidate base moves per movement component -/

section Gen
variable (o : Options) (p : Position) (c : Color) (s : Sq)

def canLand (t : Sq) : Bool := !(p.isColor t c)
def isEnemy (t : Sq) : Bool := p.isColor t c.opp

def base (t : Sq) : Move := { src := s, dst := t }

/-- Squares along a direction, k = from, from+1, ... while on the board. -/
def ray (d : Dir) (from_ : Nat) : List Sq :=
  ((List.range N).drop from_).filterMap fun k => step c s d k

/-- Ordinary slide over the given squares (empty squares, then the first
enemy piece). -/
def slideOver : List Sq → List Move
  | [] => []
  | t :: ts =>
    if p.isEmpty t then base s t :: slideOver ts
    else if isEnemy p c t then [base s t] else []

def genStep (d : Dir) : List Move :=
  match step c s d with
  | some t => if canLand p c t then [base s t] else []
  | none => []

def genSlide (d : Dir) (limit : Nat) : List Move :=
  slideOver p c s ((ray c s d 1).take limit)

def genLeap (u v : Int) : List Move :=
  let a := absOf c u v
  match offset s a.1 a.2 with
  | some t => if canLand p c t then [base s t] else []
  | none => []

def squaresAtDist (k : Nat) : List Sq :=
  allSquares.filter fun t => dist s t == k

/-- 6.1. -/
def genLion : List Move :=
  let adj := neighbours s
  let steps := (adj.filter (canLand p c)).map (base s)
  let leaps := ((squaresAtDist s 2).filter (canLand p c)).map (base s)
  let doubles := (adj.filter (isEnemy p c)).flatMap fun t1 =>
    ((neighbours t1).filter fun t2 => t2 == s || canLand p c t2).map fun t2 =>
      ({ src := s, mid := some t1, dst := t2 } : Move)
  let pass := if adj.any p.isEmpty then [base s s] else []
  steps ++ leaps ++ doubles ++ pass

/-- 6.2. -/
def genLionLine (d : Dir) : List Move :=
  match step c s d 1 with
  | none => []
  | some t1 =>
    let t2 := step c s d 2
    let st := if canLand p c t1 then [base s t1] else []
    let lp := match t2 with
      | some t => if canLand p c t then [base s t] else []
      | none => []
    let cont := if isEnemy p c t1 then
        (match t2 with
          | some t => if canLand p c t then [({ src := s, mid := some t1, dst := t } : Move)] else []
          | none => []) ++ [{ src := s, mid := some t1, dst := s }]
      else []
    let pass := if p.isEmpty t1 then [base s s] else []
    st ++ lp ++ cont ++ pass

def diagNeighbours (t : Sq) : List Sq :=
  [((1 : Int), (1 : Int)), (1, -1), (-1, 1), (-1, -1)].filterMap fun d => offset t d.1 d.2

/-- 6.3 (in addition to the slides, generated separately). -/
def genDiagDouble : List Move :=
  let offs : List (Int × Int) := [(2, 0), (-2, 0), (0, 2), (0, -2), (2, 2), (2, -2), (-2, 2), (-2, -2)]
  let leaps := (offs.filterMap fun d => offset s d.1 d.2).filter (canLand p c) |>.map (base s)
  let doubles := ((diagNeighbours s).filter (isEnemy p c)).flatMap fun t1 =>
    ((diagNeighbours t1).filter fun t2 => t2 == s || canLand p c t2).map fun t2 =>
      ({ src := s, mid := some t1, dst := t2 } : Move)
  let pass := if (diagNeighbours s).any p.isEmpty then [base s s] else []
  leaps ++ doubles ++ pass

/-- 7.1. `own`: the general's jump rank. Walk the line; empty squares before
the first piece are slide moves; an enemy piece is a capture if every
piece passed has a lower rank (and, after a jump under `lower_only`, the
target too); a piece of lower rank is jumped, any other stops the line. -/
def genJumpSlide (d : Dir) (own : Nat) : List Move :=
  let rec go : List Sq → Nat → List Move
    | [], _ => []
    | t :: ts, jumped =>
      match p.at t with
      | none => (if jumped == 0 then [base s t] else []) ++ go ts jumped
      | some q =>
        let cap := q.color != c &&
          (jumped == 0 || o.jump == .any || q.rank < own)
        (if cap then [base s t] else []) ++ (if q.rank < own then go ts (jumped + 1) else [])
  go (ray c s d 1) 0

/-- The 7.2 area move entering square t: it may stop there if t is the start,
empty or an enemy, and continue from it if t is the start or empty. -/
def areaVisit (acc : List Sq × List Sq) (t : Sq) : List Sq × List Sq :=
  if t == s || p.isEmpty t then (acc.1 ++ [t], acc.2 ++ [t])
  else if isEnemy p c t then (acc.1 ++ [t], acc.2)
  else acc

/-- One king step of the 7.2 area move from each square of `frontier`:
(destinations, squares to continue from). A destination is the start, an
empty square or an enemy piece; only the start and empty squares can be
passed through. -/
def areaStep (frontier : List Sq) : List Sq × List Sq :=
  frontier.foldl (fun acc f => (neighbours f).foldl (areaVisit p c s) acc) ([], [])

/-- 7.2: up to three king steps; squares entered before the last must be
empty (the start counts as empty once left); the move ends with a capture. -/
def genArea : List Move :=
  let s1 := areaStep p c s [s]
  let s2 := areaStep p c s s1.2.eraseDups
  let s3 := areaStep p c s s2.2.eraseDups
  (s1.1 ++ s2.1 ++ s3.1).eraseDups.map (base s)

/-- 7.4, kind 1: skip the adjacent square, then an ordinary slide. -/
def genSkipSlide (d : Dir) : List Move := slideOver p c s (ray c s d 2)

/-- 7.4, kind 2, first description: up to three king steps, the first
through any adjacent square (not a stopping point); later squares entered
before the last must be empty (the start counts as empty); the move never
ends adjacent to the start (nor on it: a tetrarch cannot pass). -/
def tAreaDests : List Sq :=
  let ok (t : Sq) := dist s t ≥ 2 && canLand p c t
  let through (t : Sq) := t == s || p.isEmpty t
  (neighbours s).flatMap fun a1 =>
    (neighbours a1).flatMap fun a2 =>
      (if ok a2 then [a2] else []) ++
      (if through a2 then (neighbours a2).filter ok else [])

def genTArea : List Move := (tAreaDests p c s).eraseDups.map (base s)

/-- 7.4, kind 3. -/
def genTIgui : List Move :=
  ((neighbours s).filter (isEnemy p c)).map fun t => { src := s, mid := some t, dst := s }

def genComponent (own : Nat) : Movement → List Move
  | .step d => genStep p c s d
  | .slide d => genSlide p c s d N
  | .slide2 d => genSlide p c s d 2
  | .leap u v => genLeap p c s u v
  | .lion => genLion p c s
  | .lionLine d => genLionLine p c s d
  | .diagDouble => genDiagDouble p c s
  | .jumpSlide d => genJumpSlide o p c s d own
  | .area => genArea p c s
  | .tSkipSlide d => genSkipSlide p c s d
  | .tArea => genTArea p c s
  | .tIgui => genTIgui p c s

end Gen

/-- Candidate base moves of the piece on s (no freezing test). -/
def baseMoves (o : Options) (p : Position) (s : Sq) : List Move :=
  match p.at s with
  | none => []
  | some q => (q.prof.moves.flatMap (genComponent o p q.color s q.rank)).eraseDups

/-! ### Effect of a written move -/

/-- Squares captured by displacement or igui, in order (5, step 2). -/
def captures (p : Position) (m : Move) : List Sq :=
  match p.at m.src with
  | none => []
  | some q =>
    let enemy (t : Sq) := p.isColor t q.color.opp
    match m.mid with
    | some t1 => [t1] ++ (if m.dst != m.src && m.dst != t1 && enemy m.dst then [m.dst] else [])
    | none => if m.dst != m.src && enemy m.dst then [m.dst] else []

def royalsAfterRemoving (p : Position) (c : Color) (sqs : List Sq) : Nat :=
  allSquares.countP fun s => !sqs.contains s && match p.at s with
    | some q => q.color == c && q.royal
    | none => false

/-- Passive burn (5, step 4): the moved piece, on m.dst, is next to an enemy
fire demon that was unfrozen at the start and is still on the board. -/
def passivelyBurned (o : Options) (p : Position) (m : Move) (caps : List Sq) : Bool :=
  match p.at m.src with
  | none => false
  | some q => (liveFireDemons o p q.color.opp).any fun f => adjacent f m.dst && !caps.contains f

def eligible (p : Position) (m : Move) (caps : List Sq) : Bool :=
  match p.at m.src with
  | none => false
  | some q =>
    q.def.promotesTo.isSome &&
      ((!inZone q.color m.src && inZone q.color m.dst) || (inZone q.color m.src && !caps.isEmpty))

/-- Written forms of one base move (sections 8, 11.3). -/
def writtenForms (o : Options) (p : Position) (m : Move) : List Move :=
  match p.at m.src with
  | none => []
  | some q =>
    let opp := q.color.opp
    let caps := captures p m
    -- a lion-type piece that takes the last royal on its first square has
    -- no continuation; the tetrarch's igui is its own move (11.3)
    let firstEnds := match m.mid with
      | some t1 => royalsAfterRemoving p opp [t1] == 0
      | none => false
    let tetrarchIgui := q.tetrarch && m.mid.isSome && m.dst == m.src
    if firstEnds && !tetrarchIgui then []
    else if royalsAfterRemoving p opp caps == 0 then [m]
    else if eligible p m caps && !passivelyBurned o p m caps then [m, { m with promo := true }]
    else [m]

/-- Section 9 (v1.6): a position in which a side has no royal piece is a
finished game and has no legal moves. -/
def bothHaveRoyals (p : Position) : Bool :=
  p.royals .sente > 0 && p.royals .gote > 0

/-- All legal moves of the side to move: none if a side has no royal (9);
repetition (9.4) needs the history and is handled in `Game.lean`. -/
def legalMoves (o : Options) (p : Position) : List Move :=
  if !bothHaveRoyals p then [] else
  allSquares.flatMap fun s =>
    if p.isColor s p.stm && !frozen o p s then (baseMoves o p s).flatMap (writtenForms o p) else []

end Tenjiku
