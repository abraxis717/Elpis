import Toolbox.QueryInvariants

namespace Elpis.Toolbox.Traversal.EndpointClosure

open Elpis.Toolbox.Relational
open Elpis.Toolbox.Traversal
open Elpis.Toolbox.Traversal.WalkInvariants
open Elpis.Toolbox.Traversal.QueryInvariants

-- A valid relation must possess uniquely
-- resolved source and target instances.

theorem endpoint_resolution
    (c : AC) (r : Relation)
    (h : endpointValid c r = true) :
    (∃ s, resolveInstance c r.source = .unique s) ∧
    (∃ t, resolveInstance c r.target = .unique t) := by
  unfold endpointValid at h
  cases hs : resolveInstance c r.source with
  | absent =>
      simp only [hs] at h
      contradiction
  | ambiguous =>
      simp only [hs] at h
      contradiction
  | unique s =>
      cases ht : resolveInstance c r.target with
      | absent =>
          simp only [hs, ht] at h
          contradiction
      | ambiguous =>
          simp only [hs, ht] at h
          contradiction
      | unique t =>
          exact ⟨⟨s, rfl⟩, ⟨t, rfl⟩⟩

-- Every admitted graph edge inherits the
-- endpoint resolution guarantee.

theorem graph_edge_resolution
    (c : AC) (g : Graph) (r : Relation)
    (hg : graphValid c g = true)
    (hm : r ∈ g.edges) :
    (∃ s, resolveInstance c r.source = .unique s) ∧
    (∃ t, resolveInstance c r.target = .unique t) := by
  have hr := graph_relation_sound c g hg r hm
  have he : endpointValid c r = true := by
    unfold relationValid at hr
    simp at hr
    exact hr.1
  exact endpoint_resolution c r he

end Elpis.Toolbox.Traversal.EndpointClosure

namespace Elpis.Toolbox.Traversal.EndpointClosure

open Elpis.Toolbox.Relational
open Elpis.Toolbox.Traversal
open Elpis.Toolbox.Traversal.WalkInvariants
open Elpis.Toolbox.Traversal.QueryInvariants

-- Both executable directional neighbour
-- functions return catalogue-resolved IDs.

theorem neighbour_resolution
    (c : AC) (g : Graph)
    (d : Direction) (a b : IID)
    (hg : graphValid c g = true)
    (hm : b ∈ neighbours g d a) :
    ∃ i, resolveInstance c b = .unique i := by
  cases d with
  | forward =>
      change b ∈
        (outgoing g a).map (fun r => r.target) at hm
      obtain ⟨r, hr, he⟩ := List.mem_map.mp hm
      unfold outgoing at hr
      have hedge := (List.mem_filter.mp hr).1
      have ht :=
        (graph_edge_resolution c g r hg hedge).2
      rw [← he]
      exact ht
  | reverse =>
      change b ∈
        (incoming g a).map (fun r => r.source) at hm
      obtain ⟨r, hr, he⟩ := List.mem_map.mp hm
      unfold incoming at hr
      have hedge := (List.mem_filter.mp hr).1
      have hs :=
        (graph_edge_resolution c g r hg hedge).1
      rw [← he]
      exact hs

-- Inductive reachability remains inside the
-- uniquely resolved implementation catalogue.

theorem reachable_resolution
    (c : AC) (g : Graph)
    (d : Direction) (root x : IID)
    (hg : graphValid c g = true)
    (hr : ∃ i, resolveInstance c root = .unique i)
    (hx : Reachable g d root x) :
    ∃ i, resolveInstance c x = .unique i := by
  induction hx with
  | root =>
      exact hr
  | step ha hb ih =>
      exact neighbour_resolution c g d _ _ hg hb

end Elpis.Toolbox.Traversal.EndpointClosure

namespace Elpis.Toolbox.Traversal.EndpointClosure

open Elpis.Toolbox.Relational
open Elpis.Toolbox.Traversal
open Elpis.Toolbox.Traversal.WalkInvariants
open Elpis.Toolbox.Traversal.QueryInvariants

-- Every returned public query instance
-- resolves uniquely in the supplied catalogue.
-- Refused queries have no returned instances.

theorem query_endpoint_resolution
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits) (x : IID)
    (hx : x ∈ (query c g d root limits).visited) :
    ∃ i, resolveInstance c x = .unique i := by
  rcases query_boundary c g d root limits with
    h | h | h | h
  · rw [h] at hx
    simp at hx
  · rw [h] at hx
    simp at hx
  · rw [h] at hx
    simp at hx
  · exact reachable_resolution
      c g d root x h.2.1 h.2.2.1
      (query_reachable c g d root limits x hx)

-- Successful completion enumerates exactly
-- the reachable set, with unique catalogue
-- resolution for every member.

theorem query_complete_resolved_exact
    (c : AC) (g : Graph)
    (d : Direction) (root : IID)
    (limits : Limits) (x : IID)
    (hc : (query c g d root limits).status =
      .complete) :
    x ∈ (query c g d root limits).visited ↔
      (Reachable g d root x ∧
        ∃ i, resolveInstance c x = .unique i) := by
  constructor
  · intro hx
    exact ⟨
      query_reachable c g d root limits x hx,
      query_endpoint_resolution c g d root limits x hx
    ⟩
  · intro hx
    exact (query_complete_exact
      c g d root limits hc x).mpr hx.1

end Elpis.Toolbox.Traversal.EndpointClosure
