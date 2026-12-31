import Toolbox.TraversalCapacity

namespace Elpis.Toolbox.Traversal.Equality

open Elpis.Toolbox.Traversal


local instance iidLawful : LawfulBEq IID where
  eq_of_beq := by
    intro a b h
    cases a with
    | mk av =>
      cases b with
      | mk bv =>
        change (av == bv) = true at h
        have hv : av = bv := eq_of_beq h
        cases hv
        rfl
  rfl := by
    intro a
    cases a with
    | mk av =>
      change (av == av) = true
      simp

theorem iid_contains_true
    (xs : List IID) (a : IID) :
    xs.contains a = true ↔ a ∈ xs := by
  exact List.contains_iff_mem

theorem iid_contains_false
    (xs : List IID) (a : IID) :
    xs.contains a = false ↔ a ∉ xs := by
  constructor
  · intro h hm
    have ht := (iid_contains_true xs a).mpr hm
    rw [h] at ht
    contradiction
  · intro h
    cases he : xs.contains a with
    | false => rfl
    | true =>
        exact False.elim
          (h ((iid_contains_true xs a).mp he))

theorem iid_nodup_snoc
    (xs : List IID) (id : IID)
    (hn : xs.Nodup) (ha : id ∉ xs) :
    (xs ++ [id]).Nodup := by
  induction xs with
  | nil =>
      simp
  | cons x rest ih =>
      have hn' := List.nodup_cons.mp hn
      have ha' : id ∉ rest := by
        intro hm
        exact ha (List.mem_cons.mpr (Or.inr hm))
      have hne : x ≠ id := by
        intro he
        subst id
        exact ha (List.mem_cons.mpr (Or.inl rfl))
      apply List.nodup_cons.mpr
      constructor
      · intro hm
        rcases List.mem_append.mp hm with hm | hm
        · exact hn'.1 hm
        · have he : x = id := by
            simpa using hm
          exact hne he
      · exact ih hn'.2 ha'

theorem iid_nodup_reverse
    (xs : List IID) (hn : xs.Nodup) :
    xs.reverse.Nodup := by
  induction xs with
  | nil =>
      simp
  | cons x rest ih =>
      have hn' := List.nodup_cons.mp hn
      rw [List.reverse_cons]
      apply iid_nodup_snoc
      · exact ih hn'.2
      · intro hm
        exact hn'.1 (List.mem_reverse.mp hm)

theorem iid_nodup_reverse_iff
    (xs : List IID) :
    xs.reverse.Nodup ↔ xs.Nodup := by
  constructor
  · intro h
    have hr := iid_nodup_reverse xs.reverse h
    simpa only [List.reverse_reverse] using hr
  · exact iid_nodup_reverse xs


end Elpis.Toolbox.Traversal.Equality
