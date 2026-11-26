/-
The piece set as data (RULES.md section 3, jump ranks of 7.1).

A *profile* is a way of moving plus the special properties that 3.3 says a
promoted piece inherits (royalty, jump rank, burning, freezing). A *kind* is
a code, a profile and an optional promotion. Unpromoted kinds come first, in
the order of table 3.2; promoted kinds follow, in the same order.
Everything a variant changes is in the three tables `profiles`,
`unpromoted` and `promotedOnly`.
-/
import Tenjiku.Basic

namespace Tenjiku

/-- Movement components (sections 4, 6, 7). -/
inductive Movement where
  | step (d : Dir)
  | slide (d : Dir)
  | slide2 (d : Dir)
  | leap (u v : Int)
  | lion                 -- 6.1
  | lionLine (d : Dir)   -- 6.2
  | diagDouble           -- 6.3
  | jumpSlide (d : Dir)  -- 7.1
  | area                 -- 7.2
  | tSkipSlide (d : Dir) -- 7.4, kind 1
  | tArea                -- 7.4, kind 2
  | tIgui                -- 7.4, kind 3
  deriving DecidableEq, Repr

structure Profile where
  name : String
  moves : List Movement
  royal : Bool := false
  rank : Nat := 0       -- jump rank (7.1)
  burns : Bool := false -- fire demon (7.3)
  tetrarch : Bool := false -- heavenly tetrarch (7.4)
  deriving Repr

open Dir Movement

def steps (ds : List Dir) : List Movement := ds.map Movement.step
def slides (ds : List Dir) : List Movement := ds.map Movement.slide

/-- Movement profiles: table 3.2 by code, and the promoted-only movements of
table 3.3 under the promoted code. -/
def profiles : List Profile := [
  { name := "KI", moves := steps all8, royal := true, rank := 4 },
  { name := "DE", moves := steps [F, L, R, FL, FR, BL, BR] },
  { name := "GO", moves := steps [F, B, L, R, FL, FR] },
  { name := "SI", moves := steps [F, FL, FR, BL, BR] },
  { name := "CO", moves := steps [F, FL, FR, B] },
  { name := "IR", moves := steps [F, FL, FR] },
  { name := "FL", moves := steps [F, B, FL, FR, BL, BR] },
  { name := "BT", moves := steps [B, L, R, FL, FR, BL, BR] },
  { name := "KN", moves := [leap 1 2, leap (-1) 2] },
  { name := "LA", moves := slides [F] },
  { name := "RC", moves := slides [F, B] },
  { name := "PA", moves := steps [F] },
  { name := "DO", moves := steps [F, BL, BR] },
  { name := "KR", moves := steps diag ++ [leap 0 2, leap 0 (-2), leap 2 0, leap (-2) 0] },
  { name := "PH", moves := steps orth ++ [leap 2 2, leap (-2) 2, leap 2 (-2), leap (-2) (-2)] },
  { name := "SM", moves := slides [L, R] ++ steps [F, B] },
  { name := "VM", moves := slides [F, B] ++ steps [L, R] },
  { name := "BI", moves := slides diag },
  { name := "RO", moves := slides orth },
  { name := "DH", moves := slides diag ++ steps orth },
  { name := "DK", moves := slides orth ++ steps diag },
  { name := "FK", moves := slides all8 },
  { name := "SS", moves := slides [L, R] ++ [slide2 F] ++ steps [B] },
  { name := "VS", moves := slides [F] ++ [slide2 L, slide2 R] ++ steps [B] },
  { name := "CH", moves := slides ([F, B] ++ diag) ++ [slide2 L, slide2 R] },
  { name := "WB", moves := slides ([L, R] ++ diag) ++ [slide2 F, slide2 B] },
  { name := "HF", moves := slides [B, L, R, FL, FR, BL, BR] ++ [lionLine F] },
  { name := "SE", moves := slides [F, B, L, R, BL, BR] ++ [lionLine FL, lionLine FR] },
  { name := "LI", moves := [lion] },
  { name := "LH", moves := [lion] ++ slides diag },
  { name := "FE", moves := slides all8 ++ [diagDouble] },
  { name := "BG", moves := diag.map jumpSlide, rank := 1 },
  { name := "RG", moves := orth.map jumpSlide, rank := 1 },
  { name := "VG", moves := diag.map jumpSlide ++ [area], rank := 2 },
  { name := "GG", moves := all8.map jumpSlide, rank := 3 },
  { name := "FI", moves := slides ([L, R] ++ diag) ++ [area], burns := true },
  -- table 3.3
  { name := "+DE", moves := steps all8, royal := true, rank := 4 },
  { name := "+DO", moves := slides [F, BL, BR] },
  { name := "+LA", moves := slides [F, B, FL, FR] },
  { name := "+RC", moves := slides [F, B, BL, BR] },
  { name := "+BT", moves := slides [F, B] ++ steps [L, R, FL, FR, BL, BR] },
  { name := "+SM", moves := slides ([L, R] ++ diag) },
  { name := "+VM", moves := slides ([F, B] ++ diag) },
  { name := "+CH", moves := [F, B, FL, FR, BL, BR].map tSkipSlide ++ [tArea, tIgui], tetrarch := true }
]

