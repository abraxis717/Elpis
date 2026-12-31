import Toolbox.RelationalImport

namespace Elpis.Toolbox.Relational.Invariants

open Elpis.Toolbox.Relational

abbrev AC := _root_.Elpis.Toolbox.Aggregate.Catalogue

-- A checked publication boundary over the existing
-- admission function. No predecessor predicate is changed.

def checkedAdmit
    (c : AC) (g : Graph) (r : Relation) :
    Admission :=
  match admit c g r with
  | .accepted successor =>
      if graphValid c successor then
        .accepted successor
      else
        .invalidPredecessor
  | refusal => refusal

theorem checked_admission_sound
    (c : AC) (g : Graph) (r : Relation)
    (successor : Graph)
    (h : checkedAdmit c g r =
      .accepted successor) :
    graphValid c successor = true := by
  unfold checkedAdmit at h
  generalize ha : admit c g r = a at h
  cases a with
  | accepted candidate =>
      by_cases hv : graphValid c candidate = true
      · simp only [hv, if_true,
          Admission.accepted.injEq] at h
        cases h
        exact hv
      · simp only [hv, if_false] at h
        contradiction
  | invalidCatalogue => contradiction
  | invalidPredecessor => contradiction
  | capacityExhausted => contradiction
  | invalidRelation => contradiction
  | duplicateRelation => contradiction
  | duplicateEvidence => contradiction


theorem checked_admission_capacity
    (c : AC) (g : Graph) (r : Relation)
    (successor : Graph)
    (h : checkedAdmit c g r =
      .accepted successor) :
    successor.edges.length ≤ 4096 := by
  exact graph_capacity_sound c successor
    (checked_admission_sound c g r successor h)

theorem checked_admission_relation
    (c : AC) (g : Graph) (r : Relation)
    (successor : Graph) (edge : Relation)
    (h : checkedAdmit c g r =
      .accepted successor)
    (hm : edge ∈ successor.edges) :
    relationValid c edge = true := by
  exact graph_relation_sound c successor
    (checked_admission_sound c g r successor h)
    edge hm

theorem refusal_publication_conservation
    (g : Graph) (a : Admission)
    (h : ∀ successor,
      a ≠ .accepted successor) :
    publish g a = g := by
  cases a with
  | accepted successor =>
      exact False.elim (h successor rfl)
  | invalidCatalogue => rfl
  | invalidPredecessor => rfl
  | capacityExhausted => rfl
  | invalidRelation => rfl
  | duplicateRelation => rfl
  | duplicateEvidence => rfl

end Elpis.Toolbox.Relational.Invariants
