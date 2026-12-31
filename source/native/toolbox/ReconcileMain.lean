import Toolbox.Reconcile

open Elpis.Toolbox

def parseObligation
    (s : String) : Except String SymbolObligation :=
  match s with
  | "required" => .ok .required
  | "typeOnly" => .ok .typeOnly
  | "observational" => .ok .observational
  | _ => .error "E-TBX-OWNER-OBLIGATION"

def parseOwnership
    (line : String) : Except String OwnershipEvidence := do
  if line.utf8ByteSize > 4096 then
    throw "E-TBX-OWNER-LINE-BOUND"

  match line.splitOn "\t" with
  | [name, expected, obligation, actual] =>
      let ob ← parseObligation obligation
      let owners :=
        if actual.isEmpty then []
        else actual.splitOn ","

      if name.isEmpty || expected.isEmpty then
        throw "E-TBX-OWNER-EMPTY-IDENTITY"

      if owners.length > 39 then
        throw "E-TBX-OWNER-COUNT-BOUND"

      return ⟨name, expected, ob, owners⟩

  | _ => throw "E-TBX-OWNER-FIELD-COUNT"

def parseOwnershipPayload
    (payload : String) : Except String (List OwnershipEvidence) := do
  if payload.utf8ByteSize > 65536 then
    throw "E-TBX-OWNER-PAYLOAD-BOUND"

  let lines := (payload.splitOn "\n").filter
    (fun s => !s.isEmpty)

  if lines.length > 64 then
    throw "E-TBX-OWNER-ENTRY-BOUND"

  lines.mapM parseOwnership

def require (label : String) (condition : Bool) : IO Unit := do
  unless condition do
    throw (IO.userError (label ++ ": FAIL"))
  IO.println (label ++ "=PASS")

def run
    (revision entities owners : String) : IO Unit := do

  let catalogue ←
    match importEntities ⟨revision⟩ entities with
    | .ok g => pure g
    | .error msg => throw (IO.userError msg)

  let rows ←
    match parseOwnershipPayload owners with
    | .ok es => pure es
    | .error msg => throw (IO.userError msg)

  require "CATALOGUE_COUNT"
    (catalogue.entries.length == 16)

  require "OWNERSHIP_EVIDENCE_COUNT"
    (rows.length == 16)

  require "UNIQUE_OWNERSHIP_ROWS"
    (rows.all (fun r =>
      (rows.filter (fun x => x.name == r.name)).length == 1))

  require "CATALOGUE_EVIDENCE_CLOSURE"
    (catalogue.entries.all (fun e =>
      (rows.filter
        (fun r => r.name == e.address.name)).length == 1))

  let requiredNames := [
    "rl_activate", "rl_sync", "rl_retire",
    "cr_observe", "rp_predict",
    "ct_harp_owner_sample", "ct_harp_activate",
    "ct_harp_append", "ct_harp_consume",
    "ct_harp_seal", "ct_harp_retire_begin",
    "ct_harp_retire_step"
  ]

  for r in rows do
    let matchedEntities := catalogue.entries.filter
      (fun e => e.address.name == r.name)

    let [entity] := matchedEntities
      | throw (IO.userError "E-TBX-OWNER-ENTITY-AMBIGUOUS")

    let scopeParts := entity.address.scope.value.splitOn "/"
    let fileName := scopeParts.getLast!

    let expectedObject :=
      if fileName.endsWith ".c" then
        String.mk (fileName.toList.take (fileName.length - 2)) ++ ".o"
      else
        ""

    unless r.expectedObject == expectedObject do
      throw (IO.userError "E-TBX-OWNER-SCOPE-MISMATCH")

    let expectedObligation :=
      if entity.address.kind == .typeDecl then
        SymbolObligation.typeOnly
      else if requiredNames.contains r.name then
        SymbolObligation.required
      else
        SymbolObligation.observational

    unless r.obligation == expectedObligation do
      throw (IO.userError "E-TBX-OWNER-CLASS-MISMATCH")

    let result := reconcileOwnership r

    IO.println (
      "ENTITY=" ++ r.name ++
      " RESULT=" ++ result.identifier
    )

    if expectedObligation != .observational then
      unless result == .qualified do
        throw (IO.userError result.identifier)

  require "REQUIRED_OWNERSHIP_COUNT"
    ((rows.filter
      (fun r => r.obligation == .required)).length == 12)

  require "TYPE_ONLY_COUNT"
    ((rows.filter
      (fun r => r.obligation == .typeOnly)).length == 1)

  require "OBSERVATIONAL_COUNT"
    ((rows.filter
      (fun r => r.obligation == .observational)).length == 3)

  let fixture : OwnershipEvidence :=
    ⟨"fixture", "expected.o", .required, ["expected.o"]⟩

  require "EXACT_OWNER"
    (reconcileOwnership fixture == .qualified)

  require "MISSING_OWNER_REFUSAL"
    (reconcileOwnership {
      fixture with actualObjects := []
    } == .missingDefinition)

  require "DUPLICATE_OWNER_REFUSAL"
    (reconcileOwnership {
      fixture with actualObjects := ["expected.o", "expected.o"]
    } == .duplicateDefinition)

  require "FOREIGN_OWNER_REFUSAL"
    (reconcileOwnership {
      fixture with actualObjects := ["foreign.o"]
    } == .wrongObject)

  require "TYPE_SYMBOL_REFUSAL"
    (reconcileOwnership {
      fixture with obligation := .typeOnly
    } == .unexpectedTypeSymbol)

  require "TYPE_WITHOUT_SYMBOL"
    (reconcileOwnership {
      fixture with obligation := .typeOnly,
                   actualObjects := []
    } == .qualified)

  require "OBSERVATIONAL_SEPARATION"
    (reconcileOwnership {
      fixture with obligation := .observational
    } == .observedOnly)

  IO.println "OWNERSHIP_FIXTURES=14/14 PASS"

def main (args : List String) : IO Unit := do
  match args with
  | [revision, entitiesPath, ownersPath] =>
      let entities ← IO.FS.readFile entitiesPath
      let owners ← IO.FS.readFile ownersPath
      run revision entities owners
  | _ =>
      throw (IO.userError
        "usage: toolbox_reconcile REVISION ENTITIES OWNERS")
