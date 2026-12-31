import Toolbox.Traversal

private def runnerExceptBEq
    {E A : Type} [BEq E] [BEq A] :
    Except E A → Except E A → Bool
  | .ok a, .ok b => a == b
  | .error a, .error b => a == b
  | _, _ => false

local instance runnerExceptEquality
    {E A : Type} [BEq E] [BEq A] :
    BEq (Except E A) where
  beq := runnerExceptBEq


open Elpis.Toolbox.Relational
open Elpis.Toolbox.Relational.Invariants
open Elpis.Toolbox.Traversal

abbrev ACat := _root_.Elpis.Toolbox.Aggregate.Catalogue

def check (name : String) (condition : Bool) : IO Unit := do
  unless condition do
    throw (IO.userError ("FAIL: " ++ name))
  IO.println ("PASS " ++ name)

def qualify (c : ACat) (g : Graph) : IO Unit := do
  check "graph-valid" (graphValid c g)

  let mut rebuilt : Graph := ⟨[]⟩

  for r in g.edges.reverse do
    match checkedAdmit c rebuilt r with
    | .accepted successor =>
        rebuilt := successor
    | _ =>
        throw (IO.userError "E-CHECKED-ADMISSION")

  check "checked-admission-parity" (rebuilt == g)

  match g.edges with
  | [] =>
      throw (IO.userError "E-TRAVERSAL-EMPTY")
  | r :: rest =>
      let a := r.source
      let b := r.target

      let forwardResult :=
        query c g .forward a ⟨2048, 2048⟩

      let reverseResult :=
        query c g .reverse b ⟨2048, 2048⟩

      check "forward-complete"
        (forwardResult.status == .complete)

      check "forward-target"
        (forwardResult.visited.contains b)

      check "reverse-complete"
        (reverseResult.status == .complete)

      check "reverse-source"
        (reverseResult.visited.contains a)

      check "forward-root"
        (forwardResult.visited.head? == some a)

      check "reverse-root"
        (reverseResult.visited.head? == some b)

      check "zero-fuel"
        (query c g .forward a ⟨0, 2048⟩ ==
          ⟨.fuelExhausted, []⟩)

      check "one-fuel"
        (query c g .forward a ⟨1, 2048⟩ ==
          ⟨.fuelExhausted, [a]⟩)

      check "capacity-one"
        (query c g .forward a ⟨2048, 1⟩ ==
          ⟨.capacityExhausted, [a]⟩)

      check "invalid-capacity"
        ((query c g .forward a ⟨2048, 2049⟩).status ==
          .invalidLimits)

      check "invalid-fuel"
        ((query c g .forward a ⟨2049, 2048⟩).status ==
          .invalidLimits)

      check "zero-capacity"
        ((query c g .forward a ⟨1, 0⟩).status ==
          .invalidLimits)

      check "missing-root"
        ((query c g .forward ⟨"missing"⟩
          ⟨2048, 2048⟩).status == .invalidRoot)

      check "invalid-graph"
        ((query c ⟨r :: g.edges⟩ .forward a
          ⟨2048, 2048⟩).status == .invalidGraph)

      check "checked-duplicate-refusal"
        (checkedAdmit c g r == .duplicateRelation)

      check "checked-refusal-conservation"
        (publish g (checkedAdmit c g r) == g)

      check "checked-publication"
        (publish ⟨rest⟩
          (checkedAdmit c ⟨rest⟩ r) == g)

      -- Synthetic traversal fixtures exercise cycles,
      -- diamonds and fan-in. They are NOT admitted
      -- as actual compiler or macro relationships.

      let x : IID := ⟨"synthetic-x"⟩
      let y : IID := ⟨"synthetic-y"⟩

      let ab := r
      let ba := {r with source := b, target := a}
      let ax := {r with source := a, target := x}
      let byEdge := {r with source := b, target := y}
      let xy := {r with source := x, target := y}
      let ya := {r with source := y, target := a}

      let cycle : Graph := ⟨[ab, ba]⟩

      check "cycle-termination"
        (walk cycle .forward 4 4 [a] [] ==
          ⟨.complete, [a,b]⟩)

      check "cycle-reverse"
        (walk cycle .reverse 4 4 [a] [] ==
          ⟨.complete, [a,b]⟩)

      let diamond : Graph :=
        ⟨[ab, ax, byEdge, xy]⟩

      check "diamond-deduplication"
        (walk diamond .forward 4 4 [a] [] ==
          ⟨.complete, [a,b,x,y]⟩)

      check "diamond-reverse"
        (walk diamond .reverse 4 4 [y] [] ==
          ⟨.complete, [y,b,x,a]⟩)

      check "diamond-exact-fuel"
        (walk diamond .forward 4 3 [a] [] ==
          ⟨.fuelExhausted, [a,b,x]⟩)

      check "diamond-capacity"
        (walk diamond .forward 3 4 [a] [] ==
          ⟨.capacityExhausted, [a,b]⟩)

      let cyclicDiamond : Graph :=
        ⟨[ab, ax, byEdge, xy, ya]⟩

      check "cyclic-diamond"
        (walk cyclicDiamond .forward 4 4 [a] [] ==
          ⟨.complete, [a,b,x,y]⟩)

      check "isolated-node"
        (walk ⟨[]⟩ .forward 1 1 [a] [] ==
          ⟨.complete, [a]⟩)

      check "visited-enqueue-conservation"
        (enqueue [a] 2 [b] a == .ok [b])

      check "pending-enqueue-conservation"
        (enqueue [a] 2 [b] b == .ok [b])

      check "new-endpoint-refusal"
        (enqueue [a] 2 [b] x ==
          .error .capacityExhausted)

      check "new-endpoint-admission"
        (enqueue [a] 3 [b] x == .ok [b,x])

      -- Exercise every admitted relationship in both
      -- directions through the authenticated query.

      for edge in g.edges do
        let f :=
          query c g .forward edge.source ⟨2048,2048⟩
        let rev :=
          query c g .reverse edge.target ⟨2048,2048⟩

        unless f.status == .complete &&
            f.visited.contains edge.target &&
            rev.status == .complete &&
            rev.visited.contains edge.source do
          throw (IO.userError "E-EDGE-TRAVERSAL")

      IO.println "PASS all-nine-edges-bidirectional"

def main (args : List String) : IO UInt32 := do
  match args with
  | [u,p,i,o,r] =>
      let mut total : Nat := 0

      for name in [u,p,i,o,r] do
        let metadata ← (System.FilePath.mk name).metadata
        total := total + metadata.byteSize.toNat

      if total > 3145728 then
        throw (IO.userError "E-TRAVERSAL-PREFLIGHT")

      let units ← IO.FS.readFile (System.FilePath.mk u)
      let identities ← IO.FS.readFile (System.FilePath.mk p)
      let instances ← IO.FS.readFile (System.FilePath.mk i)
      let owners ← IO.FS.readFile (System.FilePath.mk o)
      let relations ← IO.FS.readFile (System.FilePath.mk r)

      match _root_.Elpis.Toolbox.Aggregate.importCatalogue
          units identities instances owners with
      | .error message =>
          throw (IO.userError message)
      | .ok catalogue =>
          match importGraph catalogue relations with
          | .error message =>
              throw (IO.userError message)
          | .ok graph =>
              qualify catalogue graph
              IO.println "TRAVERSAL_QUAL=PASS"
              pure 0
  | _ => pure 2
