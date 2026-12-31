import Toolbox.EndpointClosure

namespace Elpis.Toolbox.Relational.AdmissionClosure

open Elpis.Toolbox.Relational
open Elpis.Toolbox.Relational.Invariants
open Elpis.Toolbox.Aggregate

-- Constructing the exact admitted successor
-- preserves validity under the raw guards.

theorem successor_valid
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue)
    (g : Graph) (r : Relation)
    (hc : _root_.Elpis.Toolbox.Aggregate.valid c = true)
    (hg : graphValid c g = true)
    (hb : g.edges.length < 4096)
    (hr : relationValid c r = true)
    (hk : (g.edges.map edgeKey).contains
      (edgeKey r) = false)
    (he : (g.edges.map (fun x => x.evidence)).contains
      r.evidence = false) :
    graphValid c ⟨r :: g.edges⟩ = true := by
  have hg' := hg
  unfold graphValid at hg'
  simp only [Bool.and_eq_true] at hg'
  have hkeys : graphKeys g = true :=
    hg'.1.2
  have hall :
      g.edges.all (relationValid c) = true :=
    hg'.2
  unfold graphKeys at hkeys
  simp only [Bool.and_eq_true] at hkeys
  have hcap :
      graphCapacity ⟨r :: g.edges⟩ = true := by
    unfold graphCapacity
    simp only [List.length_cons, decide_eq_true_eq]
    omega
  have hkeys' :
      graphKeys ⟨r :: g.edges⟩ = true := by
    unfold graphKeys
    simp only [
      List.map_cons,
      uniqueKeys,
      hk, he,
      Bool.not_false,
      Bool.true_and,
      hkeys.1, hkeys.2
    ]
  unfold graphValid
  simp only [
    hc, hcap, hkeys',
    List.all_cons, hr, hall,
    Bool.true_and
  ]

end Elpis.Toolbox.Relational.AdmissionClosure

namespace Elpis.Toolbox.Relational.AdmissionClosure

open Elpis.Toolbox.Relational
open Elpis.Toolbox.Relational.Invariants
open Elpis.Toolbox.Aggregate

-- Abstract each admission guard before case
-- elimination to avoid reducing the catalogue
-- and graph validation implementations.

theorem accepted_guards
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue)
    (g successor : Graph) (r : Relation)
    (h : admit c g r = .accepted successor) :
    _root_.Elpis.Toolbox.Aggregate.valid c = true ∧
    graphValid c g = true ∧
    g.edges.length < 4096 ∧
    relationValid c r = true ∧
    (g.edges.map edgeKey).contains
      (edgeKey r) = false ∧
    (g.edges.map (fun x => x.evidence)).contains
      r.evidence = false ∧
    successor = ⟨r :: g.edges⟩ := by
  unfold admit at h

  split at h
  next hc => contradiction
  next hc =>
    split at h
    next hg => contradiction
    next hg =>
      split at h
      next hb => contradiction
      next hb =>
        split at h
        next hr => contradiction
        next hr =>
          split at h
          next hk => contradiction
          next hk =>
            split at h
            next he => contradiction
            next he =>
              have hc' :
                  _root_.Elpis.Toolbox.Aggregate.valid c =
                    true := by
                simpa using hc
              have hg' : graphValid c g = true := by
                simpa using hg
              have hb' : g.edges.length < 4096 := by
                omega
              have hr' : relationValid c r = true := by
                simpa using hr
              have hk' :
                  (g.edges.map edgeKey).contains
                    (edgeKey r) = false := by
                simpa using hk
              have he' :
                  (g.edges.map (fun x => x.evidence)).contains
                    r.evidence = false := by
                simpa using he
              have hs : successor = ⟨r :: g.edges⟩ := by
                exact (Admission.accepted.inj h).symm
              exact ⟨hc', hg', hb', hr', hk', he', hs⟩

-- The raw admission implementation itself
-- preserves graph validity.

theorem raw_admission_sound
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue)
    (g successor : Graph) (r : Relation)
    (h : admit c g r = .accepted successor) :
    graphValid c successor = true := by
  obtain ⟨hc, hg, hb, hr, hk, he, hs⟩ :=
    accepted_guards c g successor r h
  rw [hs]
  exact successor_valid c g r hc hg hb hr hk he

-- Successful admission adds exactly one edge.

theorem raw_admission_exact_successor
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue)
    (g successor : Graph) (r : Relation)
    (h : admit c g r = .accepted successor) :
    successor.edges = r :: g.edges := by
  obtain ⟨_, _, _, _, _, _, hs⟩ :=
    accepted_guards c g successor r h
  rw [hs]

-- Successful admission cannot originate from
-- an invalid predecessor.

theorem raw_admission_predecessor
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue)
    (g successor : Graph) (r : Relation)
    (h : admit c g r = .accepted successor) :
    graphValid c g = true :=
  (accepted_guards c g successor r h).2.1

-- The admitted successor remains bounded.

theorem raw_admission_capacity
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue)
    (g successor : Graph) (r : Relation)
    (h : admit c g r = .accepted successor) :
    successor.edges.length ≤ 4096 :=
  graph_capacity_sound c successor
    (raw_admission_sound c g successor r h)

end Elpis.Toolbox.Relational.AdmissionClosure

namespace Elpis.Toolbox.Relational.AdmissionClosure

open Elpis.Toolbox.Relational
open Elpis.Toolbox.Relational.Invariants
open Elpis.Toolbox.Aggregate

-- Defensive checked admission is extensionally
-- equivalent to the original admission function.
-- This proof does not remove the defensive check.

theorem checked_raw_equivalence
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue)
    (g : Graph) (r : Relation) :
    checkedAdmit c g r = admit c g r := by
  unfold checkedAdmit
  generalize ha : admit c g r = a
  cases a with
  | accepted successor =>
      have hv :=
        raw_admission_sound c g successor r ha
      simp only [hv, if_true]
  | invalidCatalogue => rfl
  | invalidPredecessor => rfl
  | capacityExhausted => rfl
  | invalidRelation => rfl
  | duplicateRelation => rfl
  | duplicateEvidence => rfl

-- Both admission paths publish the same graph.

theorem checked_raw_publication
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue)
    (g : Graph) (r : Relation) :
    publish g (checkedAdmit c g r) =
      publish g (admit c g r) := by
  rw [checked_raw_equivalence c g r]

end Elpis.Toolbox.Relational.AdmissionClosure