/-- Table 3.2: code and the profile its promoted form moves as (`""`: does
not promote). -/
def unpromotedRaw : List (String × String) := [
  ("KI", ""), ("DE", "+DE"), ("GO", "RO"), ("SI", "VM"), ("CO", "SM"), ("IR", "VS"),
  ("FL", "BI"), ("BT", "+BT"), ("KN", "SS"), ("LA", "+LA"), ("RC", "+RC"), ("PA", "GO"),
  ("DO", "+DO"), ("KR", "LI"), ("PH", "FK"), ("SM", "+SM"), ("VM", "+VM"), ("BI", "DH"),
  ("RO", "DK"), ("DH", "HF"), ("DK", "SE"), ("FK", "FE"), ("SS", "WB"), ("VS", "CH"),
  ("CH", "+CH"), ("WB", "FI"), ("HF", "BG"), ("SE", "RG"), ("LI", "LH"), ("LH", ""),
  ("FE", ""), ("BG", "VG"), ("RG", "GG"), ("VG", ""), ("GG", ""), ("FI", "")
]

def unpromoted : List (String × Option String) :=
  unpromotedRaw.map fun (c, t) => (c, if t == "" then none else some t)

structure KindDef where
  code : String        -- "PA", "+PA"
  profile : Profile
  promotesTo : Option Nat
  deriving Repr

def profileOf (name : String) : Profile :=
  (profiles.find? (·.name == name)).getD { name := "?", moves := [] }

def promotingCodes : List String := unpromoted.filterMap fun (c, t) => t.map fun _ => c

/-- All kinds: the 36 unpromoted ones (index = position in `unpromoted`),
then the promoted ones in the same order. -/
def kindList : List KindDef :=
  let base := unpromoted.map fun (c, t) =>
    { code := c, profile := profileOf c,
      promotesTo := t.map fun _ => unpromoted.length + promotingCodes.idxOf c : KindDef }
  let prom := unpromoted.filterMap fun (c, t) =>
    t.map fun tgt => { code := "+" ++ c, profile := profileOf tgt, promotesTo := none : KindDef }
  base ++ prom

def kinds : Array KindDef := kindList.toArray

def numKinds : Nat := kinds.size

def kindDef (k : Nat) : KindDef := kinds[k]?.getD { code := "??", profile := profileOf "?", promotesTo := none }

def kindOfCode (code : String) : Option Nat := kindList.findIdx? (·.code == code)

structure Piece where
  color : Color
  kind : Nat
  deriving DecidableEq, Repr, Inhabited

def Piece.def (p : Piece) : KindDef := kindDef p.kind
def Piece.prof (p : Piece) : Profile := p.def.profile
def Piece.royal (p : Piece) : Bool := p.prof.royal
def Piece.rank (p : Piece) : Nat := p.prof.rank
def Piece.burns (p : Piece) : Bool := p.prof.burns
def Piece.tetrarch (p : Piece) : Bool := p.prof.tetrarch

end Tenjiku
