import Std

namespace Elpis.Toolbox

inductive EntityKind where
  | function
  | typeDecl
  | field
  | constant
  | callback
  | foreignDecl
  deriving DecidableEq, BEq, Repr

structure ComponentId where
  value : String
  deriving DecidableEq, BEq, Repr

structure ScopeId where
  value : String
  deriving DecidableEq, BEq, Repr

structure RevisionId where
  value : String
  deriving DecidableEq, BEq, Repr

structure SourceId where
  value : String
  deriving DecidableEq, BEq, Repr

structure LogicalAddress where
  component : ComponentId
  scope : ScopeId
  kind : EntityKind
  name : String
  deriving DecidableEq, BEq, Repr

structure PhysicalAddress where
  source : SourceId
  offset : Nat
  tokenBytes : Nat
  line : Nat
  column : Nat
  deriving DecidableEq, BEq, Repr

structure EvidenceAddress where
  revision : RevisionId
  sourceDigest : String
  physical : PhysicalAddress
  deriving DecidableEq, BEq, Repr

def PhysicalAddress.valid
    (p : PhysicalAddress) (sourceBytes : Nat) : Bool :=
  p.tokenBytes > 0 &&
  p.line > 0 &&
  p.column > 0 &&
  p.offset + p.tokenBytes <= sourceBytes

theorem physical_bound
    (p : PhysicalAddress)
    (sourceBytes : Nat)
    (h : p.valid sourceBytes = true) :
    p.offset + p.tokenBytes ≤ sourceBytes := by
  simp [PhysicalAddress.valid] at h
  exact h.2

end Elpis.Toolbox
