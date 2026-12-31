import Toolbox.RelationalImport

open Elpis.Toolbox.Aggregate
open Elpis.Toolbox.Relational

def check (name : String) (condition : Bool) : IO Unit := do
  unless condition do
    throw (IO.userError ("FAIL: " ++ name))
  IO.println ("PASS " ++ name)

def qualify (c : _root_.Elpis.Toolbox.Aggregate.Catalogue) (g : Graph) : IO Unit := do
  check "aggregate-valid" (Elpis.Toolbox.Aggregate.valid c)
  check "graph-valid" (graphValid c g)
  check "edges-9" (g.edges.length == 9)

  check "delegations-7"
    ((g.edges.filter
      (fun r => r.kind == .delegation)).length == 7)

  check "helpers-2"
    ((g.edges.filter
      (fun r => r.kind == .helper)).length == 2)

  let mut rebuilt : Graph := ⟨[]⟩

  for r in g.edges.reverse do
    match admit c rebuilt r with
    | .accepted successor =>
        rebuilt := successor
    | _ =>
        throw (IO.userError "E-REL-INCREMENTAL-ADMISSION")

  check "incremental-batch-parity" (rebuilt == g)

  match g.edges with
  | [] => throw (IO.userError "E-REL-EMPTY")
  | r :: rest =>
      check "duplicate-edge-refusal"
        (!(graphValid c ⟨r :: g.edges⟩))

      check "duplicate-admission-refusal"
        (admit c g r == .duplicateRelation)

      let missing : Relation :=
        {r with source := ⟨"missing-source"⟩}

      check "missing-source-refusal"
        (!(endpointValid c missing))

      let missingTarget : Relation :=
        {r with target := ⟨"missing-target"⟩}

      check "missing-target-refusal"
        (!(endpointValid c missingTarget))

      let selfEdge : Relation :=
        {r with target := r.source}

      check "self-edge-refusal"
        (!(endpointValid c selfEdge))

      let wrongEvidence : Relation :=
        {r with evidence := ⟨"invalid"⟩}

      check "invalid-evidence-refusal"
        (!(relationValid c wrongEvidence))

      check "invalid-relation-admission"
        (admit c g missing == .invalidRelation)

      check "rejected-publication-conservation"
        (publish g (admit c g missing) == g)

      check "duplicate-publication-conservation"
        (publish g (admit c g r) == g)

      check "capacity-refusal"
        (!(graphCapacity ⟨List.replicate 4097 r⟩))

      check "outgoing-resolution"
        ((outgoing g r.source).contains r)

      check "incoming-resolution"
        ((incoming g r.target).contains r)

      check "absent-outgoing"
        ((outgoing g ⟨"missing-source"⟩).isEmpty)

      check "absent-incoming"
        ((incoming g ⟨"missing-target"⟩).isEmpty)

      let predecessor : Graph := ⟨rest⟩

      check "accepted-publication"
        (publish predecessor (admit c predecessor r) == g)

      match rest with
      | [] => throw (IO.userError "E-REL-FIXTURE")
      | second :: _ =>
          let duplicateEvidence : Relation :=
            {r with evidence := second.evidence}

          check "duplicate-evidence-refusal"
            (!(graphValid c ⟨duplicateEvidence :: rest⟩))

          check "duplicate-evidence-admission"
            (admit c predecessor duplicateEvidence ==
              .duplicateEvidence)

      match resolveInstance c r.source with
      | .unique i =>
          let ambiguousCatalogue : _root_.Elpis.Toolbox.Aggregate.Catalogue :=
            {c with instances := i :: c.instances}

          check "ambiguous-source-refusal"
            (!(endpointValid ambiguousCatalogue r))

          check "invalid-catalogue-admission"
            (admit ambiguousCatalogue g r ==
              .invalidCatalogue)
      | _ =>
          throw (IO.userError "E-REL-SOURCE-RESOLUTION")

def main (args : List String) : IO UInt32 := do
  match args with
  | [u, p, i, o, r] =>
      let mut total : Nat := 0

      for name in [u, p, i, o, r] do
        let metadata ← (System.FilePath.mk name).metadata
        total := total + metadata.byteSize.toNat

      if total > 3145728 then
        throw (IO.userError "E-REL-PREFLIGHT")

      let units ← IO.FS.readFile (System.FilePath.mk u)
      let identities ← IO.FS.readFile (System.FilePath.mk p)
      let instances ← IO.FS.readFile (System.FilePath.mk i)
      let owners ← IO.FS.readFile (System.FilePath.mk o)
      let relations ← IO.FS.readFile (System.FilePath.mk r)

      match importCatalogue units identities instances owners with
      | .error message => throw (IO.userError message)
      | .ok catalogue =>
          match importGraph catalogue relations with
          | .error message => throw (IO.userError message)
          | .ok graph =>
              qualify catalogue graph
              IO.println "RELATIONAL_ADMISSION_QUAL=PASS"
              pure 0
  | _ => pure 2
