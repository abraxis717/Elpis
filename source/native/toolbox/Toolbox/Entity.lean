import Toolbox.Address

namespace Elpis.Toolbox

inductive EvidenceKind where
  | compilerDefinition
  | compilerDeclaration
  | compilerType
  | archiveDefinition
  | archiveReference
  | sourceOccurrence
  deriving DecidableEq, BEq, Repr

inductive Linkage where
  | internal
  | external
  | foreign
  | unknown
  deriving DecidableEq, BEq, Repr

inductive MutationClass where
  | readOnly
  | volatileLocal
  | ownerPublication
  | unknown
  deriving DecidableEq, BEq, Repr

structure Entity where
  address : LogicalAddress
  evidence : EvidenceAddress
  evidenceKind : EvidenceKind
  signature : String
  linkage : Linkage
  mutation : MutationClass
  sourceBytes : Nat
  deriving DecidableEq, BEq, Repr

def Entity.isDefinition (e : Entity) : Bool :=
  e.evidenceKind == .compilerDefinition

def Entity.locationValid (e : Entity) : Bool :=
  e.evidence.physical.valid e.sourceBytes

end Elpis.Toolbox
