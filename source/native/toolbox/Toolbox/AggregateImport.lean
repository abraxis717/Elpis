import Toolbox.Aggregate

namespace Elpis.Toolbox.Aggregate

def parseDomain : String → Except String Domain
  | "native" => .ok .native
  | "external" => .ok .external
  | "generated" => .ok .generated
  | _ => .error "E-AGG-DOMAIN"

def parseNat (s : String) : Except String Nat :=
  match s.toNat? with
  | some n => .ok n
  | none => .error "E-AGG-NAT"

def digestValid (s : String) : Bool :=
  s.length == 64 &&
  s.toList.all (fun c =>
    ('0' <= c && c <= '9') ||
    ('a' <= c && c <= 'f'))

def identifierValid (s : String) : Bool :=
  match s.toList with
  | [] => false
  | x :: xs =>
      (x.isAlpha || x == '_') &&
      xs.all (fun c =>
        c.isAlpha || c.isDigit || c == '_')

def require (b : Bool) (message : String) :
    Except String Unit :=
  if b then .ok () else .error message

def parseUnit : List String → Except String UnitRecord
  | [p, o] => do
      let n ← parseNat p
      require (n < 64) "E-AGG-PARTITION"
      require (o.endsWith ".o") "E-AGG-OBJECT"
      pure ⟨n, ⟨o⟩⟩
  | _ => .error "E-AGG-UNIT-FIELDS"

def parseIdentity : List String → Except String Identity
  | [d, k, n] => do
      let domain ← parseDomain d
      require (digestValid k) "E-AGG-IDENTITY"
      require (identifierValid n) "E-AGG-SEMANTIC"
      pure ⟨domain, ⟨k⟩, ⟨n⟩⟩
  | _ => .error "E-AGG-IDENTITY-FIELDS"

def parseInstance : List String → Except String Instance
  | [k, p, q, d, g, n, o, storage, symbol, abi] => do
      let partition ← parseNat p
      let ordinal ← parseNat q
      let domain ← parseDomain d
      require (partition < 64) "E-AGG-PARTITION"
      require (ordinal < 4000000) "E-AGG-ORDINAL"
      require (digestValid k && digestValid g) "E-AGG-ID"
      require (identifierValid n) "E-AGG-SEMANTIC"
      require (o.endsWith ".o") "E-AGG-OBJECT"
      require (storage == "internal" ||
               storage == "nonstatic") "E-AGG-STORAGE"
      let archiveName :=
        if symbol == "-" then none else some ⟨symbol⟩
      let compilerAbi :=
        if abi == "-" then none else some ⟨abi⟩
      pure {
        id := ⟨k⟩
        partition := partition
        ordinal := ordinal
        domain := domain
        identity := ⟨g⟩
        semantic := ⟨n⟩
        object := ⟨o⟩
        internal := storage == "internal"
        archiveName := archiveName
        compilerAbi := compilerAbi
      }
  | _ => .error "E-AGG-INSTANCE-FIELDS"

def parseOwner : List String → Except String Owner
  | [s, a, o, k] => do
      require (identifierValid s) "E-AGG-SYMBOL"
      require (digestValid k) "E-AGG-OWNER-ID"
      require (o.endsWith ".o") "E-AGG-OBJECT"
      pure ⟨⟨s⟩, ⟨a⟩, ⟨o⟩, ⟨k⟩⟩
  | _ => .error "E-AGG-OWNER-FIELDS"

def parseRows
    (limit : Nat)
    (parser : List String → Except String α)
    (payload : String) : Except String (List α) := do
  require (payload.utf8ByteSize <= 2097152) "E-AGG-BYTES"
  let lines := (payload.splitOn "\n").filter
    (fun s => s != "")
  require (lines.length <= limit) "E-AGG-ROWS"
  lines.mapM (fun line => do
    require (line.utf8ByteSize <= 16384) "E-AGG-ROW-BYTES"
    let fields := line.splitOn "\t"
    require (fields.all
      (fun s => s.utf8ByteSize <= 4096)) "E-AGG-FIELD"
    parser fields)

def importCatalogue
    (units identities instances owners : String) :
    Except String Catalogue := do
  require (
    units.utf8ByteSize +
    identities.utf8ByteSize +
    instances.utf8ByteSize +
    owners.utf8ByteSize <= 2097152
  ) "E-AGG-TOTAL-BYTES"
  let u ← parseRows 64 parseUnit units
  let p ← parseRows 4352 parseIdentity identities
  let i ← parseRows 2048 parseInstance instances
  let o ← parseRows 1024 parseOwner owners
  let c : Catalogue := ⟨u, p, i, o⟩
  require (valid c) "E-AGG-CATALOGUE"
  pure c

end Elpis.Toolbox.Aggregate
