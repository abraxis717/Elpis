import Toolbox.Import

namespace Elpis.Toolbox

inductive SymbolObligation where
  | required
  | typeOnly
  | observational
  deriving DecidableEq, BEq, Repr

structure OwnershipEvidence where
  name : String
  expectedObject : String
  obligation : SymbolObligation
  actualObjects : List String
  deriving DecidableEq, BEq, Repr

inductive OwnershipResult where
  | qualified
  | missingDefinition
  | duplicateDefinition
  | wrongObject
  | unexpectedTypeSymbol
  | observedOnly
  deriving DecidableEq, BEq, Repr

def reconcileOwnership
    (e : OwnershipEvidence) : OwnershipResult :=
  match e.obligation with
  | .observational => .observedOnly
  | .typeOnly =>
      if e.actualObjects.isEmpty then
        .qualified
      else
        .unexpectedTypeSymbol
  | .required =>
      match e.actualObjects with
      | [] => .missingDefinition
      | [owner] =>
          if owner = e.expectedObject then
            .qualified
          else
            .wrongObject
      | _ :: _ :: _ => .duplicateDefinition

theorem required_ownership_sound
    (e : OwnershipEvidence)
    (ho : e.obligation = .required)
    (h : reconcileOwnership e = .qualified) :
    e.actualObjects = [e.expectedObject] := by
  unfold reconcileOwnership at h
  rw [ho] at h
  cases hs : e.actualObjects with
  | nil =>
      simp [hs] at h
  | cons owner rest =>
      cases rest with
      | nil =>
          simp [hs] at h
          exact congrArg (fun x : String => [x]) h
      | cons second tail =>
          simp [hs] at h

theorem required_ownership_complete
    (e : OwnershipEvidence)
    (ho : e.obligation = .required)
    (hs : e.actualObjects = [e.expectedObject]) :
    reconcileOwnership e = .qualified := by
  simp [reconcileOwnership, ho, hs]

theorem missing_definition_refusal
    (e : OwnershipEvidence)
    (ho : e.obligation = .required)
    (hs : e.actualObjects = []) :
    reconcileOwnership e = .missingDefinition := by
  simp [reconcileOwnership, ho, hs]

theorem duplicate_definition_refusal
    (e : OwnershipEvidence)
    (a b : String)
    (rest : List String)
    (ho : e.obligation = .required)
    (hs : e.actualObjects = a :: b :: rest) :
    reconcileOwnership e = .duplicateDefinition := by
  simp [reconcileOwnership, ho, hs]

theorem wrong_object_refusal
    (e : OwnershipEvidence)
    (owner : String)
    (ho : e.obligation = .required)
    (hs : e.actualObjects = [owner])
    (hn : owner ≠ e.expectedObject) :
    reconcileOwnership e = .wrongObject := by
  simp [reconcileOwnership, ho, hs, hn]

theorem type_symbol_refusal
    (e : OwnershipEvidence)
    (owner : String)
    (rest : List String)
    (ho : e.obligation = .typeOnly)
    (hs : e.actualObjects = owner :: rest) :
    reconcileOwnership e = .unexpectedTypeSymbol := by
  simp [reconcileOwnership, ho, hs]

theorem observational_not_qualified
    (e : OwnershipEvidence)
    (ho : e.obligation = .observational) :
    reconcileOwnership e = .observedOnly := by
  simp [reconcileOwnership, ho]

def OwnershipResult.identifier : OwnershipResult → String
  | .qualified            => "TBX-OWNER-OK"
  | .missingDefinition    => "E-TBX-DEF-001"
  | .duplicateDefinition  => "E-TBX-DEF-002"
  | .wrongObject          => "E-TBX-DEF-003"
  | .unexpectedTypeSymbol => "E-TBX-DEF-004"
  | .observedOnly         => "TBX-OWNER-OBSERVED"

end Elpis.Toolbox
