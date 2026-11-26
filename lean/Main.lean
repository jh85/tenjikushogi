/-
tenjiku-lean: the Lean model as a line-protocol program, for cross-checks
against ./tenjiku (stage 5). One command per line:

  options <any|lower_only> <on|off>      -> "ok"
  position startpos | position sfen <fields...> [moves m1 m2 ...]
                                         -> "ok" | "error <why>"
  legal        -> "legal m1 m2 ..." (sorted; none once the game is over)
  transitions  -> "<move> <board> <side> <order>" per legal move, sorted, then "end"
  status       -> "status ongoing | win sente|gote <reason> | draw <reason>"
  sfen         -> "sfen <board> <side> <order>"
  perft <d>    -> "perft <n>"
  symcheck     -> "symcheck ok" | "symcheck FAIL ..." (theorem (g), tested)
  quit
-/
import Tenjiku

open Tenjiku

def resultStr : Option (Result × String) → String
  | none => "ongoing"
  | some (.senteWins, r) => s!"win sente {r}"
  | some (.goteWins, r) => s!"win gote {r}"
  | some (.draw, r) => s!"draw {r}"

def sortStrings (l : List String) : List String := (l.toArray.qsort (· < ·)).toList

def setPosition (o : Options) (toks : List String) : Except String Game := do
  let (sfenToks, rest) := match toks with
    | "startpos" :: r => ((startSfen.splitOn " "), r)
    | "sfen" :: r => (r.takeWhile (· ≠ "moves"), r.dropWhile (· ≠ "moves"))
    | _ => ([], [])
  if sfenToks.isEmpty then throw "expected startpos or sfen"
  let p ← parseSfen o (" ".intercalate sfenToks)
  let mut g : Game := { start := p }
  let moves := match rest with
    | "moves" :: ms => ms
    | _ => []
  for mv in moves do
    match (g.legal o).find? (fun (m : Move) => m.toUsi == mv) with
    | some m => g := g.play o m
    | none => throw s!"illegal move {mv}"
  return g

partial def loop (o : Options) (g : Game) : IO Unit := do
  let stdin ← IO.getStdin
  let line ← stdin.getLine
  if line.isEmpty then return
  let clean := String.ofList (line.toList.filter fun ch => ch != '\n' && ch != '\r')
  let toks := (clean.splitOn " ").filter (· ≠ "")
  let out ← IO.getStdout
  match toks with
  | [] => loop o g
  | "quit" :: _ => return
  | ["options", j, f] =>
    let o' : Options := { jump := if j == "lower_only" then .lowerOnly else .any, freeze := f == "on" }
    out.putStrLn "ok"; out.flush
    loop o' g
  | "position" :: rest =>
    match setPosition o rest with
    | .ok g' => out.putStrLn "ok"; out.flush; loop o g'
    | .error e => out.putStrLn s!"error {e}"; out.flush; loop o g
  | ["legal"] =>
    out.putStrLn ("legal" ++ String.join ((sortStrings ((g.legal o).map Move.toUsi)).map (" " ++ ·)))
    out.flush; loop o g
  | ["transitions"] =>
    let lines := (g.legal o).map fun (m : Move) => m.toUsi ++ " " ++ (playMove o g.current m).pos.sfen3
    for l in sortStrings lines do out.putStrLn l
    out.putStrLn "end"; out.flush; loop o g
  | ["status"] =>
    out.putStrLn ("status " ++ resultStr (g.status o)); out.flush; loop o g
  | ["sfen"] =>
    out.putStrLn ("sfen " ++ g.current.sfen3); out.flush; loop o g
  | ["symcheck"] =>
    -- theorem (g), tested: legal moves and results commute with rotation
    -- (colours swapped) and with mirroring
    let fs := symFailures o g.current
    out.putStrLn (if fs.isEmpty then "symcheck ok" else "symcheck FAIL " ++ "; ".intercalate fs)
    out.flush; loop o g
  | ["perft", d] =>
    out.putStrLn s!"perft {perft o g.current d.toNat!}"; out.flush; loop o g
  | ["counts"] =>
    -- pieces on the board by code (section 3.2 counts)
    let codes := allSquares.filterMap fun sq => g.current.at sq |>.map pieceCode
    let uniq := sortStrings codes.eraseDups
    out.putStrLn ("counts" ++ String.join (uniq.map fun c => s!" {c}:{codes.count c}")); out.flush; loop o g
  | ["bypiece"] =>
    -- legal moves by the moving piece's code (section 12 breakdown)
    let codes := (g.legal o).filterMap fun m => g.current.at m.src |>.map (·.def.code)
    let uniq := sortStrings codes.eraseDups
    out.putStrLn ("bypiece" ++ String.join (uniq.map fun c => s!" {c}:{codes.count c}")); out.flush; loop o g
  | ["endings", d] =>
    -- game-ending moves at each ply up to d (does perft's convention matter?)
    let rec walk (p : Position) : Nat → List Nat
      | 0 => []
      | k + 1 =>
        let ms := legalMoves o p
        let here := ms.countP fun m => (playMove o p m).result.isSome
        let deeper := ms.foldl (fun (acc : List Nat) m =>
          let pl := playMove o p m
          if pl.result.isSome then acc else
          (List.zipWith (· + ·) (acc ++ List.replicate k 0) (walk pl.pos k ++ List.replicate k 0)).take k) (List.replicate k 0)
        here :: deeper
    out.putStrLn ("endings" ++ String.join ((walk g.current d.toNat!).map fun n => s!" {n}")); out.flush; loop o g
  | _ => out.putStrLn "error unknown command"; out.flush; loop o g

def main : IO Unit := do
  match parseSfen {} startSfen with
  | .ok p => loop {} { start := p }
  | .error e => IO.eprintln e
