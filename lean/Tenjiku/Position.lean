/-
Positions and SFEN (RULES.md sections 3.4, 7.4 seniority, 9.4, 11.1).

A position is the board, the side to move and the seniority order (a list
of squares, most senior first; empty with `tetrarch_freeze = off`).
-/
import Tenjiku.Pieces

namespace Tenjiku

structure Position where
  board : Array (Option Piece)
  stm : Color
  order : List Sq
  deriving DecidableEq, Repr, Inhabited

def Position.at (p : Position) (s : Sq) : Option Piece := (p.board[s]?).join

def Position.set (p : Position) (s : Sq) (x : Option Piece) : Position :=
  { p with board := p.board.set! s x }

def Position.isEmpty (p : Position) (s : Sq) : Bool := (p.at s).isNone

def Position.isColor (p : Position) (s : Sq) (c : Color) : Bool :=
  match p.at s with
  | some q => q.color == c
  | none => false

def Position.royals (p : Position) (c : Color) : Nat :=
  allSquares.countP fun s => match p.at s with
    | some q => q.color == c && q.royal
    | none => false

def Position.tetrarchSquares (p : Position) : List Sq :=
  allSquares.filter fun s => match p.at s with
    | some q => q.tetrarch
    | none => false

/-! ### SFEN -/

def rankChar (y : Nat) : Char := Char.ofNat ('a'.toNat + y)
def sqName (s : Sq) : String := toString (sqX s + 1) ++ (rankChar (sqY s)).toString

def parseSq (str : String) : Option Sq := do
  let cs := str.toList
  guard (cs.length ≥ 2)
  let r := cs.getLast!
  let digits := String.ofList cs.dropLast
  let f ← digits.toNat?
  guard (1 ≤ f && f ≤ N && 'a' ≤ r && r.toNat < 'a'.toNat + N)
  pure (mkSq (f - 1) (r.toNat - 'a'.toNat))

def pieceCode (q : Piece) : String :=
  let c := q.def.code
  match q.color with
  | .sente => c
  | .gote => c.map Char.toLower

/-- Board field: ranks a..p, files 16..1. -/
def boardField (p : Position) : String :=
  let rankStr (y : Nat) : String := Id.run do
    let mut out := ""
    let mut empty := 0
    for i in [0:N] do
      let x := N - 1 - i
      match p.at (mkSq x y) with
      | none => empty := empty + 1
      | some q =>
        if empty > 0 then out := out ++ toString empty; empty := 0
        out := out ++ pieceCode q
    if empty > 0 then out := out ++ toString empty
    return out
  "/".intercalate ((List.range N).map rankStr)

def orderField (p : Position) : String :=
  if p.order.isEmpty then "-" else ",".intercalate (p.order.map sqName)

/-- The first three SFEN fields (the move number is informational). -/
def Position.sfen3 (p : Position) : String :=
  boardField p ++ " " ++ (if p.stm == .sente then "b" else "w") ++ " " ++ orderField p

/-- One rank's tokens. A token is a number 1-16, two letters of one case,
or `+` and two letters (11.1). -/
partial def parseRank (cs : List Char) (acc : List (Option Piece)) : Except String (List (Option Piece)) :=
  match cs with
  | [] => .ok acc
  | c :: rest =>
    if c.isDigit then
      -- a run of digits is one token: 1-16, no leading zero (11.1, v1.6)
      let ds := cs.takeWhile Char.isDigit
      let n := (String.ofList ds).toNat!
      if ds.length > 1 && c == '0' then .error "count with a leading zero" else
      if n < 1 || n > N then .error s!"bad count {n}" else
      parseRank (cs.drop ds.length) (acc ++ List.replicate n none)
    else
      let (prom, cs') := if c == '+' then (true, rest) else (false, cs)
      match cs' with
      | a :: b :: rest' =>
        if !(a.isAlpha && b.isAlpha) then .error "bad piece token" else
        let upper := a.isUpper && b.isUpper
        let lower := a.isLower && b.isLower
        if !(upper || lower) then .error "mixed-case code" else
        let code := (if prom then "+" else "") ++ String.ofList [a.toUpper, b.toUpper]
        match kindOfCode code with
        | none => .error s!"unknown code {code}"
        | some k =>
          parseRank rest' (acc ++ [some { color := if upper then .sente else .gote, kind := k }])
      | _ => .error "single letter"

def parseSfen (opts : Options) (str : String) : Except String Position := do
  let fields := (str.splitOn " ").filter (· ≠ "")
  let boardStr ← match fields with
    | b :: _ => pure b
    | [] => throw "empty SFEN"
  if fields.length > 4 then throw "more than four fields"
  -- the move number, if given, is a positive decimal integer of at most 9
  -- digits, without sign or leading zero (11.1, v1.8)
  match fields[3]? with
  | none => pure ()
  | some t =>
    if t.isEmpty || t.length > 9 || !t.all Char.isDigit || t.startsWith "0" then
      throw s!"bad move number {t}"
  let ranks := boardStr.splitOn "/"
  if ranks.length != N then throw "wrong number of ranks"
  let mut cells : Array (Option Piece) := Array.replicate (N * N) none
  for y in [0:N] do
    let r ← parseRank (ranks[y]!).toList []
    if r.length != N then throw s!"rank {y} has {r.length} squares"
    for i in [0:N] do
      cells := cells.set! (mkSq (N - 1 - i) y) r[i]!
  let stm ← match fields[1]? with
    | none | some "b" => pure Color.sente
    | some "w" => pure Color.gote
    | some s => throw s!"bad side {s}"
  let pos : Position := { board := cells, stm := stm, order := [] }
  let tet := pos.tetrarchSquares
  let ord ← match fields[2]? with
    | none | some "-" => pure []
    | some s => (s.splitOn ",").mapM fun t => match parseSq t with
      | some q => pure q
      | none => throw s!"bad square {t}"
  -- every tetrarch exactly once, and nothing else (11.1; FINDINGS.md F6)
  let valid := ord.length == tet.length && tet.all (fun t => ord.count t == 1)
  let listed := match fields[2]? with
    | none | some "-" => false
    | some _ => true
  if (opts.freeze || listed) && !valid then
    throw "tetrarch order does not list every tetrarch exactly once"
  pure { pos with order := if opts.freeze then ord else [] }

def startSfen : String :=
  "laknflircosigodekigosicoirflknla/rc1chch1btphfklikrbt1chch1rc/ssvsbidhdkwbfifelhfiwbdkdhbivsss/smvmrohfsebgrgvgggrgbgsehfrovmsm/papapapapapapapapapapapapapapapa/4do6do4/16/16/16/16/4DO6DO4/PAPAPAPAPAPAPAPAPAPAPAPAPAPAPAPA/SMVMROHFSEBGRGGGVGRGBGSEHFROVMSM/SSVSBIDHDKWBFILHFEFIWBDKDHBIVSSS/RC1CHCH1BTKRLIFKPHBT1CHCH1RC/LAKNFLIRCOSIGOKIDEGOSICOIRFLKNLA b - 1"

end Tenjiku
