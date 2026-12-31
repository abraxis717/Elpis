import Toolbox.AggregateImport

namespace Elpis.Toolbox.Relational

open Elpis.Toolbox.Aggregate

inductive RelationKind where
  | delegation
  | helper
  deriving DecidableEq, BEq, Repr

structure RelationEvidenceId where
  value : String
  deriving DecidableEq, BEq, Repr

structure Relation where
  source : InstanceId
  target : InstanceId
  kind : RelationKind
  evidence : RelationEvidenceId
  deriving DecidableEq, BEq, Repr

structure Graph where
  edges : List Relation
  deriving DecidableEq, BEq, Repr

def edgeKey (r : Relation) :=
  (r.source, r.target, r.kind)

def resolveInstance
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue) (id : InstanceId) :
    Resolution Instance :=
  _root_.Elpis.Toolbox.Aggregate.resolve (c.instances.filter (fun i => i.id == id))

def endpointValid
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue) (r : Relation) : Bool :=
  match resolveInstance c r.source,
        resolveInstance c r.target with
  | .unique s, .unique t =>
      s.domain == .generated &&
      s.id != t.id &&
      match r.kind with
      | .delegation =>
          t.domain == .native &&
          !s.internal &&
          !t.internal
      | .helper =>
          t.domain == .generated &&
          s.object == t.object &&
          s.partition == t.partition &&
          s.internal &&
          t.internal
  | _, _ => false

def relationValid
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue) (r : Relation) : Bool :=
  endpointValid c r &&
  digestValid r.evidence.value

def graphCapacity (g : Graph) : Bool :=
  g.edges.length <= 4096

def graphKeys (g : Graph) : Bool :=
  uniqueKeys (g.edges.map edgeKey) &&
  uniqueKeys (g.edges.map (fun r => r.evidence))

def graphValid
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue) (g : Graph) : Bool :=
  Elpis.Toolbox.Aggregate.valid c &&
  graphCapacity g &&
  graphKeys g &&
  g.edges.all (relationValid c)

inductive Admission where
  | accepted (graph : Graph)
  | invalidCatalogue
  | invalidPredecessor
  | capacityExhausted
  | invalidRelation
  | duplicateRelation
  | duplicateEvidence
  deriving DecidableEq, BEq, Repr

def admit
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue) (g : Graph)
    (r : Relation) : Admission :=
  if !(Elpis.Toolbox.Aggregate.valid c) then
    .invalidCatalogue
  else if !(graphValid c g) then
    .invalidPredecessor
  else if g.edges.length >= 4096 then
    .capacityExhausted
  else if !(relationValid c r) then
    .invalidRelation
  else if (g.edges.map edgeKey).contains (edgeKey r) then
    .duplicateRelation
  else if (g.edges.map (fun x => x.evidence)).contains
      r.evidence then
    .duplicateEvidence
  else
    .accepted ⟨r :: g.edges⟩

def publish (g : Graph) (a : Admission) : Graph :=
  match a with
  | .accepted successor => successor
  | _ => g

def outgoing (g : Graph) (id : InstanceId) :
    List Relation :=
  g.edges.filter (fun r => r.source == id)

def incoming (g : Graph) (id : InstanceId) :
    List Relation :=
  g.edges.filter (fun r => r.target == id)

-- Formal bridge from the executable capacity
-- predicate to its propositional bound.

theorem capacity_sound
    (g : Graph)
    (h : graphCapacity g = true) :
    g.edges.length ≤ 4096 := by
  simpa [graphCapacity] using h

theorem graph_catalogue_sound
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue) (g : Graph)
    (h : graphValid c g = true) :
    Elpis.Toolbox.Aggregate.valid c = true := by
  simp [graphValid] at h
  exact h.1.1.1

theorem graph_capacity_sound
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue) (g : Graph)
    (h : graphValid c g = true) :
    g.edges.length ≤ 4096 := by
  apply capacity_sound
  simp [graphValid] at h
  exact h.1.1.2

theorem graph_relation_sound
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue) (g : Graph)
    (h : graphValid c g = true)
    (r : Relation) (hr : r ∈ g.edges) :
    relationValid c r = true := by
  simp [graphValid] at h
  exact h.2 r hr

theorem invalid_relation_conserves (g : Graph) :
    publish g .invalidRelation = g := rfl

theorem invalid_catalogue_conserves (g : Graph) :
    publish g .invalidCatalogue = g := rfl

theorem invalid_predecessor_conserves (g : Graph) :
    publish g .invalidPredecessor = g := rfl

theorem capacity_refusal_conserves (g : Graph) :
    publish g .capacityExhausted = g := rfl

theorem duplicate_relation_conserves (g : Graph) :
    publish g .duplicateRelation = g := rfl

theorem duplicate_evidence_conserves (g : Graph) :
    publish g .duplicateEvidence = g := rfl

theorem accepted_publishes (g successor : Graph) :
    publish g (.accepted successor) = successor := rfl

theorem absent_source_refusal
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue) (r : Relation)
    (h : resolveInstance c r.source = .absent) :
    endpointValid c r = false := by
  simp [endpointValid, h]

theorem ambiguous_source_refusal
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue) (r : Relation)
    (h : resolveInstance c r.source = .ambiguous) :
    endpointValid c r = false := by
  simp [endpointValid, h]

end Elpis.Toolbox.Relational
