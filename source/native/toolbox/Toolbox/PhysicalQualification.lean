import Toolbox.Import
import Toolbox.Qualification

namespace Elpis.Toolbox.PhysicalQualification

def require (label : String) (condition : Bool) : IO Unit := do
  unless condition do
    throw (IO.userError (label ++ ": FAIL"))
  IO.println (label ++ "=PASS")

def rejected (result : Except String Catalogue) : Bool :=
  match result with
  | .error _ => true
  | .ok _ => false

def run (revision : String) (payload : String) : IO Unit := do
  let catalogue ←
    match importEntities ⟨revision⟩ payload with
    | .ok g => pure g
    | .error message =>
        throw (IO.userError message)

  require "REAL_ENTITIES_IMPORTED"
    (catalogue.entries.length == 16)

  require "REAL_FUNCTION_DEFINITIONS"
    ((catalogue.entries.filter
      (fun e => e.address.kind == .function)).length == 15)

  require "REAL_TYPE_DEFINITIONS"
    ((catalogue.entries.filter
      (fun e => e.address.kind == .typeDecl)).length == 1)

  require "REAL_ADDRESS_RESOLUTION"
    (catalogue.entries.all
      (fun e => resolve e.address catalogue.entries == some e))

  require "REAL_REVISION_COHERENCE"
    (catalogue.entries.all
      (fun e => e.evidence.revision == ⟨revision⟩))

  require "REAL_LOCATION_BOUNDS"
    (catalogue.entries.all Entity.locationValid)

  require "REAL_PAYLOAD_BOUNDS"
    (catalogue.entries.all (evidenceWithin importLimits))

  let some entity := catalogue.entries.head?
    | throw (IO.userError "empty imported catalogue")

  let address := entity.evidence.physical

  require "PHYSICAL_SINGLETON"
    (resolvePhysical [address] == .resolved address)

  require "PHYSICAL_EMPTY"
    (resolvePhysical [] == .unresolved)

  let other := { address with offset := address.offset + 1 }

  require "PHYSICAL_AMBIGUITY"
    (resolvePhysical [address, other] == .ambiguous)

  require "DUPLICATE_CANDIDATE_REFUSAL"
    (resolvePhysical [address, address] == .ambiguous)

  require "DUPLICATE_IMPORT_REFUSAL"
    (rejected (importEntities ⟨revision⟩ (payload ++ payload)))

  require "FOREIGN_REVISION_REFUSAL"
    (rejected (importEntities ⟨"foreign"⟩ payload))

  require "MALFORMED_RECORD_REFUSAL"
    (rejected (importEntities ⟨revision⟩ "invalid"))

  let strictLimits := {
    importLimits with maxEntityBytes := 0
  }

  require "PAYLOAD_REFUSAL_CONSERVATION"
    (commitEvidence strictLimits catalogue entity == catalogue)

  require "DUPLICATE_REFUSAL_CONSERVATION"
    (commitEvidence importLimits catalogue entity == catalogue)

  IO.println "PHYSICAL_IMPORT_FIXTURES=16/16 PASS"

end Elpis.Toolbox.PhysicalQualification
