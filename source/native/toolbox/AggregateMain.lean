import Toolbox.AggregateImport

open Elpis.Toolbox.Aggregate

def check (name : String) (condition : Bool) : IO Unit := do
  unless condition do
    throw (IO.userError ("FAIL: " ++ name))
  IO.println ("PASS " ++ name)

def qualify (c : Catalogue) : IO Unit := do
  check "catalogue-valid" (valid c)
  check "units-39" (c.units.length == 39)
  check "identities-617" (c.identities.length == 617)
  check "instances-935" (c.instances.length == 935)
  check "owners-381" (c.owners.length == 381)

  check "native-identities-584"
    ((c.identities.filter
      (fun p => p.domain == .native)).length == 584)

  check "external-identities-22"
    ((c.identities.filter
      (fun p => p.domain == .external)).length == 22)

  check "generated-identities-11"
    ((c.identities.filter
      (fun p => p.domain == .generated)).length == 11)

  check "native-instances-587"
    ((c.instances.filter
      (fun i => i.domain == .native)).length == 587)

  check "external-instances-337"
    ((c.instances.filter
      (fun i => i.domain == .external)).length == 337)

  check "generated-instances-11"
    ((c.instances.filter
      (fun i => i.domain == .generated)).length == 11)

  check "internal-instances-217"
    ((c.instances.filter
      (fun i => i.domain != .external &&
                i.internal)).length == 217)

  let required := [
    "ct_harp_activate", "ct_harp_append",
    "ct_harp_consume", "ct_harp_owner_sample",
    "ct_harp_retire_begin", "ct_harp_retire_step",
    "ct_harp_seal", "cr_observe", "rl_activate",
    "rl_retire", "rl_sync", "rp_predict"
  ]

  for name in required do
    let matchedOwners := c.owners.filter
      (fun o => o.symbol.value == name)
    check ("critical-" ++ name) (matchedOwners.length == 1)

  match c.instances, c.owners, c.identities, c.units with
  | i :: _, o :: _, p :: _, u :: _ =>
      check "duplicate-instance-refusal"
        (!(valid {c with instances := i :: c.instances}))

      check "duplicate-owner-refusal"
        (!(valid {c with owners := o :: c.owners}))

      check "duplicate-identity-refusal"
        (!(valid {c with identities := p :: c.identities}))

      check "duplicate-unit-refusal"
        (!(valid {c with units := u :: c.units}))

      check "missing-owner-refusal"
        (!(valid {c with owners := c.owners.drop 1}))

      check "missing-identity-refusal"
        (!(valid {c with identities := c.identities.drop 1}))

      check "missing-unit-refusal"
        (!(valid {c with units := c.units.drop 1}))

      let wrongObject : Owner :=
        {o with object := ⟨"foreign_fixture.o"⟩}

      check "wrong-object-refusal"
        (!(valid {c with
          owners := wrongObject :: c.owners.drop 1}))

      let wrongAbi : Owner :=
        {o with raw := ⟨"__" ++ o.symbol.value⟩}

      check "wrong-abi-refusal"
        (!(valid {c with
          owners := wrongAbi :: c.owners.drop 1}))

      let wrongInstance : Owner :=
        {o with instanceId := ⟨"missing-instance"⟩}

      check "unresolved-owner-refusal"
        (!(valid {c with
          owners := wrongInstance :: c.owners.drop 1}))

      check "instance-capacity-refusal"
        (!(capacityValid {c with
          instances := List.replicate 2049 i}))

      check "unit-capacity-refusal"
        (!(capacityValid {c with
          units := List.replicate 65 u}))

      check "owner-capacity-refusal"
        (!(capacityValid {c with
          owners := List.replicate 1025 o}))

      let rejected :=
        {c with owners := o :: c.owners}

      check "rejected-commit-conservation"
        (commit c rejected == c)

      check "accepted-commit"
        (commit rejected c == c)

      check "external-owner-refusal"
        (!(expectedOwner {i with domain := .external}))

      check "internal-owner-refusal"
        (!(expectedOwner {i with internal := true}))

      check "leading-underscore-conservation"
        (abiValid ⟨"_internal"⟩ ⟨"__internal"⟩)

      check "double-decoration-refusal"
        (!(abiValid ⟨"internal"⟩ ⟨"__internal"⟩))

      check "resolution-absent"
        (resolve ([] : List Instance) == .absent)

      check "resolution-unique"
        (resolve [i] == .unique i)

      check "resolution-ambiguous"
        (resolve [i, i] == .ambiguous)

  | _, _, _, _ =>
      throw (IO.userError "E-AGG-EMPTY-FIXTURE")

def main (args : List String) : IO UInt32 := do
  match args with
  | [u, p, i, o] =>
      let paths := [u, p, i, o].map System.FilePath.mk

      let mut total : Nat := 0

      for path in paths do
        let metadata ← path.metadata
        total := total + metadata.byteSize.toNat

      if total > 2097152 then
        throw (IO.userError "E-AGG-PREFLIGHT-BYTES")

      let units ← IO.FS.readFile (System.FilePath.mk u)
      let identities ← IO.FS.readFile (System.FilePath.mk p)
      let instances ← IO.FS.readFile (System.FilePath.mk i)
      let owners ← IO.FS.readFile (System.FilePath.mk o)

      match importCatalogue units identities instances owners with
      | .error message =>
          throw (IO.userError message)
      | .ok catalogue =>
          qualify catalogue
          IO.println "AGGREGATE_CATALOGUE_QUAL=PASS"
          pure 0
  | _ =>
      IO.eprintln "usage: toolbox_aggregate units identities instances owners"
      pure 2
