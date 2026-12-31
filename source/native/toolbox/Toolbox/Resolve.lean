import Toolbox.Diagnostic

namespace Elpis.Toolbox

def resolve
    (target : LogicalAddress) : List Entity → Option Entity
  | [] => none
  | head :: tail =>
      if head.address = target then
        some head
      else
        resolve target tail

theorem resolve_sound
    (target : LogicalAddress)
    (entries : List Entity)
    (entity : Entity)
    (h : resolve target entries = some entity) :
    entity.address = target := by
  induction entries with
  | nil =>
      simp [resolve] at h
  | cons head tail ih =>
      by_cases heq : head.address = target
      · simp [resolve, heq] at h
        subst entity
        exact heq
      · simp [resolve, heq] at h
        exact ih h

theorem resolve_membership
    (target : LogicalAddress)
    (entries : List Entity)
    (entity : Entity)
    (h : resolve target entries = some entity) :
    entity ∈ entries := by
  induction entries with
  | nil =>
      simp [resolve] at h
  | cons head tail ih =>
      by_cases heq : head.address = target
      · simp [resolve, heq] at h
        subst entity
        exact List.mem_cons.mpr (Or.inl rfl)
      · simp [resolve, heq] at h
        exact List.mem_cons.mpr (Or.inr (ih h))

theorem resolve_complete
    (target : LogicalAddress)
    (entries : List Entity)
    (h : ∃ entity ∈ entries, entity.address = target) :
    ∃ entity, resolve target entries = some entity := by
  induction entries with
  | nil =>
      simp at h
  | cons head tail ih =>
      by_cases heq : head.address = target
      · exact ⟨head, by simp [resolve, heq]⟩
      · have ht : ∃ entity ∈ tail, entity.address = target := by
          obtain ⟨entity, hm, ha⟩ := h
          rcases List.mem_cons.mp hm with hs | hs
          · subst entity
            exact False.elim (heq ha)
          · exact ⟨entity, hs, ha⟩
        obtain ⟨entity, hr⟩ := ih ht
        exact ⟨entity, by simp [resolve, heq, hr]⟩

end Elpis.Toolbox
