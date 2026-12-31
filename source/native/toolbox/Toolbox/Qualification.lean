import Toolbox.Catalogue

namespace Elpis.Toolbox.Qualification

def address (name : String) : LogicalAddress :=
  {
    component := ⟨"runtime.recurrent"⟩
    scope := ⟨"recurrent_orchestration.c"⟩
    kind := .function
    name := name
  }

def entity (name : String) : Entity :=
  {
    address := address name
    evidence := {
      revision := ⟨"fixture-revision"⟩
      sourceDigest := "fixture-digest"
      physical := {
        source := ⟨"fixture.c"⟩
        offset := 10
        tokenBytes := 8
        line := 2
        column := 5
      }
    }
    evidenceKind := .compilerDefinition
    signature := "int (void)"
    linkage := .external
    mutation := .unknown
    sourceBytes := 128
  }

def empty : Catalogue :=
  {
    revision := ⟨"fixture-revision"⟩
    capacity := 2
    entries := []
  }

def expectRejected
    (label : String)
    (g : Catalogue)
    (e : Entity)
    (code : DiagnosticCode) : IO Unit := do
  match admit g e with
  | .accepted _ =>
      throw (IO.userError (label ++ ": unexpectedly accepted"))
  | .rejected d =>
      unless d.code == code do
        throw (IO.userError (label ++ ": wrong diagnostic"))
      unless d.locus == e.address do
        throw (IO.userError (label ++ ": wrong locus"))
      unless commit g e == g do
        throw (IO.userError (label ++ ": conservation failed"))
      IO.println (label ++ "=PASS " ++ d.code.identifier)

def run : IO Unit := do
  let a := entity "rl_activate"
  let b := entity "rl_sync"
  let c := entity "rl_retire"

  let g1 := commit empty a

  unless g1.entries == [a] do
    throw (IO.userError "initial admission failed")
  IO.println "INITIAL_ADMISSION=PASS"

  unless resolve a.address g1.entries == some a do
    throw (IO.userError "positive resolution failed")
  IO.println "POSITIVE_RESOLUTION=PASS"

  unless resolve b.address g1.entries == none do
    throw (IO.userError "absent resolution failed")
  IO.println "ABSENT_RESOLUTION=PASS"

  expectRejected "DUPLICATE_ADDRESS"
    g1 a .duplicateAddress

  let foreign := {
    b with evidence := {
      b.evidence with revision := ⟨"foreign"⟩
    }
  }

  expectRejected "FOREIGN_REVISION"
    g1 foreign .foreignRevision

  let invalid := {
    b with evidence := {
      b.evidence with physical := {
        b.evidence.physical with offset := 128
      }
    }
  }

  expectRejected "INVALID_LOCATION"
    g1 invalid .invalidLocation

  let g2 := commit g1 b

  unless g2.entries.length == 2 do
    throw (IO.userError "capacity fill failed")
  IO.println "EXACT_CAPACITY=PASS"

  expectRejected "CAPACITY_EXHAUSTED"
    g2 c .capacityExhausted

  let typed := {
    a.address with kind := .typeDecl
  }

  unless resolve typed g2.entries == none do
    throw (IO.userError "entity-kind collision")
  IO.println "ENTITY_KIND_SEPARATION=PASS"

  let otherScopeAddress := {
    a.address with scope := ⟨"other.c"⟩
  }

  unless resolve otherScopeAddress g2.entries == none do
    throw (IO.userError "scope collision")
  IO.println "TRANSLATION_SCOPE_SEPARATION=PASS"

  let zero := { empty with capacity := 0 }

  expectRejected "ZERO_CAPACITY"
    zero a .capacityExhausted

  IO.println "TOOLBOX_FIXTURES=11/11 PASS"

end Elpis.Toolbox.Qualification
