import Toolbox.Traversal

namespace Elpis.Toolbox.Traversal.Capacity

open Elpis.Toolbox.Relational
open Elpis.Toolbox.Traversal

-- Successful expansion of the frontier preserves
-- the combined visited/pending capacity.

theorem extend_capacity_sound
    (visited : List IID)
    (capacity : Nat)
    (pending endpoints successor : List IID)
    (hb : visited.length + pending.length ≤ capacity)
    (h : extend visited capacity pending endpoints =
      .ok successor) :
    visited.length + successor.length ≤ capacity := by
  induction endpoints generalizing pending successor with
  | nil =>
      change Except.ok pending = Except.ok successor at h
      cases h
      exact hb
  | cons id rest ih =>
      rw [extend] at h
      cases he : enqueue visited capacity pending id with
      | error status =>
          simp only [he] at h
          contradiction
      | ok next =>
          simp only [he] at h
          exact ih next successor
            (enqueue_capacity_sound
              visited pending next capacity id hb he)
            h

-- A walk beginning with an admitted combined state
-- cannot return a visited sequence above capacity.
-- This includes both successful and incomplete results.

theorem walk_capacity_sound
    (g : Graph)
    (d : Direction)
    (capacity fuel : Nat)
    (pending visited : List IID)
    (hb : visited.length + pending.length ≤ capacity) :
    (walk g d capacity fuel pending visited).visited.length
      ≤ capacity := by
  induction fuel generalizing pending visited with
  | zero =>
      cases pending with
      | nil =>
          simp [walk]
          omega
      | cons id rest =>
          simp [walk]
          omega
  | succ fuel ih =>
      cases pending with
      | nil =>
          simp [walk]
          omega
      | cons id rest =>
          have hm :
              (id :: visited).length + rest.length
                ≤ capacity := by
            simp only [List.length_cons] at hb ⊢
            omega
          rw [walk]
          cases he :
              extend (id :: visited) capacity rest
                (neighbours g d id) with
          | error status =>
              simp only [he, List.length_reverse,
                List.length_cons]
              simp only [List.length_cons] at hm
              omega
          | ok next =>
              simp only [he]
              exact ih next (id :: visited)
                (extend_capacity_sound
                  (id :: visited) capacity rest
                  (neighbours g d id) next hm he)

-- Each recursive step can add at most one visited
-- instance. Fuel exhaustion cannot create extra visits.

theorem walk_fuel_sound
    (g : Graph)
    (d : Direction)
    (capacity fuel : Nat)
    (pending visited : List IID) :
    (walk g d capacity fuel pending visited).visited.length
      ≤ visited.length + fuel := by
  induction fuel generalizing pending visited with
  | zero =>
      cases pending <;> simp [walk]
  | succ fuel ih =>
      cases pending with
      | nil =>
          simp [walk]
      | cons id rest =>
          rw [walk]
          cases he :
              extend (id :: visited) capacity rest
                (neighbours g d id) with
          | error status =>
              simp only [he, List.length_reverse,
                List.length_cons]
              omega
          | ok next =>
              simp only [he]
              have hs := ih next (id :: visited)
              simp only [List.length_cons] at hs
              omega

-- Root-initialized traversal inherits the capacity
-- guarantee from its singleton initial frontier.

theorem root_walk_capacity
    (g : Graph)
    (d : Direction)
    (capacity fuel : Nat)
    (root : IID)
    (hc : 0 < capacity) :
    (walk g d capacity fuel [root] []).visited.length
      ≤ capacity := by
  apply walk_capacity_sound
  simp
  omega

-- Root-initialized traversal returns at most fuel visits.

theorem root_walk_fuel
    (g : Graph)
    (d : Direction)
    (capacity fuel : Nat)
    (root : IID) :
    (walk g d capacity fuel [root] []).visited.length
      ≤ fuel := by
  have h :=
    walk_fuel_sound g d capacity fuel [root] []
  simpa using h

end Elpis.Toolbox.Traversal.Capacity
