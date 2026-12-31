import Toolbox.TraversalEquality

namespace Elpis.Toolbox.Traversal.Membership

open Elpis.Toolbox.Relational
open Elpis.Toolbox.Traversal
open Elpis.Toolbox.Traversal.Equality

-- Explicit bridge for the actual executable
-- combined membership condition.

private theorem discovered_true
    (visited pending : List IID) (id : IID)
    (h : (visited.contains id ||
      pending.contains id) = true) :
    id ∈ visited ++ pending := by
  apply List.mem_append.mpr
  cases hv : visited.contains id with
  | false =>
      right
      have hp : pending.contains id = true := by
        simpa [hv] using h
      exact (iid_contains_true pending id).mp hp
  | true =>
      left
      exact (iid_contains_true visited id).mp hv

private theorem discovered_false
    (visited pending : List IID) (id : IID)
    (h : ¬ (visited.contains id ||
      pending.contains id) = true) :
    id ∉ visited ++ pending := by
  intro hm
  apply h
  rcases List.mem_append.mp hm with hv | hp
  · have ht := (iid_contains_true visited id).mpr hv
    simp [ht]
  · have ht := (iid_contains_true pending id).mpr hp
    simp [ht]

-- Successful enqueue either conserves the
-- frontier or appends exactly one instance.

theorem enqueue_shape
    (visited pending successor : List IID)
    (capacity : Nat) (id : IID)
    (h : enqueue visited capacity pending id =
      .ok successor) :
    successor = pending ∨
      successor = pending ++ [id] := by
  unfold enqueue at h
  split at h
  next hd =>
    cases h
    exact Or.inl rfl
  next hd =>
    split at h
    next hc =>
      contradiction
    next hc =>
      cases h
      exact Or.inr rfl

-- Membership is preserved and expanded by
-- the examined endpoint on successful enqueue.

theorem enqueue_membership
    (visited pending successor : List IID)
    (capacity : Nat) (id x : IID)
    (h : enqueue visited capacity pending id =
      .ok successor) :
    x ∈ visited ++ successor ↔
      x ∈ visited ++ pending ∨ x = id := by
  unfold enqueue at h
  split at h
  next hd =>
    cases h
    have hm := discovered_true visited pending id hd
    constructor
    · intro hx
      exact Or.inl hx
    · intro hx
      rcases hx with hx | hx
      · exact hx
      · subst x
        exact hm
  next hd =>
    split at h
    next hc =>
      contradiction
    next hc =>
      cases h
      rw [← List.append_assoc]
      rw [List.mem_append]
      have hs : x ∈ [id] ↔ x = id := by
        simp
      rw [hs]

-- Successful extension accounts for every
-- endpoint, regardless of repeated endpoints.

theorem extend_membership
    (visited : List IID)
    (capacity : Nat)
    (pending endpoints successor : List IID)
    (x : IID)
    (h : extend visited capacity pending endpoints =
      .ok successor) :
    x ∈ visited ++ successor ↔
      x ∈ visited ++ pending ∨ x ∈ endpoints := by
  induction endpoints generalizing pending successor with
  | nil =>
      change Except.ok pending =
        Except.ok successor at h
      cases h
      simp
  | cons id rest ih =>
      rw [extend] at h
      cases he : enqueue visited capacity pending id with
      | error status =>
          simp only [he] at h
          contradiction
      | ok next =>
          simp only [he] at h
          rw [ih next successor h]
          rw [enqueue_membership
            visited pending next capacity id x he]
          rw [List.mem_cons]
          exact or_assoc

-- Combined visited/pending uniqueness
-- survives successful enqueue.

theorem enqueue_nodup
    (visited pending successor : List IID)
    (capacity : Nat) (id : IID)
    (hn : (visited ++ pending).Nodup)
    (h : enqueue visited capacity pending id =
      .ok successor) :
    (visited ++ successor).Nodup := by
  unfold enqueue at h
  split at h
  next hd =>
    cases h
    exact hn
  next hd =>
    split at h
    next hc =>
      contradiction
    next hc =>
      cases h
      have ha := discovered_false visited pending id hd
      rw [← List.append_assoc]
      exact iid_nodup_snoc
        (visited ++ pending) id hn ha

-- Recursive frontier expansion preserves
-- the combined uniqueness invariant.

theorem extend_nodup
    (visited : List IID)
    (capacity : Nat)
    (pending endpoints successor : List IID)
    (hn : (visited ++ pending).Nodup)
    (h : extend visited capacity pending endpoints =
      .ok successor) :
    (visited ++ successor).Nodup := by
  induction endpoints generalizing pending successor with
  | nil =>
      change Except.ok pending =
        Except.ok successor at h
      cases h
      exact hn
  | cons id rest ih =>
      rw [extend] at h
      cases he : enqueue visited capacity pending id with
      | error status =>
          simp only [he] at h
          contradiction
      | ok next =>
          simp only [he] at h
          exact ih next successor
            (enqueue_nodup
              visited pending next capacity id hn he)
            h

end Elpis.Toolbox.Traversal.Membership
