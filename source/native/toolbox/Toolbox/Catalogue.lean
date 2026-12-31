import Toolbox.Resolve

namespace Elpis.Toolbox

structure Catalogue where
  revision : RevisionId
  capacity : Nat
  entries : List Entity
  deriving DecidableEq, BEq, Repr

inductive Admission where
  | accepted (catalogue : Catalogue)
  | rejected (diagnostic : Diagnostic)
  deriving Repr

def diagnostic
    (code : DiagnosticCode)
    (e : Entity)
    (expected observed : String) : Diagnostic :=
  ⟨code, e.address, expected, observed⟩

def admit (g : Catalogue) (e : Entity) : Admission :=
  if e.evidence.revision != g.revision then
    .rejected (diagnostic .foreignRevision e
      g.revision.value e.evidence.revision.value)
  else if !e.locationValid then
    .rejected (diagnostic .invalidLocation e
      "bounded source location" "invalid source location")
  else if (resolve e.address g.entries).isSome then
    .rejected (diagnostic .duplicateAddress e
      "unique logical address" "existing logical address")
  else if g.entries.length >= g.capacity then
    .rejected (diagnostic .capacityExhausted e
      (toString g.capacity) (toString g.entries.length))
  else
    .accepted { g with entries := e :: g.entries }

def commit (g : Catalogue) (e : Entity) : Catalogue :=
  match admit g e with
  | .accepted next => next
  | .rejected _ => g

theorem rejected_conserves
    (g : Catalogue)
    (e : Entity)
    (d : Diagnostic)
    (h : admit g e = .rejected d) :
    commit g e = g := by
  simp [commit, h]

theorem accepted_publishes
    (g next : Catalogue)
    (e : Entity)
    (h : admit g e = .accepted next) :
    commit g e = next := by
  simp [commit, h]

theorem accepted_shape
    (g next : Catalogue)
    (e : Entity)
    (h : admit g e = .accepted next) :
    next.entries = e :: g.entries ∧
    next.capacity = g.capacity ∧
    next.revision = g.revision := by
  unfold admit at h
  split at h
  · contradiction
  · split at h
    · contradiction
    · split at h
      · contradiction
      · split at h
        · contradiction
        · cases h
          exact ⟨rfl, rfl, rfl⟩

theorem accepted_capacity
    (g next : Catalogue)
    (e : Entity)
    (h : admit g e = .accepted next) :
    next.entries.length ≤ next.capacity := by
  unfold admit at h
  split at h
  · contradiction
  · split at h
    · contradiction
    · split at h
      · contradiction
      · split at h
        · contradiction
        · rename_i hcap
          cases h
          simp
          omega

end Elpis.Toolbox
