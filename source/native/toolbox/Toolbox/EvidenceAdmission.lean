import Toolbox.Physical

namespace Elpis.Toolbox

structure EvidenceLimits where
  maxFieldBytes : Nat
  maxEntityBytes : Nat
  maxSourceBytes : Nat
  deriving DecidableEq, BEq, Repr

def entityFields (e : Entity) : List String :=
  [
    e.address.component.value,
    e.address.scope.value,
    e.address.name,
    e.evidence.revision.value,
    e.evidence.sourceDigest,
    e.evidence.physical.source.value,
    e.signature
  ]

def entityPayloadBytes (e : Entity) : Nat :=
  (entityFields e).foldl
    (fun total field => total + field.utf8ByteSize) 0

def evidenceWithin
    (limits : EvidenceLimits)
    (e : Entity) : Bool :=
  (entityFields e).all
    (fun field => field.utf8ByteSize <= limits.maxFieldBytes) &&
  entityPayloadBytes e <= limits.maxEntityBytes &&
  e.sourceBytes <= limits.maxSourceBytes

inductive EvidenceResult where
  | accepted (catalogue : Catalogue)
  | payloadRefused
  | admissionRefused (diagnostic : Diagnostic)
  deriving Repr

def admitEvidence
    (limits : EvidenceLimits)
    (g : Catalogue)
    (e : Entity) : EvidenceResult :=
  if evidenceWithin limits e then
    match admit g e with
    | .accepted next => .accepted next
    | .rejected d => .admissionRefused d
  else
    .payloadRefused

def commitEvidence
    (limits : EvidenceLimits)
    (g : Catalogue)
    (e : Entity) : Catalogue :=
  match admitEvidence limits g e with
  | .accepted next => next
  | _ => g

theorem payload_refusal_conserves
    (limits : EvidenceLimits)
    (g : Catalogue)
    (e : Entity)
    (h : evidenceWithin limits e = false) :
    commitEvidence limits g e = g := by
  simp [commitEvidence, admitEvidence, h]

theorem evidence_admission_refusal_conserves
    (limits : EvidenceLimits)
    (g : Catalogue)
    (e : Entity)
    (d : Diagnostic)
    (h : admitEvidence limits g e =
      .admissionRefused d) :
    commitEvidence limits g e = g := by
  simp [commitEvidence, h]

theorem evidence_accepted_payload
    (limits : EvidenceLimits)
    (g next : Catalogue)
    (e : Entity)
    (h : admitEvidence limits g e = .accepted next) :
    evidenceWithin limits e = true := by
  cases hb : evidenceWithin limits e with
  | false =>
      simp [admitEvidence, hb] at h
  | true =>
      rfl

end Elpis.Toolbox
