import Toolbox.Reconcile

namespace Elpis.Toolbox.Aggregate

inductive Domain where
  | native
  | external
  | generated
  deriving DecidableEq, BEq, Repr

structure InstanceId where
  value : String
  deriving DecidableEq, BEq, Repr

structure IdentityId where
  value : String
  deriving DecidableEq, BEq, Repr

structure ObjectId where
  value : String
  deriving DecidableEq, BEq, Repr

structure SemanticId where
  value : String
  deriving DecidableEq, BEq, Repr

structure AbiId where
  value : String
  deriving DecidableEq, BEq, Repr

structure UnitRecord where
  partition : Nat
  object : ObjectId
  deriving DecidableEq, BEq, Repr

structure Identity where
  domain : Domain
  id : IdentityId
  semantic : SemanticId
  deriving DecidableEq, BEq, Repr

structure Instance where
  id : InstanceId
  partition : Nat
  ordinal : Nat
  domain : Domain
  identity : IdentityId
  semantic : SemanticId
  object : ObjectId
  internal : Bool
  archiveName : Option SemanticId
  compilerAbi : Option AbiId
  deriving DecidableEq, BEq, Repr

structure Owner where
  symbol : SemanticId
  raw : AbiId
  object : ObjectId
  instanceId : InstanceId
  deriving DecidableEq, BEq, Repr

inductive Resolution (α : Type) where
  | absent
  | unique (value : α)
  | ambiguous
  deriving DecidableEq, BEq, Repr

def resolve (xs : List α) : Resolution α :=
  match xs with
  | [] => .absent
  | [x] => .unique x
  | _ :: _ :: _ => .ambiguous

def darwinAbi (s : SemanticId) : AbiId :=
  ⟨"_" ++ s.value⟩

def abiValid (s : SemanticId) (a : AbiId) : Bool :=
  darwinAbi s == a

def uniqueKeys [BEq α] : List α → Bool
  | [] => true
  | x :: xs => !(xs.contains x) && uniqueKeys xs

structure Catalogue where
  units : List UnitRecord
  identities : List Identity
  instances : List Instance
  owners : List Owner
  deriving DecidableEq, BEq, Repr

def capacityValid (c : Catalogue) : Bool :=
  c.units.length <= 64 &&
  c.identities.length <= 4352 &&
  c.instances.length <= 2048 &&
  c.owners.length <= 1024 &&
  (c.identities.filter
    (fun x => x.domain == .native)).length <= 2048 &&
  (c.identities.filter
    (fun x => x.domain == .external)).length <= 2048 &&
  (c.identities.filter
    (fun x => x.domain == .generated)).length <= 256

def keysValid (c : Catalogue) : Bool :=
  uniqueKeys (c.units.map (fun x => x.partition)) &&
  uniqueKeys (c.units.map (fun x => x.object)) &&
  uniqueKeys (c.identities.map (fun x => (x.domain, x.id))) &&
  uniqueKeys (c.instances.map (fun x => x.id)) &&
  uniqueKeys (c.instances.map
    (fun x => (x.partition, x.ordinal))) &&
  uniqueKeys (c.owners.map (fun x => x.symbol)) &&
  uniqueKeys (c.owners.map (fun x => x.instanceId))

def instanceValid (c : Catalogue) (i : Instance) : Bool :=
  let unitOk :=
    match resolve (c.units.filter
        (fun u => u.partition == i.partition)) with
    | .unique u => u.object == i.object
    | _ => false
  let identityOk :=
    match resolve (c.identities.filter
        (fun p => p.domain == i.domain &&
                  p.id == i.identity)) with
    | .unique p => p.semantic == i.semantic
    | _ => false
  let abiOk :=
    match i.domain with
    | .native =>
        i.archiveName == some i.semantic &&
        i.compilerAbi == some (darwinAbi i.semantic)
    | .generated =>
        i.archiveName == some i.semantic &&
        i.compilerAbi == none
    | .external =>
        i.archiveName == none &&
        i.compilerAbi == none
  unitOk && identityOk && abiOk

def ownerValid (c : Catalogue) (o : Owner) : Bool :=
  match resolve (c.instances.filter
      (fun i => i.id == o.instanceId)) with
  | .unique i =>
      i.domain != .external &&
      !i.internal &&
      i.object == o.object &&
      i.archiveName == some o.symbol &&
      i.semantic == o.symbol &&
      abiValid o.symbol o.raw
  | _ => false

def expectedOwner (i : Instance) : Bool :=
  i.domain != .external && !i.internal

def ownerClosure (c : Catalogue) : Bool :=
  c.instances.all (fun i =>
    if expectedOwner i then
      (c.owners.filter
        (fun o => o.instanceId == i.id)).length == 1
    else
      !(c.owners.any
        (fun o => o.instanceId == i.id)))

def identityClosure (c : Catalogue) : Bool :=
  c.identities.all (fun p =>
    c.instances.any (fun i =>
      i.domain == p.domain && i.identity == p.id))

def unitClosure (c : Catalogue) : Bool :=
  c.units.all (fun u =>
    c.instances.any (fun i =>
      i.partition == u.partition))

def valid (c : Catalogue) : Bool :=
  capacityValid c &&
  keysValid c &&
  c.instances.all (instanceValid c) &&
  c.owners.all (ownerValid c) &&
  ownerClosure c &&
  identityClosure c &&
  unitClosure c

def commit (current candidate : Catalogue) : Catalogue :=
  if valid candidate then candidate else current

theorem resolve_empty :
    resolve ([] : List α) = .absent := rfl

theorem resolve_single (x : α) :
    resolve [x] = .unique x := rfl

theorem resolve_multiple (x y : α) (xs : List α) :
    resolve (x :: y :: xs) = .ambiguous := rfl

theorem abi_constructed (s : SemanticId) :
    abiValid s (darwinAbi s) = true := by
  cases s with
  | mk value =>
    change ("_" ++ value == "_" ++ value) = true
    simp

theorem refused_conserves
    (current candidate : Catalogue)
    (h : valid candidate = false) :
    commit current candidate = current := by
  simp [commit, h]

theorem accepted_publishes
    (current candidate : Catalogue)
    (h : valid candidate = true) :
    commit current candidate = candidate := by
  simp [commit, h]

theorem external_not_expected (i : Instance)
    (h : i.domain = .external) :
    expectedOwner i = false := by
  have hd : (i.domain != Domain.external) = false := by
    rw [h]
    decide
  simp [expectedOwner, hd]

theorem internal_not_expected (i : Instance)
    (h : i.internal = true) :
    expectedOwner i = false := by
  simp [expectedOwner, h]

end Elpis.Toolbox.Aggregate
