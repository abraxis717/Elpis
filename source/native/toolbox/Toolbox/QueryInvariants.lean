import Toolbox.WalkInvariants

namespace Elpis.Toolbox.Traversal.QueryInvariants

open Elpis.Toolbox.Relational
open Elpis.Toolbox.Traversal
open Elpis.Toolbox.Traversal.Capacity
open Elpis.Toolbox.Traversal.WalkInvariants

-- Invalid limits take precedence over graph
-- and root validation.

theorem query_invalid_limits
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits)
    (h : limitsValid limits = false) :
    query c g d root limits =
      ⟨.invalidLimits, []⟩ := by
  simp [query, h]

-- Graph refusal occurs before root resolution.

theorem query_invalid_graph
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits)
    (hl : limitsValid limits = true)
    (hg : graphValid c g = false) :
    query c g d root limits =
      ⟨.invalidGraph, []⟩ := by
  simp [query, hl, hg]

-- Absent roots cannot initiate traversal.

theorem query_absent_root
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits)
    (hl : limitsValid limits = true)
    (hg : graphValid c g = true)
    (hr : resolveInstance c root = .absent) :
    query c g d root limits =
      ⟨.invalidRoot, []⟩ := by
  simp [query, hl, hg, hr]

-- Ambiguous roots cannot initiate traversal.

theorem query_ambiguous_root
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits)
    (hl : limitsValid limits = true)
    (hg : graphValid c g = true)
    (hr : resolveInstance c root = .ambiguous) :
    query c g d root limits =
      ⟨.invalidRoot, []⟩ := by
  simp [query, hl, hg, hr]

-- A uniquely resolved root under valid limits
-- and a valid graph invokes the exact walk.

theorem query_valid_root
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits)
    (i : _root_.Elpis.Toolbox.Aggregate.Instance)
    (hl : limitsValid limits = true)
    (hg : graphValid c g = true)
    (hr : resolveInstance c root = .unique i) :
    query c g d root limits =
      walk g d limits.capacity limits.fuel [root] [] := by
  simp [query, hl, hg, hr]

-- Every query either returns a typed refusal
-- with no visits, or invokes the qualified walk
-- under all three admission conditions.

theorem query_boundary
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits) :
    query c g d root limits = ⟨.invalidLimits, []⟩ ∨
    query c g d root limits = ⟨.invalidGraph, []⟩ ∨
    query c g d root limits = ⟨.invalidRoot, []⟩ ∨
    (limitsValid limits = true ∧
     graphValid c g = true ∧
     (∃ i, resolveInstance c root = .unique i) ∧
     query c g d root limits =
       walk g d limits.capacity limits.fuel [root] []) := by
  cases hl : limitsValid limits with
  | false =>
      exact Or.inl
        (query_invalid_limits c g d root limits hl)
  | true =>
      cases hg : graphValid c g with
      | false =>
          exact Or.inr (Or.inl
            (query_invalid_graph c g d root limits hl hg))
      | true =>
          cases hr : resolveInstance c root with
          | absent =>
              exact Or.inr (Or.inr (Or.inl
                (query_absent_root c g d root limits hl hg hr)))
          | ambiguous =>
              exact Or.inr (Or.inr (Or.inl
                (query_ambiguous_root c g d root limits hl hg hr)))
          | unique i =>
              exact Or.inr (Or.inr (Or.inr
                ⟨rfl, rfl, ⟨i, rfl⟩,
                  query_valid_root c g d root limits i hl hg hr⟩))

end Elpis.Toolbox.Traversal.QueryInvariants

namespace Elpis.Toolbox.Traversal.QueryInvariants

open Elpis.Toolbox.Relational
open Elpis.Toolbox.Traversal
open Elpis.Toolbox.Traversal.Capacity
open Elpis.Toolbox.Traversal.WalkInvariants

theorem query_nodup
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits) :
    (query c g d root limits).visited.Nodup := by
  rcases query_boundary c g d root limits with
    h | h | h | h
  · rw [h]
    simp
  · rw [h]
    simp
  · rw [h]
    simp
  · rw [h.2.2.2]
    exact root_walk_nodup
      g d limits.capacity limits.fuel root

theorem query_reachable
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits) :
    ∀ x, x ∈ (query c g d root limits).visited →
      Reachable g d root x := by
  rcases query_boundary c g d root limits with
    h | h | h | h
  · rw [h]
    intro x hx
    simp at hx
  · rw [h]
    intro x hx
    simp at hx
  · rw [h]
    intro x hx
    simp at hx
  · rw [h.2.2.2]
    exact root_walk_reachable
      g d limits.capacity limits.fuel root

theorem query_complete_authority
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits)
    (hc : (query c g d root limits).status =
      .complete) :
    limitsValid limits = true ∧
    graphValid c g = true ∧
    (∃ i, resolveInstance c root = .unique i) ∧
    query c g d root limits =
      walk g d limits.capacity limits.fuel [root] [] := by
  rcases query_boundary c g d root limits with
    h | h | h | h
  · rw [h] at hc
    contradiction
  · rw [h] at hc
    contradiction
  · rw [h] at hc
    contradiction
  · exact h

theorem query_complete_exact
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits)
    (hc : (query c g d root limits).status =
      .complete)
    (x : IID) :
    x ∈ (query c g d root limits).visited ↔
      Reachable g d root x := by
  have ha :=
    query_complete_authority c g d root limits hc
  rw [ha.2.2.2] at hc ⊢
  exact root_walk_exact
    g d limits.capacity limits.fuel root hc x

theorem valid_limits_positive
    (limits : Limits)
    (h : limitsValid limits = true) :
    0 < limits.capacity := by
  unfold limitsValid at h
  simp at h
  omega

theorem query_capacity
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits) :
    (query c g d root limits).visited.length ≤
      limits.capacity := by
  rcases query_boundary c g d root limits with
    h | h | h | h
  · rw [h]
    simp
  · rw [h]
    simp
  · rw [h]
    simp
  · rw [h.2.2.2]
    exact root_walk_capacity
      g d limits.capacity limits.fuel root
      (valid_limits_positive limits h.1)

theorem query_fuel
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits) :
    (query c g d root limits).visited.length ≤
      limits.fuel := by
  rcases query_boundary c g d root limits with
    h | h | h | h
  · rw [h]
    simp
  · rw [h]
    simp
  · rw [h]
    simp
  · rw [h.2.2.2]
    exact root_walk_fuel
      g d limits.capacity limits.fuel root

end Elpis.Toolbox.Traversal.QueryInvariants
