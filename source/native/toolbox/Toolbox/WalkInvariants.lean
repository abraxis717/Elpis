import Toolbox.TraversalMembership

namespace Elpis.Toolbox.Traversal.WalkInvariants

open Elpis.Toolbox.Relational
open Elpis.Toolbox.Traversal
open Elpis.Toolbox.Traversal.Equality
open Elpis.Toolbox.Traversal.Membership

-- Removing a suffix cannot introduce duplicates.

theorem nodup_prefix
    (xs ys : List IID)
    (h : (xs ++ ys).Nodup) :
    xs.Nodup := by
  induction xs with
  | nil =>
      simp
  | cons x rest ih =>
      change (x :: (rest ++ ys)).Nodup at h
      have hh := List.nodup_cons.mp h
      apply List.nodup_cons.mpr
      constructor
      · intro hm
        exact hh.1
          (List.mem_append.mpr (Or.inl hm))
      · exact ih hh.2

-- Moving the first pending instance to the
-- visited list preserves combined uniqueness.

theorem move_frontier_nodup
    (visited pending : List IID)
    (id : IID)
    (h : (visited ++ id :: pending).Nodup) :
    ((id :: visited) ++ pending).Nodup := by
  induction visited with
  | nil =>
      exact h
  | cons x rest ih =>
      change (x :: (rest ++ id :: pending)).Nodup at h
      have hh := List.nodup_cons.mp h
      have ht := ih hh.2
      change (id :: x :: (rest ++ pending)).Nodup
      change (id :: (rest ++ pending)).Nodup at ht
      have hi := List.nodup_cons.mp ht
      apply List.nodup_cons.mpr
      constructor
      · intro hm
        rcases List.mem_cons.mp hm with he | hm
        · exact hh.1
            (List.mem_append.mpr
              (Or.inr
                (List.mem_cons.mpr
                  (Or.inl he.symm))))
        · exact hi.1 hm
      · apply List.nodup_cons.mpr
        constructor
        · intro hm
          apply hh.1
          rcases List.mem_append.mp hm with hr | hp
          · exact List.mem_append.mpr (Or.inl hr)
          · exact List.mem_append.mpr
              (Or.inr (List.mem_cons.mpr (Or.inr hp)))
        · exact hi.2

-- All returned visited sequences are unique
-- when the initial discovered state is unique.

theorem walk_nodup
    (g : Graph)
    (d : Direction)
    (capacity fuel : Nat)
    (pending visited : List IID)
    (hn : (visited ++ pending).Nodup) :
    (walk g d capacity fuel pending visited).visited.Nodup := by
  induction fuel generalizing pending visited with
  | zero =>
      cases pending with
      | nil =>
          simp only [walk]
          exact iid_nodup_reverse visited
            (nodup_prefix visited [] hn)
      | cons id rest =>
          simp only [walk]
          exact iid_nodup_reverse visited
            (nodup_prefix visited (id :: rest) hn)
  | succ fuel ih =>
      cases pending with
      | nil =>
          simp only [walk]
          exact iid_nodup_reverse visited
            (nodup_prefix visited [] hn)
      | cons id rest =>
          have hm :=
            move_frontier_nodup visited rest id hn
          rw [walk]
          cases he :
              extend (id :: visited) capacity rest
                (neighbours g d id) with
          | error status =>
              simp only [he]
              exact iid_nodup_reverse (id :: visited)
                (nodup_prefix (id :: visited) rest hm)
          | ok next =>
              simp only [he]
              exact ih next (id :: visited)
                (extend_nodup
                  (id :: visited) capacity rest
                  (neighbours g d id) next hm he)

theorem root_walk_nodup
    (g : Graph)
    (d : Direction)
    (capacity fuel : Nat)
    (root : IID) :
    (walk g d capacity fuel [root] []).visited.Nodup := by
  apply walk_nodup
  simp

end Elpis.Toolbox.Traversal.WalkInvariants

namespace Elpis.Toolbox.Traversal.WalkInvariants

open Elpis.Toolbox.Relational
open Elpis.Toolbox.Traversal
open Elpis.Toolbox.Traversal.Equality
open Elpis.Toolbox.Traversal.Membership

-- Reachability is defined directly over the
-- executable directional neighbour function.

inductive Reachable
    (g : Graph)
    (d : Direction)
    (root : IID) : IID → Prop where
  | root : Reachable g d root root
  | step {a b : IID} :
      Reachable g d root a →
      b ∈ neighbours g d a →
      Reachable g d root b

-- Every element of a combined discovered state
-- is reachable from the original root.

def AllReachable
    (g : Graph)
    (d : Direction)
    (root : IID)
    (visited pending : List IID) : Prop :=
  ∀ x, x ∈ visited ++ pending →
    Reachable g d root x

-- Moving an instance between the frontier
-- and visited list preserves set membership.

