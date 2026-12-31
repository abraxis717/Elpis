import Toolbox.Catalogue

namespace Elpis.Toolbox

inductive PhysicalResolution where
  | unresolved
  | resolved (address : PhysicalAddress)
  | ambiguous
  deriving DecidableEq, BEq, Repr

def resolvePhysical :
    List PhysicalAddress → PhysicalResolution
  | [] => .unresolved
  | [address] => .resolved address
  | _ :: _ :: _ => .ambiguous

theorem physical_unique_sound
    (candidates : List PhysicalAddress)
    (address : PhysicalAddress)
    (h : resolvePhysical candidates = .resolved address) :
    candidates = [address] := by
  cases candidates with
  | nil =>
      simp [resolvePhysical] at h
  | cons head tail =>
      cases tail with
      | nil =>
          simp [resolvePhysical] at h
          subst address
          rfl
      | cons second rest =>
          simp [resolvePhysical] at h

theorem physical_unique_complete
    (address : PhysicalAddress) :
    resolvePhysical [address] = .resolved address := by
  rfl

theorem physical_empty_refusal :
    resolvePhysical [] = .unresolved := by
  rfl

theorem physical_ambiguity_refusal
    (a b : PhysicalAddress)
    (rest : List PhysicalAddress) :
    resolvePhysical (a :: b :: rest) = .ambiguous := by
  rfl

theorem physical_resolved_membership
    (candidates : List PhysicalAddress)
    (address : PhysicalAddress)
    (h : resolvePhysical candidates = .resolved address) :
    address ∈ candidates := by
  rw [physical_unique_sound candidates address h]
  simp

end Elpis.Toolbox
