import Toolbox.RelationalInvariants

namespace Elpis.Toolbox.Traversal

open Elpis.Toolbox.Relational

abbrev AC := _root_.Elpis.Toolbox.Aggregate.Catalogue
abbrev IID := _root_.Elpis.Toolbox.Aggregate.InstanceId

inductive Direction where
  | forward
  | reverse
  deriving DecidableEq, BEq, Repr

inductive Status where
  | complete
  | fuelExhausted
  | capacityExhausted
  | invalidGraph
  | invalidRoot
  | invalidLimits
  deriving DecidableEq, BEq, Repr

structure Limits where
  fuel : Nat
  capacity : Nat
  deriving DecidableEq, BEq, Repr

structure Result where
  status : Status
  visited : List IID
  deriving DecidableEq, BEq, Repr

def limitsValid (limits : Limits) : Bool :=
  limits.fuel <= 2048 &&
  limits.capacity > 0 &&
  limits.capacity <= 2048

def neighbours
    (g : Graph) (direction : Direction)
    (id : IID) : List IID :=
  match direction with
  | .forward =>
      (outgoing g id).map (fun r => r.target)
  | .reverse =>
      (incoming g id).map (fun r => r.source)

-- Pending and visited together constitute the
-- discovered set. Each new endpoint is enqueued once.

def enqueue
    (visited : List IID)
    (capacity : Nat)
    (pending : List IID)
    (id : IID) :
    Except Status (List IID) :=
  if visited.contains id || pending.contains id then
    .ok pending
  else if visited.length + pending.length >= capacity then
    .error .capacityExhausted
  else
    .ok (pending ++ [id])

def extend
    (visited : List IID)
    (capacity : Nat) :
    List IID → List IID → Except Status (List IID)
  | pending, [] => .ok pending
  | pending, id :: rest =>
      match enqueue visited capacity pending id with
      | .error status => .error status
      | .ok successor =>
          extend visited capacity successor rest

-- Recursion is structurally decreasing in fuel.
-- One unit of fuel processes one discovered instance.
-- The frontier never expands beyond admitted capacity.

def walk
    (g : Graph)
    (direction : Direction)
    (capacity : Nat) :
    Nat → List IID → List IID → Result
  | _, [], visited =>
      ⟨.complete, visited.reverse⟩
  | 0, _ :: _, visited =>
      ⟨.fuelExhausted, visited.reverse⟩
  | fuel + 1, id :: pending, visited =>
      let nextVisited := id :: visited
      match extend nextVisited capacity pending
          (neighbours g direction id) with
      | .error status =>
          ⟨status, nextVisited.reverse⟩
      | .ok successor =>
          walk g direction capacity fuel
            successor nextVisited

-- Raw walk is a reference implementation.
-- Only this checked boundary is intended for
-- authenticated diagnostic queries.

def query
    (c : AC) (g : Graph)
    (direction : Direction)
    (root : IID) (limits : Limits) :
    Result :=
  if !limitsValid limits then
    ⟨.invalidLimits, []⟩
  else if !graphValid c g then
    ⟨.invalidGraph, []⟩
  else
    match resolveInstance c root with
    | .unique _ =>
        walk g direction limits.capacity
          limits.fuel [root] []
    | _ => ⟨.invalidRoot, []⟩

theorem empty_frontier_complete
    (g : Graph) (d : Direction)
    (capacity fuel : Nat)
    (visited : List IID) :
    walk g d capacity fuel [] visited =
      ⟨.complete, visited.reverse⟩ := by
  cases fuel <;> rfl

theorem zero_fuel_refusal
    (g : Graph) (d : Direction)
    (capacity : Nat)
    (id : IID)
    (pending visited : List IID) :
    walk g d capacity 0
      (id :: pending) visited =
      ⟨.fuelExhausted, visited.reverse⟩ := rfl

theorem invalid_limits_refusal
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits)
    (h : limitsValid limits = false) :
    query c g d root limits =
      ⟨.invalidLimits, []⟩ := by
  simp [query, h]

theorem visited_endpoint_not_enqueued
    (visited pending : List IID)
    (capacity : Nat) (id : IID)
    (h : visited.contains id = true) :
    enqueue visited capacity pending id =
      .ok pending := by
  simp [enqueue, h]

theorem pending_endpoint_not_enqueued
    (visited pending : List IID)
    (capacity : Nat) (id : IID)
    (h : pending.contains id = true) :
    enqueue visited capacity pending id =
      .ok pending := by
  simp [enqueue, h]

theorem new_endpoint_capacity_refusal
    (visited pending : List IID)
    (capacity : Nat) (id : IID)
    (hv : visited.contains id = false)
    (hp : pending.contains id = false)
    (hc : capacity ≤
      visited.length + pending.length) :
    enqueue visited capacity pending id =
      .error .capacityExhausted := by
  simp [enqueue, hv, hp, hc]

theorem enqueue_capacity_sound
    (visited pending successor : List IID)
    (capacity : Nat) (id : IID)
    (hb : visited.length + pending.length ≤ capacity)
    (h : enqueue visited capacity pending id =
      .ok successor) :
    visited.length + successor.length ≤ capacity := by
  unfold enqueue at h
  split at h
  next hd =>
    cases h
    exact hb
  next hd =>
    split at h
    next hc =>
      contradiction
    next hc =>
      cases h
      simp only [List.length_append, List.length_cons,
        List.length_nil]
      omega

end Elpis.Toolbox.Traversal