theorem move_frontier_membership
    (visited pending : List IID)
    (id x : IID) :
    x ∈ (id :: visited) ++ pending ↔
      x ∈ visited ++ id :: pending := by
  simp only [List.mem_append, List.mem_cons]
  constructor
  · intro h
    rcases h with (hi | hv) | hp
    · exact Or.inr (Or.inl hi)
    · exact Or.inl hv
    · exact Or.inr (Or.inr hp)
  · intro h
    rcases h with hv | hi | hp
    · exact Or.inl (Or.inr hv)
    · exact Or.inl (Or.inl hi)
    · exact Or.inr hp

-- Successful expansion from a reachable
-- instance introduces only reachable endpoints.

theorem extend_reachable
    (g : Graph)
    (d : Direction)
    (root id : IID)
    (visited pending successor : List IID)
    (capacity : Nat)
    (hr : Reachable g d root id)
    (ha : AllReachable g d root visited pending)
    (he : extend visited capacity pending
      (neighbours g d id) = .ok successor) :
    AllReachable g d root visited successor := by
  intro x hx
  have hm :=
    (extend_membership visited capacity pending
      (neighbours g d id) successor x he).mp hx
  rcases hm with hm | hm
  · exact ha x hm
  · exact Reachable.step hr hm

-- Reachability holds for every returned visit,
-- including fuel and capacity refusal results.

theorem walk_reachable
    (g : Graph)
    (d : Direction)
    (root : IID)
    (capacity fuel : Nat)
    (pending visited : List IID)
    (ha : AllReachable g d root visited pending) :
    ∀ x, x ∈
      (walk g d capacity fuel pending visited).visited →
      Reachable g d root x := by
  induction fuel generalizing pending visited with
  | zero =>
      cases pending with
      | nil =>
          intro x hx
          simp only [walk] at hx
          exact ha x
            (List.mem_append.mpr
              (Or.inl (List.mem_reverse.mp hx)))
      | cons id rest =>
          intro x hx
          simp only [walk] at hx
          exact ha x
            (List.mem_append.mpr
              (Or.inl (List.mem_reverse.mp hx)))
  | succ fuel ih =>
      cases pending with
      | nil =>
          intro x hx
          simp only [walk] at hx
          exact ha x
            (List.mem_append.mpr
              (Or.inl (List.mem_reverse.mp hx)))
      | cons id rest =>
          have hr : Reachable g d root id :=
            ha id
              (List.mem_append.mpr
                (Or.inr
                  (List.mem_cons.mpr (Or.inl rfl))))
          have hm :
              AllReachable g d root (id :: visited) rest := by
            intro x hx
            exact ha x
              ((move_frontier_membership
                visited rest id x).mp hx)
          rw [walk]
          cases he :
              extend (id :: visited) capacity rest
                (neighbours g d id) with
          | error status =>
              simp only [he]
              intro x hx
              exact hm x
                (List.mem_append.mpr
                  (Or.inl (List.mem_reverse.mp hx)))
          | ok next =>
              simp only [he]
              exact ih next (id :: visited)
                (extend_reachable
                  g d root id (id :: visited)
                  rest next capacity hr hm he)

theorem root_walk_reachable
    (g : Graph)
    (d : Direction)
    (capacity fuel : Nat)
    (root : IID) :
    ∀ x, x ∈
      (walk g d capacity fuel [root] []).visited →
      Reachable g d root x := by
  apply walk_reachable
  intro x hx
  have he : x = root := by
    simpa using hx
  subst x
  exact Reachable.root

end Elpis.Toolbox.Traversal.WalkInvariants

namespace Elpis.Toolbox.Traversal.WalkInvariants

open Elpis.Toolbox.Relational
open Elpis.Toolbox.Traversal
open Elpis.Toolbox.Traversal.Membership

-- An extension failure cannot masquerade
-- as a successful traversal completion.

theorem extend_error_capacity
    (visited : List IID)
    (capacity : Nat)
    (pending endpoints : List IID)
    (status : Status)
    (h : extend visited capacity pending endpoints =
      .error status) :
    status = .capacityExhausted := by
  induction endpoints generalizing pending with
  | nil =>
      change Except.ok pending =
        Except.error status at h
      contradiction
  | cons id rest ih =>
      rw [extend] at h
      cases he : enqueue visited capacity pending id with
      | error failure =>
          simp only [he] at h
          cases h
          unfold enqueue at he
          split at he
          next hd =>
            contradiction
          next hd =>
            split at he
            next hc =>
              cases he
              rfl
            next hc =>
              contradiction
      | ok next =>
          simp only [he] at h
          exact ih next h

-- Completed traversal conserves every
-- initially discovered instance.

