import Toolbox.EvidenceAdmission

namespace Elpis.Toolbox

def parseKind (s : String) : Except String EntityKind :=
  match s with
  | "function" => .ok .function
  | "typeDecl" => .ok .typeDecl
  | _ => .error "E-TBX-IMPORT-KIND"

def parseEvidenceKind
    (s : String) : Except String EvidenceKind :=
  match s with
  | "compilerDefinition" => .ok .compilerDefinition
  | "compilerType" => .ok .compilerType
  | _ => .error "E-TBX-IMPORT-EVIDENCE"

def parseLinkage (s : String) : Except String Linkage :=
  match s with
  | "internal" => .ok .internal
  | "external" => .ok .external
  | "unknown" => .ok .unknown
  | _ => .error "E-TBX-IMPORT-LINKAGE"

def parseNatField (s : String) : Except String Nat :=
  match s.toNat? with
  | some n => .ok n
  | none => .error "E-TBX-IMPORT-NAT"

def parseEntity (line : String) : Except String Entity := do
  if line.utf8ByteSize > 16384 then
    throw "E-TBX-IMPORT-LINE-BOUND"

  match line.splitOn "\t" with
  | [component, scope, kind, name, revision, digest,
     source, offset, tokenBytes, row, column, sourceBytes,
     evidenceKind, signature, linkage] =>

      let k ← parseKind kind
      let ek ← parseEvidenceKind evidenceKind
      let lk ← parseLinkage linkage
      let o ← parseNatField offset
      let n ← parseNatField tokenBytes
      let r ← parseNatField row
      let c ← parseNatField column
      let size ← parseNatField sourceBytes

      if component.isEmpty || scope.isEmpty ||
         name.isEmpty || source.isEmpty then
        throw "E-TBX-IMPORT-EMPTY-IDENTITY"

      if digest.length != 64 then
        throw "E-TBX-IMPORT-DIGEST-LENGTH"

      if !digest.toList.all
          (fun ch =>
            "0123456789abcdef".contains ch) then
        throw "E-TBX-IMPORT-DIGEST-FORMAT"

      if k == .function && ek != .compilerDefinition then
        throw "E-TBX-IMPORT-KIND-MISMATCH"

      if k == .typeDecl && ek != .compilerType then
        throw "E-TBX-IMPORT-KIND-MISMATCH"

      if n != name.utf8ByteSize then
        throw "E-TBX-IMPORT-TOKEN-LENGTH"

      return {
        address := {
          component := ⟨component⟩
          scope := ⟨scope⟩
          kind := k
          name := name
        }
        evidence := {
          revision := ⟨revision⟩
          sourceDigest := digest
          physical := {
            source := ⟨source⟩
            offset := o
            tokenBytes := n
            line := r
            column := c
          }
        }
        evidenceKind := ek
        signature := signature
        linkage := lk
        mutation := .unknown
        sourceBytes := size
      }

  | _ => throw "E-TBX-IMPORT-FIELD-COUNT"

def importLimits : EvidenceLimits :=
  {
    maxFieldBytes := 4096
    maxEntityBytes := 16384
    maxSourceBytes := 8 * 1024 * 1024
  }

def importEntities
    (revision : RevisionId)
    (payload : String) : Except String Catalogue := do

  if payload.utf8ByteSize > 65536 then
    throw "E-TBX-IMPORT-PAYLOAD-BOUND"

  let lines := (payload.splitOn "\n").filter
    (fun line => !line.isEmpty)

  if lines.length > 64 then
    throw "E-TBX-IMPORT-ENTRY-BOUND"

  let mut catalogue : Catalogue :=
    {
      revision := revision
      capacity := 64
      entries := []
    }

  for line in lines do
    let entity ← parseEntity line

    match admitEvidence importLimits catalogue entity with
    | .accepted next =>
        catalogue := next
    | .payloadRefused =>
        throw "E-TBX-IMPORT-ENTITY-BOUND"
    | .admissionRefused diagnostic =>
        throw diagnostic.code.identifier

  return catalogue

end Elpis.Toolbox
