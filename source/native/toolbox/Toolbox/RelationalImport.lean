import Toolbox.Relational

namespace Elpis.Toolbox.Relational

open Elpis.Toolbox.Aggregate

def parseKind : String → Except String RelationKind
  | "delegation" => .ok .delegation
  | "helper" => .ok .helper
  | _ => .error "E-REL-KIND"

def parseRelation : List String → Except String Relation
  | [s, t, k, e] => do
      require (digestValid s) "E-REL-SOURCE-ID"
      require (digestValid t) "E-REL-TARGET-ID"
      require (digestValid e) "E-REL-EVIDENCE-ID"
      let kind ← parseKind k
      pure ⟨⟨s⟩, ⟨t⟩, kind, ⟨e⟩⟩
  | _ => .error "E-REL-FIELDS"

def importGraph
    (c : _root_.Elpis.Toolbox.Aggregate.Catalogue) (payload : String) :
    Except String Graph := do
  require (payload.utf8ByteSize <= 1048576)
    "E-REL-BYTES"

  let edges ← parseRows 4096 parseRelation payload

  let graph : Graph := ⟨edges⟩

  require (graphValid c graph) "E-REL-GRAPH"

  pure graph

end Elpis.Toolbox.Relational