theorem complete_discovered
    (g : Graph)
    (d : Direction)
    (capacity fuel : Nat)
    (pending visited : List IID)
    (hc : (walk g d capacity fuel pending visited).status =
      .complete) :
    ∀ x, x ∈ visited ++ pending →
      x ∈ (walk g d capacity fuel pending visited).visited := by
  induction fuel generalizing pending visited with
  | zero =>
      cases pending with
      | nil =>
          intro x hx
          simp only [walk]
          apply List.mem_reverse.mpr
          simpa using hx
      | cons id rest =>
          simp only [walk] at hc
          contradiction
  | succ fuel ih =>
      cases pending with
      | nil =>
          intro x hx
          simp only [walk]
          apply List.mem_reverse.mpr
          simpa using hx
      | cons id rest =>
          rw [walk] at hc ⊢
          cases he :
              extend (id :: visited) capacity rest
                (neighbours g d id) with
          | error status =>
              simp only [he] at hc
              have hs :=
                extend_error_capacity
                  (id :: visited) capacity rest
                  (neighbours g d id) status he
              rw [hs] at hc
              contradiction
          | ok next =>
              simp only [he] at hc ⊢
              intro x hx
              apply ih next (id :: visited) hc x
              apply (extend_membership
                (id :: visited) capacity rest
                (neighbours g d id) next x he).mpr
              exact Or.inl
                ((move_frontier_membership
                  visited rest id x).mpr hx)

-- Every previously visited instance has all
-- of its neighbours in the discovered set.

def Expanded
    (g : Graph)
    (d : Direction)
    (visited pending : List IID) : Prop :=
  ∀ a, a ∈ visited →
    ∀ b, b ∈ neighbours g d a →
      b ∈ visited ++ pending

-- Successful processing preserves expansion
-- closure for both old and newly visited nodes.

theorem expanded_step
    (g : Graph)
    (d : Direction)
    (capacity : Nat)
    (id : IID)
    (visited pending successor : List IID)
    (hx : Expanded g d visited (id :: pending))
    (he : extend (id :: visited) capacity pending
      (neighbours g d id) = .ok successor) :
    Expanded g d (id :: visited) successor := by
  intro a ha b hb
  apply (extend_membership
    (id :: visited) capacity pending
    (neighbours g d id) successor b he).mpr
  rcases List.mem_cons.mp ha with ha | ha
  · subst a
    exact Or.inr hb
  · exact Or.inl
      ((move_frontier_membership
        visited pending id b).mpr
          (hx a ha b hb))

-- Completion with an expanded initial state
-- produces a neighbour-closed visited set.

theorem complete_neighbour_closed
    (g : Graph)
    (d : Direction)
    (capacity fuel : Nat)
    (pending visited : List IID)
    (hx : Expanded g d visited pending)
    (hc : (walk g d capacity fuel pending visited).status =
      .complete) :
    ∀ a, a ∈
      (walk g d capacity fuel pending visited).visited →
      ∀ b, b ∈ neighbours g d a →
        b ∈
          (walk g d capacity fuel pending visited).visited := by
  induction fuel generalizing pending visited with
  | zero =>
      cases pending with
      | nil =>
          intro a ha b hb
          simp only [walk] at ha ⊢
          apply List.mem_reverse.mpr
          have hm :=
            hx a (List.mem_reverse.mp ha) b hb
          simpa using hm
      | cons id rest =>
          simp only [walk] at hc
          contradiction
  | succ fuel ih =>
      cases pending with
      | nil =>
          intro a ha b hb
          simp only [walk] at ha ⊢
          apply List.mem_reverse.mpr
          have hm :=
            hx a (List.mem_reverse.mp ha) b hb
          simpa using hm
      | cons id rest =>
          rw [walk] at hc ⊢
          cases he :
              extend (id :: visited) capacity rest
                (neighbours g d id) with
          | error status =>
              simp only [he] at hc
              have hs :=
                extend_error_capacity
                  (id :: visited) capacity rest
                  (neighbours g d id) status he
              rw [hs] at hc
              contradiction
          | ok next =>
              simp only [he] at hc ⊢
              exact ih next (id :: visited)
                (expanded_step
                  g d capacity id visited rest next hx he)
                hc

-- A completed root walk contains every
-- instance reachable in its chosen direction.

theorem root_walk_complete
    (g : Graph)
    (d : Direction)
    (capacity fuel : Nat)
    (root : IID)
    (hc : (walk g d capacity fuel [root] []).status =
      .complete) :
    ∀ x, Reachable g d root x →
      x ∈ (walk g d capacity fuel [root] []).visited := by
  have hx : Expanded g d [] [root] := by
    intro a ha
    simp at ha
  have hclosed :=
    complete_neighbour_closed
      g d capacity fuel [root] [] hx hc
  have hr :=
    complete_discovered
      g d capacity fuel [root] [] hc root (by simp)
  intro x h
  induction h with
  | root =>
      exact hr
  | step ha hb ih =>
      exact hclosed _ ih _ hb

-- Successful root traversal is exact:
-- neither unreachable nor omitted reachable nodes.

theorem root_walk_exact
    (g : Graph)
    (d : Direction)
    (capacity fuel : Nat)
    (root : IID)
    (hc : (walk g d capacity fuel [root] []).status =
      .complete)
    (x : IID) :
    x ∈ (walk g d capacity fuel [root] []).visited ↔
      Reachable g d root x := by
  constructor
  · exact root_walk_reachable g d capacity fuel root x
  · exact root_walk_complete g d capacity fuel root hc x

end Elpis.Toolbox.Traversal.WalkInvariants
