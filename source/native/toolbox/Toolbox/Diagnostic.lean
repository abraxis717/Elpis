import Toolbox.Entity

namespace Elpis.Toolbox

inductive DiagnosticCode where
  | duplicateAddress
  | foreignRevision
  | invalidLocation
  | capacityExhausted
  | unresolvedAddress
  | evidenceKindMismatch
  deriving DecidableEq, BEq, Repr

structure Diagnostic where
  code : DiagnosticCode
  locus : LogicalAddress
  expected : String
  observed : String
  deriving DecidableEq, BEq, Repr

def DiagnosticCode.identifier : DiagnosticCode → String
  | .duplicateAddress     => "E-TBX-ADDR-001"
  | .foreignRevision      => "E-TBX-REV-002"
  | .invalidLocation      => "E-TBX-LOC-003"
  | .capacityExhausted    => "E-TBX-CAP-004"
  | .unresolvedAddress    => "E-TBX-ADDR-005"
  | .evidenceKindMismatch => "E-TBX-EVD-006"

end Elpis.Toolbox
