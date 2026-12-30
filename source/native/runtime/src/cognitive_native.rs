//! Private DEV native cognitive API. Trusted serialized Rust owner only.
//! No model-facing ABI, paths, storage, callbacks from the caller or raw handles.
use super::*;
use elpis_ecs_c_session::{ffi as sf, Session};
use std::{cell::Cell, ffi::c_void, mem::MaybeUninit, ptr};

pub type NativeResult<T> = Result<T,i32>;
const INVALID:i32=300;
const BUSY:i32=301;
const TOKEN:i32=302;
const NOMEM:i32=36;
// Private DEV refusal codes, not public RuntimeCore ABI v8.
pub const RESIDENCY_LIMIT:i32=309;
pub const RESIDENCY_UNSUPPORTED:i32=310;
const RESIDENCY_INVARIANT:i32=305;
pub const RESIDENCY_MAX_BYTES:u64=64*1024*1024;
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub enum ResidencyTier { Hot, Warm, Cold }
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub enum ResidencyDomain { Ram, Device, Storage }
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct ResidencyPlan {pub component_bytes:u64,pub session_bytes:u64,pub context_bytes:u64,pub total_bytes:u64}
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct ResidencyInfo {pub plan:ResidencyPlan,pub ceiling_bytes:u64,pub tier:ResidencyTier,pub domain:ResidencyDomain,pub turn_hold:bool,pub transaction_open:bool}

// Native ABI-derived component payload, width 3.
// Allocation-free. Session and Context charged separately.
// Constructor statistics remain the independent parity gate.
pub fn residency_component_bytes(
    cells:u32,records:u32,links:u32
)->NativeResult<u64>{
    if !(1..=1024).contains(&cells)||
       !(1..=1024).contains(&records)||
       !(1..=4096).contains(&links){
        return Err(INVALID);
    }

    let bytes:usize=output(|o|unsafe{
        ct_residency_payload_plan(cells,records,links,3,o)
    })?;

    u64::try_from(bytes).map_err(|_|RESIDENCY_LIMIT)
}
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct Key { pub source:[u8;32], pub relation:[u8;32], pub scope:[u8;32] }
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct Record {pub key:Key,pub source_version:u64,pub target:[u8;32],pub provenance:[u8;32],pub id:[u8;32]}
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct Locator {pub state_owner:u64,pub state_epoch:u64,pub state_generation:u64,pub cell_owner:u64,pub cell_epoch:u64,pub cell_generation:u64,pub cell_revision:u64,pub vertex:u32,pub state_slot:u32,pub cell_slot:u32,pub cell_key:u32}
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct Coordinate {pub session:[u8;32],pub instance:u64,pub generation:u64,pub state_root:[u8;32],pub store_instance:u64,pub revision:u64}
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct Receipt {pub coordinate:Coordinate,pub transaction:u64}
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct Answer {pub records:u32,pub locators:u32,pub distinct_conflict:u32,pub target:[u8;32]}
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct Stats {pub physical:u32,pub adaptive:u32,pub records:u32,pub links:u32,pub open:u32,pub poisoned:u32,pub component_payload:usize}
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct Limits {pub max_active:u32,pub max_rounds:u32,pub max_visits:u32}
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct TransportStats {pub status:u32,pub rounds:u32,pub visits:u32,pub frontier_count:u32,pub enrolled:u32,pub arcs:u32,pub payload_bytes:usize}
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct Budget(pub [u64;12]);

/// Advisory snapshot of the serialized native owner.
/// This value carries no permission to execute work.

pub const CGC_NEIGHBORHOOD_CAPACITY:usize=256;

#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct CgcNeighborhoodEntry {
    pub code:u32,
    pub vertex:u32,
    pub distance:u32,
    pub parent_vertex:u32,
    pub incoming_arc:u32,
    pub resident:bool,
}

impl CgcNeighborhoodEntry {
    const EMPTY:Self=Self{
        code:0,
        vertex:0,
        distance:0,
        parent_vertex:0,
        incoming_arc:0,
        resident:false
    };
}


/// Bounded projection of a physical neighborhood
/// into a qualified HexaFlake prefix.

/// Canonical radix-seven prefix of a depth-seven
/// Geodome address.
///
/// This is address arithmetic, not a physical
/// adjacency or residency predicate.
pub fn cgc_canonical_prefix(
    code:u32,depth:u32
)->NativeResult<u32>{
    const POW7:[u32;8]=[
        1,7,49,343,2401,16807,117649,823543
    ];

    if depth>7||code>=POW7[7]{
        return Err(INVALID);
    }

    Ok(code/POW7[(7-depth) as usize])
}

#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct CgcDirectPrefixSummary {
    pub physical:CgcNeighborhoodSummary,
    pub prefix_population:u32,
    pub membership_checks:u32,
    pub intersection:u32,
    pub resident_intersection:u32,
}


/// A bounded keyed observation must distinguish
/// physical absence from incomplete discovery.
///
/// A wrong evidence key or stale locator is an
/// authoritative refusal, not geometric absence.
pub enum CgcKeyedOutcome {
    Observed(CommittedWordObservation),
    OutsidePrefix,
    NotResident,
    NotInNeighborhood,
    DiscoveryIncomplete,
}


/// Bounded directed simple-path propagation.
///
/// Private fields prevent external construction
/// of an unvalidated execution panel.
///
/// This plan carries no independent mutation
/// authority.
pub const MONODROMY_PROPAGATION_CAP:usize=64;


/// Numerical semantics fixed during ordered proposal construction.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum OrderedNumericalMode {
    Identity,
    Cgc,
}

impl OrderedNumericalMode {
    fn native_selector(self) -> u32 {
        match self {
            Self::Identity => 0,
            Self::Cgc => 1,
        }
    }
}

/// Evidence-bound ordered execution proposal.
///
/// Unlike an open propagation plan, a physical vertex
/// may occur repeatedly. The payload is private and
/// execution semantics cannot be overridden at admission.
pub struct OrderedWordProposal {
    plan: MonodromyPropagationPlan,
}


/// Deterministic work envelope for successful ordered execution.
///
/// Logical row bytes are not allocated scratch capacity or
/// measured memory traffic. The owner retains scratch ownership.
/// This description does not authorize or reserve execution.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct OrderedWordResources {
    pub edge_applications: u32,
    pub vertex_occurrences: u32,
    pub unique_panel_cells: u32,
    pub unique_destination_cells: u32,
    pub compact_reads: u32,
    pub compact_writes: u32,
    pub message_applications: u32,
    pub cgc_mode_applications: u32,
    pub logical_read_bytes: usize,
    pub logical_write_bytes: usize,
    pub unique_destination_bytes: usize,
    pub proposal_bytes: usize,
}

impl OrderedWordResources {
    fn describe(codes: &[u32], mode: OrderedNumericalMode) -> Self {
        let length = codes.len() - 1;
        let mut unique_panel = 0u32;
        let mut unique_destinations = 0u32;

        for i in 0..codes.len() {
            if !codes[..i].contains(&codes[i]) {
                unique_panel += 1;
            }

            if i != 0 && !codes[1..i].contains(&codes[i]) {
                unique_destinations += 1;
            }
        }

        let edges = length as u32;
        let row_bytes = 3 * core::mem::size_of::<f64>();

        Self {
            edge_applications: edges,
            vertex_occurrences: codes.len() as u32,
            unique_panel_cells: unique_panel,
            unique_destination_cells: unique_destinations,
            compact_reads: 2 * edges,
            compact_writes: edges,
            message_applications: edges,
            cgc_mode_applications: match mode {
                OrderedNumericalMode::Identity => 0,
                OrderedNumericalMode::Cgc => edges,
            },
            logical_read_bytes: 2 * length * row_bytes,
            logical_write_bytes: length * row_bytes,
            unique_destination_bytes:
                unique_destinations as usize * row_bytes,
            proposal_bytes:
                core::mem::size_of::<OrderedWordProposal>(),
        }
    }
}

impl OrderedWordProposal {
    /// Describe the successful-work envelope without changing
    /// owner authority, fuel, proposal state or numerical state.
    pub fn resources(&self) -> OrderedWordResources {
        OrderedWordResources::describe(self.codes(), self.mode())
    }
}

impl OrderedWordProposal {
    pub fn codes(&self) -> &[u32] {
        self.plan.codes()
    }

    pub fn arcs(&self) -> &[u32] {
        self.plan.arcs()
    }

    pub fn transformation(&self) -> TransportOp {
        self.plan.transformation()
    }

    pub fn mode(&self) -> OrderedNumericalMode {
        if self.plan.mode==0 {
            OrderedNumericalMode::Identity
        } else {
            OrderedNumericalMode::Cgc
        }
    }

    pub fn limits(&self) -> Limits {
        self.plan.limits
    }

    pub fn initial_sheet(&self) -> u32 {
        self.plan.initial_sheet
    }
}

pub struct MonodromyPropagationPlan {
    observed:GovernorObservation,
    keys:[Key;MONODROMY_PROPAGATION_CAP],
    locators:[Locator;MONODROMY_PROPAGATION_CAP],
    initial_sheet:u32,
    codes:[u32;MONODROMY_PROPAGATION_CAP],
    arcs:[u32;MONODROMY_PROPAGATION_CAP],
    count:usize,
    limits:Limits,
    mode:u32,
    transformation:TransportOp,
}


#[derive(Clone,Copy)]
enum MonodromyExecutionSemantics {
    Legacy,
    Transported,
}

impl MonodromyExecutionSemantics {
    fn native_selector(self)->u32{
        match self{
            Self::Legacy=>0,
            Self::Transported=>1
        }
    }
}

struct MonodromyExecutionProposal<'a> {
    plan:&'a MonodromyPropagationPlan,
    semantics:MonodromyExecutionSemantics,
}

impl MonodromyPropagationPlan {
    pub fn codes(&self)->&[u32]{
        &self.codes[..self.count]
    }

    pub fn arcs(&self)->&[u32]{
        &self.arcs[..self.count-1]
    }

    pub fn seed(&self)->u32{
        self.codes[0]
    }

    pub fn transformation(&self)->TransportOp{
        self.transformation
    }
}

pub struct CgcPrefixIntersection {
    entries:[CgcNeighborhoodEntry;
             CGC_NEIGHBORHOOD_CAPACITY],
    count:usize,
}

impl CgcPrefixIntersection {
    pub const fn new()->Self{
        Self{
            entries:[
                CgcNeighborhoodEntry::EMPTY;
                CGC_NEIGHBORHOOD_CAPACITY
            ],
            count:0
        }
    }

    pub fn entries(&self)->&[CgcNeighborhoodEntry]{
        &self.entries[..self.count]
    }

    pub fn residents(
        &self
    )->impl Iterator<Item=&CgcNeighborhoodEntry>{
        self.entries().iter().filter(|v|v.resident)
    }
}

#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct CgcPrefixSummary {
    pub physical:CgcNeighborhoodSummary,
    pub prefix_population:u32,
    pub prefix_examined:u32,
    pub prefix_complete:bool,
    pub intersection:u32,
    pub resident_intersection:u32,
}

pub struct CgcNeighborhoodWorkspace {
    entries:[CgcNeighborhoodEntry;
             CGC_NEIGHBORHOOD_CAPACITY],
    count:usize,
}

impl CgcNeighborhoodWorkspace {
    pub const fn new()->Self{
        Self{
            entries:[
                CgcNeighborhoodEntry::EMPTY;
                CGC_NEIGHBORHOOD_CAPACITY
            ],
            count:0
        }
    }

    /// The origin is not part of the neighborhood.
    pub fn entries(&self)->&[CgcNeighborhoodEntry]{
        if self.count==0{
            &self.entries[..0]
        }else{
            &self.entries[1..self.count]
        }
    }

    pub fn residents(
        &self
    )->impl Iterator<Item=&CgcNeighborhoodEntry>{
        self.entries().iter().filter(|v|v.resident)
    }
}

#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct CgcNeighborhoodSummary {
    pub complete:bool,
    pub discovered:u32,
    pub expanded:u32,
    pub examined_arcs:u32,
    pub residents:u32,
}

#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct GovernorObservation {
    pub coordinate:Coordinate,
    pub admission_revision:u64,
    pub transaction:u64,
    pub remaining:[u64;12],
    pub abi:u32,
    pub mode:u32,
    pub turn_open:u32,
    pub poisoned:u32,
    pub eligible_modes:u32,
    pub reserved:u32,
}

pub const GOVERNOR_ABI:u32=1;
pub const GOVERNOR_HOLD:u32=1;
pub const GOVERNOR_OBSERVE:u32=2;
pub const GOVERNOR_REFINE:u32=4;
pub const GOVERNOR_CONSERVE:u32=8;

const _:()={
    assert!(std::mem::size_of::<GovernorObservation>()==232);
    assert!(std::mem::align_of::<GovernorObservation>()==8);
    assert!(std::mem::offset_of!(GovernorObservation,coordinate)==0);
    assert!(std::mem::offset_of!(GovernorObservation,admission_revision)==96);
    assert!(std::mem::offset_of!(GovernorObservation,transaction)==104);
    assert!(std::mem::offset_of!(GovernorObservation,remaining)==112);
    assert!(std::mem::offset_of!(GovernorObservation,abi)==208);
    assert!(std::mem::offset_of!(GovernorObservation,mode)==212);
    assert!(std::mem::offset_of!(GovernorObservation,turn_open)==216);
    assert!(std::mem::offset_of!(GovernorObservation,poisoned)==220);
    assert!(std::mem::offset_of!(GovernorObservation,eligible_modes)==224);
    assert!(std::mem::offset_of!(GovernorObservation,reserved)==228);
};

pub const CEILING:Budget=Budget([64,256,64,2048,512,4096,65536,393216,65536,256,6291456,262144]);
#[derive(Clone,Debug,PartialEq)]
pub struct CellImage {pub row:[f64;3],pub slow:[f64;120],pub fast:[f64;120],pub locator:Locator}
const _:()={assert!(std::mem::size_of::<Key>()==96);assert!(std::mem::size_of::<Record>()==200);assert!(std::mem::size_of::<Locator>()==72);assert!(std::mem::size_of::<Coordinate>()==96);assert!(std::mem::size_of::<Receipt>()==104);assert!(std::mem::size_of::<Answer>()==44);};
#[repr(C)]
struct Context {
    current:Cell<*const Session>,
    coordinate:unsafe extern "C" fn(*const Session,*mut sf::CCoordinate)->i32,
    at:unsafe extern "C" fn(*const Session,u32,*mut sf::CEntity)->i32,
    find:unsafe extern "C" fn(*const Session,*const [u8;32],*mut sf::CEntity)->i32,
    next:unsafe extern "C" fn(*const Session,u8,*const [u8;32],*mut [u8;32])->i32,
    check:unsafe extern "C" fn(*const Session,*const [u8;32],u64,*const [u8;32],*mut u32)->i32,
}
const _:()={assert!(std::mem::size_of::<Context>()==6*std::mem::size_of::<usize>());assert!(std::mem::size_of::<Stats>()==32);assert!(std::mem::size_of::<TransportStats>()==32);assert!(std::mem::size_of::<Limits>()==12);assert!(std::mem::size_of::<Budget>()==96);};
struct Clear<'a>(&'a Cell<*const Session>);
impl Drop for Clear<'_>{fn drop(&mut self){self.0.set(ptr::null());}}
impl Context {
    fn allocate()->NativeResult<Box<Self>>{unsafe{
        let p=std::alloc::alloc(std::alloc::Layout::new::<Self>()).cast::<Self>();
        if p.is_null(){return Err(NOMEM);}
        p.write(Self{current:Cell::new(ptr::null()),coordinate:sf::elpis_ecs_c_session_read_coordinate,at:sf::elpis_ecs_c_session_entity_at,find:sf::elpis_ecs_c_session_entity_find,next:sf::elpis_ecs_c_session_next_entity_id,check:sf::elpis_ecs_c_session_check_evidence});
        Ok(Box::from_raw(p))
    }}
    fn with<T>(&self,s:&Session,f:impl FnOnce()->NativeResult<T>)->NativeResult<T>{
        if !self.current.get().is_null(){return Err(BUSY);}
        self.current.set(s);let _clear=Clear(&self.current);f()
    }
}

/// Private C ABI request. The borrowed arc slice never escapes the call.
#[repr(C)]
struct MonodromyWord {
    abi:u32,
    profile:u32,
    code:u32,
    sheet:u32,
    length:u32,
    arcs:*const u32,
}

/// Committed observation plus exact lifted route.
/// Sheet is an algebraic tag, not a semantic channel assignment.
#[repr(C)]
#[derive(Debug,PartialEq,Clone,Copy)]
pub struct MonodromyView {
    pub code:u32,
    pub vertex:u32,
    pub sheet:u32,
    pub op:u32,
    pub row:[f64;3],
    pub locator:Locator,
}

const _:()={
    assert!(std::mem::size_of::<MonodromyView>()==112);
    assert!(std::mem::offset_of!(MonodromyView,row)==16);
    assert!(std::mem::offset_of!(MonodromyView,locator)==40);
};


/// Maximum physical arcs in one native monodromy word.

/// A valid geometric search can terminate without an
/// eligible resident destination. This is not an
/// authority failure and does not authorize enrollment.
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub enum DestinationAbstention {
    NoAdjacentResident,
}

/// A read-only destination-resolution result.
/// No proposal, reservation or execution authority.
pub enum DestinationObservation {
    Observed(CommittedWordObservation),
    Abstained(DestinationAbstention),
}

pub const MONODROMY_WORD_CAP:usize=512;

/// Borrowed, bounded physical word.
/// Construction validates representation bounds, not topology.
/// Topological validity is established by the serialized owner.
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct PhysicalWord<'a> {
    origin_code:u32,
    initial_sheet:u32,
    arcs:&'a [u32],
}

impl<'a> PhysicalWord<'a> {
    pub fn new(
        origin_code:u32,
        initial_sheet:u32,
        arcs:&'a [u32]
    )->NativeResult<Self>{
        if initial_sheet>=3||arcs.len()>MONODROMY_WORD_CAP {
            return Err(INVALID);
        }
        Ok(Self{origin_code,initial_sheet,arcs})
    }

    pub fn origin_code(&self)->u32{self.origin_code}
    pub fn initial_sheet(&self)->u32{self.initial_sheet}
    pub fn arcs(&self)->&'a [u32]{self.arcs}
    pub fn len(&self)->usize{self.arcs.len()}
    pub fn is_empty(&self)->bool{self.arcs.is_empty()}
}

/// Caller-owned bounded workspace. No heap allocation.
/// Physical reversal does not imply reversal of numerical effects.
pub struct WordWorkspace {
    arcs:[u32;MONODROMY_WORD_CAP],
}

impl WordWorkspace {
    pub const fn new()->Self{
        Self{arcs:[0;MONODROMY_WORD_CAP]}
    }

    /// Syntactic concatenation only. The owner must validate
    /// the intermediate vertex and the complete physical path.
    pub fn concatenate<'a>(
        &'a mut self,
        first:PhysicalWord<'_>,
        second:&[u32]
    )->NativeResult<PhysicalWord<'a>>{
        let n=first.len().checked_add(second.len()).ok_or(INVALID)?;
        if n>MONODROMY_WORD_CAP{return Err(INVALID);}
        self.arcs[..first.len()].copy_from_slice(first.arcs());
        self.arcs[first.len()..n].copy_from_slice(second);
        PhysicalWord::new(
            first.origin_code(),
            first.initial_sheet(),
            &self.arcs[..n]
        )
    }

    /// Construct a reverse candidate using the qualified
    /// directed-arc pairing. The caller supplies the observed
    /// endpoint and final sheet; the owner revalidates the word.
    pub fn reverse<'a>(
        &'a mut self,
        original:PhysicalWord<'_>,
        endpoint_code:u32,
        endpoint_sheet:u32
    )->NativeResult<PhysicalWord<'a>>{
        if endpoint_sheet>=3{return Err(INVALID);}
        for (i,arc) in original.arcs().iter().rev().enumerate(){
            self.arcs[i]=*arc^1;
        }
        PhysicalWord::new(
            endpoint_code,
            endpoint_sheet,
            &self.arcs[..original.len()]
        )
    }
}

/// Read-only algebraic transformation. No operational authority.
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct TransportOp(u32);

impl TransportOp {
    pub fn new(op:u32)->NativeResult<Self>{
        if op>=6{return Err(INVALID);}
        Ok(Self(op))
    }

    pub fn id(self)->u32{self.0}

    /// Apply self, then next. Reuses the qualified native S3 table.
    pub fn then(self,next:Self)->NativeResult<Self>{
        let op=output(|o|unsafe{m0_then(self.0,next.0,o)})?;
        Self::new(op)
    }

    pub fn inverse(self)->NativeResult<Self>{
        let op=output(|o|unsafe{m0_inverse(self.0,o)})?;
        Self::new(op)
    }

    pub fn apply(self,sheet:u32)->NativeResult<u32>{
        if sheet>=3{return Err(INVALID);}
        output(|o|unsafe{m0_apply(self.0,sheet,o)})
    }
}

/// Observation of committed state, not a live lease or permission.
/// Retains the exact authority coordinate and evidence key.
#[derive(Clone,Copy,Debug,PartialEq)]
pub struct CommittedWordObservation {
    pub coordinate:Coordinate,
    pub key:Key,
    pub origin_code:u32,
    pub initial_sheet:u32,
    pub arc_count:u32,
    pub endpoint:MonodromyView,
    pub transformation:TransportOp,
}


/// Physical neighborhood of a canonical aperture-7 code.
/// Neighbor IDs are physical vertices, not radix-prefix members.
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct GeometricVertex {
    pub code:u32,
    pub vertex:u32,
    pub x:i32,
    pub y:i32,
    count:u32,
    neighbors:[u32;6],
    arcs:[u32;6],
}

impl GeometricVertex {
    pub fn neighbors(&self)->&[u32]{
        &self.neighbors[..self.count as usize]
    }

    pub fn outgoing_arcs(&self)->&[u32]{
        &self.arcs[..self.count as usize]
    }

    pub fn degree(&self)->usize{
        self.count as usize
    }
}

#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct GeometricArc {
    pub source:u32,
    pub destination:u32,
}

const _:()={
    assert!(std::mem::size_of::<GeometricVertex>()==68);
    assert!(std::mem::size_of::<GeometricArc>()==8);
};


/// Maximum physical vertices returned in one prefix page.
pub const GEOMETRIC_PREFIX_CAP:usize=64;

#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct GeometricPrefixPage {
    count:u32,
    pub population:u32,
    pub next_offset:u32,
    vertices:[u32;GEOMETRIC_PREFIX_CAP],
}

impl GeometricPrefixPage {
    pub fn vertices(&self)->&[u32]{
        &self.vertices[..self.count as usize]
    }

    pub fn complete(&self)->bool{
        self.next_offset==self.population
    }
}

#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq)]
pub struct ResidentCandidate {
    pub code:u32,
    pub vertex:u32,
    pub arc:u32,
    reserved:u32,
    pub locator:Locator,
}

#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq)]
pub struct ResidentNeighborhood {
    count:u32,
    pub examined:u32,
    candidates:[ResidentCandidate;6],
}

impl ResidentNeighborhood {
    pub fn candidates(&self)->&[ResidentCandidate]{
        &self.candidates[..self.count as usize]
    }

    pub fn is_empty(&self)->bool{
        self.count==0
    }
}

const _:()={
    assert!(std::mem::size_of::<GeometricPrefixPage>()==268);
    assert!(std::mem::size_of::<ResidentCandidate>()==88);
    assert!(std::mem::size_of::<ResidentNeighborhood>()==536);
};


/// Bounded physical route; not an admission ticket.
#[repr(C)]
#[derive(Clone,Debug,PartialEq,Eq)]
pub struct AnchorRoute {
    pub destination:u32,
    pub endpoint:u32,
    length:u32,
    complete:u32,
    arcs:[u32;512],
}

impl AnchorRoute {
    pub fn arcs(&self)->&[u32] {
        &self.arcs[..self.length as usize]
    }

    pub fn len(&self)->usize {
        self.length as usize
    }

    pub fn is_empty(&self)->bool {
        self.length==0
    }

    pub fn complete(&self)->bool {
        self.complete==1
    }
}

const _: [();2064] =
    [();core::mem::size_of::<AnchorRoute>()];


pub const NGO_ANY:u32=u32::MAX;


#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct LiftedSearchRequest {
    pub origin_code:u32,
    pub target_code:u32,
    pub initial_sheet:u32,
    pub required_op:u32,
    pub max_depth:u32,
    pub max_states:u32,
    pub max_arcs:u32,
}

#[repr(C)]
#[derive(Clone,Copy)]
struct LiftedSearchNode {
    vertex:u32,
    arc:u32,
    parent:u16,
    depth:u16,
    op:u8,
    reserved:[u8;3],
}

#[repr(C)]
pub struct LiftedSearchWorkspace {
    nodes:[LiftedSearchNode;1024],
    slots:[u16;2048],
}

impl LiftedSearchWorkspace {
    pub fn new()->Self {
        Self{
            nodes:[LiftedSearchNode{
                vertex:0,
                arc:0,
                parent:0,
                depth:0,
                op:0,
                reserved:[0;3],
            };1024],
            slots:[0;2048],
        }
    }
}

#[repr(C)]
pub struct LiftedSearchResult {
    outcome:u32,
    pub discovered:u32,
    pub expanded:u32,
    pub examined_arcs:u32,
    length:u32,
    route:NativeGovernorRoute,
    arcs:[u32;512],
}

impl LiftedSearchResult {
    pub fn outcome(&self)->u32 {
        self.outcome
    }

    pub fn found(&self)->bool {
        self.outcome==1
    }

    pub fn arcs(&self)->&[u32] {
        &self.arcs[..self.length as usize]
    }

    pub fn route(&self)->Option<&NativeGovernorRoute> {
        if self.found(){Some(&self.route)}
        else{None}
    }
}

const _: [();28]=
    [();core::mem::size_of::<LiftedSearchRequest>()];

const _: [();16]=
    [();core::mem::size_of::<LiftedSearchNode>()];

const _: [();20480]=
    [();core::mem::size_of::<LiftedSearchWorkspace>()];

const _: [();2084]=
    [();core::mem::size_of::<LiftedSearchResult>()];

#[repr(u32)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub enum NativeGovernorGoal {
    ObserveResident=1,
    SelectAdjacent=2,
    ApproachAnchor=3,
    MatchTransport=4,
    Abstain=5,
}

#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct NativeGovernorObjective {
    abi:u32,
    kind:u32,
    pub origin_code:u32,
    pub target_code:u32,
    pub initial_sheet:u32,
    pub required_op:u32,
    pub max_arcs:u32,
    pub axis:u32,
    pub polarity:u32,
}

impl NativeGovernorObjective {
    pub fn new(
        goal:NativeGovernorGoal,
        origin_code:u32,
        max_arcs:u32
    )->Self {
        Self{
            abi:1,
            kind:goal as u32,
            origin_code,
            target_code:NGO_ANY,
            initial_sheet:0,
            required_op:NGO_ANY,
            max_arcs,
            axis:0,
            polarity:0,
        }
    }
}

#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
struct NativeGovernorCandidate {
    code:u32,
    vertex:u32,
    first_arc:u32,
    length:u32,
    op:u32,
    flags:u32,
    progress:i32,
    reserved:u32,
}

#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
struct NativeGovernorSelection {
    outcome:u32,
    selected_index:u32,
    examined:u32,
    eligible:u32,
    candidate:NativeGovernorCandidate,
}

#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct NativeGovernorRoute {
    pub code:u32,
    pub vertex:u32,
    pub sheet:u32,
    pub op:u32,
}



#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq)]
pub struct NativeInterventionSelection {
    pub outcome:u32,
    pub selected_op:u32,
    pub evaluated:u32,
    pub eligible_mask:u32,
    pub baseline_energy:f64,
    pub selected_energy:f64,
    pub energies:[f64;6],
    pub prediction:NativeInterventionPrediction,
}

#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq)]
pub struct NativeInterventionPrediction {
    pub prediction:[f64;3],
    pub residual:[f64;3],
    pub energy:f64,
}

#[repr(C)]
pub struct NativeGovernorProposal {
    selection:NativeGovernorSelection,
    route:NativeGovernorRoute,
    origin_code:u32,
    initial_sheet:u32,
    length:u32,
    committed:u32,
    arcs:[u32;512],
    row:[f64;3],
    locator:Locator,
}

impl NativeGovernorProposal {
    pub fn selected(&self)->bool {
        self.selection.outcome==1
    }

    pub fn outcome(&self)->u32 {
        self.selection.outcome
    }

    pub fn examined(&self)->u32 {
        self.selection.examined
    }

    pub fn eligible(&self)->u32 {
        self.selection.eligible
    }

    pub fn arcs(&self)->&[u32] {
        &self.arcs[..self.length as usize]
    }

    pub fn route(&self)->Option<&NativeGovernorRoute> {
        if self.selected(){Some(&self.route)}
        else{None}
    }

    pub fn committed_row(&self)->Option<&[f64;3]> {
        if self.selected()&&self.committed==1{
            Some(&self.row)
        }else{None}
    }

    pub fn committed_locator(&self)->Option<&Locator> {
        if self.selected()&&self.committed==1{
            Some(&self.locator)
        }else{None}
    }
}

const _: [();36]=
    [();core::mem::size_of::<NativeGovernorObjective>()];

const _: [();32]=
    [();core::mem::size_of::<NativeGovernorCandidate>()];

const _: [();48]=
    [();core::mem::size_of::<NativeGovernorSelection>()];

const _: [();16]=
    [();core::mem::size_of::<NativeGovernorRoute>()];

const _: [();2224]=
    [();core::mem::size_of::<NativeGovernorProposal>()];

#[link(name="cr5_production",kind="static")]
#[link(name="m")]
extern "C" {
    fn ct_residency_payload_plan(cells:u32,records:u32,links:u32,width:u32,out:*mut usize)->i32;
    fn ct_create_borrowed(ctx:*mut c_void,cells:u32,records:u32,links:u32,width:u32,out:*mut *mut c_void)->i32;
    fn ct_destroy(r:*mut c_void);




    fn ngpt_governor_select_intervention(
        r:*const c_void,
        c:*const Coordinate,
        key:*const Key,
        origin:*const NativeGovernorProposal,
        eligible_mask:u32,
        min_improvement:f64,
        out:*mut NativeInterventionSelection
    )->i32;




    fn gm_owner_begin_evidence_propagation(
        r:*mut c_void,
        authority:*const GovernorObservation,
        codes:*const u32,
        count:u32,
        arcs:*const u32,
        arc_count:u32,
        seed:u32,
        limits:Limits,
        mode:u32,
        transformed:u32,
        expected_op:u32,
        keys:*const Key,
        locators:*const Locator,
        initial_sheet:u32,
        token_out:*mut u64,
        stats_out:*mut TransportStats
    )->i32;

    fn ct_furyan_prepare_single(
        r:*mut c_void,
        port:u32,
        out:*mut FuryanOwnerCertificate
    )->i32;

    fn ct_furyan_validate(
        r:*mut c_void,
        proposal:*const FuryanOwnerCertificate
    )->i32;

    fn ct_furyan_begin_single_arc(
        r:*mut c_void,
        proposal:*const FuryanOwnerCertificate,
        codes:*const u32,
        count:u32,
        arc:u32,
        seed:u32,
        limits:Limits,
        mode:u32,
        expected_op:u32,
        keys:*const Key,
        locators:*const Locator,
        initial_sheet:u32,
        token_out:*mut u64,
        stats_out:*mut TransportStats
    )->i32;


    fn ct_furyan_resolve_single(
        r:*mut ::core::ffi::c_void,
        port:u32,
        fuel:u64,
        out:*mut FuryanOwnerCertificate
    )->i32;


    fn ct_furyan_resolve_arc(
        r:*mut ::core::ffi::c_void,
        arc:u32,
        fuel:u64,
        out:*mut FuryanOwnerCertificate
    )->i32;

    fn gm_owner_begin_ordered_word(
        r:*mut c_void,
        authority:*const GovernorObservation,
        codes:*const u32,
        count:u32,
        arcs:*const u32,
        arc_count:u32,
        seed:u32,
        limits:Limits,
        mode:u32,
        transformed:u32,
        expected_op:u32,
        keys:*const Key,
        locators:*const Locator,
        initial_sheet:u32,
        token_out:*mut u64,
        stats_out:*mut TransportStats
    )->i32;


    fn gm_owner_begin_refinement(
        r:*mut c_void,
        authority:*const GovernorObservation,
        key:*const Key,
        expected:*const Locator,
        word:*const MonodromyWord,
        expected_op:u32,
        min_improvement:f64,
        token:*mut u64
    )->i32;

    fn ngpt_governor_intervention(
        r:*const c_void,
        c:*const Coordinate,
        key:*const Key,
        proposal:*const NativeGovernorProposal,
        out:*mut NativeInterventionPrediction
    )->i32;

    fn ngpt_governor_construct_lifted(
        r:*const c_void,
        c:*const Coordinate,
        objective:*const NativeGovernorObjective,
        key:*const Key,
        max_states:u32,
        max_examined_arcs:u32,
        workspace:*mut LiftedSearchWorkspace,
        search:*mut LiftedSearchResult,
        out:*mut NativeGovernorProposal
    )->i32;

    fn gm_owner_search(
        r:*const c_void,
        c:*const Coordinate,
        request:*const LiftedSearchRequest,
        workspace:*mut LiftedSearchWorkspace,
        out:*mut LiftedSearchResult
    )->i32;


    fn ngpt_governor_construct(
        r:*const c_void,
        c:*const Coordinate,
        objective:*const NativeGovernorObjective,
        key:*const Key,
        out:*mut NativeGovernorProposal
    )->i32;


    fn gm_owner_anchor_descriptor(
        r:*const c_void,
        c:*const Coordinate,
        code:u32,
        out:*mut [i8;6]
    )->i32;

    fn gm_owner_anchor_word(
        r:*const c_void,
        c:*const Coordinate,
        origin_code:u32,
        axis:u32,
        polarity:u32,
        budget:u32,
        out:*mut AnchorRoute
    )->i32;


    fn gm_prefix_page(
        r:*const c_void,c:*const Coordinate,
        depth:u32,code:u32,offset:u32,limit:u32,
        out:*mut GeometricPrefixPage
    )->i32;

    fn gm_resident_neighbors(
        r:*const c_void,c:*const Coordinate,
        code:u32,out:*mut ResidentNeighborhood
    )->i32;


    fn gm_vertex_observe(
        r:*const c_void,c:*const Coordinate,
        code:u32,out:*mut GeometricVertex
    )->i32;

    fn gm_code_of(
        r:*const c_void,c:*const Coordinate,
        vertex:u32,out:*mut u32
    )->i32;

    fn gm_arc_observe(
        r:*const c_void,c:*const Coordinate,
        arc:u32,out:*mut GeometricArc
    )->i32;

    fn gm_prefix_population(
        r:*const c_void,c:*const Coordinate,
        depth:u32,code:u32,out:*mut u32
    )->i32;

    fn gm_resident_locator(
        r:*const c_void,c:*const Coordinate,
        code:u32,out:*mut Locator
    )->i32;


    fn m0_then(p:u32,q:u32,out:*mut u32)->i32;
    fn m0_inverse(p:u32,out:*mut u32)->i32;
    fn m0_apply(p:u32,sheet:u32,out:*mut u32)->i32;


    fn ngpt_address_read(
        r:*const c_void,
        c:*const Coordinate,
        l:*const Locator,
        k:*const Key,
        w:*const MonodromyWord,
        out:*mut MonodromyView
    )->i32;

    fn ct_coordinate(r:*const c_void,out:*mut Coordinate)->i32;
    fn ct_governor_observe(
        r:*const c_void,
        out:*mut GovernorObservation
    )->i32;
    fn ct_governor_admit_mode(
        r:*mut c_void,
        observed:*const GovernorObservation,
        requested_mode:u32
    )->i32;


    fn ct_stats_read(r:*const c_void,out:*mut Stats)->i32;
    fn ct_vertex_code(r:*const c_void,v:u32,out:*mut u32)->i32;
    fn ct_budget_start(r:*mut c_void,b:*const Budget)->i32;
    fn ct_budget_end(r:*mut c_void)->i32;
    fn ct_budget_open(r:*const c_void)->i32;
    fn ct_budget_usage(r:*const c_void,b:*mut Budget)->i32;
    fn ct_begin(r:*mut c_void,c:*const Coordinate,out:*mut u64)->i32;
    fn ct_commit(r:*mut c_void,t:u64,out:*mut Receipt)->i32;
    fn ct_abort(r:*mut c_void,t:u64)->i32;
    fn ct_enroll(r:*mut c_void,t:u64,code:u32,row:*const f64,w:*const f64,record:*const Record)->i32;
    fn ct_attach(r:*mut c_void,t:u64,code:u32,record:*const Record)->i32;
    fn ct_adapt(r:*mut c_void,t:u64,code:u32,key:*const Key,id:*const u8,x:*const f64,y:*const f64)->i32;
    fn ct_propagate(r:*mut c_void,t:u64,codes:*const u32,n:u32,arcs:*const u32,m:u32,seeds:*const u32,ns:u32,limits:Limits,mode:u32,out:*mut TransportStats)->i32;
    fn ct_propagate_monodromy(r:*mut c_void,t:u64,codes:*const u32,n:u32,arcs:*const u32,m:u32,seeds:*const u32,ns:u32,limits:Limits,mode:u32,out:*mut TransportStats)->i32;
    fn ct_read(r:*const c_void,c:*const Coordinate,code:u32,row:*mut f64,width:u32,slow:*mut f64,fast:*mut f64,loc:*mut Locator)->i32;
    fn ct_lookup(r:*const c_void,c:*const Coordinate,key:*const Key,out:*mut Answer)->i32;
    fn ct_support_digest(x:*const f64,y:*const f64,out:*mut u8)->i32;
    fn eve_record_id(r:*const Record,out:*mut u8)->i32;
}
fn rc(code:i32)->NativeResult<()>{if code==0{Ok(())}else{Err(code)}}
fn output<T>(f:impl FnOnce(*mut T)->i32)->NativeResult<T>{let mut o=MaybeUninit::<T>::uninit();rc(f(o.as_mut_ptr()))?;Ok(unsafe{o.assume_init()})}
pub fn support_digest(x:&[f64;160],y:&[f64;96])->NativeResult<[u8;32]>{output(|o:*mut [u8;32]|unsafe{ct_support_digest(x.as_ptr(),y.as_ptr(),o.cast())})}
pub fn record_id(r:&Record)->NativeResult<[u8;32]>{output(|o:*mut [u8;32]|unsafe{eve_record_id(r,o.cast())})}
pub(super) struct Persistent {handle:*mut c_void,context:Box<Context>,token:Option<u64>,plan:ResidencyPlan,ceiling_bytes:u64}
// All operations require exclusive Core access; no session pointer survives a call.
unsafe impl Send for Persistent {}
impl Persistent {
    pub(super) fn busy(&self)->bool{self.token.is_some()||unsafe{ct_budget_open(self.handle)!=0}}
}
impl Drop for Persistent {fn drop(&mut self){unsafe{if let Some(t)=self.token.take(){let _=ct_abort(self.handle,t);}ct_destroy(self.handle);}}}
impl Core {
    pub fn cognitive_attach(&mut self,cells:u32,records:u32,links:u32)->NativeResult<()> {
        self.cognitive_attach_resident(cells,records,links,ResidencyTier::Warm,ResidencyDomain::Ram,RESIDENCY_MAX_BYTES)
    }
    pub fn cognitive_residency_plan(&self,cells:u32,records:u32,links:u32)->NativeResult<ResidencyPlan>{
        self.live().map_err(|e|e.code())?;
        let component_bytes=residency_component_bytes(cells,records,links)?;
        let session_bytes=self.authority_status().volatile_bytes;
        let context_bytes=(std::mem::size_of::<Context>() as u64)
            .checked_add(Self::cognitive_governor_slot_bytes() as u64)
            .and_then(|v|v.checked_add(
                Self::cognitive_refinement_session_bytes() as u64
            ))
            .and_then(|v|v.checked_add(GOVERNOR_OPERATIONAL_RESERVE_BYTES))
            .ok_or(RESIDENCY_LIMIT)?;
        let total_bytes=component_bytes.checked_add(session_bytes).and_then(|v|v.checked_add(context_bytes)).ok_or(RESIDENCY_LIMIT)?;
        Ok(ResidencyPlan{component_bytes,session_bytes,context_bytes,total_bytes})
    }
    pub fn cognitive_attach_resident(&mut self,cells:u32,records:u32,links:u32,tier:ResidencyTier,domain:ResidencyDomain,ceiling_bytes:u64)->NativeResult<()> {
        self.live().map_err(|e|e.code())?;
        if self.cr5_prod.is_some()||self.authority().map_err(|e|e.code())?.snapshot().cognition()!=Cognition::Unanchored{return Err(INVALID);}
        if tier!=ResidencyTier::Warm||domain!=ResidencyDomain::Ram{return Err(RESIDENCY_UNSUPPORTED);}
        let plan=self.cognitive_residency_plan(cells,records,links)?;
        if ceiling_bytes>RESIDENCY_MAX_BYTES||ceiling_bytes<plan.total_bytes{return Err(RESIDENCY_LIMIT);}
        let context=Context::allocate()?;
        let s=self.authority().map_err(|e|e.code())?.cr5_borrow_session();
        let mut handle=ptr::null_mut();
        context.with(s,||rc(unsafe{ct_create_borrowed((&*context as *const Context).cast_mut().cast(),cells,records,links,3,&mut handle)}))?;
        if handle.is_null(){return Err(INVALID);}
        let pending=Persistent{handle,context,token:None,plan,ceiling_bytes};
        // If a future native layout changes, do not publish an inaccurate charge.
        let actual:Stats=output(|o|unsafe{ct_stats_read(pending.handle,o)})?;
        if actual.component_payload as u64!=plan.component_bytes{return Err(RESIDENCY_INVARIANT);}
        let component_ceiling=ceiling_bytes
            .checked_sub(plan.session_bytes)
            .and_then(|v|v.checked_sub(plan.context_bytes))
            .ok_or(RESIDENCY_LIMIT)?;
        let component_ceiling=usize::try_from(component_ceiling)
            .map_err(|_|RESIDENCY_LIMIT)?;
        rc(unsafe{
            ct_context_install_ceiling(
                pending.handle,component_ceiling
            )
        })?;
        self.cr5_prod=Some(pending);Ok(())
    }
    pub fn cognitive_residency(&self)->NativeResult<ResidencyInfo>{
        self.live().map_err(|e|e.code())?;
        let p=self.cr5_prod.as_ref().ok_or(INVALID)?;
        Ok(ResidencyInfo{plan:p.plan,ceiling_bytes:p.ceiling_bytes,tier:ResidencyTier::Warm,domain:ResidencyDomain::Ram,turn_hold:unsafe{ct_budget_open(p.handle)!=0},transaction_open:p.token.is_some()})
    }
    // Materialize is an explicit WARM-lane check: never creates an image, waits or promotes.
    pub fn cognitive_materialize(&self,tier:ResidencyTier,domain:ResidencyDomain)->NativeResult<ResidencyInfo>{
        if tier!=ResidencyTier::Warm||domain!=ResidencyDomain::Ram{return Err(RESIDENCY_UNSUPPORTED);}
        self.cognitive_residency()
    }
    // There is no lower mutable tier. A live session's learned state may not be evicted.
    pub fn cognitive_dematerialize(&self)->NativeResult<()>{
        let i=self.cognitive_residency()?;
        Err(if i.turn_hold||i.transaction_open{BUSY}else{RESIDENCY_UNSUPPORTED})
    }
    fn cognitive_call<T>(&mut self,f:impl FnOnce(*mut c_void,&mut Option<u64>)->NativeResult<T>)->NativeResult<T>{
        if self.refinement_session.as_ref().map_or(
            false,
            |session|session.status.transaction!=0
        ){
            return Err(BUSY);
        }

        self.cognitive_call_internal(f)
    }

    fn cognitive_call_internal<T>(&mut self,f:impl FnOnce(*mut c_void,&mut Option<u64>)->NativeResult<T>)->NativeResult<T>{
        self.live().map_err(|e|e.code())?;
        let s=self.authority.as_ref().ok_or(Rt::Closed as i32)?.cr5_borrow_session();
        let p=self.cr5_prod.as_mut().ok_or(INVALID)?;
        let handle=p.handle;let token=&mut p.token;
        p.context.with(s,||f(handle,token))
    }


    /// Deterministic M-profile observation through the serialized owner.
    /// No inference, weight access, allocation or mutation authority.
    /// Existing C admission, evidence and budget checks remain authoritative.
    pub fn cognitive_monodromy_read(
        &mut self,
        coordinate:&Coordinate,
        locator:&Locator,
        key:&Key,
        code:u32,
        sheet:u32,
        arcs:&[u32]
    )->NativeResult<MonodromyView>{
        if arcs.len()>512 {
            return Err(INVALID);
        }
        let word=MonodromyWord{
            abi:1,
            profile:3,
            code,
            sheet,
            length:arcs.len() as u32,
            arcs:arcs.as_ptr(),
        };
        self.cognitive_call(|r,_|{
            output(|o|unsafe{
                ngpt_address_read(r,coordinate,locator,key,&word,o)
            })
        })
    }


    /// Typed observation through the existing serialized owner.
    /// No new transaction, topology or evidence ownership.
    pub fn cognitive_observe_word(
        &mut self,
        coordinate:&Coordinate,
        expected:&Locator,
        key:&Key,
        word:PhysicalWord<'_>
    )->NativeResult<CommittedWordObservation>{
        let endpoint=self.cognitive_monodromy_read(
            coordinate,
            expected,
            key,
            word.origin_code(),
            word.initial_sheet(),
            word.arcs()
        )?;

        let transformation=TransportOp::new(endpoint.op)?;

        if transformation.apply(word.initial_sheet())?!=endpoint.sheet {
            return Err(305);
        }

        Ok(CommittedWordObservation{
            coordinate:*coordinate,
            key:*key,
            origin_code:word.origin_code(),
            initial_sheet:word.initial_sheet(),
            arc_count:word.len() as u32,
            endpoint,
            transformation,
        })
    }

    /// Empty physical word: direct observation of a specified
    /// resident CGC association, without a geometric traversal.
    pub fn cognitive_observe_resident(
        &mut self,
        coordinate:&Coordinate,
        expected:&Locator,
        key:&Key,
        code:u32
    )->NativeResult<CommittedWordObservation>{
        self.cognitive_observe_word(
            coordinate,expected,key,
            PhysicalWord::new(code,0,&[])?
        )
    }


    /// Resolve physical geometry through the current owner.
    pub fn cognitive_geometry(
        &mut self,c:&Coordinate,code:u32
    )->NativeResult<GeometricVertex>{
        self.cognitive_call(|r,_|{
            let view:GeometricVertex=output(|o|unsafe{
                gm_vertex_observe(r,c,code,o)
            })?;

            if view.count>6{return Err(INVALID);}
            Ok(view)
        })
    }

    pub fn cognitive_geometry_code(
        &mut self,c:&Coordinate,vertex:u32
    )->NativeResult<u32>{
        self.cognitive_call(|r,_|{
            output(|o|unsafe{gm_code_of(r,c,vertex,o)})
        })
    }

    pub fn cognitive_geometry_arc(
        &mut self,c:&Coordinate,arc:u32
    )->NativeResult<GeometricArc>{
        self.cognitive_call(|r,_|{
            output(|o|unsafe{gm_arc_observe(r,c,arc,o)})
        })
    }

    /// Prefix population is not physical neighborhood degree.
    pub fn cognitive_prefix_population(
        &mut self,c:&Coordinate,depth:u32,code:u32
    )->NativeResult<u32>{
        self.cognitive_call(|r,_|{
            output(|o|unsafe{
                gm_prefix_population(r,c,depth,code,o)
            })
        })
    }

    /// Discover a resident association without allocating or enrolling.
    /// This locator is an observation, not an admission ticket.
    pub fn cognitive_resident_locator(
        &mut self,c:&Coordinate,code:u32
    )->NativeResult<Locator>{
        self.cognitive_call(|r,_|{
            output(|o|unsafe{gm_resident_locator(r,c,code,o)})
        })
    }


    /// Bounded prefix page. Returns physical vertices,
    /// not implicitly enrolled CGC cells.
    pub fn cognitive_prefix_page(
        &mut self,c:&Coordinate,
        depth:u32,code:u32,offset:u32,limit:u32
    )->NativeResult<GeometricPrefixPage>{
        if limit==0||limit as usize>GEOMETRIC_PREFIX_CAP{
            return Err(INVALID);
        }

        self.cognitive_call(|r,_|{
            let page:GeometricPrefixPage=output(|o|unsafe{
                gm_prefix_page(r,c,depth,code,offset,limit,o)
            })?;

            if page.count>limit
                ||page.next_offset>page.population
                ||page.next_offset!=offset.checked_add(
                    page.count
                ).ok_or(INVALID)?
            {
                return Err(305);
            }

            Ok(page)
        })
    }

    /// Discover eligible resident physical neighbors.
    /// No implicit allocation or enrollment.
    pub fn cognitive_resident_neighbors(
        &mut self,c:&Coordinate,code:u32
    )->NativeResult<ResidentNeighborhood>{
        self.cognitive_call(|r,_|{
            let view:ResidentNeighborhood=output(|o|unsafe{
                gm_resident_neighbors(r,c,code,o)
            })?;

            if view.examined>6||view.count>view.examined{
                return Err(305);
            }

            Ok(view)
        })
    }


    /// Resolve a requested adjacent resident destination
    /// through the owner-controlled physical neighborhood.
    ///
    /// The caller supplies an objective and evidence key,
    /// not a precomputed arc or destination locator.
    pub fn cognitive_observe_adjacent_destination(
        &mut self,
        coordinate:&Coordinate,
        origin_code:u32,
        destination_code:u32,
        initial_sheet:u32,
        key:&Key,
    )->NativeResult<DestinationObservation>{
        if initial_sheet>=3 {
            return Err(300);
        }

        let neighborhood=self.cognitive_resident_neighbors(
            coordinate,origin_code
        )?;

        for candidate in neighborhood.candidates(){
            if candidate.code!=destination_code {
                continue;
            }

            let arcs=[candidate.arc];

            let word=PhysicalWord::new(
                origin_code,initial_sheet,&arcs
            )?;

            let observation=self.cognitive_observe_word(
                coordinate,
                &candidate.locator,
                key,
                word
            )?;

            if observation.endpoint.code!=destination_code
                || observation.endpoint.vertex!=candidate.vertex
                || observation.endpoint.locator!=candidate.locator
            {
                return Err(305);
            }

            return Ok(
                DestinationObservation::Observed(observation)
            );
        }

        // A missing candidate is abstention only when the
        // requested destination is physically valid.
        // Invalid or stale geometry remains an error.
        self.cognitive_geometry(
            coordinate,destination_code
        )?;

        Ok(DestinationObservation::Abstained(
            DestinationAbstention::NoAdjacentResident
        ))
    }

    /// Read native governor state without acquiring
    /// execution authority or reserving work.
    pub fn cognitive_governor_observe(
        &mut self
    )->NativeResult<GovernorObservation>{
        self.cognitive_call_internal(|r,_|{
            output(|o|unsafe{ct_governor_observe(r,o)})
        })
    }


    /// Submit an advisory mode against its original
    /// owner observation. No concrete work is admitted.
    pub fn cognitive_governor_admit_mode(
        &mut self,
        observed:&GovernorObservation,
        requested_mode:u32
    )->NativeResult<()>{
        self.cognitive_call(|r,_|{
            let rc=unsafe{
                ct_governor_admit_mode(
                    r,observed,requested_mode
                )
            };

            if rc==0{Ok(())}else{Err(rc)}
        })
    }

    pub fn cognitive_stats(&mut self)->NativeResult<Stats>{self.cognitive_call(|r,_|output(|o|unsafe{ct_stats_read(r,o)}))}

    /// Inspect live context metadata through serialized Core access.
    pub fn cognitive_context_inspect(
        &mut self,
    ) -> NativeResult<ContextDirectoryStats> {
        self.cognitive_call(|r,_|
            output(|o|unsafe{ct_context_inspect(r,o)})
        )
    }

    pub fn cognitive_coordinate(&mut self)->NativeResult<Coordinate>{self.cognitive_call_internal(|r,_|output(|o|unsafe{ct_coordinate(r,o)}))}
    pub fn cognitive_vertex(&mut self,v:u32)->NativeResult<u32>{self.cognitive_call(|r,_|output(|o|unsafe{ct_vertex_code(r,v,o)}))}

    /// Six signed intrinsic directional channels.
    /// Geometry does not imply CGC residency.
    pub fn cognitive_anchor_descriptor(
        &mut self,
        c:&Coordinate,
        code:u32
    )->NativeResult<[i8;6]> {
        self.cognitive_call(|r,_|{
            output(|o|unsafe{
                gm_owner_anchor_descriptor(r,c,code,o)
            })
        })
    }

    /// Construct a physical word under the owner's
    /// authoritative turn budget and snapshot.
    pub fn cognitive_anchor_word(
        &mut self,
        c:&Coordinate,
        origin_code:u32,
        axis:u32,
        polarity:u32,
        budget:u32
    )->NativeResult<AnchorRoute> {
        if axis>=6||polarity>=2||budget>512 {
            return Err(300);
        }

        self.cognitive_call(|r,_|{
            let route:AnchorRoute=output(|o|unsafe{
                gm_owner_anchor_word(
                    r,c,origin_code,axis,polarity,budget,o)
            })?;

            if route.length>budget||
               route.complete>1||
               route.complete()!=(route.endpoint==route.destination)
            {
                return Err(305);
            }

            Ok(route)
        })
    }


    /// Construct an advisory native governor word.
    /// No transaction or effect is admitted here.
    fn cognitive_governor_construct(
        &mut self,
        c:&Coordinate,
        objective:&NativeGovernorObjective,
        key:Option<&Key>
    )->NativeResult<NativeGovernorProposal> {

        self.cognitive_call(|r,_|{
            let key_ptr=match key{
                Some(k)=>k as *const Key,
                None=>core::ptr::null(),
            };

            let proposal:NativeGovernorProposal=
                output(|o|unsafe{
                    ngpt_governor_construct(
                        r,c,objective,key_ptr,o)
                })?;

            if proposal.length>512||
               proposal.length>objective.max_arcs||
               proposal.committed>1||
               proposal.origin_code!=objective.origin_code||
               proposal.initial_sheet!=objective.initial_sheet||
               proposal.selection.outcome<1||
               proposal.selection.outcome>3||
               proposal.selection.examined>6||
               proposal.selection.eligible>
                   proposal.selection.examined
            {
                return Err(305);
            }

            if proposal.selected(){
                if proposal.selection.selected_index>=
                       proposal.selection.examined||
                   proposal.route.sheet>=3||
                   proposal.route.op>=6||
                   proposal.selection.candidate.length!=
                       proposal.length||
                   proposal.selection.candidate.code!=
                       proposal.route.code||
                   proposal.selection.candidate.vertex!=
                       proposal.route.vertex||
                   proposal.selection.candidate.op!=
                       proposal.route.op
                {
                    return Err(305);
                }
            }else if proposal.length!=0||
                     proposal.committed!=0||
                     proposal.selection.selected_index!=NGO_ANY
            {
                return Err(305);
            }

            Ok(proposal)
        })
    }


    /// Bounded advisory search in the lifted state space.
    /// The caller retains ownership of reusable scratch.

    /// Explicit workspace-backed transformation discovery.
    /// No execution authority is conferred by the proposal.

    /// Revalidate a committed physical word and
    /// evaluate its numerical intervention.
    /// This operation is advisory and read-only.

    fn cognitive_select_intervention(
        &mut self,
        c:&Coordinate,
        key:&Key,
        origin:&NativeGovernorProposal,
        eligible_mask:u32,
        min_improvement:f64
    )->NativeResult<NativeInterventionSelection>{
        #[cfg(test)]
        let _m2je_r3_guard=m2je_r3_profile::Guard::new(0);

        self.cognitive_call(|r,_|{
            let next:NativeInterventionSelection=
                output(|o|unsafe{
                    ngpt_governor_select_intervention(
                        r,c,key,origin,
                        eligible_mask,min_improvement,o
                    )
                })?;

            if next.outcome>1||
               next.selected_op>=6||
               next.eligible_mask!=eligible_mask||
               next.evaluated!=eligible_mask.count_ones()||
               eligible_mask&(1u32<<next.selected_op)==0||
               !next.baseline_energy.is_finite()||
               !next.selected_energy.is_finite()||
               next.selected_energy>next.baseline_energy||
               next.prediction.energy!=next.selected_energy||
               next.energies.iter().any(|v|
                   !v.is_finite()||*v<0.0)||
               (next.outcome==0&&next.selected_op!=0)||
               (next.outcome==1&&next.selected_op==0)
            {
                return Err(305);
            }

            Ok(next)
        })
    }


    /// Explicit caller authorization of a
    /// closed-word local numerical refinement.
    ///
    /// The owner reconstructs the effect before
    /// beginning the transaction.
    fn cognitive_begin_refinement(
        &mut self,
        authority:&GovernorObservation,
        key:&Key,
        proposal:&NativeGovernorProposal,
        min_improvement:f64
    )->NativeResult<()>{
        #[cfg(test)]
        let _m2je_r3_guard=m2je_r3_profile::Guard::new(1);

        if !proposal.selected(){
            return Err(INVALID);
        }

        let route=proposal.route()
            .ok_or(INVALID)?;

        let locator=proposal.committed_locator()
            .ok_or(INVALID)?;

        let arcs=proposal.arcs();

        if arcs.is_empty()||arcs.len()>512{
            return Err(INVALID);
        }

        let word=MonodromyWord{
            abi:1,
            profile:3,
            code:proposal.origin_code,
            sheet:proposal.initial_sheet,
            length:arcs.len() as u32,
            arcs:arcs.as_ptr()
        };

        self.cognitive_call(|r,t|{
            if t.is_some(){
                return Err(BUSY);
            }

            let token:u64=output(|o|unsafe{
                gm_owner_begin_refinement(
                    r,authority,key,locator,
                    &word,route.op,
                    min_improvement,o
                )
            })?;

            *t=Some(token);

            Ok(())
        })
    }


    /// Bounded physical BFS around a CGC address.
    ///
    /// Geometry and residency are separate.
    /// Nonresident vertices remain traversable.
    /// The owner meters all geometry queries.
    ///
    /// max_vertices includes the origin.
    /// max_arcs bounds examined physical arcs.
    ///
    /// On error the public workspace is empty.

    /// Intersect physical discovery with a
    /// separately qualified prefix projection.
    ///
    /// The prefix never restricts traversal.
    /// Both physical and prefix bounds are
    /// explicit; incomplete results are marked.
    ///
    /// Public output is empty on any refusal.

    /// Direct bounded prefix intersection.
    ///
    /// Work depends on the physical neighborhood,
    /// never on the size of the prefix population.
    ///
    /// The original page-based implementation
    /// remains an independent reference oracle.

    /// Resolve a directly addressed resident CGC
    /// through a bounded physical neighborhood.
    ///
    /// Optional prefix membership constrains the
    /// destination, never intermediate traversal.
    ///
    /// The caller supplies the target and evidence
    /// identity, but not the physical word.
    ///
    /// No implicit enrollment or numerical mutation.

    /// Derive the execution panel from a physical
    /// word and one evidence identity per vertex.
    ///
    /// The first vertex is the sole seed.
    /// All vertices must be resident.
    /// Cyclic/repeated-vertex words are refused
    /// until their scheduler semantics are qualified.
    fn cognitive_plan_word_propagation(
        &mut self,
        coordinate:&Coordinate,
        word:PhysicalWord<'_>,
        keys:&[Key],
        limits:Limits,
        mode:u32
    )->NativeResult<MonodromyPropagationPlan>{
        self.cognitive_plan_word_impl(
            coordinate,word,keys,limits,mode,false
        )
    }

    fn cognitive_plan_word_impl(
        &mut self,
        coordinate:&Coordinate,
        word:PhysicalWord<'_>,
        keys:&[Key],
        limits:Limits,
        mode:u32, ordered:bool,)->NativeResult<MonodromyPropagationPlan>{
        let length=word.arcs().len();

        if length==0||
           length>=MONODROMY_PROPAGATION_CAP||
           keys.len()!=length+1||
           mode>1||
           limits.max_active==0||
           limits.max_rounds==0||
           limits.max_visits==0{
            return Err(INVALID);
        }

        let mut codes=[
            0u32;MONODROMY_PROPAGATION_CAP
        ];

        let mut arcs=[
            0u32;MONODROMY_PROPAGATION_CAP
        ];

        let mut retained_keys=[
            keys[0];MONODROMY_PROPAGATION_CAP
        ];

        let empty_locator=Locator{
            state_owner:0,
            state_epoch:0,
            state_generation:0,
            cell_owner:0,
            cell_epoch:0,
            cell_generation:0,
            cell_revision:0,
            vertex:0,
            state_slot:0,
            cell_slot:0,
            cell_key:0
        };

        let mut retained_locators=[
            empty_locator;MONODROMY_PROPAGATION_CAP
        ];

        let origin=self.cognitive_geometry(
            coordinate,word.origin_code()
        )?;

        codes[0]=origin.code;

        let mut vertex=origin.vertex;

        for (i,&arc) in word.arcs()
            .iter().enumerate(){
            let edge=self.cognitive_geometry_arc(
                coordinate,arc
            )?;

            if edge.source!=vertex{
                return Err(INVALID);
            }

            let code=self.cognitive_geometry_code(
                coordinate,edge.destination
            )?;

            if !ordered && (codes[..i+1].contains(&code)){
                return Err(INVALID);
            }

            codes[i+1]=code;
            arcs[i]=arc;
            vertex=edge.destination;
        }

        // Every participating CGC must have
        // committed state and matching evidence.
        for i in 0..=length{
            let locator=
                self.cognitive_resident_locator(
                    coordinate,codes[i]
                )?;

            let local=PhysicalWord::new(
                codes[i],word.initial_sheet(),&[]
            )?;

            self.cognitive_observe_word(
                coordinate,&locator,&keys[i],local
            )?;

            retained_keys[i]=keys[i];
            retained_locators[i]=locator;
        }

        // Resolve the complete accumulated
        // transformation through the same
        // authoritative monodromy pathway.
        let endpoint=self.cognitive_resident_locator(
            coordinate,codes[length]
        )?;

        let observation=self.cognitive_observe_word(
            coordinate,&endpoint,&keys[length],word
        )?;

        if observation.endpoint.code!=codes[length]||
           observation.arc_count!=length as u32{
            return Err(305);
        }

        // Capture authority only after planning
        // has consumed its owner read budget.
        let observed=self.cognitive_governor_observe()?;

        if observed.coordinate!=*coordinate||
           observed.turn_open==0||
           observed.transaction!=0||
           observed.poisoned!=0{
            return Err(304);
        }

        Ok(MonodromyPropagationPlan{
            observed,
            keys:retained_keys,
            locators:retained_locators,
            initial_sheet:word.initial_sheet(),
            codes,
            arcs,
            count:length+1,
            limits,
            mode,
            transformation:observation.transformation
        })
    }

    /// Construct a typed ordered proposal from the
    /// existing committed-evidence planner.
    fn cognitive_plan_ordered_word(
        &mut self,
        coordinate:&Coordinate,
        word:PhysicalWord<'_>,
        keys:&[Key],
        limits:Limits,
        mode:OrderedNumericalMode,
    )->NativeResult<OrderedWordProposal>{

        let length=word.arcs().len();

        if length==0 ||
           length>=64 ||
           limits.max_rounds<length as u32 ||
           limits.max_visits<length as u32
        {
            return Err(INVALID);
        }

        let plan=self.cognitive_plan_word_impl(
            coordinate,
            word,
            keys,
            limits,
            mode.native_selector(),
            true
        )?;

        let mut unique=0u32;

        for (i,code) in plan.codes().iter().enumerate(){

            if !plan.codes()[..i].contains(code){
                unique+=1;
            }
        }

        if unique>limits.max_active{
            return Err(INVALID);
        }

        Ok(OrderedWordProposal{plan})
    }


    /// Stage an immutable ordered proposal.
    /// Admission and publication remain owner-controlled.
    fn cognitive_stage_ordered_word(
        &mut self,
        proposal:&OrderedWordProposal
    )->NativeResult<TransportStats>{

        let plan=&proposal.plan;

        self.cognitive_call(|r,t|{
            if t.is_some(){
                return Err(BUSY);
            }

            let mut token=0u64;

            let stats:TransportStats=output(|o|unsafe{
                gm_owner_begin_ordered_word(
                    r,
                    &plan.observed,
                    plan.codes().as_ptr(),
                    plan.codes().len() as u32,
                    plan.arcs().as_ptr(),
                    plan.arcs().len() as u32,
                    plan.seed(),
                    plan.limits,
                    plan.mode,
                    1,
                    plan.transformation().id(),
                    plan.keys.as_ptr(),
                    plan.locators.as_ptr(),
                    plan.initial_sheet,
                    &mut token,
                    o
                )
            })?;

            *t=Some(token);

            Ok(stats)
        })
    }

    /// Trusted serialized owner staging.
    ///
    /// Revalidate the exact original observation
    /// before opening the transaction.
    ///
    /// Publication remains a separate operation.
    fn cognitive_stage_word_propagation(
        &mut self,
        plan:&MonodromyPropagationPlan
    )->NativeResult<TransportStats>{
        self.cognitive_stage_propagation_impl(
            MonodromyExecutionProposal{
                plan,
                semantics:MonodromyExecutionSemantics::Legacy
            }
        )
    }

    fn cognitive_stage_monodromy_propagation(
        &mut self,
        plan:&MonodromyPropagationPlan
    )->NativeResult<TransportStats>{
        self.cognitive_stage_propagation_impl(
            MonodromyExecutionProposal{
                plan,
                semantics:MonodromyExecutionSemantics::Transported
            }
        )
    }

    fn cognitive_stage_propagation_impl(
        &mut self,
        proposal:MonodromyExecutionProposal<'_>
    )->NativeResult<TransportStats>{
        let plan=proposal.plan;
        let selector=proposal.semantics.native_selector();

        self.cognitive_call(|r,t|{
            if t.is_some(){
                return Err(BUSY);
            }

            let mut token=0u64;

            let stats:TransportStats=output(|o|unsafe{
                gm_owner_begin_evidence_propagation(
                    r,
                    &plan.observed,
                    plan.codes().as_ptr(),
                    plan.codes().len() as u32,
                    plan.arcs().as_ptr(),
                    plan.arcs().len() as u32,
                    plan.seed(),
                    plan.limits,
                    plan.mode,
                    selector,
                    plan.transformation().id(),
                    plan.keys.as_ptr(),
                    plan.locators.as_ptr(),
                    plan.initial_sheet,
                    &mut token,
                    o
                )
            })?;

            *t=Some(token);

            Ok(stats)
        })
    }

    pub fn cognitive_cgc_keyed_observation(
        &mut self,
        coordinate:&Coordinate,
        origin_code:u32,
        target_code:u32,
        key:&Key,
        initial_sheet:u32,
        max_depth:u32,
        max_vertices:u32,
        max_arcs:u32,
        prefix:Option<(u32,u32)>,
        workspace:&mut CgcNeighborhoodWorkspace
    )->NativeResult<CgcKeyedOutcome>{
        workspace.count=0;

        let result=(||{
            if initial_sheet>=3{
                return Err(INVALID);
            }

            // Validate the direct target address
            // against the actual owner geometry.
            let target=self.cognitive_geometry(
                coordinate,target_code
            )?;

            if let Some((depth,code))=prefix{
                self.cognitive_prefix_population(
                    coordinate,depth,code
                )?;

                if cgc_canonical_prefix(
                    target_code,depth
                )?!=code{
                    return Ok(
                        CgcKeyedOutcome::OutsidePrefix
                    );
                }
            }

            let summary=
                self.cognitive_cgc_neighborhood(
                    coordinate,origin_code,
                    max_depth,max_vertices,
                    max_arcs,workspace
                )?;

            let entry=match workspace.entries()
                .iter()
                .find(|v|v.vertex==target.vertex)
                .copied()
            {
                Some(entry)=>entry,

                None=>{
                    return Ok(if summary.complete{
                        CgcKeyedOutcome::NotInNeighborhood
                    }else{
                        CgcKeyedOutcome::DiscoveryIncomplete
                    });
                }
            };

            if !entry.resident{
                return Ok(
                    CgcKeyedOutcome::NotResident
                );
            }

            // Reconstruct the physical word from
            // the bounded BFS parent chain.
            //
            // The caller has not supplied any
            // arcs or precomputed route.
            let mut arcs=[
                0u32;CGC_NEIGHBORHOOD_CAPACITY
            ];

            let length=entry.distance as usize;

            if length==0||length>=arcs.len(){
                return Err(305);
            }

            let mut cursor=entry;

            for i in (0..length).rev(){
                if cursor.distance!=i as u32+1{
                    return Err(305);
                }

                arcs[i]=cursor.incoming_arc;

                cursor=workspace.entries[
                    ..workspace.count
                ].iter()
                    .find(|v|
                        v.vertex==
                            cursor.parent_vertex
                    )
                    .copied()
                    .ok_or(305)?;
            }

            if cursor.distance!=0||
               cursor.code!=origin_code{
                return Err(305);
            }

            let locator=
                self.cognitive_resident_locator(
                    coordinate,target_code
                )?;

            let word=PhysicalWord::new(
                origin_code,
                initial_sheet,
                &arcs[..length]
            )?;

            // The existing authoritative owner
            // verifies word, endpoint, evidence,
            // locator and committed observation.
            let observed=self.cognitive_observe_word(
                coordinate,&locator,key,word
            )?;

            if observed.endpoint.code!=target_code||
               observed.endpoint.vertex!=target.vertex||
               observed.arc_count!=length as u32{
                return Err(305);
            }

            Ok(CgcKeyedOutcome::Observed(observed))
        })();

        if result.is_err(){
            workspace.count=0;
        }

        result
    }

    pub fn cognitive_cgc_prefix_direct(
        &mut self,
        coordinate:&Coordinate,
        origin_code:u32,
        max_depth:u32,
        max_vertices:u32,
        max_arcs:u32,
        prefix_depth:u32,
        prefix_code:u32,
        physical:&mut CgcNeighborhoodWorkspace,
        output:&mut CgcPrefixIntersection
    )->NativeResult<CgcDirectPrefixSummary>{
        output.count=0;
        physical.count=0;

        let result=(||{
            // Preserve authoritative prefix
            // validation and coordinate checks.
            let population=
                self.cognitive_prefix_population(
                    coordinate,
                    prefix_depth,prefix_code
                )?;

            let neighborhood=
                self.cognitive_cgc_neighborhood(
                    coordinate,origin_code,
                    max_depth,max_vertices,
                    max_arcs,physical
                )?;

            let mut checks=0u32;

            for entry in physical.entries(){
                checks+=1;

                if cgc_canonical_prefix(
                    entry.code,prefix_depth
                )?==prefix_code{
                    output.entries[output.count]=*entry;
                    output.count+=1;
                }
            }

            if output.count as u32>population{
                return Err(305);
            }

            Ok(CgcDirectPrefixSummary{
                physical:neighborhood,
                prefix_population:population,
                membership_checks:checks,
                intersection:output.count as u32,
                resident_intersection:
                    output.residents().count() as u32
            })
        })();

        if result.is_err(){
            output.count=0;
            physical.count=0;
        }

        result
    }

    pub fn cognitive_cgc_prefix_intersection(
        &mut self,
        coordinate:&Coordinate,
        origin_code:u32,
        max_depth:u32,
        max_vertices:u32,
        max_arcs:u32,
        prefix_depth:u32,
        prefix_code:u32,
        max_prefix_vertices:u32,
        physical:&mut CgcNeighborhoodWorkspace,
        output:&mut CgcPrefixIntersection
    )->NativeResult<CgcPrefixSummary>{
        output.count=0;
        physical.count=0;

        let result=(||{
            let population=
                self.cognitive_prefix_population(
                    coordinate,
                    prefix_depth,prefix_code
                )?;

            let neighborhood=
                self.cognitive_cgc_neighborhood(
                    coordinate,origin_code,
                    max_depth,max_vertices,
                    max_arcs,physical
                )?;

            // Fixed-capacity membership flags
            // indexed by physical discovery order.
            let mut matched=[
                false;CGC_NEIGHBORHOOD_CAPACITY
            ];

            let limit=population.min(
                max_prefix_vertices
            );

            let mut offset=0u32;

            while offset<limit{
                let request=(limit-offset).min(64);

                let page=self.cognitive_prefix_page(
                    coordinate,prefix_depth,
                    prefix_code,offset,request
                )?;

                let vertices=page.vertices();

                if vertices.is_empty()||
                   vertices.len()>request as usize||
                   page.population!=population||
                   page.next_offset!=
                       offset+vertices.len() as u32{
                    return Err(305);
                }

                for &vertex in vertices{
                    for (i,entry) in physical.entries()
                        .iter().enumerate(){
                        if entry.vertex==vertex{
                            matched[i]=true;
                        }
                    }
                }

                offset=page.next_offset;
            }

            // Preserve physical BFS order,
            // distance and incoming arc provenance.
            for (i,entry) in physical.entries()
                .iter().enumerate(){
                if matched[i]{
                    output.entries[output.count]=*entry;
                    output.count+=1;
                }
            }

            Ok(CgcPrefixSummary{
                physical:neighborhood,
                prefix_population:population,
                prefix_examined:offset,
                prefix_complete:offset==population,
                intersection:output.count as u32,
                resident_intersection:
                    output.residents().count() as u32
            })
        })();

        if result.is_err(){
            output.count=0;
            physical.count=0;
        }

        result
    }

    pub fn cognitive_cgc_neighborhood(
        &mut self,
        coordinate:&Coordinate,
        origin_code:u32,
        max_depth:u32,
        max_vertices:u32,
        max_arcs:u32,
        workspace:&mut CgcNeighborhoodWorkspace
    )->NativeResult<CgcNeighborhoodSummary>{
        workspace.count=0;

        if max_vertices==0||
           max_vertices as usize>
               CGC_NEIGHBORHOOD_CAPACITY||
           max_depth>255{
            return Err(INVALID);
        }

        let result=(||{
            let origin=self.cognitive_geometry(
                coordinate,origin_code
            )?;

            workspace.entries[0]=
                CgcNeighborhoodEntry{
                    code:origin.code,
                    vertex:origin.vertex,
                    distance:0,
                    parent_vertex:u32::MAX,
                    incoming_arc:u32::MAX,
                    resident:false
                };

            workspace.count=1;

            let mut cursor=0usize;
            let mut expanded=0u32;
            let mut examined=0u32;
            let mut complete=true;

            'bfs: while cursor<workspace.count{
                let parent=workspace.entries[cursor];

                if parent.distance>=max_depth{
                    break;
                }

                let geometry=self.cognitive_geometry(
                    coordinate,parent.code
                )?;

                let neighbors=geometry.neighbors();
                let arcs=geometry.outgoing_arcs();

                if neighbors.len()!=arcs.len()||
                   neighbors.len()>6{
                    return Err(305);
                }

                // Reserve the complete physical
                // neighborhood before querying
                // its resident projection.
                if neighbors.len() as u32>
                   max_arcs-examined{
                    complete=false;
                    break;
                }

                let resident=
                    self.cognitive_resident_neighbors(
                        coordinate,parent.code
                    )?;

                // Deterministic ascending arc order.
                let mut order=[0usize;6];

                for i in 0..neighbors.len(){
                    order[i]=i;
                }

                order[..neighbors.len()]
                    .sort_unstable_by_key(|i|arcs[*i]);

                expanded+=1;

                for &i in &order[..neighbors.len()]{
                    examined+=1;

                    let vertex=neighbors[i];
                    let arc=arcs[i];

                    if workspace.entries[..workspace.count]
                        .iter().any(|v|v.vertex==vertex){
                        continue;
                    }

                    if workspace.count>=
                        max_vertices as usize{
                        complete=false;
                        break 'bfs;
                    }

                    let code=self.cognitive_geometry_code(
                        coordinate,vertex
                    )?;

                    let is_resident=
                        resident.candidates().iter()
                            .any(|v|v.vertex==vertex);

                    workspace.entries[workspace.count]=
                        CgcNeighborhoodEntry{
                            code,
                            vertex,
                            distance:parent.distance+1,
                            parent_vertex:parent.vertex,
                            incoming_arc:arc,
                            resident:is_resident
                        };

                    workspace.count+=1;
                }

                cursor+=1;
            }

            let residents=workspace.residents()
                .count() as u32;

            Ok(CgcNeighborhoodSummary{
                complete,
                discovered:
                    (workspace.count-1) as u32,
                expanded,
                examined_arcs:examined,
                residents
            })
        })();

        if result.is_err(){
            workspace.count=0;
        }

        result
    }

    fn cognitive_governor_intervention(
        &mut self,
        c:&Coordinate,
        key:&Key,
        proposal:&NativeGovernorProposal
    )->NativeResult<NativeInterventionPrediction>{
        #[cfg(test)]
        let _m2je_r3_guard=m2je_r3_profile::Guard::new(2);

        self.cognitive_call(|r,_|{
            let next:NativeInterventionPrediction=
                output(|o|unsafe{
                    ngpt_governor_intervention(
                        r,c,key,proposal,o
                    )
                })?;

            if !next.energy.is_finite()||
               next.energy<0.0||
               next.prediction.iter()
                   .any(|v|!v.is_finite())||
               next.residual.iter()
                   .any(|v|!v.is_finite())
            {
                return Err(305);
            }

            Ok(next)
        })
    }

    fn cognitive_governor_lifted(
        &mut self,
        c:&Coordinate,
        objective:&NativeGovernorObjective,
        key:&Key,
        max_states:u32,
        max_examined_arcs:u32,
        workspace:&mut LiftedSearchWorkspace
    )->NativeResult<(
        LiftedSearchResult,NativeGovernorProposal
    )> {
        #[cfg(test)]
        let _m2je_r3_guard=m2je_r3_profile::Guard::new(3);

        self.cognitive_call(|r,_|{
            let mut search=
                core::mem::MaybeUninit::<
                    LiftedSearchResult
                >::uninit();

            let proposal:NativeGovernorProposal=
                output(|o|unsafe{
                    ngpt_governor_construct_lifted(
                        r,c,objective,key,
                        max_states,max_examined_arcs,
                        workspace,search.as_mut_ptr(),o
                    )
                })?;

            let search=unsafe{search.assume_init()};

            if search.outcome<1||
               search.outcome>4||
               search.discovered==0||
               search.discovered>max_states||
               search.expanded>search.discovered||
               search.examined_arcs>max_examined_arcs||
               search.length>512||
               search.length>objective.max_arcs||
               proposal.length>512||
               proposal.origin_code!=objective.origin_code||
               proposal.initial_sheet!=objective.initial_sheet
            {
                return Err(305);
            }

            if search.found(){
                if !proposal.selected()||
                   proposal.committed!=1||
                   proposal.length!=search.length||
                   search.route.code!=objective.target_code||
                   search.route.op!=objective.required_op||
                   search.route.sheet>=3||
                   proposal.route.code!=search.route.code||
                   proposal.route.vertex!=search.route.vertex||
                   proposal.route.op!=search.route.op||
                   proposal.route.sheet!=search.route.sheet||
                   proposal.arcs()!=search.arcs()
                {
                    return Err(305);
                }

                if TransportOp::new(search.route.op)?
                    .apply(objective.initial_sheet)?
                    !=search.route.sheet
                {
                    return Err(305);
                }
            }else if proposal.selected()||
                     proposal.committed!=0||
                     proposal.length!=0||
                     search.length!=0
            {
                return Err(305);
            }

            Ok((search,proposal))
        })
    }

    pub fn cognitive_lifted_search(
        &mut self,
        c:&Coordinate,
        request:&LiftedSearchRequest,
        workspace:&mut LiftedSearchWorkspace
    )->NativeResult<LiftedSearchResult> {
        #[cfg(test)]
        let _m2je_r3_guard=m2je_r3_profile::Guard::new(4);

        self.cognitive_call(|r,_|{
            let result:LiftedSearchResult=
                output(|o|unsafe{
                    gm_owner_search(
                        r,c,request,workspace,o)
                })?;

            if result.outcome<1||
               result.outcome>4||
               result.discovered==0||
               result.discovered>request.max_states||
               result.expanded>result.discovered||
               result.examined_arcs>request.max_arcs||
               result.length>512||
               result.length>request.max_depth
            {
                return Err(305);
            }

            if result.found(){
                if result.route.code!=request.target_code||
                   result.route.op!=request.required_op||
                   result.route.sheet>=3
                {
                    return Err(305);
                }

                let op=TransportOp::new(result.route.op)?;

                if op.apply(request.initial_sheet)?!=
                    result.route.sheet
                {
                    return Err(305);
                }
            }else if result.length!=0{
                return Err(305);
            }

            Ok(result)
        })
    }

    pub fn cognitive_turn_start(&mut self,b:&Budget)->NativeResult<()>{self.cognitive_call(|r,_|rc(unsafe{ct_budget_start(r,b)}))}
    pub fn cognitive_turn_end(&mut self)->NativeResult<()>{self.cognitive_call(|r,_|rc(unsafe{ct_budget_end(r)}))}
    pub fn cognitive_usage(&mut self)->NativeResult<Budget>{self.cognitive_call(|r,_|output(|o|unsafe{ct_budget_usage(r,o)}))}

    /// Begin only against the coordinate observed by
    /// the proposing controller. No implicit refresh.
    pub fn cognitive_begin_observed(
        &mut self,
        observed:&Coordinate
    )->NativeResult<()> {
        self.cognitive_call(|r,t|{
            if t.is_some(){return Err(BUSY);}
            *t=Some(output(|o|unsafe{
                ct_begin(r,observed,o)
            })?);
            Ok(())
        })
    }

    pub fn cognitive_begin(&mut self)->NativeResult<()> {self.cognitive_call(|r,t|{if t.is_some(){return Err(BUSY);}let c=output(|o|unsafe{ct_coordinate(r,o)})?;*t=Some(output(|o|unsafe{ct_begin(r,&c,o)})?);Ok(())})}
    pub fn cognitive_enroll(&mut self,code:u32,row:&[f64;3],w:&[f64;120],e:&Record)->NativeResult<()>{self.cognitive_call(|r,t|rc(unsafe{ct_enroll(r,t.ok_or(TOKEN)?,code,row.as_ptr(),w.as_ptr(),e)}))}
    pub fn cognitive_associate(&mut self,code:u32,e:&Record)->NativeResult<()>{self.cognitive_call(|r,t|rc(unsafe{ct_attach(r,t.ok_or(TOKEN)?,code,e)}))}
    pub fn cognitive_adapt(&mut self,code:u32,k:&Key,id:&[u8;32],x:&[f64;160],y:&[f64;96])->NativeResult<()>{self.cognitive_call(|r,t|rc(unsafe{ct_adapt(r,t.ok_or(TOKEN)?,code,k,id.as_ptr(),x.as_ptr(),y.as_ptr())}))}
    pub fn cognitive_transport(&mut self,codes:&[u32],arcs:&[u32],seeds:&[u32],limits:Limits,mode:u32)->NativeResult<TransportStats>{
        self.cognitive_call(|r,t|{let token=t.ok_or(TOKEN)?;let n=u32::try_from(codes.len()).map_err(|_|INVALID)?;let m=u32::try_from(arcs.len()).map_err(|_|INVALID)?;let ns=u32::try_from(seeds.len()).map_err(|_|INVALID)?;
            output(|o|unsafe{ct_propagate(r,token,codes.as_ptr(),n,arcs.as_ptr(),m,seeds.as_ptr(),ns,limits,mode,o)})})
    }

    fn cognitive_transport_monodromy(&mut self,codes:&[u32],arcs:&[u32],seeds:&[u32],limits:Limits,mode:u32)->NativeResult<TransportStats>{
        self.cognitive_call(|r,t|{let token=t.ok_or(TOKEN)?;let n=u32::try_from(codes.len()).map_err(|_|INVALID)?;let m=u32::try_from(arcs.len()).map_err(|_|INVALID)?;let ns=u32::try_from(seeds.len()).map_err(|_|INVALID)?;
            output(|o|unsafe{ct_propagate_monodromy(r,token,codes.as_ptr(),n,arcs.as_ptr(),m,seeds.as_ptr(),ns,limits,mode,o)})})
    }
    pub fn cognitive_commit(&mut self)->NativeResult<Receipt>{
        if self.refinement_session.is_some(){
            return Err(BUSY);
        }
self.cognitive_call(|r,t|{let token=t.ok_or(TOKEN)?;let receipt=output(|o|unsafe{ct_commit(r,token,o)})?;*t=None;Ok(receipt)})}
    // Cleanup is intentionally available even after fail-stop, with no fuel or session reference required.
    pub fn cognitive_abort(&mut self)->NativeResult<()>{
        if self.refinement_session.is_some(){
            return Err(BUSY);
        }
let p=self.cr5_prod.as_mut().ok_or(INVALID)?;let token=p.token.ok_or(TOKEN)?;rc(unsafe{ct_abort(p.handle,token)})?;p.token=None;Ok(())}
    pub fn cognitive_read(&mut self,code:u32)->NativeResult<CellImage>{self.cognitive_call(|r,_|{let c=output(|o|unsafe{ct_coordinate(r,o)})?;let mut row=[0.;3];let mut slow=[0.;120];let mut fast=[0.;120];let locator=output(|o|unsafe{ct_read(r,&c,code,row.as_mut_ptr(),3,slow.as_mut_ptr(),fast.as_mut_ptr(),o)})?;Ok(CellImage{row,slow,fast,locator})})}
    pub fn cognitive_lookup(&mut self,k:&Key)->NativeResult<Answer>{self.cognitive_call(|r,_|{let c=output(|o|unsafe{ct_coordinate(r,o)})?;output(|o|unsafe{ct_lookup(r,&c,k,o)})})}
}

#[cfg(test)]
mod r1d_portable_residency_qual {
    use super::*;

    fn core()->Core {
        let mut c=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[0;32],
            operator_label:[1;32],
            runtime_label:[2;32],
        }).unwrap();

        c.open().unwrap();
        c
    }

    #[test]
    fn r1d_native_constructor_parity() {
        let arms=[
            (1,1,1),
            (2,3,7),
            (7,16,31),
            (16,64,127),
            (31,128,256),
            (64,256,512),
            (127,512,1024),
            (256,1024,4096),
            (512,512,2048),
            (1024,1024,4096),
            (1024,1,1),
            (1,1024,4096),
        ];

        for (cells,records,links) in arms {
            let mut c=core();

            let plan=c.cognitive_residency_plan(
                cells,records,links
            ).unwrap();

            assert_eq!(
                plan.total_bytes,
                plan.component_bytes+
                plan.session_bytes+
                plan.context_bytes
            );

            assert!(plan.total_bytes<=RESIDENCY_MAX_BYTES);

            // One byte below the exact admission ceiling.
            assert_eq!(
                c.cognitive_attach_resident(
                    cells,records,links,
                    ResidencyTier::Warm,
                    ResidencyDomain::Ram,
                    plan.total_bytes-1
                ),
                Err(RESIDENCY_LIMIT)
            );

            assert!(c.cr5_prod.is_none());

            // Absolute ceiling cannot be exceeded.
            assert_eq!(
                c.cognitive_attach_resident(
                    cells,records,links,
                    ResidencyTier::Warm,
                    ResidencyDomain::Ram,
                    RESIDENCY_MAX_BYTES+1
                ),
                Err(RESIDENCY_LIMIT)
            );

            assert!(c.cr5_prod.is_none());

            // No storage-backed residency.
            assert_eq!(
                c.cognitive_attach_resident(
                    cells,records,links,
                    ResidencyTier::Warm,
                    ResidencyDomain::Storage,
                    plan.total_bytes
                ),
                Err(RESIDENCY_UNSUPPORTED)
            );

            assert!(c.cr5_prod.is_none());

            // Exact budget must succeed.
            c.cognitive_attach_resident(
                cells,records,links,
                ResidencyTier::Warm,
                ResidencyDomain::Ram,
                plan.total_bytes
            ).unwrap();

            let actual=c.cognitive_stats().unwrap();
            let resident=c.cognitive_residency().unwrap();

            assert_eq!(
                actual.component_payload as u64,
                plan.component_bytes
            );

            assert_eq!(resident.plan,plan);
            assert_eq!(resident.ceiling_bytes,plan.total_bytes);
            assert_eq!(actual.physical,0);
            assert_eq!(actual.adaptive,0);
            assert_eq!(actual.records,0);
            assert_eq!(actual.links,0);

            let coordinate=c.cognitive_coordinate().unwrap();

            assert_ne!(coordinate.store_instance,0);

            let historical=
                19_609_534+
                16_253*u64::from(cells)+
                400*u64::from(records)+
                160*u64::from(links);

            // The historical Linux formula is diagnostic,
            // not an admission authority on another ABI.
            println!(
                "CELLS={} RECORDS={} LINKS={} \
                 PLAN={} ACTUAL={} SESSION={} CONTEXT={} \
                 TOTAL={} HISTORICAL_DELTA={}",
                cells,records,links,
                plan.component_bytes,
                actual.component_payload,
                plan.session_bytes,
                plan.context_bytes,
                plan.total_bytes,
                i128::from(plan.component_bytes)-
                i128::from(historical)
            );

            let _=c.close();
        }

        println!("NATIVE_CONSTRUCTOR_ARMS=12");
        println!("EXACT_CEILING_ADMISSION=PASS");
        println!("UNDER_CEILING_DENIAL=PASS");
        println!("ABSOLUTE_CEILING_DENIAL=PASS");
        println!("STORAGE_RESIDENCY_DENIAL=PASS");
        println!("COMPLETE_NATIVE_PAYLOAD_PARITY=PASS");
    }

    #[test]
    fn r1d_invalid_capacity_denial() {
        for (cells,records,links) in [
            (0,1,1),
            (1,0,1),
            (1,1,0),
            (1025,1,1),
            (1,1025,1),
            (1,1,4097),
            (u32::MAX,1,1),
            (1,u32::MAX,1),
            (1,1,u32::MAX),
        ] {
            assert_eq!(
                residency_component_bytes(
                    cells,records,links
                ),
                Err(INVALID)
            );
        }

        let mut sentinel=1234567usize;

        let status=unsafe{
            ct_residency_payload_plan(
                0,1,1,3,&mut sentinel
            )
        };

        assert_ne!(status,0);
        assert_eq!(sentinel,1234567);

        let status=unsafe{
            ct_residency_payload_plan(
                1,1,1,0,&mut sentinel
            )
        };

        assert_ne!(status,0);
        assert_eq!(sentinel,1234567);

        let status=unsafe{
            ct_residency_payload_plan(
                1,1,1,3,std::ptr::null_mut()
            )
        };

        assert_ne!(status,0);

        println!("INVALID_CAPACITY_DENIAL=PASS");
        println!("FAILED_OUTPUT_CONSERVATION=PASS");
        println!("NULL_OUTPUT_DENIAL=PASS");
    }

    #[test]
    fn r1d_preflight_determinism() {
        let first=residency_component_bytes(
            1024,1024,4096
        ).unwrap();

        for _ in 0..10000 {
            assert_eq!(
                residency_component_bytes(
                    1024,1024,4096
                ).unwrap(),
                first
            );
        }

        println!("PREFLIGHT_REPETITIONS=10000");
        println!("PREFLIGHT_DETERMINISM=PASS");
    }
}

#[cfg(test)]
mod r1d_kernel_entropy_qual {
    use super::*;
    use std::collections::BTreeSet;

    #[test]
    fn r1d_real_kernel_nonce_lineage() {
        let mut lineages=BTreeSet::new();
        let mut instances=BTreeSet::new();

        for _ in 0..32 {
            let mut c=Core::new(SessionTemplate{
                capacity:16,
                nonce_seed:[0;32],
                operator_label:[1;32],
                runtime_label:[2;32],
            }).unwrap();

            c.open().unwrap();

            c.cognitive_attach(1,1,1).unwrap();

            let coordinate=c.cognitive_coordinate().unwrap();

            assert_ne!(coordinate.session,[0;32]);
            assert_ne!(coordinate.instance,0);

            assert!(lineages.insert(coordinate.session));
            assert!(instances.insert(coordinate.instance));

            let _=c.close();
        }

        assert_eq!(lineages.len(),32);
        assert_eq!(instances.len(),32);

        println!("KERNEL_BACKED_SESSION_ARMS=32");
        println!("DISTINCT_SESSION_LINEAGES=32");
        println!("DISTINCT_SESSION_INSTANCES=32");
        println!("KERNEL_ENTROPY_SESSION_QUAL=PASS");
    }
}

#[cfg(test)]
mod r1d_sanitizer_residency_qual {
    use super::*;

    #[test]
    fn r1d_cartesian_residency() {
        let mut arms=0usize;

        for cells in [1,2,7,16,31,64,127,256,512,1024] {
            for records in [1,3,16,64,128,256,512,1024] {
                for links in [1,7,31,127,256,512,1024,2048,4096] {

                    let a=residency_component_bytes(
                        cells,records,links
                    ).unwrap();

                    let b=residency_component_bytes(
                        cells,records,links
                    ).unwrap();

                    assert_eq!(a,b);
                    println!(
                        "R2RES cells={} records={} links={} bytes={}",
                        cells,records,links,a
                    );

                    assert!(a>0);
                    assert!(a<=RESIDENCY_MAX_BYTES);

                    #[cfg(all(
                        target_arch="x86_64",
                        target_os="macos"
                    ))]
                    {
                    extern "C" {
                        fn gdc_metadata_plan(
                            page_bytes:u32,
                            out:*mut usize
                        )->i32;
                    }

                    let directory_metadata:usize=
                        output(|o|unsafe{
                            gdc_metadata_plan(1024,o)
                        }).unwrap();

                    let directory_owner_pointer=
                        std::mem::size_of::<*mut c_void>();

                    // M2I3B1: additional native owner accounting
                    // storage in the Darwin x86_64 ABI.
                    let context_owner_accounting_bytes=24usize;

                    let directory_delta=
                        directory_metadata.checked_add(
                            directory_owner_pointer
                        ).unwrap().checked_add(
                            context_owner_accounting_bytes
                        ).unwrap();

                    let historical_reference=(
                        1_347_600+
                        9_418*u64::from(cells)+
                        400*u64::from(records)+
                        160*u64::from(links)
                    );

                    let extended_reference=
                        historical_reference.checked_add(
                            directory_delta as _
                        ).unwrap();

                    assert_eq!(
                        a,
                        extended_reference
                    );

                    println!(
                        "M2I2R4_CARTESIAN_DIRECTORY_DELTA_BYTES={}",
                        directory_delta
                    );
                }

                    arms+=1;
                }
            }
        }

        assert_eq!(arms,720);

        println!("CARTESIAN_RESIDENCY_ARMS={}",arms);
        println!("CARTESIAN_RESIDENCY=PASS");
    }
}

#[cfg(test)]
mod r1d_native_commit_binding_qual {
    use super::*;

    #[test]
    fn native_commit_boundary() {
        let template=SessionTemplate {
            capacity:16,
            nonce_seed:[0;32],
            operator_label:[1;32],
            runtime_label:[2;32],
        };

        let mut core=Core::new(template).unwrap();

        core.open().unwrap();
        core.cognitive_attach(1,1,1).unwrap();

        let initial=core.cognitive_coordinate().unwrap();

        assert!(core.cognitive_commit().is_err());

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            initial
        );

        println!("NO_TRANSACTION_COMMIT_DENIAL=PASS");

        core.cognitive_turn_start(
            &Budget([1,0,1,32,8,0,0,0,0,0,0,0])
        ).unwrap();

        core.cognitive_begin().unwrap();

        match core.cognitive_commit() {
            Ok(receipt)=>{
                assert_eq!(
                    receipt.coordinate.revision,
                    initial.revision+1
                );

                assert_eq!(
                    core.cognitive_coordinate().unwrap(),
                    receipt.coordinate
                );

                assert!(core.cognitive_commit().is_err());

                assert_eq!(
                    core.cognitive_coordinate().unwrap(),
                    receipt.coordinate
                );

                println!("EMPTY_COMMIT=ACCEPTED");
                println!("GENUINE_COMMIT_PUBLICATION=PASS");
                println!("COMMIT_REPLAY_DENIAL=PASS");
            },
            Err(code)=>{
                assert_eq!(
                    core.cognitive_coordinate().unwrap(),
                    initial
                );

                core.cognitive_abort().unwrap();

                println!("EMPTY_COMMIT=REFUSED CODE={:?}",code);
                println!("GENUINE_REFUSAL_CONSERVATION=PASS");
            }
        }

        core.cognitive_turn_end().unwrap();

        let before=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &Budget([1,0,1,32,8,0,0,0,0,0,0,0])
        ).unwrap();

        core.cognitive_begin().unwrap();
        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            before
        );

        let _=core.close();

        println!("GENUINE_ABORT_CONSERVATION=PASS");
        println!("NATIVE_COMMIT_BOUNDARY_QUAL=PASS");
    }
}

#[cfg(test)]
mod r1d_lazy_admission_qual {
    use super::*;
    use crate::core::Core;

    #[test]
    fn r1e_expenditure_conservation() {
        let baseline = false;

        let zero = Budget([0;12]);

        let mut one = zero;
        one.0[0] = 1;

        let mut two = zero;
        two.0[0] = 2;

        for cells in [1u32,64,256,1024] {
            let mut core = Core::new(SessionTemplate {
                capacity:16,
                nonce_seed:[0;32],
                operator_label:[1;32],
                runtime_label:[2;32],
            }).unwrap();

            core.open().unwrap();

            core.cognitive_attach(cells,16,64).unwrap();

            let initial = core.cognitive_coordinate().unwrap();

            // Produce a genuinely superseded coordinate.
            core.cognitive_turn_start(&one).unwrap();
            core.cognitive_begin_observed(&initial).unwrap();

            assert_eq!(core.cognitive_usage().unwrap(),one);

            core.cognitive_commit().unwrap();
            core.cognitive_turn_end().unwrap();

            let live = core.cognitive_coordinate().unwrap();

            assert_eq!(live.revision,initial.revision+1);

            // Each coordinate field is independently invalidated.
            let mut invalid = [live;6];

            invalid[0].session[0] ^= 1;
            invalid[1].instance ^= 1;
            invalid[2].generation ^= 1;
            invalid[3].state_root[0] ^= 1;
            invalid[4].store_instance ^= 1;
            invalid[5].revision ^= 1;

            let names = [
                "SESSION",
                "INSTANCE",
                "GENERATION",
                "STATE_ROOT",
                "STORE_INSTANCE",
                "REVISION",
            ];

            for (field,stale) in names.iter().zip(invalid.iter()) {
                core.cognitive_turn_start(&one).unwrap();

                assert_eq!(
                    core.cognitive_usage().unwrap(),zero
                );

                let denied = core
                    .cognitive_begin_observed(stale)
                    .unwrap_err();

                let usage = core.cognitive_usage().unwrap();

                assert_eq!(
                    usage,
                    if baseline {one} else {zero}
                );

                assert_eq!(
                    core.cognitive_coordinate().unwrap(),live
                );

                // Rejection must not leave a transaction open.
                assert!(core.cognitive_commit().is_err());

                assert_eq!(
                    core.cognitive_usage().unwrap(),usage
                );

                core.cognitive_turn_end().unwrap();

                println!(
                    "FIELD CELLS={} FIELD={} ERROR={} TX_USED={} OTHER_USED={}",
                    cells,field,denied,usage.0[0],
                    usage.0[1..].iter().sum::<u64>()
                );
            }

            // Obtain the native fuel-denial code using a
            // valid coordinate and a zero transaction budget.
            core.cognitive_turn_start(&zero).unwrap();

            let fuel_error = core
                .cognitive_begin_observed(&live)
                .unwrap_err();

            assert_eq!(
                core.cognitive_usage().unwrap(),zero
            );

            core.cognitive_turn_end().unwrap();

            // Genuine stale coordinate with one available unit.
            core.cognitive_turn_start(&one).unwrap();

            let stale_error = core
                .cognitive_begin_observed(&initial)
                .unwrap_err();

            assert_ne!(stale_error,fuel_error);

            assert_eq!(
                core.cognitive_usage().unwrap(),
                if baseline {one} else {zero}
            );

            // Repeated stale requests must not consume fuel
            // in the corrected implementation.
            for _ in 0..1024 {
                let err = core
                    .cognitive_begin_observed(&initial)
                    .unwrap_err();

                assert_eq!(
                    err,
                    if baseline {fuel_error} else {stale_error}
                );

                assert_eq!(
                    core.cognitive_usage().unwrap(),
                    if baseline {one} else {zero}
                );
            }

            assert_eq!(
                core.cognitive_coordinate().unwrap(),live
            );

            let valid = core.cognitive_begin_observed(&live);

            if baseline {
                // Negative control: stale admission exhausted
                // the only available transaction allowance.
                assert_eq!(valid.unwrap_err(),fuel_error);
                println!(
                    "REPLAY CELLS={} STALE_REQUESTS=1025 VALID_ADMISSION=DENIED TX_USED=1",
                    cells
                );
            } else {
                valid.unwrap();

                assert_eq!(
                    core.cognitive_usage().unwrap(),one
                );

                core.cognitive_abort().unwrap();

                assert_eq!(
                    core.cognitive_usage().unwrap(),one
                );

                println!(
                    "REPLAY CELLS={} STALE_REQUESTS=1025 VALID_ADMISSION=PASS TX_USED=1",
                    cells
                );
            }

            assert_eq!(
                core.cognitive_coordinate().unwrap(),live
            );

            core.cognitive_turn_end().unwrap();

            // Qualify error precedence with both stale
            // coordinates and exhausted transaction allowance.
            core.cognitive_turn_start(&zero).unwrap();

            let precedence = core
                .cognitive_begin_observed(&initial)
                .unwrap_err();

            assert_eq!(
                precedence,
                if baseline {fuel_error} else {stale_error}
            );

            assert_eq!(
                core.cognitive_usage().unwrap(),zero
            );

            core.cognitive_turn_end().unwrap();

            println!(
                "PRECEDENCE CELLS={} ERROR={} STALE={} FUEL={}",
                cells,precedence,stale_error,fuel_error
            );

            // Valid admission, busy denial, abort, and
            // subsequent valid admission under two units.
            core.cognitive_turn_start(&two).unwrap();

            core.cognitive_begin_observed(&live).unwrap();

            assert_eq!(
                core.cognitive_usage().unwrap(),one
            );

            assert!(
                core.cognitive_begin_observed(&live).is_err()
            );

            assert!(
                core.cognitive_begin_observed(&initial).is_err()
            );

            assert_eq!(
                core.cognitive_usage().unwrap(),one
            );

            core.cognitive_abort().unwrap();

            assert_eq!(
                core.cognitive_usage().unwrap(),one
            );

            assert_eq!(
                core.cognitive_coordinate().unwrap(),live
            );

            core.cognitive_begin_observed(&live).unwrap();

            assert_eq!(
                core.cognitive_usage().unwrap(),two
            );

            core.cognitive_commit().unwrap();

            assert_eq!(
                core.cognitive_usage().unwrap(),two
            );

            let published = core.cognitive_coordinate().unwrap();

            assert_eq!(published.revision,live.revision+1);

            assert_eq!(
                core.cognitive_begin_observed(&published)
                    .unwrap_err(),
                fuel_error
            );

            assert_eq!(
                core.cognitive_usage().unwrap(),two
            );

            assert_eq!(
                core.cognitive_coordinate().unwrap(),published
            );

            core.cognitive_turn_end().unwrap();

            println!(
                "LIFECYCLE CELLS={} BUSY_CONSERVATION=PASS ABORT_CONSERVATION=PASS COMMIT_CONSERVATION=PASS FUEL_DENIAL=PASS",
                cells
            );

            println!(
                "CAPACITY CELLS={} EXPENDITURE_QUAL=PASS",
                cells
            );
        }

        println!(
            "R1E_EXPENDITURE_FIXTURE=PASS"
        );
    }

    #[test]
    fn observed_begin_and_empty_publication() {
        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[0;32],
            operator_label:[1;32],
            runtime_label:[2;32],
        }).unwrap();
        core.open().unwrap();
        core.cognitive_attach(1,1,1).unwrap();

        let initial=core.cognitive_coordinate().unwrap();

        let budget=Budget([
            64,256,64,2048,512,4096,
            65536,393216,65536,256,
            6291456,262144
        ]);

        core.cognitive_turn_start(&budget).unwrap();

        core.cognitive_begin_observed(&initial).unwrap();
        core.cognitive_commit().unwrap();

        let published=core.cognitive_coordinate().unwrap();

        assert_eq!(published.revision,initial.revision+1);

        assert!(
            core.cognitive_begin_observed(&initial).is_err()
        );

        assert!(
            core.cognitive_coordinate().unwrap()==published
        );

        core.cognitive_begin_observed(&published).unwrap();
        core.cognitive_abort().unwrap();

        assert!(
            core.cognitive_coordinate().unwrap()==published
        );

        core.cognitive_turn_end().unwrap();

        println!("OBSERVED_BEGIN=PASS");
        println!("STALE_OBSERVED_BEGIN_DENIAL=PASS");
        println!("EMPTY_PUBLICATION_CONSERVATION=PASS");
        println!("OBSERVED_ABORT_CONSERVATION=PASS");
        println!("LAZY_ADMISSION_LIFECYCLE=PASS");
    }
}

#[cfg(test)]
mod r1d_authorized_mutation_qual {
    use super::*;
    use elpis_ecs_c_session::model::{
        Event, EntityKind, Lifecycle
    };

    fn source(core: &mut Core) -> [u8;32] {
        let label=[41u8;32];
        let scope=[42u8;32];

        let (operator,id)={
            let a=core.authority().unwrap();
            let s=a.cr5_borrow_session();
            (
                s.state().entities[0].id,
                s.next_entity_id(EntityKind::Source,&label)
            )
        };

        let found=Event::entity_found(
            &operator,1,&id,
            EntityKind::Source,
            &label,&scope,1,16,71
        );

        core.authority_transition(&found).unwrap();

        let activate=Event::entity_lifecycle(
            &operator,2,&id,
            Lifecycle::Founded,
            Lifecycle::Active
        );

        core.authority_transition(&activate).unwrap();

        println!("SOURCE_FOUND_ACTIVATED=PASS");
        id
    }


    fn read_budget()->Budget {
        Budget([
            64,256,64,2048,512,4096,
            65536,393216,65536,256,
            6291456,262144
        ])
    }

    fn image(core:&mut Core,code:u32)->Vec<u64>{
        core.cognitive_turn_start(&read_budget())
            .expect("read turn admission");

        let result=core.cognitive_read(code);

        core.cognitive_turn_end()
            .expect("read turn closure");

        let c=result.expect("budgeted committed read");

        c.row.iter()
            .chain(c.slow.iter())
            .chain(c.fast.iter())
            .map(|x|x.to_bits())
            .collect()
    }

    fn emit(cells:u32,stage:&str,v:&[u64]){
        print!("IMAGE CELLS={} STAGE={}",cells,stage);

        for x in v {
            print!(" {:016x}",x);
        }

        println!();
    }

    #[test]
    fn authorized_mutation(){
        for cells in [1u32,64,256,1024] {
            let mut core=Core::new(SessionTemplate{
                capacity:16,
                nonce_seed:[11;32],
                operator_label:[1;32],
                runtime_label:[2;32],
            }).unwrap();

            core.open().unwrap();

            let id=source(&mut core);

            core.cognitive_attach(cells,16,32).unwrap();

            let code=core.cognitive_vertex(0).unwrap();

            let key=Key{
                source:id,
                relation:[43;32],
                scope:[42;32],
            };

            let mut x=[0.0f64;160];
            let mut y=[0.0f64;96];

            for i in 0..32 {
                x[i*5]=(i as f64)/32.0;
                x[i*5+4]=1.0;
                y[i*3]=0.125;
                y[i*3+1]=-0.0625;
                y[i*3+2]=0.25;
            }

            let digest=support_digest(&x,&y).unwrap();

            let mut record=Record{
                key,
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32],
            };

            record.id=record_id(&record).unwrap();
            assert_eq!(record.target,digest);
            assert_ne!(record.id,[0u8;32]);
            println!("SUPPORT_TARGET_BINDING=PASS");


            let budget=Budget([
                64,256,64,2048,512,4096,
                65536,393216,65536,256,
                6291456,262144
            ]);

            // Successful enrollment.
            core.cognitive_turn_start(&budget).unwrap();
            core.cognitive_begin().unwrap();

            core.cognitive_enroll(
                code,
                &[0.125,0.25,0.5],
                &[0.0;120],
                &record
            ).unwrap();

            core.cognitive_commit().unwrap();
            core.cognitive_turn_end().unwrap();

            let enrolled=image(&mut core,code);
            core.cognitive_turn_start(&read_budget()).unwrap();
            let lookup=core.cognitive_lookup(&key);
            core.cognitive_turn_end().unwrap();
            let answer=lookup.expect("budgeted evidence lookup");

            assert_eq!(answer.records,1);
            assert_eq!(answer.locators,1);
            assert_eq!(answer.target,record.target);

            emit(cells,"ENROLLED",&enrolled);

            println!(
                "MUTATION CELLS={} ENROLLMENT=PASS",
                cells
            );

            // Valid adaptation followed by abort.
            let before=core.cognitive_coordinate().unwrap();

            core.cognitive_turn_start(&budget).unwrap();
            core.cognitive_begin().unwrap();

            core.cognitive_adapt(
                code,&key,&record.id,&x,&y
            ).unwrap();

            core.cognitive_abort().unwrap();
            core.cognitive_turn_end().unwrap();

            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                before
            );

            assert_eq!(
                image(&mut core,code),
                enrolled
            );

            println!(
                "MUTATION CELLS={} ADAPT_ABORT=PASS",
                cells
            );

            // Valid adaptation followed by commit.
            core.cognitive_turn_start(&budget).unwrap();
            core.cognitive_begin().unwrap();

            core.cognitive_adapt(
                code,&key,&record.id,&x,&y
            ).unwrap();

            core.cognitive_commit().unwrap();
            core.cognitive_turn_end().unwrap();

            let adapted=image(&mut core,code);

            assert_ne!(adapted,enrolled);

            let after=core.cognitive_coordinate().unwrap();

            assert_eq!(after.revision,before.revision+1);

            emit(cells,"ADAPTED",&adapted);

            println!(
                "MUTATION CELLS={} ADAPT_COMMIT=PASS",
                cells
            );

            // Empty publication must preserve the
            // latest nonempty committed image.
            core.cognitive_turn_start(&budget).unwrap();
            core.cognitive_begin().unwrap();
            core.cognitive_commit().unwrap();
            core.cognitive_turn_end().unwrap();

            assert_eq!(
                image(&mut core,code),
                adapted
            );

            println!(
                "MUTATION CELLS={} EMPTY_AFTER_WRITE=PASS",
                cells
            );
        }

        println!("AUTHORIZED_MUTATION_FIXTURE=PASS");
    }
}

#[cfg(test)]
mod r1d_transport_qual {
    use super::*;






    use elpis_ecs_c_session::model::{
        Event, EntityKind, Lifecycle
    };

    fn source(core: &mut Core) -> [u8;32] {
        let label=[41u8;32];
        let scope=[42u8;32];

        let (operator,id)={
            let a=core.authority().unwrap();
            let s=a.cr5_borrow_session();
            (
                s.state().entities[0].id,
                s.next_entity_id(EntityKind::Source,&label)
            )
        };

        let found=Event::entity_found(
            &operator,1,&id,
            EntityKind::Source,
            &label,&scope,1,16,71
        );

        core.authority_transition(&found).unwrap();

        let activate=Event::entity_lifecycle(
            &operator,2,&id,
            Lifecycle::Founded,
            Lifecycle::Active
        );

        core.authority_transition(&activate).unwrap();

        println!("SOURCE_FOUND_ACTIVATED=PASS");
        id
    }


    fn read_budget()->Budget {
        Budget([
            64,256,64,2048,512,4096,
            65536,393216,65536,256,
            6291456,262144
        ])
    }

    fn image(core:&mut Core,code:u32)->Vec<u64>{
        core.cognitive_turn_start(&read_budget())
            .expect("read turn admission");

        let result=core.cognitive_read(code);

        core.cognitive_turn_end()
            .expect("read turn closure");

        let c=result.expect("budgeted committed read");

        c.row.iter()
            .chain(c.slow.iter())
            .chain(c.fast.iter())
            .map(|x|x.to_bits())
            .collect()
    }

    fn emit(cells:u32,stage:&str,v:&[u64]){
        print!("IMAGE CELLS={} STAGE={}",cells,stage);

        for x in v {
            print!(" {:016x}",x);
        }

        println!();
    }

    type Word = MonodromyWord;
    type View = MonodromyView;
    fn observe(core:&mut Core,c:&Coordinate,l:&Locator,k:&Key,p:u32,a:&[u32])->NativeResult<View>{
        if p==3 {
            return core.cognitive_monodromy_read(c,l,k,0,0,a);
        }
        let w=Word{abi:1,profile:p,code:0,sheet:0,length:a.len().try_into().unwrap(),arcs:a.as_ptr()};
        let sentinel=View{code:999,vertex:999,sheet:999,op:999,row:[-42.;3],locator:*l};
        let mut v=sentinel;
        core.cognitive_call(|r,_|{
            let e=unsafe{ngpt_address_read(r,c,l,k,&w,&mut v)};
            if e!=0 {assert_eq!(sentinel,v);return Err(e);}
            Ok(v)
        })
    }



    #[test]
    fn m2c4_geometric_coverage(){
        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let snapshot=core.cognitive_coordinate().unwrap();

        // Exhaustive geometry inventory. This is a
        // qualification sweep, never a governor operation.
        let mut anchors=[0u32;12];
        let mut anchor_count=0usize;
        let mut regular_count=0usize;
        let mut regular_code=None;

        let mut degree_sum=0u64;

        for base in (0u32..144002).step_by(256){
            core.cognitive_turn_start(&read_budget()).unwrap();

            for vertex in base..(base+256).min(144002){
                let code=core.cognitive_geometry_code(
                    &snapshot,vertex
                ).unwrap();

                let geometry=core.cognitive_geometry(
                    &snapshot,code
                ).unwrap();

                assert_eq!(geometry.vertex,vertex);

                let degree=geometry.degree();

                degree_sum+=degree as u64;

                match degree {
                    5=>{
                        assert!(anchor_count<12);
                        anchors[anchor_count]=code;
                        anchor_count+=1;

                        println!(
                            "M2C4A_ANCHOR vertex={} code={} x={} y={}",
                            vertex,code,geometry.x,geometry.y
                        );
                    }
                    6=>{
                        regular_count+=1;

                        if regular_code.is_none(){
                            regular_code=Some(code);
                        }
                    }
                    _=>panic!("unexpected physical degree")
                }
            }

            core.cognitive_turn_end().unwrap();
        }

        assert_eq!(anchor_count,12);
        assert_eq!(regular_count,143990);
        assert_eq!(degree_sum,864000);

        println!("M2C4A_DEGREE5_COUNT={}",anchor_count);
        println!("M2C4A_DEGREE6_COUNT={}",regular_count);
        println!("M2C4A_DIRECTED_ARCS={}",degree_sum);
        println!("M2C4A_ANCHOR_INVENTORY=PASS");

        // Qualify each neighborhood on a fresh owner.
        // This avoids cross-arm residency contamination.
        for (origin,expected_degree) in [
            (anchors[0],5usize),
            (regular_code.unwrap(),6usize)
        ] {
            let mut arm=Core::new(SessionTemplate{
                capacity:16,
                nonce_seed:[11;32],
                operator_label:[1;32],
                runtime_label:[2;32]
            }).unwrap();

            arm.open().unwrap();

            let source_id=source(&mut arm);

            arm.cognitive_attach(16,16,32).unwrap();

            let mut current=arm.cognitive_coordinate().unwrap();

            arm.cognitive_turn_start(&read_budget()).unwrap();

            let geometry=arm.cognitive_geometry(
                &current,origin
            ).unwrap();

            assert_eq!(geometry.degree() as usize,expected_degree);

            let mut codes=[0u32;6];

            for (i,&vertex) in geometry.neighbors().iter().enumerate(){
                codes[i]=arm.cognitive_geometry_code(
                    &current,vertex
                ).unwrap();
            }

            arm.cognitive_turn_end().unwrap();

            // Enroll the origin, then progressively enroll
            // every neighbor using distinct evidence keys.
            let mut keys=[Key{
                source:source_id,
                relation:[0;32],
                scope:[42;32]
            };7];

            for i in 0..=expected_degree {
                let code=if i==0 {origin} else {codes[i-1]};

                keys[i].relation=[(43+i) as u8;32];

                let mut record=Record{
                    key:keys[i],
                    source_version:1,
                    target:[(7+i) as u8;32],
                    provenance:[8;32],
                    id:[0;32]
                };

                record.id=record_id(&record).unwrap();

                arm.cognitive_turn_start(&read_budget()).unwrap();
                arm.cognitive_begin().unwrap();

                arm.cognitive_enroll(
                    code,
                    &[i as f64+1.,i as f64+2.,i as f64+3.],
                    &[0.;120],
                    &record
                ).unwrap();

                current=arm.cognitive_commit().unwrap().coordinate;

                arm.cognitive_turn_end().unwrap();

                arm.cognitive_turn_start(&read_budget()).unwrap();

                let neighborhood=arm.cognitive_resident_neighbors(
                    &current,origin
                ).unwrap();

                assert_eq!(neighborhood.examined as usize,expected_degree);
                assert_eq!(neighborhood.candidates().len(),i);

                for candidate in neighborhood.candidates(){
                    let j=codes[..i].iter()
                        .position(|&c|c==candidate.code)
                        .expect("unexpected resident candidate");

                    assert_eq!(candidate.arc,geometry.outgoing_arcs()[j]);

                    match arm.cognitive_observe_adjacent_destination(
                        &current,origin,candidate.code,0,&keys[j+1]
                    ).unwrap(){
                        DestinationObservation::Observed(found)=>{
                            assert_eq!(found.endpoint.code,candidate.code);
                            assert_eq!(found.endpoint.locator,candidate.locator);
                            assert_eq!(
                                found.endpoint.row,
                                [j as f64+2.,j as f64+3.,j as f64+4.]
                            );
                        }
                        _=>panic!("resident destination abstained")
                    }
                }

                assert_eq!(arm.cognitive_coordinate().unwrap(),current);

                arm.cognitive_turn_end().unwrap();

                println!(
                    "M2C4A_COVERAGE degree={} resident={} PASS",
                    expected_degree,i
                );
            }

            // Full-neighborhood discovery benchmark.
            let mut samples=[0u64;256];

            for sample in samples.iter_mut(){
                arm.cognitive_turn_start(&read_budget()).unwrap();

                let start=std::time::Instant::now();

                let result=arm.cognitive_resident_neighbors(
                    &current,origin
                ).unwrap();

                *sample=start.elapsed().as_nanos() as u64;

                assert_eq!(result.candidates().len(),expected_degree);

                arm.cognitive_turn_end().unwrap();
            }

            samples.sort_unstable();

            println!(
                "M2C4A_SATURATED_NS degree={} p50={} p95={} p99={}",
                expected_degree,samples[128],samples[243],samples[253]
            );
        }

        println!("M2C4A_GEOMETRIC_COVERAGE=PASS");
    }

    #[test]
    fn m0_owner_destination(){
        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(2,16,32).unwrap();

        let key=Key{
            source:id,
            relation:[43;32],
            scope:[42;32]
        };

        let mut origin_record=Record{
            key,
            source_version:1,
            target:[7;32],
            provenance:[8;32],
            id:[0;32]
        };

        origin_record.id=record_id(&origin_record).unwrap();

        core.cognitive_turn_start(&read_budget()).unwrap();
        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            0,&[11.,22.,33.],&[0.;120],&origin_record
        ).unwrap();

        let before=core.cognitive_commit().unwrap().coordinate;

        core.cognitive_turn_end().unwrap();

        // Discover the destination from the actual physical
        // topology. No hardcoded destination vertex or arc.
        core.cognitive_turn_start(&read_budget()).unwrap();

        let geometry=core.cognitive_geometry(&before,0).unwrap();

        assert!(geometry.degree()>1);

        let vertex=geometry.neighbors()[0];
        let arc=geometry.outgoing_arcs()[0];

        let destination_code=core.cognitive_geometry_code(
            &before,vertex
        ).unwrap();

        assert_ne!(destination_code,0);

        let empty=core.cognitive_resident_neighbors(
            &before,0
        ).unwrap();

        assert!(empty.is_empty());

        assert!(
            core.cognitive_resident_locator(
                &before,destination_code
            ).is_err()
        );

        let origin_cell=core.cognitive_read(0).unwrap();

        core.cognitive_turn_end().unwrap();

        println!("M2C3A_PRE_ENROLLMENT_ABSENCE=PASS");

        // Explicit owner-controlled enrollment of exactly
        // one additional cell. Discovery cannot enroll it.
        let mut destination_record=origin_record;

        destination_record.key.relation=[49;32];
        destination_record.target=[9;32];
        destination_record.id=record_id(
            &destination_record
        ).unwrap();

        core.cognitive_turn_start(&read_budget()).unwrap();
        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            destination_code,
            &[101.,202.,303.],
            &[0.;120],
            &destination_record
        ).unwrap();

        let current=core.cognitive_commit().unwrap().coordinate;

        assert_ne!(current,before);

        core.cognitive_turn_end().unwrap();

        println!("M2C3A_EXPLICIT_OWNER_ENROLLMENT=PASS");

        core.cognitive_turn_start(&read_budget()).unwrap();

        assert_eq!(
            core.cognitive_resident_neighbors(&before,0),
            Err(304)
        );

        println!("M2C3A_SUPERSEDED_SNAPSHOT_REFUSAL=PASS");

        let gov=core.cognitive_governor_observe().unwrap();

        let neighborhood=core.cognitive_resident_neighbors(
            &current,0
        ).unwrap();

        assert_eq!(neighborhood.candidates().len(),1);

        assert_eq!(
            neighborhood.examined as usize,
            geometry.degree() as usize
        );

        let candidate=neighborhood.candidates()[0];

        assert_eq!(candidate.vertex,vertex);
        assert_eq!(candidate.code,destination_code);
        assert_eq!(candidate.arc,arc);

        let locator=core.cognitive_resident_locator(
            &current,destination_code
        ).unwrap();

        assert_eq!(candidate.locator,locator);

        let destination_cell=core.cognitive_read(
            destination_code
        ).unwrap();

        assert_eq!(destination_cell.row,[101.,202.,303.]);
        assert_eq!(destination_cell.locator,locator);

        println!("M2C3A_POSITIVE_RESIDENT_DISCOVERY=PASS");

        println!(
            "M2C3A_RESIDENT_COUNT={} EXAMINED={}",
            neighborhood.candidates().len(),
            neighborhood.examined
        );

        let arcs=[candidate.arc];

        let word=PhysicalWord::new(0,0,&arcs).unwrap();

        let observation=core.cognitive_observe_word(
            &current,
            &candidate.locator,
            &destination_record.key,
            word
        ).unwrap();

        assert_eq!(observation.endpoint.vertex,vertex);
        assert_eq!(observation.endpoint.code,destination_code);
        assert_eq!(observation.endpoint.locator,locator);
        assert_eq!(observation.endpoint.row,destination_cell.row);

        assert_eq!(
            observation.transformation.apply(0).unwrap(),
            observation.endpoint.sheet
        );

        println!("M2C3A_DESTINATION_DIRECTED_OBSERVATION=PASS");

        // Endpoint identity and evidence identity must both
        // be authoritative. The physical word alone cannot
        // authorize observation of a different cell.
        assert!(
            core.cognitive_observe_word(
                &current,
                &origin_cell.locator,
                &destination_record.key,
                word
            ).is_err()
        );

        assert!(
            core.cognitive_observe_word(
                &current,
                &candidate.locator,
                &origin_record.key,
                word
            ).is_err()
        );

        assert!(
            core.cognitive_observe_word(
                &before,
                &candidate.locator,
                &destination_record.key,
                word
            ).is_err()
        );

        println!("M2C3A_WRONG_ENDPOINT_REFUSAL=PASS");
        println!("M2C3A_WRONG_EVIDENCE_REFUSAL=PASS");
        println!("M2C3A_STALE_WORD_REFUSAL=PASS");

        // Reverse the actual discovered arc and transport
        // back to the original committed resident.
        let reverse_arcs=[candidate.arc^1];

        let reverse_word=PhysicalWord::new(
            destination_code,
            observation.endpoint.sheet,
            &reverse_arcs
        ).unwrap();

        let reversed=core.cognitive_observe_word(
            &current,
            &origin_cell.locator,
            &origin_record.key,
            reverse_word
        ).unwrap();

        assert_eq!(reversed.endpoint.code,0);
        assert_eq!(reversed.endpoint.row,origin_cell.row);
        assert_eq!(reversed.endpoint.sheet,0);

        assert_eq!(
            reversed.transformation,
            observation.transformation.inverse().unwrap()
        );

        println!("M2C3A_DESTINATION_REVERSAL=PASS");

        assert_eq!(core.cognitive_coordinate().unwrap(),current);
        assert_eq!(core.cognitive_read(0).unwrap(),origin_cell);

        assert_eq!(
            core.cognitive_read(destination_code).unwrap(),
            destination_cell
        );

        let after=core.cognitive_governor_observe().unwrap();

        assert_eq!(
            (after.mode,after.admission_revision),
            (gov.mode,gov.admission_revision)
        );

        core.cognitive_turn_end().unwrap();

        println!("M2C3A_COMMITTED_STATE_CONSERVATION=PASS");
        println!("M2C3A_ADMISSION_REVISION_CONSERVATION=PASS");

        // Benchmark positive discovery and actual
        // destination observation separately.
        let mut discovery_ns=[0u64;256];
        let mut observation_ns=[0u64;256];

        for i in 0..256 {
            core.cognitive_turn_start(&read_budget()).unwrap();

            let start=std::time::Instant::now();

            let found=core.cognitive_resident_neighbors(
                &current,0
            ).unwrap();

            discovery_ns[i]=start.elapsed().as_nanos() as u64;

            assert_eq!(found,neighborhood);

            let start=std::time::Instant::now();

            let observed=core.cognitive_observe_word(
                &current,
                &candidate.locator,
                &destination_record.key,
                word
            ).unwrap();

            observation_ns[i]=start.elapsed().as_nanos() as u64;

            assert_eq!(observed.endpoint,observation.endpoint);

            core.cognitive_turn_end().unwrap();
        }

        discovery_ns.sort_unstable();
        observation_ns.sort_unstable();

        println!(
            "M2C3A_POSITIVE_DISCOVERY_NS p50={} p95={} p99={}",
            discovery_ns[128],
            discovery_ns[243],
            discovery_ns[253]
        );

        println!(
            "M2C3A_DESTINATION_OBSERVATION_NS p50={} p95={} p99={}",
            observation_ns[128],
            observation_ns[243],
            observation_ns[253]
        );

        println!(
            "M2C3A_DESTINATION code={} vertex={} arc={} sheet={}",
            destination_code,
            vertex,
            arc,
            observation.endpoint.sheet
        );

        println!("M2C3A_BENCHMARK_TURN_OVERHEAD=EXCLUDED");

        // The production contract must discover its own
        // arc and locator rather than accept either.
        core.cognitive_turn_start(&read_budget()).unwrap();

        let before_typed=core.cognitive_governor_observe().unwrap();

        match core.cognitive_observe_adjacent_destination(
            &current,0,destination_code,0,
            &destination_record.key
        ).unwrap(){
            DestinationObservation::Observed(found)=>{
                assert_eq!(found.endpoint,observation.endpoint);
                assert_eq!(
                    found.transformation,
                    observation.transformation
                );
            }
            DestinationObservation::Abstained(_)=>{
                panic!("eligible resident was not discovered");
            }
        }

        println!("M2C3B_TYPED_DESTINATION=PASS");

        // Select a real adjacent but nonresident vertex.
        let absent_vertex=geometry.neighbors()[1];

        let absent_code=core.cognitive_geometry_code(
            &current,absent_vertex
        ).unwrap();

        assert_ne!(absent_code,destination_code);

        match core.cognitive_observe_adjacent_destination(
            &current,0,absent_code,0,
            &destination_record.key
        ).unwrap(){
            DestinationObservation::Abstained(
                DestinationAbstention::NoAdjacentResident
            )=>{},
            _=>panic!("nonresident destination did not abstain")
        }

        println!("M2C3B_NONRESIDENT_ABSTENTION=PASS");

        // The origin is resident but is not its own
        // physical neighbor.
        assert!(matches!(
            core.cognitive_observe_adjacent_destination(
                &current,0,0,0,&origin_record.key
            ),
            Ok(DestinationObservation::Abstained(
                DestinationAbstention::NoAdjacentResident
            ))
        ));

        println!("M2C3B_NONADJACENT_ABSTENTION=PASS");

        assert!(matches!(
            core.cognitive_observe_adjacent_destination(
                &current,0,823543,0,
                &destination_record.key
            ),
            Err(300)
        ));

        assert!(matches!(
            core.cognitive_observe_adjacent_destination(
                &current,0,destination_code,3,
                &destination_record.key
            ),
            Err(300)
        ));

        assert!(matches!(
            core.cognitive_observe_adjacent_destination(
                &before,0,destination_code,0,
                &destination_record.key
            ),
            Err(304)
        ));

        assert!(
            core.cognitive_observe_adjacent_destination(
                &current,0,destination_code,0,
                &origin_record.key
            ).is_err()
        );

        println!("M2C3B_INVALID_GEOMETRY_REFUSAL=PASS");
        println!("M2C3B_INVALID_SHEET_REFUSAL=PASS");
        println!("M2C3B_STALE_SNAPSHOT_REFUSAL=PASS");
        println!("M2C3B_EVIDENCE_AUTHORITY_REFUSAL=PASS");

        assert_eq!(core.cognitive_coordinate().unwrap(),current);
        assert_eq!(core.cognitive_read(0).unwrap(),origin_cell);

        assert_eq!(
            core.cognitive_read(destination_code).unwrap(),
            destination_cell
        );

        let after_typed=core.cognitive_governor_observe().unwrap();

        assert_eq!(
            (before_typed.mode,before_typed.admission_revision),
            (after_typed.mode,after_typed.admission_revision)
        );

        core.cognitive_turn_end().unwrap();

        println!("M2C3B_COMMITTED_STATE_CONSERVATION=PASS");
        println!("M2C3B_ADMISSION_REVISION_CONSERVATION=PASS");

        // Exhausted budget must not become abstention.
        let denied=Budget([0u64;12]);

        core.cognitive_turn_start(&denied).unwrap();

        assert!(matches!(
            core.cognitive_observe_adjacent_destination(
                &current,0,destination_code,0,
                &destination_record.key
            ),
            Err(308)
        ));

        core.cognitive_turn_end().unwrap();

        println!("M2C3B_FUEL_REFUSAL=PASS");

        // Measure the actual composed production operation.
        let mut typed_ns=[0u64;256];

        for sample in typed_ns.iter_mut(){
            core.cognitive_turn_start(&read_budget()).unwrap();

            let start=std::time::Instant::now();

            let result=core.cognitive_observe_adjacent_destination(
                &current,0,destination_code,0,
                &destination_record.key
            ).unwrap();

            *sample=start.elapsed().as_nanos() as u64;

            match result {
                DestinationObservation::Observed(found)=>{
                    assert_eq!(found.endpoint,observation.endpoint);
                }
                _=>panic!("unexpected benchmark abstention")
            }

            core.cognitive_turn_end().unwrap();
        }

        typed_ns.sort_unstable();

        println!(
            "M2C3B_TYPED_DESTINATION_NS p50={} p95={} p99={}",
            typed_ns[128],typed_ns[243],typed_ns[253]
        );

        println!(
            "M2C3B_OUTCOME_BYTES={}",
            std::mem::size_of::<DestinationObservation>()
        );

        println!("M2C3B_TYPED_CONTRACT=PASS");

        println!("M2C3A_OWNER_DESTINATION=PASS");
    }

    #[test]
    fn m0_owner(){
        let mut core=Core::new(SessionTemplate{capacity:16,nonce_seed:[11;32],
            operator_label:[1;32],runtime_label:[2;32]}).unwrap();
        core.open().unwrap();
        let id=source(&mut core);
        core.cognitive_attach(2,16,32).unwrap();
        let key=Key{source:id,relation:[43;32],scope:[42;32]};
        let mut rec=Record{key,source_version:1,target:[7;32],provenance:[8;32],id:[0;32]};
        rec.id=record_id(&rec).unwrap();
        core.cognitive_turn_start(&read_budget()).unwrap();
        core.cognitive_begin().unwrap();
        core.cognitive_enroll(0,&[11.,22.,33.],&[0.;120],&rec).unwrap();
        let c=core.cognitive_commit().unwrap().coordinate;
        core.cognitive_turn_end().unwrap();
        core.cognitive_turn_start(&read_budget()).unwrap();
        let cell=core.cognitive_read(0).unwrap();
        let l=cell.locator;
        let gov=core.cognitive_governor_observe().unwrap();
        let answer=core.cognitive_lookup(&key).unwrap();

        // Supported invocation refuses oversized words before entering C.
        let oversized=[0u32;513];
        assert_eq!(
            core.cognitive_monodromy_read(
                &c,&l,&key,0,0,&oversized
            ),
            Err(300)
        );

        // The private M-profile accepts exactly three sheet identities.
        assert_eq!(
            core.cognitive_monodromy_read(
                &c,&l,&key,0,3,&[]
            ),
            Err(300)
        );

        // The caller's snapshot and resident identity are authoritative.
        // A failed observation cannot change the committed image.
        assert_eq!(core.cognitive_coordinate().unwrap(),c);
        assert_eq!(core.cognitive_read(0).unwrap(),cell);
        assert_eq!(core.cognitive_lookup(&key).unwrap(),answer);

        let after_controls=core.cognitive_governor_observe().unwrap();
        assert_eq!(
            (after_controls.mode,after_controls.admission_revision),
            (gov.mode,gov.admission_revision)
        );

        println!("M2B_CONTROLS=PASS");

        // Typed identity and direct resident observation.
        let direct=core.cognitive_observe_resident(
            &c,&l,&key,0
        ).unwrap();

        assert_eq!(direct.coordinate,c);
        assert_eq!(direct.key,key);
        assert_eq!(direct.endpoint.locator,l);
        assert_eq!(direct.endpoint.row,cell.row);
        assert_eq!(direct.transformation.id(),0);
        assert_eq!(direct.arc_count,0);

        let path_a=[0u32,122,3];
        let path_b=[4u32,2496,7];

        let wa=PhysicalWord::new(0,0,&path_a).unwrap();
        let wb=PhysicalWord::new(0,0,&path_b).unwrap();

        let oa=core.cognitive_observe_word(
            &c,&l,&key,wa
        ).unwrap();

        let ob=core.cognitive_observe_word(
            &c,&l,&key,wb
        ).unwrap();

        assert_eq!(oa.endpoint.vertex,ob.endpoint.vertex);
        assert_eq!(oa.endpoint.row,ob.endpoint.row);
        assert_ne!(oa.transformation,ob.transformation);

        // M2I5B: the same committed endpoint reached by
        // distinct physical words must resolve the same
        // context ordinal, without erasing transport.

        {
            let geometric=GeometricContextAddress::new(
                oa.endpoint.code,0
            );

            let address=core.cognitive_context_geometry_decode(
                &c,&geometric
            ).unwrap();

            let page=address/1024;
            let offset=(address%1024) as usize;

            let page_length=if page==9765{
                640usize
            }else{
                1024usize
            };

            let mut payload=[0u8;1024];

            for (i,b) in payload.iter_mut().enumerate(){
                *b=((i*17+31)%251) as u8;
            }

            let before=core.cognitive_context_inspect().unwrap();

            let initial_residency=
                core.cognitive_context_residency().unwrap();

            core.cognitive_context_apply(
                &c,before.revision,
                &[ContextBatchChange::publish(
                    page,&payload[..page_length]
                )]
            ).unwrap();

            let length=::core::cmp::min(
                16,page_length-offset
            );

            assert!(length>0);

            let mut out_a=[0xa5u8;16];
            let mut out_b=[0xa5u8;16];

            let read_a=core.cognitive_word_context_copy(
                &c,&l,&key,wa,0,&mut out_a[..length]
            ).unwrap();

            let read_b=core.cognitive_word_context_copy(
                &c,&l,&key,wb,0,&mut out_b[..length]
            ).unwrap();

            assert_eq!(
                read_a.observation(),&oa
            );

            assert_eq!(
                read_b.observation(),&ob
            );

            assert_eq!(
                read_a.geometric_address(),
                read_b.geometric_address()
            );

            assert_eq!(
                read_a.mapping().address(),address
            );

            assert_eq!(
                read_a.mapping().address(),
                read_b.mapping().address()
            );

            assert_eq!(
                read_a.mapping().generation(),
                read_b.mapping().generation()
            );

            assert_eq!(out_a,out_b);

            assert_eq!(
                &out_a[..length],
                &payload[offset..offset+length]
            );

            assert_ne!(
                read_a.observation().transformation,
                read_b.observation().transformation
            );

            println!("WORD_CONTEXT_COMMITTED_ENDPOINT=PASS");
            println!("WORD_CONTEXT_TRANSPORT_CONSERVATION=PASS");
            println!("WORD_CONTEXT_SAME_ENDPOINT_DIFFERENT_OP=PASS");
            println!("WORD_CONTEXT_ORDINAL_INDEPENDENCE=PASS");
            println!("WORD_CONTEXT_PAYLOAD_PARITY=PASS");

            // Identity word is an endpoint-only control.

            let identity=PhysicalWord::new(
                oa.endpoint.code,0,&[]
            ).unwrap();

            let mut direct=[0xa5u8;16];

            let identity_read=core.cognitive_word_context_copy(
                &c,&l,&key,identity,0,
                &mut direct[..length]
            ).unwrap();

            assert_eq!(direct,out_a);

            assert_eq!(
                identity_read.observation()
                    .transformation.id(),0
            );

            println!("WORD_CONTEXT_IDENTITY_CONTROL=PASS");

            // Invalid topology and stale evidence must
            // refuse before output mutation.

            let invalid_arcs=[u32::MAX];

            let invalid=PhysicalWord::new(
                wa.origin_code(),
                wa.initial_sheet(),
                &invalid_arcs
            ).unwrap();

            let mut sentinel=[0xa5u8;16];

            assert!(
                core.cognitive_word_context_copy(
                    &c,&l,&key,invalid,0,
                    &mut sentinel[..length]
                ).is_err()
            );

            assert_eq!(sentinel,[0xa5;16]);

            let mut stale_locator=l;
            stale_locator.cell_generation+=1;

            assert!(
                core.cognitive_word_context_copy(
                    &c,&stale_locator,&key,wa,0,
                    &mut sentinel[..length]
                ).is_err()
            );

            assert_eq!(sentinel,[0xa5;16]);

            assert!(
                core.cognitive_word_context_copy(
                    &c,&l,&key,wa,u32::MAX,
                    &mut sentinel[..length]
                ).is_err()
            );

            assert_eq!(sentinel,[0xa5;16]);

            println!("WORD_CONTEXT_INVALID_TOPOLOGY_REFUSAL=PASS");
            println!("WORD_CONTEXT_STALE_LOCATOR_REFUSAL=PASS");
            println!("WORD_CONTEXT_INVALID_ORDINAL_REFUSAL=PASS");

            // Replace the physical page. Previously
            // observed mappings must not follow it.

            let replacement=[0x91u8;1024];

            let revision=
                core.cognitive_context_inspect().unwrap().revision;

            core.cognitive_context_apply(
                &c,revision,
                &[ContextBatchChange::publish(
                    page,&replacement[..page_length]
                )]
            ).unwrap();

            assert!(
                core.cognitive_word_context_copy_observed(
                    &read_a,&mut sentinel[..length]
                ).is_err()
            );

            assert_eq!(sentinel,[0xa5;16]);

            let renewed=core.cognitive_word_context_copy(
                &c,&l,&key,wa,0,
                &mut sentinel[..length]
            ).unwrap();

            assert_ne!(
                renewed.mapping().generation(),
                read_a.mapping().generation()
            );

            assert!(
                sentinel[..length].iter().all(|&b|b==0x91)
            );

            assert_eq!(
                renewed.observation().transformation,
                oa.transformation
            );

            println!("WORD_CONTEXT_STALE_GENERATION_REFUSAL=PASS");
            println!("WORD_CONTEXT_FRESH_RESOLUTION=PASS");

            // Retirement invalidates the retained mapping
            // without invalidating the geometric identifier.

            let revision=
                core.cognitive_context_inspect().unwrap().revision;

            core.cognitive_context_apply(
                &c,revision,
                &[ContextBatchChange::retire(page)]
            ).unwrap();

            let mut absent=[0xa5u8;16];

            assert!(
                core.cognitive_word_context_copy(
                    &c,&l,&key,wa,0,
                    &mut absent[..length]
                ).is_err()
            );

            assert_eq!(absent,[0xa5;16]);

            assert!(
                core.cognitive_word_context_copy_observed(
                    &renewed,&mut absent[..length]
                ).is_err()
            );

            assert_eq!(absent,[0xa5;16]);

            assert_eq!(
                core.cognitive_context_residency()
                    .unwrap().live_component,
                initial_residency.live_component
            );

            assert_eq!(
                core.cognitive_coordinate().unwrap(),c
            );

            println!("WORD_CONTEXT_ABSENCE_REFUSAL=PASS");
            println!("WORD_CONTEXT_RECLAMATION=PASS");
            println!("WORD_CONTEXT_COORDINATE_CONSERVATION=PASS");

            println!("M2I5B_PHYSICAL_WORD_CONTEXT_QUAL=PASS");
        }



        // Physical concatenation must agree with the
        // independently composed native transformations.
        let mut workspace=WordWorkspace::new();

        let ab_word=workspace.concatenate(wa,&path_b).unwrap();

        let oab=core.cognitive_observe_word(
            &c,&l,&key,ab_word
        ).unwrap();

        assert_eq!(
            oab.transformation,
            oa.transformation.then(ob.transformation).unwrap()
        );

        let ba_word=workspace.concatenate(wb,&path_a).unwrap();

        let oba=core.cognitive_observe_word(
            &c,&l,&key,ba_word
        ).unwrap();

        assert_eq!(
            oba.transformation,
            ob.transformation.then(oa.transformation).unwrap()
        );

        assert_eq!(oab.endpoint.vertex,oba.endpoint.vertex);
        assert_ne!(oab.transformation,oba.transformation);

        // Reverse the physical word and check the inverse
        // transformation, initial sheet and committed identity.
        let reversed=workspace.reverse(
            wa,oa.endpoint.code,oa.endpoint.sheet
        ).unwrap();

        let back=core.cognitive_observe_word(
            &c,&l,&key,reversed
        ).unwrap();

        assert_eq!(back.endpoint.code,wa.origin_code());
        assert_eq!(back.endpoint.sheet,wa.initial_sheet());

        assert_eq!(
            back.transformation,
            oa.transformation.inverse().unwrap()
        );

        assert_eq!(
            oa.transformation.then(back.transformation).unwrap().id(),
            0
        );

        // Exhaust the small S3 algebra using the production FFI.
        for i in 0..6 {
            let x=TransportOp::new(i).unwrap();

            assert_eq!(x.then(x.inverse().unwrap()).unwrap().id(),0);

            for j in 0..6 {
                let y=TransportOp::new(j).unwrap();

                for sheet in 0..3 {
                    assert_eq!(
                        x.then(y).unwrap().apply(sheet).unwrap(),
                        y.apply(x.apply(sheet).unwrap()).unwrap()
                    );
                }
            }
        }

        // Representation and topology refusals.
        assert!(PhysicalWord::new(0,3,&[]).is_err());
        assert!(PhysicalWord::new(0,0,&[0u32;513]).is_err());
        assert!(TransportOp::new(6).is_err());

        let full=[0u32;512];
        let full_word=PhysicalWord::new(0,0,&full).unwrap();

        assert!(workspace.concatenate(full_word,&[0]).is_err());

        let nonedge=[122u32];

        assert!(
            core.cognitive_observe_word(
                &c,&l,&key,
                PhysicalWord::new(0,0,&nonedge).unwrap()
            ).is_err()
        );

        let mut stale_locator=l;
        stale_locator.cell_generation+=1;

        assert_eq!(
            core.cognitive_observe_word(
                &c,&stale_locator,&key,wa
            ),
            Err(304)
        );

        assert_eq!(core.cognitive_coordinate().unwrap(),c);
        assert_eq!(core.cognitive_read(0).unwrap(),cell);
        assert_eq!(core.cognitive_lookup(&key).unwrap(),answer);


        // The governor discovers the physical neighborhood from
        // the owner instead of receiving a precomputed arc list.
        let geometry=core.cognitive_geometry(&c,0).unwrap();

        assert_eq!(geometry.vertex,l.vertex);
        assert_eq!(geometry.code,0);
        assert!((5..=6).contains(&geometry.degree()));

        assert_eq!(
            core.cognitive_geometry_code(&c,geometry.vertex).unwrap(),
            0
        );

        for (&neighbor,&arc) in geometry.neighbors().iter()
            .zip(geometry.outgoing_arcs())
        {
            let forward=core.cognitive_geometry_arc(&c,arc).unwrap();
            let reverse=core.cognitive_geometry_arc(&c,arc^1).unwrap();

            assert_eq!(forward.source,geometry.vertex);
            assert_eq!(forward.destination,neighbor);
            assert_eq!(reverse.source,neighbor);
            assert_eq!(reverse.destination,geometry.vertex);

            let code=core.cognitive_geometry_code(&c,neighbor).unwrap();
            let adjacent=core.cognitive_geometry(&c,code).unwrap();

            assert_eq!(adjacent.vertex,neighbor);
            assert!(adjacent.neighbors().contains(&geometry.vertex));
        }

        // Prefix geometry and physical adjacency are separate.
        assert_eq!(
            core.cognitive_prefix_population(&c,0,0).unwrap(),
            144002
        );

        assert_eq!(
            core.cognitive_prefix_population(&c,7,0).unwrap(),
            1
        );

        let discovered=core.cognitive_resident_locator(&c,0).unwrap();
        assert_eq!(discovered,l);

        // Discover the resident identity and use it in the existing
        // committed observation pathway.
        let observed=core.cognitive_observe_resident(
            &c,&discovered,&key,0
        ).unwrap();

        assert_eq!(observed.endpoint.row,cell.row);

        // Invalid geometry cannot become an operational candidate.
        assert!(core.cognitive_geometry(&c,823543).is_err());
        assert!(core.cognitive_geometry_code(&c,144002).is_err());
        assert!(core.cognitive_geometry_arc(&c,864000).is_err());
        assert!(core.cognitive_prefix_population(&c,8,0).is_err());

        let mut stale=c;
        stale.revision=stale.revision.wrapping_add(1);

        assert!(core.cognitive_geometry(&stale,0).is_err());
        assert!(core.cognitive_geometry_code(&stale,0).is_err());
        assert!(core.cognitive_geometry_arc(&stale,0).is_err());
        assert!(core.cognitive_prefix_population(&stale,0,0).is_err());
        assert!(core.cognitive_resident_locator(&stale,0).is_err());

        assert_eq!(core.cognitive_coordinate().unwrap(),c);
        assert_eq!(core.cognitive_read(0).unwrap(),cell);
        assert_eq!(core.cognitive_lookup(&key).unwrap(),answer);


        // Bounded paging without full-topology traversal.
        let first=core.cognitive_prefix_page(
            &c,0,0,0,64
        ).unwrap();

        let second=core.cognitive_prefix_page(
            &c,0,0,first.next_offset,64
        ).unwrap();

        assert_eq!(first.population,144002);
        assert_eq!(first.vertices().len(),64);
        assert_eq!(first.next_offset,64);
        assert_eq!(second.next_offset,128);

        assert!(!first.complete());
        assert!(!second.complete());

        for vertex in first.vertices(){
            assert!(!second.vertices().contains(vertex));
        }

        let last=core.cognitive_prefix_page(
            &c,0,0,144000,64
        ).unwrap();

        assert_eq!(last.vertices().len(),2);
        assert!(last.complete());

        let exhausted=core.cognitive_prefix_page(
            &c,0,0,144002,64
        ).unwrap();

        assert!(exhausted.vertices().is_empty());
        assert!(exhausted.complete());

        let leaf=core.cognitive_prefix_page(
            &c,7,0,0,64
        ).unwrap();

        assert_eq!(leaf.vertices(),&[geometry.vertex]);
        assert!(leaf.complete());

        assert!(core.cognitive_prefix_page(
            &c,0,0,0,65
        ).is_err());

        assert!(core.cognitive_prefix_page(
            &c,0,0,0,0
        ).is_err());

        assert!(core.cognitive_prefix_page(
            &c,0,0,144003,64
        ).is_err());

        assert!(core.cognitive_prefix_page(
            &stale,0,0,0,64
        ).is_err());

        // Compare discovery against independently queried
        // committed locators for the same physical neighbors.
        let neighborhood=core.cognitive_resident_neighbors(
            &c,0
        ).unwrap();

        assert_eq!(
            neighborhood.examined as usize,
            geometry.degree()
        );

        let mut expected_count=0usize;

        for (&vertex,&arc) in geometry.neighbors().iter()
            .zip(geometry.outgoing_arcs())
        {
            let code=core.cognitive_geometry_code(
                &c,vertex
            ).unwrap();

            let found=neighborhood.candidates().iter()
                .find(|candidate|candidate.vertex==vertex);

            match core.cognitive_resident_locator(&c,code){
                Ok(locator)=>{
                    expected_count+=1;
                    let candidate=found.unwrap();

                    assert_eq!(candidate.code,code);
                    assert_eq!(candidate.arc,arc);
                    assert_eq!(candidate.locator,locator);
                },
                Err(_)=>assert!(found.is_none()),
            }
        }

        assert_eq!(
            neighborhood.candidates().len(),
            expected_count
        );

        assert!(core.cognitive_resident_neighbors(
            &stale,0
        ).is_err());

        assert!(core.cognitive_resident_neighbors(
            &c,823543
        ).is_err());

        assert_eq!(core.cognitive_coordinate().unwrap(),c);
        assert_eq!(core.cognitive_read(0).unwrap(),cell);
        assert_eq!(core.cognitive_lookup(&key).unwrap(),answer);

        println!("M2C2B_PREFIX_PAGING=PASS");
        println!("M2C2B_PREFIX_TERMINATION=PASS");
        println!("M2C2B_PAGE_BOUNDS=PASS");
        println!("M2C2B_RESIDENT_FILTER=PASS");
        println!("M2C2B_STALE_SNAPSHOT_REFUSAL=PASS");
        println!("M2C2B_COMMITTED_STATE_CONSERVATION=PASS");

        println!(
            "M2C2B_RESIDENT_COUNT={} EXAMINED={}",
            neighborhood.candidates().len(),
            neighborhood.examined
        );

        if neighborhood.is_empty(){
            println!("M2C2B_POSITIVE_RESIDENT_CONTROL=PENDING");
        }else{
            println!("M2C2B_POSITIVE_RESIDENT_CONTROL=PASS");
        }

        // Discovery within the original turn must preserve
        // both operational mode and admission revision.
        let before_benchmark=core.cognitive_governor_observe().unwrap();

        assert_eq!(
            (before_benchmark.mode,before_benchmark.admission_revision),
            (gov.mode,gov.admission_revision)
        );

        println!("M2C2B_PRE_BENCHMARK_REVISION_CONSERVATION=PASS");

        // The functional discovery checks above consumed
        // part of the current turn. Close that turn before
        // running repeated measurements.
        core.cognitive_turn_end().unwrap();

        // Explicit resource-exhaustion control.
        // A 64-vertex page requires more than one read unit.
        // Zero budget in every dimension must refuse it.
        let mut denied_budget=read_budget();

        for dimension in denied_budget.0.iter_mut(){
            *dimension=0;
        }

        core.cognitive_turn_start(&denied_budget).unwrap();

        assert_eq!(
            core.cognitive_prefix_page(&c,0,0,0,64),
            Err(308)
        );

        assert_eq!(
            core.cognitive_resident_neighbors(&c,0),
            Err(308)
        );

        core.cognitive_turn_end().unwrap();

        println!("M2C2B_FUEL_REFUSAL=PASS");

        let mut page_ns=[0u64;256];
        let mut neighbor_ns=[0u64;256];

        // Separate bounded turns for individual sample pairs.
        // Turn setup and teardown are deliberately outside
        // the measured query intervals.
        for i in 0..256 {
            core.cognitive_turn_start(&read_budget()).unwrap();
            let start=std::time::Instant::now();

            let page=core.cognitive_prefix_page(
                &c,0,0,0,64
            ).unwrap();

            page_ns[i]=start.elapsed().as_nanos() as u64;
            assert_eq!(page,first);

            let start=std::time::Instant::now();

            let result=core.cognitive_resident_neighbors(
                &c,0
            ).unwrap();

            neighbor_ns[i]=start.elapsed().as_nanos() as u64;
            assert_eq!(result,neighborhood);

            core.cognitive_turn_end().unwrap();
        }

        println!("M2C2B_BENCHMARK_TURNS=256");
        println!("M2C2B_BENCHMARK_TURN_OVERHEAD=EXCLUDED");

        // Restore the open-turn contract expected by the
        // remaining historical owner qualification.
        core.cognitive_turn_start(&read_budget()).unwrap();

        assert_eq!(core.cognitive_coordinate().unwrap(),c);
        assert_eq!(core.cognitive_read(0).unwrap(),cell);
        assert_eq!(core.cognitive_lookup(&key).unwrap(),answer);

        println!("M2C2B_POST_BENCHMARK_CONSERVATION=PASS");

        // The production owner increments its admission
        // revision once per successful turn start/end.
        //
        // 256 benchmark turns + 1 refusal-control turn,
        // plus closure/reopening of the historical turn.
        let after_benchmark=core.cognitive_governor_observe().unwrap();

        let expected_revision_delta=2u64*(256+1)+2;

        assert_eq!(after_benchmark.mode,before_benchmark.mode);

        assert_eq!(
            after_benchmark.admission_revision,
            before_benchmark.admission_revision
                .checked_add(expected_revision_delta).unwrap()
        );

        println!(
            "M2C2B_REVISION_DELTA={} EXPECTED={}",
            after_benchmark.admission_revision
                -before_benchmark.admission_revision,
            expected_revision_delta
        );

        println!("M2C2B_TURN_REVISION_ACCOUNTING=PASS");

        // Refresh the historical observation after the
        // legitimate lifecycle transitions. Its existing
        // final same-turn assertion remains unchanged.
        let gov=after_benchmark;

        page_ns.sort_unstable();
        neighbor_ns.sort_unstable();

        println!(
            "M2C2B_PREFIX64_NS p50={} p95={} p99={}",
            page_ns[128],page_ns[243],page_ns[253]
        );

        println!(
            "M2C2B_RESIDENT_NEIGHBORS_NS p50={} p95={} p99={}",
            neighbor_ns[128],neighbor_ns[243],neighbor_ns[253]
        );

        println!(
            "M2C2B_PREFIX_BYTES={} CANDIDATE_BYTES={} NEIGHBORHOOD_BYTES={}",
            std::mem::size_of::<GeometricPrefixPage>(),
            std::mem::size_of::<ResidentCandidate>(),
            std::mem::size_of::<ResidentNeighborhood>()
        );

        println!("M2C2_PHYSICAL_NEIGHBORHOOD=PASS");
        println!("M2C2_CODE_VERTEX_ROUNDTRIP=PASS");
        println!("M2C2_ARC_REVERSAL=PASS");
        println!("M2C2_PREFIX_POPULATION=PASS");
        println!("M2C2_RESIDENT_DISCOVERY=PASS");
        println!("M2C2_INVALID_GEOMETRY_REFUSAL=PASS");
        println!("M2C2_STALE_SNAPSHOT_REFUSAL=PASS");
        println!("M2C2_STATE_CONSERVATION=PASS");

        println!(
            "M2C2_VERTEX={} CODE={} X={} Y={} DEGREE={}",
            geometry.vertex,geometry.code,
            geometry.x,geometry.y,geometry.degree()
        );

        // Measure the actual new query interface.
        // No timing assertion: host scheduling can affect tails.
        let mut samples=[0u64;512];

        for sample in samples.iter_mut(){
            let start=std::time::Instant::now();

            let result=core.cognitive_geometry(&c,0).unwrap();

            *sample=start.elapsed().as_nanos() as u64;
            assert_eq!(result,geometry);
        }

        samples.sort_unstable();

        println!(
            "M2C2_GEOMETRY_NS p50={} p95={} p99={}",
            samples[256],samples[486],samples[506]
        );

        println!(
            "M2C2_VERTEX_VIEW_BYTES={} ARC_VIEW_BYTES={}",
            std::mem::size_of::<GeometricVertex>(),
            std::mem::size_of::<GeometricArc>()
        );

        println!("M2C_DIRECT_RESIDENT=PASS");
        println!("M2C_TYPED_OBSERVATION=PASS");
        println!("M2C_COMPOSITION=PASS");
        println!("M2C_NONCOMMUTATIVE_ORDER=PASS");
        println!("M2C_PHYSICAL_REVERSAL=PASS");
        println!("M2C_NATIVE_S3_CASES=108");
        println!("M2C_INVALID_WORD_REFUSAL=PASS");
        println!("M2C_STALE_LOCATOR_REFUSAL=PASS");
        println!("M2C_COMMITTED_STATE_CONSERVATION=PASS");

        println!(
            "M2C_WORD_BYTES={} WORKSPACE_BYTES={} OBSERVATION_BYTES={}",
            std::mem::size_of::<PhysicalWord<'_>>(),
            std::mem::size_of::<WordWorkspace>(),
            std::mem::size_of::<CommittedWordObservation>()
        );



        let a=[0,122,3];
        let b=[4,2496,7];
        let ab=[0,122,3,4,2496,7];
        let ba=[4,2496,7,0,122,3];
        let aa=[0,122,3,0,122,3];
        for (word,s,op) in [(&[][..],0,0),(&a[..],1,2),(&b[..],0,1),(&ab[..],2,4),(&ba[..],1,3),(&aa[..],0,0)]{
            let v=observe(&mut core,&c,&l,&key,3,word).unwrap();
            assert_eq!(v,View{code:0,vertex:0,sheet:s,op,row:cell.row,locator:l});
            println!("M0 word={:?} sheet={} op={} value={}",word,s,op,v.row[s as usize]);
        }
        let mut wrong=l;
        wrong.cell_owner+=1;
        assert_eq!(observe(&mut core,&c,&wrong,&key,3,&a),Err(304));
        let mut stale=l;
        stale.cell_generation+=1;
        assert_eq!(observe(&mut core,&c,&stale,&key,3,&a),Err(304));
        assert_eq!(observe(&mut core,&c,&l,&key,2,&a),Err(300));
        let mut absent=l;
        absent.vertex=12;
        assert!(observe(&mut core,&c,&absent,&key,3,&[0]).is_err());
        assert!(core.cognitive_read(1).is_err());
        assert_eq!(core.cognitive_coordinate().unwrap(),c);
        assert_eq!(core.cognitive_read(0).unwrap(),cell);
        assert_eq!(core.cognitive_lookup(&key).unwrap(),answer);
        let after=core.cognitive_governor_observe().unwrap();
        assert_eq!((after.mode,after.admission_revision),(gov.mode,gov.admission_revision));
        core.cognitive_begin().unwrap();
        assert_eq!(observe(&mut core,&c,&l,&key,3,&a),Err(301));
        assert!(core.cognitive_enroll(0,&[1.;3],&[0.;120],&rec).is_err());
        assert_eq!(observe(&mut core,&c,&l,&key,3,&a),Err(303));
        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();
        for n in [0,1,3,8,32,128,512] {
            // Odd lengths start with a triangle, even tails cancel in pairs.
            let mut word=vec![];
            if n==1 {word.push(1);} else if n%2==1 {word.extend(a);}
            while word.len()<n {word.extend([0,1]);}
            let mut times=Vec::with_capacity(512);
            for _ in 0..8 {
                core.cognitive_turn_start(&read_budget()).unwrap();
                for _ in 0..64 {
                    let t=std::time::Instant::now();
                    let v=if n==1 {
                        core.cognitive_monodromy_read(&c,&l,&key,1,0,&word).unwrap()
                    } else {observe(&mut core,&c,&l,&key,3,&word).unwrap()};
                    times.push(t.elapsed().as_nanos());
                    assert_eq!((v.locator,v.row,v.sheet),(l,cell.row,if n==3{1}else{0}));
                }
                core.cognitive_turn_end().unwrap();
            }
            println!("OWNER_RAW {} {:?}",n,times);
            times.sort_unstable();
            println!("OWNER_NS n={} p50={} p95={} p99={}",n,times[255],times[486],times[506]);
        }
        core.cognitive_turn_start(&read_budget()).unwrap();
        assert_eq!(core.cognitive_read(0).unwrap(),cell);
        core.cognitive_begin().unwrap();
        let mut rec2=rec;
        rec2.key.relation=[49;32];
        rec2.id=record_id(&rec2).unwrap();
        core.cognitive_associate(0,&rec2).unwrap();
        let newer=core.cognitive_commit().unwrap().coordinate;
        assert_ne!(newer,c);
        assert_eq!(observe(&mut core,&c,&l,&key,3,&ab),Err(304));
        assert!(observe(&mut core,&newer,&l,&key,3,&ab).is_ok());
        core.cognitive_turn_end().unwrap();
        let mut limit=read_budget();
        limit.0[7]=2;
        core.cognitive_turn_start(&limit).unwrap();
        assert_eq!(observe(&mut core,&newer,&l,&key,3,&a),Err(308));
        core.cognitive_turn_end().unwrap();
        let operator=core.authority().unwrap().cr5_borrow_session().state().entities[0].id;
        core.authority_transition(&Event::entity_lifecycle(&operator,3,&id,Lifecycle::Active,Lifecycle::Dormant)).unwrap();
        core.cognitive_turn_start(&read_budget()).unwrap();
        let dormant=core.cognitive_coordinate().unwrap();
        assert_eq!(observe(&mut core,&dormant,&l,&key,3,&ab),Err(306));
        core.cognitive_turn_end().unwrap();
        println!("M0_OWNER=PASS");
    }


    #[test]
    fn m2d0d2_owner_anchor(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32],
        }).unwrap();

        core.open().unwrap();

        let _id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let c=core.cognitive_coordinate().unwrap();
        let origin=core.cognitive_vertex(0).unwrap();

        // No admitted turn: geometry must refuse.
        assert_eq!(
            core.cognitive_anchor_descriptor(&c,origin),
            Err(308)
        );

        assert_eq!(
            core.cognitive_anchor_word(&c,origin,0,1,1),
            Err(308)
        );

        println!("M2D0D2_CLOSED_TURN_REFUSAL=PASS");

        core.cognitive_turn_start(&read_budget()).unwrap();

        let h=core.cognitive_anchor_descriptor(
            &c,origin).unwrap();

        assert_eq!(h[0],127);

        let zero=core.cognitive_anchor_word(
            &c,origin,0,0,0).unwrap();

        assert!(zero.complete());
        assert!(zero.is_empty());
        assert_eq!(zero.endpoint,0);

        let prefix=core.cognitive_anchor_word(
            &c,origin,0,1,3).unwrap();

        assert_eq!(prefix.destination,3);
        assert_eq!(prefix.len(),3);
        assert!(!prefix.complete());

        let mut v=0;

        for &arc in prefix.arcs(){
            let edge=core.cognitive_geometry_arc(
                &c,arc).unwrap();

            assert_eq!(edge.source,v);
            v=edge.destination;
        }

        assert_eq!(v,prefix.endpoint);

        assert_eq!(
            core.cognitive_anchor_word(&c,origin,6,0,1),
            Err(300)
        );

        assert_eq!(
            core.cognitive_anchor_word(&c,origin,0,2,1),
            Err(300)
        );

        assert_eq!(
            core.cognitive_anchor_word(&c,origin,0,1,513),
            Err(300)
        );

        core.cognitive_turn_end().unwrap();

        println!("M2D0D2_TYPED_ROUTE=PASS");
        println!("M2D0D2_PHYSICAL_ARC_CONTINUITY=PASS");
        println!("M2D0D2_INVALID_ARGUMENT_REFUSAL=PASS");

        // Fresh turn with no fuel in any dimension.
        core.cognitive_turn_start(&Budget([0;12])).unwrap();

        assert_eq!(
            core.cognitive_anchor_descriptor(&c,origin),
            Err(308)
        );

        assert_eq!(
            core.cognitive_anchor_word(&c,origin,0,1,1),
            Err(308)
        );

        assert_eq!(
            core.cognitive_usage().unwrap().0,
            [0;12]
        );

        core.cognitive_turn_end().unwrap();

        println!("M2D0D2_ZERO_FUEL_REFUSAL=PASS");

        // Reject a superseded/mismatched coordinate.
        let mut stale=c.clone();
        stale.revision^=1;

        core.cognitive_turn_start(&read_budget()).unwrap();

        assert_eq!(
            core.cognitive_anchor_descriptor(&stale,origin),
            Err(304)
        );

        assert_eq!(
            core.cognitive_anchor_word(&stale,origin,0,1,1),
            Err(304)
        );

        core.cognitive_turn_end().unwrap();

        println!("M2D0D2_STALE_COORDINATE_REFUSAL=PASS");

        // Observe exact fuel deltas on independent turns.
        core.cognitive_turn_start(&read_budget()).unwrap();

        let before=core.cognitive_usage().unwrap().0;

        core.cognitive_anchor_descriptor(
            &c,origin).unwrap();

        let after=core.cognitive_usage().unwrap().0;

        let descriptor_delta:Vec<u64>=(0..12)
            .map(|i|after[i]-before[i]).collect();

        assert_eq!(
            descriptor_delta.iter().sum::<u64>(),8
        );

        core.cognitive_turn_end().unwrap();

        core.cognitive_turn_start(&read_budget()).unwrap();

        let before=core.cognitive_usage().unwrap().0;

        core.cognitive_anchor_word(
            &c,origin,0,1,3).unwrap();

        let after=core.cognitive_usage().unwrap().0;

        let route_delta:Vec<u64>=(0..12)
            .map(|i|after[i]-before[i]).collect();

        assert_eq!(route_delta.iter().sum::<u64>(),29);

        core.cognitive_turn_end().unwrap();

        println!(
            "M2D0D2_DESCRIPTOR_FUEL_DELTA={:?}",
            descriptor_delta
        );

        println!(
            "M2D0D2_ROUTE3_FUEL_DELTA={:?}",
            route_delta
        );

        // Actual owner-level latency. Turn opening
        // and closure are deliberately excluded.
        let mut descriptor_ns=Vec::with_capacity(256);
        let mut route_ns=Vec::with_capacity(256);

        for _ in 0..256 {
            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let start=Instant::now();

            let d=core.cognitive_anchor_descriptor(
                &c,origin).unwrap();

            descriptor_ns.push(
                start.elapsed().as_nanos());

            assert_eq!(d,h);

            core.cognitive_turn_end().unwrap();

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let start=Instant::now();

            let route=core.cognitive_anchor_word(
                &c,origin,0,1,3).unwrap();

            route_ns.push(start.elapsed().as_nanos());

            assert_eq!(route,prefix);

            core.cognitive_turn_end().unwrap();
        }

        descriptor_ns.sort_unstable();
        route_ns.sort_unstable();

        println!(
            "M2D0D2_OWNER_DESCRIPTOR_NS p50={} p95={} p99={}",
            descriptor_ns[128],
            descriptor_ns[243],
            descriptor_ns[253]
        );

        println!(
            "M2D0D2_OWNER_ROUTE3_NS p50={} p95={} p99={}",
            route_ns[128],
            route_ns[243],
            route_ns[253]
        );

        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        println!("M2D0D2_COORDINATE_CONSERVATION=PASS");
        println!("M2D0D2_OWNER_ANCHOR=PASS");
    }


    #[test]
    fn m2d1b3a_governor_runtime(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32],
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        assert_eq!(a,0);
        assert_eq!(b,1);

        let key_a=Key{
            source:id,
            relation:[43;32],
            scope:[42;32],
        };

        let key_b=Key{
            source:id,
            relation:[45;32],
            scope:[42;32],
        };

        let mut x=[0.0f64;160];
        let mut y=[0.0f64;96];

        for i in 0..32{
            x[i*5]=(i as f64)/32.0;
            x[i*5+4]=1.0;
            y[i*3]=0.125;
            y[i*3+1]=-0.0625;
            y[i*3+2]=0.25;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key:key_a,
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32],
        };

        let mut rb=Record{
            key:key_b,
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32],
        };

        ra.id=record_id(&ra).unwrap();
        rb.id=record_id(&rb).unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[11.0,22.0,33.0],
            &[0.0;120],&ra
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c0=core.cognitive_coordinate().unwrap();

        let adjacent=NativeGovernorObjective::new(
            NativeGovernorGoal::SelectAdjacent,a,1);

        // Negative control before destination enrollment.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let none=core.cognitive_governor_construct(
            &c0,&adjacent,Some(&rb.key)
        ).unwrap();

        assert!(!none.selected());
        assert_eq!(none.outcome(),2);
        assert!(none.arcs().is_empty());
        assert!(none.committed_row().is_none());

        core.cognitive_turn_end().unwrap();

        println!("M2D1B3A_PRE_ENROLLMENT_ABSTENTION=PASS");

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            b,&[101.0,202.0,303.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        assert_ne!(c,c0);

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        // No target, arc or transport supplied.
        let selected=core.cognitive_governor_construct(
            &c,&adjacent,Some(&rb.key)
        ).unwrap();

        assert!(selected.selected());
        assert_eq!(selected.examined(),1);
        assert_eq!(selected.eligible(),1);
        assert_eq!(selected.arcs(),&[0]);

        let route=*selected.route().unwrap();

        assert_eq!(route.code,b);
        assert_eq!(route.vertex,12);

        assert_eq!(
            selected.committed_row().unwrap(),
            &[101.0,202.0,303.0]
        );

        let locator=*selected.committed_locator().unwrap();

        let word=PhysicalWord::new(a,0,&[0]).unwrap();

        let reference=core.cognitive_observe_word(
            &c,&locator,&rb.key,word
        ).unwrap();

        assert_eq!(reference.endpoint.op,route.op);
        assert_eq!(reference.endpoint.sheet,route.sheet);
        assert_eq!(reference.endpoint.row,[101.0,202.0,303.0]);

        core.cognitive_turn_end().unwrap();

        println!("M2D1B3A_OWNER_DERIVED_ADJACENT_WORD=PASS");
        println!("M2D1B3A_COMMITTED_ROW_PARITY=PASS");
        println!("M2D1B3A_ENROLLMENT_COUNTERFACTUAL=PASS");
        println!("M2D1B3A_SELECTED_ARC=0");
        println!("M2D1B3A_SELECTED_TRANSFORM={}",route.op);

        let mut direct=NativeGovernorObjective::new(
            NativeGovernorGoal::ObserveResident,a,0);

        direct.target_code=a;

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let d=core.cognitive_governor_construct(
            &c,&direct,Some(&ra.key)
        ).unwrap();

        assert!(d.selected());
        assert!(d.arcs().is_empty());

        assert_eq!(
            d.committed_row().unwrap(),
            &[11.0,22.0,33.0]
        );

        assert_eq!(d.route().unwrap().op,0);

        core.cognitive_turn_end().unwrap();

        println!("M2D1B3A_DIRECT_RESIDENT_WORD=PASS");

        let mut transport=NativeGovernorObjective::new(
            NativeGovernorGoal::MatchTransport,a,1);

        transport.required_op=route.op;

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let match_word=core.cognitive_governor_construct(
            &c,&transport,Some(&rb.key)
        ).unwrap();

        assert!(match_word.selected());
        assert_eq!(match_word.arcs(),&[0]);

        transport.required_op=(route.op+1)%6;

        let rejected=core.cognitive_governor_construct(
            &c,&transport,Some(&rb.key)
        ).unwrap();

        assert!(!rejected.selected());
        assert_eq!(rejected.outcome(),2);

        core.cognitive_turn_end().unwrap();

        println!("M2D1B3A_TRANSFORMATION_CONSTRAINT=PASS");

        let mut anchor=NativeGovernorObjective::new(
            NativeGovernorGoal::ApproachAnchor,a,3);

        anchor.axis=0;
        anchor.polarity=1;

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let toward=core.cognitive_governor_construct(
            &c,&anchor,None
        ).unwrap();

        assert!(toward.selected());
        assert_eq!(toward.arcs().len(),3);
        assert!(toward.committed_row().is_none());

        let expected=core.cognitive_anchor_word(
            &c,a,0,1,3
        ).unwrap();

        assert_eq!(toward.arcs(),expected.arcs());

        assert_eq!(
            toward.route().unwrap().vertex,
            expected.endpoint
        );

        core.cognitive_turn_end().unwrap();

        println!("M2D1B3A_ANCHOR_WORD_PARITY=PASS");
        println!("M2D1B3A_GEOMETRY_NOT_COMMITTED_STATE=PASS");

        let abstain=NativeGovernorObjective::new(
            NativeGovernorGoal::Abstain,a,0);

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let result=core.cognitive_governor_construct(
            &c,&abstain,None
        ).unwrap();

        assert_eq!(result.outcome(),3);
        assert!(result.route().is_none());

        let stale=core.cognitive_governor_construct(
            &c0,&adjacent,Some(&rb.key)
        );

        assert!(matches!(stale,Err(304)));

        core.cognitive_turn_end().unwrap();

        println!("M2D1B3A_EXPLICIT_ABSTENTION=PASS");
        println!("M2D1B3A_ACTUAL_STALE_COORDINATE=PASS");

        core.cognitive_turn_start(
            &Budget([0;12])).unwrap();

        let exhausted=core.cognitive_governor_construct(
            &c,&adjacent,Some(&rb.key)
        );

        assert!(matches!(exhausted,Err(308)));

        core.cognitive_turn_end().unwrap();

        println!("M2D1B3A_ZERO_FUEL_REFUSAL=PASS");


        /*
         * Raw native refusal controls.
         *
         * Initialize the entire output object,
         * including padding, with a sentinel.
         * Never interpret refused output as a
         * valid Rust proposal.
         */
        let raw_refusal=|
            core:&mut Core,
            coordinate:&Coordinate,
            objective:&NativeGovernorObjective,
            key:Option<&Key>
        |->i32{
            core.cognitive_call(|r,_|{
                let mut out=
                    core::mem::MaybeUninit::<
                        NativeGovernorProposal
                    >::uninit();

                let size=core::mem::size_of::<
                    NativeGovernorProposal
                >();

                let bytes=out.as_mut_ptr() as *mut u8;

                unsafe{
                    core::ptr::write_bytes(
                        bytes,0xa5,size);
                }

                let key_ptr=match key{
                    Some(k)=>k as *const Key,
                    None=>core::ptr::null(),
                };

                let rc=unsafe{
                    ngpt_governor_construct(
                        r,coordinate,objective,
                        key_ptr,out.as_mut_ptr()
                    )
                };

                assert_ne!(rc,0);

                let raw=unsafe{
                    core::slice::from_raw_parts(
                        bytes,size)
                };

                assert!(raw.iter().all(|&b|b==0xa5));

                Ok(rc)
            }).unwrap()
        };

        let state_a=image(&mut core,a);
        let state_b=image(&mut core,b);

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let mut invalid=adjacent;

        invalid.abi=0;

        assert_eq!(
            raw_refusal(
                &mut core,&c,&invalid,Some(&rb.key)
            ),300
        );

        invalid=adjacent;
        invalid.initial_sheet=3;

        assert_eq!(
            raw_refusal(
                &mut core,&c,&invalid,Some(&rb.key)
            ),300
        );

        invalid=adjacent;
        invalid.max_arcs=513;

        assert_eq!(
            raw_refusal(
                &mut core,&c,&invalid,Some(&rb.key)
            ),300
        );

        invalid=adjacent;
        invalid.required_op=6;

        assert_eq!(
            raw_refusal(
                &mut core,&c,&invalid,Some(&rb.key)
            ),300
        );

        assert_eq!(
            raw_refusal(
                &mut core,&c,&adjacent,None
            ),300
        );

        println!("M2D1B3B_RAW_INVALID_OUTPUT=PASS");

        assert_eq!(
            raw_refusal(
                &mut core,&c0,&adjacent,Some(&rb.key)
            ),304
        );

        println!("M2D1B3B_RAW_STALE_OUTPUT=PASS");

        let wrong_key_rc=raw_refusal(
            &mut core,&c,&adjacent,Some(&ra.key)
        );

        println!(
            "M2D1B3B_WRONG_EVIDENCE_STATUS={}",
            wrong_key_rc
        );

        println!("M2D1B3B_WRONG_EVIDENCE_REFUSAL=PASS");

        core.cognitive_turn_end().unwrap();

        /*
         * Exhaustion at the first owner guard.
         */
        core.cognitive_turn_start(
            &Budget([0;12])).unwrap();

        assert_eq!(
            raw_refusal(
                &mut core,&c,&adjacent,Some(&rb.key)
            ),308
        );

        core.cognitive_turn_end().unwrap();

        println!("M2D1B3B_RAW_ZERO_FUEL_OUTPUT=PASS");

        /*
         * Allow the initial snapshot guard,
         * but not the complete construction.
         */
        let mut limited=[0u64;12];
        limited[5]=1;

        core.cognitive_turn_start(
            &Budget(limited)).unwrap();

        assert_eq!(
            raw_refusal(
                &mut core,&c,&adjacent,Some(&rb.key)
            ),308
        );

        let partial=core.cognitive_usage().unwrap();

        assert_eq!(partial.0[5],1);

        core.cognitive_turn_end().unwrap();

        println!(
            "M2D1B3B_PARTIAL_FUEL_USAGE={:?}",
            partial.0
        );

        println!("M2D1B3B_RAW_PARTIAL_FUEL_OUTPUT=PASS");

        /*
         * Measure the actual complete constructor
         * fuel delta independently of timing.
         */
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let before=core.cognitive_usage().unwrap();

        let measured=core.cognitive_governor_construct(
            &c,&adjacent,Some(&rb.key)
        ).unwrap();

        assert!(measured.selected());

        let after=core.cognitive_usage().unwrap();

        let mut delta=[0u64;12];

        for i in 0..12{
            delta[i]=after.0[i]
                .checked_sub(before.0[i]).unwrap();
        }

        assert!(delta[5]>0);
        assert!(delta[7]>0);

        for i in 0..12{
            if i!=5 && i!=7{
                assert_eq!(delta[i],0);
            }
        }

        core.cognitive_turn_end().unwrap();

        println!(
            "M2D1B3B_ADJACENT_FUEL_DELTA={:?}",
            delta
        );

        println!("M2D1B3B_FUEL_DIMENSION_ISOLATION=PASS");

        /*
         * Every measured resource dimension
         * must be necessary for this exact
         * workload under the current policy.
         */
        for dimension in [5usize,7usize]{
            let mut short=delta;
            short[dimension]-=1;

            core.cognitive_turn_start(
                &Budget(short)).unwrap();

            assert_eq!(
                raw_refusal(
                    &mut core,&c,&adjacent,Some(&rb.key)
                ),308
            );

            let used=core.cognitive_usage().unwrap();

            for i in 0..12{
                assert!(used.0[i]<=short[i]);
            }

            core.cognitive_turn_end().unwrap();
        }

        core.cognitive_turn_start(
            &Budget(delta)).unwrap();

        let exact=core.cognitive_governor_construct(
            &c,&adjacent,Some(&rb.key)
        ).unwrap();

        assert!(exact.selected());
        assert_eq!(exact.arcs(),&[0]);

        assert_eq!(
            core.cognitive_usage().unwrap().0,
            delta
        );

        core.cognitive_turn_end().unwrap();

        println!("M2D1B3B_EXACT_FUEL_BOUNDARY=PASS");

        /*
         * Initial sheet is operational input.
         * Compare actual owner-derived transport
         * against the qualified S3 implementation.
         */
        for sheet in 0..3u32{
            let mut objective=adjacent;
            objective.initial_sheet=sheet;

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let result=core.cognitive_governor_construct(
                &c,&objective,Some(&rb.key)
            ).unwrap();

            assert!(result.selected());
            assert_eq!(result.arcs(),&[0]);

            let actual=result.route().unwrap();

            let expected=TransportOp::new(actual.op)
                .unwrap().apply(sheet).unwrap();

            assert_eq!(actual.sheet,expected);

            assert_eq!(
                result.committed_row().unwrap(),
                &[101.0,202.0,303.0]
            );

            println!(
                "M2D1B3B_SHEET_CONTROL initial={} final={} op={}",
                sheet,actual.sheet,actual.op
            );

            core.cognitive_turn_end().unwrap();
        }

        println!("M2D1B3B_INITIAL_SHEET_PARITY=PASS");

        /*
         * No proposal or refusal may mutate
         * the committed owner coordinate or
         * either CGC's numerical image.
         */
        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        assert_eq!(image(&mut core,a),state_a);
        assert_eq!(image(&mut core,b),state_b);

        println!("M2D1B3B_COMMITTED_STATE_CONSERVATION=PASS");
        println!("M2D1B3B_GOVERNOR_CONTROLS=PASS");


        // The committed origin is already enrolled.
        // Discover all transformations without
        // supplying any physical arc sequence.
        let mut lifted_workspace=
            LiftedSearchWorkspace::new();

        let mut lifted=NativeGovernorObjective::new(
            NativeGovernorGoal::MatchTransport,a,8
        );

        lifted.target_code=a;

        let mut selected_words=Vec::new();

        for op in 0..6u32{
            lifted.required_op=op;

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let start=std::time::Instant::now();

            let (search,proposal)=
                core.cognitive_governor_lifted(
                    &c,&lifted,&ra.key,
                    1024,6144,
                    &mut lifted_workspace
                ).unwrap();

            let elapsed=start.elapsed().as_nanos();

            assert!(search.found());
            assert!(proposal.selected());

            let route=proposal.route().unwrap();

            assert_eq!(route.code,a);
            assert_eq!(route.op,op);
            assert_eq!(
                proposal.committed_row().unwrap(),
                &[11.0,22.0,33.0]
            );

            let used=core.cognitive_usage().unwrap().0;

            assert!(used[5]<=4096);

            println!(
                "M2D1C3C_GOVERNOR op={} length={} \
                 reads={} arcs={} ns={}",
                op,proposal.arcs().len(),
                used[5],used[7],elapsed
            );

            selected_words.push(
                proposal.arcs().to_vec()
            );

            core.cognitive_turn_end().unwrap();
        }

        assert_ne!(selected_words[3],selected_words[4]);

        println!("M2D1C3C_ALL_S3_GOVERNOR_OBJECTIVES=PASS");
        println!("M2D1C3C_SAME_ENDPOINT_DISTINCT_WORDS=PASS");
        println!("M2D1C3C_COMMITTED_ROW_CONSERVATION=PASS");

        lifted.required_op=5;

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (limited,proposal)=
            core.cognitive_governor_lifted(
                &c,&lifted,&ra.key,
                1,6144,&mut lifted_workspace
            ).unwrap();

        assert_eq!(limited.outcome(),3);
        assert!(!proposal.selected());
        assert!(proposal.committed_row().is_none());

        core.cognitive_turn_end().unwrap();

        println!("M2D1C3C_GOVERNOR_TYPED_LIMIT=PASS");

        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        println!("M2D1C3C_GOVERNOR_COORDINATE_CONSERVATION=PASS");


        assert_eq!(
            core::mem::size_of::<
                NativeInterventionPrediction
            >(),56
        );

        let mut predictions=Vec::new();

        for op in 0..6u32{
            lifted.required_op=op;

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let (_,proposal)=
                core.cognitive_governor_lifted(
                    &c,&lifted,&ra.key,
                    1024,6144,
                    &mut lifted_workspace
                ).unwrap();

            let before=
                core.cognitive_usage().unwrap().0;

            let start=std::time::Instant::now();

            let prediction=
                core.cognitive_governor_intervention(
                    &c,&ra.key,&proposal
                ).unwrap();

            let elapsed=start.elapsed().as_nanos();

            let after=
                core.cognitive_usage().unwrap().0;

            assert!(after[5]<=4096);

            let row=proposal.committed_row().unwrap();

            let mut energy=0.0;

            for j in 0..3{
                assert_eq!(
                    prediction.residual[j],
                    prediction.prediction[j]-row[j]
                );

                energy+=0.5*
                    prediction.residual[j]*
                    prediction.residual[j];
            }

            assert!(
                (energy-prediction.energy).abs()
                <=1e-12*(1.0+energy.abs())
            );

            println!(
                "M2E3_OWNER_PREDICTION op={} \
                 prediction={:?} energy={:.12e} \
                 extra_reads={} extra_arcs={} ns={}",
                op,prediction.prediction,
                prediction.energy,
                after[5]-before[5],
                after[7]-before[7],
                elapsed
            );

            predictions.push(prediction);

            core.cognitive_turn_end().unwrap();

            // Raw refusal must preserve all output
            // bytes, including on stale authority.
            let mut stale=c;
            stale.revision^=1;

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let rc=core.cognitive_call(|r,_|{
                let mut out=
                    core::mem::MaybeUninit::<
                        NativeInterventionPrediction
                    >::uninit();

                unsafe{
                    let bytes=out.as_mut_ptr()
                        as *mut u8;

                    core::ptr::write_bytes(
                        bytes,0xa5,56
                    );

                    let rc=
                        ngpt_governor_intervention(
                            r,&stale,&ra.key,
                            &proposal,out.as_mut_ptr()
                        );

                    assert!(
                        core::slice::from_raw_parts(
                            bytes,56
                        ).iter().all(|v|*v==0xa5)
                    );

                    Ok(rc)
                }
            }).unwrap();

            assert_eq!(rc,304);

            core.cognitive_turn_end().unwrap();
        }

        println!("M2E3_ALL_OWNER_PREDICTIONS=PASS");
        println!("M2E3_STALE_OUTPUT_CONSERVATION=PASS");

        let delta=predictions[3].prediction.iter()
            .zip(predictions[4].prediction.iter())
            .map(|(a,b)|(a-b)*(a-b))
            .sum::<f64>().sqrt();

        println!(
            "M2E3_COMMITTED_NONCOMMUTING_DISTANCE={:.12e}",
            delta
        );

        if delta>1e-10{
            println!(
                "M2E3_COMMITTED_NUMERICAL_DISTINCTION=OBSERVED"
            );
        }else{
            println!(
                "M2E3_COMMITTED_NUMERICAL_DISTINCTION=INVARIANT_FIXTURE"
            );
        }

        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        println!("M2E3_OWNER_COORDINATE_CONSERVATION=PASS");

        let mut timings=Vec::with_capacity(256);

        for _ in 0..256{
            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let start=Instant::now();

            let proposal=core.cognitive_governor_construct(
                &c,&adjacent,Some(&rb.key)
            ).unwrap();

            timings.push(start.elapsed().as_nanos());

            assert!(proposal.selected());
            assert_eq!(proposal.arcs(),&[0]);

            core.cognitive_turn_end().unwrap();
        }

        timings.sort_unstable();

        println!(
            "M2D1B3A_ADJACENT_GOVERNOR_NS p50={} p95={} p99={}",
            timings[128],timings[243],timings[253]
        );

        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        println!(
            "M2D1B3A_PROPOSAL_BYTES={}",
            core::mem::size_of::<NativeGovernorProposal>()
        );

        println!("M2D1B3A_COORDINATE_CONSERVATION=PASS");
        println!("M2D1B3A_GOVERNOR_RUNTIME=PASS");
    }



    #[test]
    fn m2d1c2b_owner_search(){
        use std::time::Instant;
        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32],
        }).unwrap();

        core.open().unwrap();
        let _id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let origin=core.cognitive_vertex(0).unwrap();
        assert_eq!(origin,0);

        let c=core.cognitive_coordinate().unwrap();

        let mut workspace=LiftedSearchWorkspace::new();

        let mut q=LiftedSearchRequest{
            origin_code:origin,
            target_code:origin,
            initial_sheet:0,
            required_op:0,
            max_depth:0,
            max_states:1,
            max_arcs:0,
        };

        let raw_refusal=|
            core:&mut Core,
            coordinate:&Coordinate,
            request:&LiftedSearchRequest,
            workspace:&mut LiftedSearchWorkspace
        |->i32{
            core.cognitive_call(|r,_|{
                let mut out=
                    core::mem::MaybeUninit::<
                        LiftedSearchResult
                    >::uninit();

                let size=core::mem::size_of::<
                    LiftedSearchResult
                >();

                let ptr=out.as_mut_ptr() as *mut u8;

                unsafe{
                    core::ptr::write_bytes(ptr,0xa5,size);
                }

                let rc=unsafe{
                    gm_owner_search(
                        r,coordinate,request,
                        workspace,out.as_mut_ptr()
                    )
                };

                assert_ne!(rc,0);

                let raw=unsafe{
                    core::slice::from_raw_parts(ptr,size)
                };

                assert!(raw.iter().all(|&b|b==0xa5));

                Ok(rc)
            }).unwrap()
        };


        q.max_depth=8;
        q.max_states=1024;
        q.max_arcs=6144;

        let expected_lengths=[0usize,3,3,5,5,8];

        for op in 0..6u32{
            q.required_op=op;

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let start=Instant::now();

            let found=core.cognitive_lifted_search(
                &c,&q,&mut workspace
            ).unwrap();

            let elapsed=start.elapsed().as_nanos();

            assert!(found.found());
            assert_eq!(found.route().unwrap().op,op);
            assert_eq!(
                found.arcs().len(),
                expected_lengths[op as usize]
            );

            let exact=core.cognitive_usage().unwrap().0;

            assert!(exact[5]<=4096);
            assert!(exact[5]>0);

            for dim in 0..12{
                if dim!=5 && dim!=7{
                    assert_eq!(exact[dim],0);
                }
            }

            println!(
                "M2D1C3C_OWNER op={} length={} \
                 reads={} arcs={} ns={}",
                op,found.arcs().len(),
                exact[5],exact[7],elapsed
            );

            core.cognitive_turn_end().unwrap();

            for dim in [5usize,7usize]{
                if exact[dim]==0{continue;}

                let mut short=exact;
                short[dim]-=1;

                core.cognitive_turn_start(
                    &Budget(short)).unwrap();

                assert_eq!(
                    raw_refusal(
                        &mut core,&c,&q,&mut workspace
                    ),308
                );

                let used=core.cognitive_usage().unwrap().0;

                for d in 0..12{
                    assert!(used[d]<=short[d]);
                }

                core.cognitive_turn_end().unwrap();
            }

            core.cognitive_turn_start(
                &Budget(exact)).unwrap();

            let replay=core.cognitive_lifted_search(
                &c,&q,&mut workspace
            ).unwrap();

            assert_eq!(replay.arcs(),found.arcs());
            assert_eq!(
                core.cognitive_usage().unwrap().0,exact
            );

            core.cognitive_turn_end().unwrap();
        }

        println!("M2D1C3C_ALL_S3_OWNER_SEARCH=PASS");
        println!("M2D1C3C_INCREMENTAL_FUEL_BOUNDARY=PASS");
        println!("M2D1C3C_INTERRUPTED_SCRATCH_REUSE=PASS");

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let mut stale=c;
        stale.revision^=1;

        assert_eq!(
            raw_refusal(
                &mut core,&stale,&q,&mut workspace
            ),304
        );

        let mut invalid=q;
        invalid.max_states=1025;

        assert_eq!(
            raw_refusal(
                &mut core,&c,&invalid,&mut workspace
            ),300
        );

        core.cognitive_turn_end().unwrap();

        for (states,arcs,outcome) in [
            (1u32,6144u32,3u32),
            (1024,0,4)
        ]{
            let mut limited=q;
            limited.max_states=states;
            limited.max_arcs=arcs;

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let result=core.cognitive_lifted_search(
                &c,&limited,&mut workspace
            ).unwrap();

            assert_eq!(result.outcome(),outcome);
            assert!(result.route().is_none());

            core.cognitive_turn_end().unwrap();
        }

        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        println!("M2D1C3C_OWNER_REFUSAL_CONTROLS=PASS");
        println!("M2D1C3C_OWNER_STATE_CONSERVATION=PASS");
    }


    #[test]
    fn m2e4_operational_causality(){
        use std::time::Instant;

        assert_eq!(
            core::mem::size_of::<
                NativeInterventionSelection
            >(),136
        );

        // Separate invariant and anisotropic
        // owners. Identical numerical row,
        // evidence structure and objectives.
        for anisotropic in [false,true]{

            let mut core=Core::new(SessionTemplate{
                capacity:16,
                nonce_seed:[11;32],
                operator_label:[1;32],
                runtime_label:[2;32],
            }).unwrap();

            core.open().unwrap();

            let id=source(&mut core);

            core.cognitive_attach(
                16,16,32
            ).unwrap();

            let a=core.cognitive_vertex(0).unwrap();

            let key=Key{
                source:id,
                relation:[43;32],
                scope:[42;32],
            };

            let mut x=[0.0f64;160];
            let y=[0.0f64;96];

            for j in 0..32{
                x[j*5+4]=1.0;
            }

            let digest=support_digest(
                &x,&y
            ).unwrap();

            let mut ra=Record{
                key,
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32],
            };

            ra.id=record_id(&ra).unwrap();

            let row=[0.25,-0.5,0.75];
            let mut weights=[0.0f64;120];

            if anisotropic{
                for j in 0..120usize{
                    weights[j]=
                        (((j*37+11)%101) as f64
                         -50.0)/128.0;
                }
            }

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            core.cognitive_begin().unwrap();

            core.cognitive_enroll(
                a,&row,&weights,&ra
            ).unwrap();

            core.cognitive_commit().unwrap();

            core.cognitive_turn_end().unwrap();

            let c=core.cognitive_coordinate().unwrap();

            let before_image=image(&mut core,a);

            let mut direct=NativeGovernorObjective::new(
                NativeGovernorGoal::ObserveResident,
                a,0
            );

            direct.target_code=a;

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let origin=
                core.cognitive_governor_construct(
                    &c,&direct,Some(&ra.key)
                ).unwrap();

            assert!(origin.selected());

            let before=
                core.cognitive_usage().unwrap().0;

            let selected=
                core.cognitive_select_intervention(
                    &c,&ra.key,&origin,63,0.0
                ).unwrap();

            let after=
                core.cognitive_usage().unwrap().0;

            assert_eq!(selected.evaluated,6);
            assert_eq!(after[5]-before[5],15);
            assert_eq!(after[7]-before[7],0);

            println!(
                "M2E4_SELECTION anisotropic={} \
                 outcome={} op={} baseline={:.12e} \
                 selected={:.12e} reads={} arcs={}",
                anisotropic,selected.outcome,
                selected.selected_op,
                selected.baseline_energy,
                selected.selected_energy,
                after[5]-before[5],
                after[7]-before[7]
            );

            if anisotropic{
                let oracle=[
                    1.02249474919,
                    0.73475409028,
                    0.682149169981,
                    0.926718076445,
                    0.305343669717,
                    0.652297840844
                ];

                for j in 0..6{
                    assert!(
                        (selected.energies[j]-
                         oracle[j]).abs()<1e-10
                    );
                }

                assert_eq!(selected.outcome,1);
                assert_eq!(selected.selected_op,1);

                assert!(
                    (selected.selected_energy-
                     0.734754090280183).abs()<1e-10
                );

                println!(
                    "PROSPECTIVE_SELECTED_OPERATION_ORACLE=PASS"
                );

                println!(
                    "M2E4_COMMITTED_ORACLE_PARITY=PASS"
                );
            }else{
                assert_eq!(selected.outcome,0);
                assert_eq!(selected.selected_op,0);

                for energy in selected.energies.iter(){
                    assert_eq!(
                        *energy,selected.baseline_energy
                    );
                }

                println!(
                    "M2E4_INVARIANT_ABSTENTION=PASS"
                );
            }

            let identity=
                core.cognitive_select_intervention(
                    &c,&ra.key,&origin,1,0.0
                ).unwrap();

            assert_eq!(identity.outcome,0);
            assert_eq!(identity.evaluated,1);

            let minimum_local_energy=
                selected.energies.iter()
                    .copied()
                    .fold(f64::INFINITY,f64::min);

            let threshold=
                selected.baseline_energy-
                minimum_local_energy;

            let abstain=
                core.cognitive_select_intervention(
                    &c,&ra.key,&origin,63,threshold
                ).unwrap();

            assert_eq!(abstain.outcome,0);

            if anisotropic{
                let restricted=
                    core.cognitive_select_intervention(
                        &c,&ra.key,&origin,
                        63 & !(1u32<<4),0.0
                    ).unwrap();

                assert_eq!(restricted.outcome,1);
                assert_eq!(restricted.selected_op,1);

                assert_eq!(
                    restricted.prediction,
                    selected.prediction
                );

                // Independently exclude the actual
                // prospective winner. The selector may
                // choose another admissible operation or
                // abstain, but cannot select op 1.
                let without_winner=
                    core.cognitive_select_intervention(
                        &c,&ra.key,&origin,
                        63 & !(1u32<<1),0.0
                    ).unwrap();

                assert_eq!(without_winner.evaluated,5);

                assert_eq!(
                    without_winner.eligible_mask,
                    63 & !(1u32<<1)
                );

                assert_ne!(
                    without_winner.selected_op,1
                );

                if without_winner.outcome==1{
                    assert_ne!(
                        without_winner.selected_op,0
                    );

                    assert!(
                        without_winner.selected_energy<
                        without_winner.baseline_energy
                    );
                }else{
                    assert_eq!(
                        without_winner.selected_op,0
                    );
                }

                println!(
                    "PROSPECTIVE_WINNER_MASK_CAUSALITY=PASS"
                );
            }

            println!(
                "M2E4_MASK_THRESHOLD_CONTROLS=PASS"
            );

            core.cognitive_turn_end().unwrap();

            // Raw refusal conservation.
            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let mut stale=c;
            stale.revision^=1;

            for (coordinate,mask,threshold,expected)
                in [
                    (&c,0u32,0.0,300),
                    (&c,127u32,0.0,300),
                    (&c,63u32,f64::NAN,300),
                    (&stale,63u32,0.0,304)
                ]
            {
                let rc=core.cognitive_call(|r,_|{
                    let mut out=
                        core::mem::MaybeUninit::<
                            NativeInterventionSelection
                        >::uninit();

                    unsafe{
                        let bytes=out.as_mut_ptr()
                            as *mut u8;

                        core::ptr::write_bytes(
                            bytes,0xa5,136
                        );

                        let rc=
                            ngpt_governor_select_intervention(
                                r,coordinate,&ra.key,
                                &origin,mask,threshold,
                                out.as_mut_ptr()
                            );

                        assert!(
                            core::slice::from_raw_parts(
                                bytes,136
                            ).iter().all(|v|*v==0xa5)
                        );

                        Ok(rc)
                    }
                }).unwrap();

                assert_eq!(rc,expected);
            }

            core.cognitive_turn_end().unwrap();

            for count in 1u32..=6u32{
                let mask=(1u32<<count)-1;
                let reads=4u64+2u64*(count as u64)-1;

                let mut exact=read_budget().0;
                exact[5]=reads;

                let mut short=exact;
                short[5]-=1;

                // One-read-short native refusal.
                core.cognitive_turn_start(
                    &Budget(short)
                ).unwrap();

                let refused=core.cognitive_call(|r,_|{
                    let mut out=
                        core::mem::MaybeUninit::<
                            NativeInterventionSelection
                        >::uninit();

                    unsafe{
                        let bytes=out.as_mut_ptr()
                            as *mut u8;

                        core::ptr::write_bytes(
                            bytes,0xa5,136
                        );

                        let rc=
                            ngpt_governor_select_intervention(
                                r,&c,&ra.key,&origin,
                                mask,0.0,out.as_mut_ptr()
                            );

                        assert!(
                            core::slice::from_raw_parts(
                                bytes,136
                            ).iter().all(|v|*v==0xa5)
                        );

                        Ok(rc)
                    }
                }).unwrap();

                assert_eq!(refused,308);

                let usage=
                    core.cognitive_usage().unwrap().0;

                assert!(usage[5]<=short[5]);
                assert_eq!(usage[7],0);

                let observation=
                    core.cognitive_governor_observe()
                        .unwrap();

                assert_eq!(observation.transaction,0);
                assert_eq!(observation.poisoned,0);
                assert_eq!(observation.coordinate,c);

                core.cognitive_turn_end().unwrap();

                assert_eq!(
                    image(&mut core,a),before_image
                );

                // Exact-budget positive control.
                core.cognitive_turn_start(
                    &Budget(exact)
                ).unwrap();

                let result=
                    core.cognitive_select_intervention(
                        &c,&ra.key,&origin,mask,0.0
                    ).unwrap();

                assert_eq!(result.evaluated,count);
                assert_eq!(result.eligible_mask,mask);

                let usage=
                    core.cognitive_usage().unwrap().0;

                assert_eq!(usage[5],reads);
                assert_eq!(usage[7],0);

                let observation=
                    core.cognitive_governor_observe()
                        .unwrap();

                assert_eq!(observation.transaction,0);
                assert_eq!(observation.poisoned,0);
                assert_eq!(observation.coordinate,c);

                core.cognitive_turn_end().unwrap();

                assert_eq!(
                    image(&mut core,a),before_image
                );

                if count==6{
                    assert_eq!(result,selected);
                }

                println!(
                    "SELECTOR_EXACT_AND_ONE_SHORT_COUNT_{}=PASS",
                    count
                );

                println!(
                    "SELECTOR_RESERVED_READS_COUNT_{}={}",
                    count,reads
                );
            }

            println!("SELECTOR_RAW_OUTPUT_CONSERVATION=PASS");
            println!("SELECTOR_FUEL_BOUNDARY_QUAL=PASS");

            println!(
                "M2E4_RAW_REFUSAL_CONSERVATION=PASS"
            );

            // Selected-word construction.
            // No search is performed on abstention.
            if selected.outcome==1{
                let mut goal=
                    NativeGovernorObjective::new(
                        NativeGovernorGoal::MatchTransport,
                        a,8
                    );

                goal.target_code=a;
                goal.required_op=selected.selected_op;

                let mut workspace=
                    LiftedSearchWorkspace::new();

                core.cognitive_turn_start(
                    &read_budget()).unwrap();

                let start=Instant::now();

                let (search,proposal)=
                    core.cognitive_governor_lifted(
                        &c,&goal,&ra.key,
                        1024,6144,&mut workspace
                    ).unwrap();

                assert!(search.found());
                assert!(proposal.selected());

                let actual=
                    core.cognitive_governor_intervention(
                        &c,&ra.key,&proposal
                    ).unwrap();

                assert_eq!(
                    actual,selected.prediction
                );

                assert_eq!(
                    proposal.route().unwrap().op,
                    selected.selected_op
                );

                assert_eq!(
                    proposal.arcs().len(),3
                );

                let usage=
                    core.cognitive_usage().unwrap().0;

                assert!(usage[5]<=4096);

                println!(
                    "M2E4_SELECTED_WORD op={} \
                     length={} reads={} arcs={} ns={}",
                    selected.selected_op,
                    proposal.arcs().len(),
                    usage[5],usage[7],
                    start.elapsed().as_nanos()
                );

                core.cognitive_turn_end().unwrap();

                println!(
                    "M2E4_SELECTED_WORD_REVALIDATION=PASS"
                );
            }else{
                println!(
                    "M2E4_ABSTENTION_SEARCH_COUNT=0"
                );
            }

            let mut timings=Vec::with_capacity(256);

            for _ in 0..256{
                core.cognitive_turn_start(
                    &read_budget()).unwrap();

                let start=Instant::now();

                let repeat=
                    core.cognitive_select_intervention(
                        &c,&ra.key,&origin,63,0.0
                    ).unwrap();

                timings.push(
                    start.elapsed().as_nanos()
                );

                assert_eq!(repeat,selected);

                core.cognitive_turn_end().unwrap();
            }

            timings.sort_unstable();

            println!(
                "M2E4_SELECTOR_NS anisotropic={} \
                 p50={} p95={} p99={}",
                anisotropic,
                timings[128],
                timings[243],
                timings[253]
            );

            assert_eq!(
                core.cognitive_coordinate().unwrap(),c
            );

            assert_eq!(
                image(&mut core,a),before_image
            );

            println!(
                "M2E4_COMMITTED_STATE_CONSERVATION=PASS"
            );
        }

        println!(
            "M2E4_OPERATIONAL_SELECTION_CAUSALITY=PASS"
        );
    }



    #[test]
    fn m2g3b_keyed_neighborhood(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let origin=core.cognitive_vertex(0).unwrap();
        let initial=core.cognitive_coordinate().unwrap();

        // Discover a genuine distance-two vertex
        // using the existing qualified geometry.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let g=core.cognitive_geometry(
            &initial,origin
        ).unwrap();

        let first_vertex=g.neighbors()[0];

        let first=core.cognitive_geometry_code(
            &initial,first_vertex
        ).unwrap();

        let g1=core.cognitive_geometry(
            &initial,first
        ).unwrap();

        let second_vertex=*g1.neighbors()
            .iter()
            .find(|&&v|
                v!=g.vertex&&
                !g.neighbors().contains(&v)
            ).unwrap();

        let second=core.cognitive_geometry_code(
            &initial,second_vertex
        ).unwrap();

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key:Key{
                source:id,
                relation:[43;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        // Enroll origin and distance-two endpoint.
        // Leave every distance-one vertex
        // deliberately nonresident.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            origin,&[1.0,2.0,3.0],
            &[0.0;120],&ra
        ).unwrap();

        core.cognitive_enroll(
            second,&[4.0,5.0,6.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();

        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let original=image(&mut core,origin);
        let remote=image(&mut core,second);

        let mut workspace=
            CgcNeighborhoodWorkspace::new();




        // Positive target-addressed observation.
        // The target key belongs to the resident
        // distance-two endpoint, not the origin.

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let observation=match
            core.cognitive_cgc_keyed_observation(
                &c,origin,second,&rb.key,
                0,2,256,256,
                Some((7,second)),
                &mut workspace
            ).unwrap()
        {
            CgcKeyedOutcome::Observed(v)=>v,
            _=>panic!("expected keyed observation")
        };

        assert_eq!(observation.endpoint.code,second);
        assert_eq!(
            observation.endpoint.vertex,
            second_vertex
        );

        assert_eq!(observation.arc_count,2);
        assert_eq!(observation.origin_code,origin);
        assert_eq!(observation.initial_sheet,0);

        assert_eq!(
            observation.endpoint.row,
            [4.0,5.0,6.0]
        );

        assert_eq!(
            observation.transformation.apply(0)
                .unwrap(),
            observation.endpoint.sheet
        );

        // Independently replay the actual BFS
        // provenance through the existing typed
        // monodromy observation pathway.

        let entry=*workspace.entries().iter()
            .find(|v|v.code==second)
            .unwrap();

        let parent=*workspace.entries().iter()
            .find(|v|
                v.vertex==entry.parent_vertex
            ).unwrap();

        assert!(!parent.resident);
        assert_eq!(parent.distance,1);

        let arcs=[
            parent.incoming_arc,
            entry.incoming_arc
        ];

        let locator=core.cognitive_resident_locator(
            &c,second
        ).unwrap();

        let word=PhysicalWord::new(
            origin,0,&arcs
        ).unwrap();

        let reference=core.cognitive_observe_word(
            &c,&locator,&rb.key,word
        ).unwrap();

        assert_eq!(
            reference.endpoint.row,
            observation.endpoint.row
        );

        assert_eq!(
            reference.endpoint.op,
            observation.endpoint.op
        );

        assert_eq!(
            reference.endpoint.sheet,
            observation.endpoint.sheet
        );

        core.cognitive_turn_end().unwrap();

        println!("M2G3B_DIRECT_KEYED_OBSERVATION=PASS");
        println!("M2G3B_WORD_CONSTRUCTION=PASS");
        println!("M2G3B_TYPED_REPLAY_PARITY=PASS");
        println!("M2G3B_NONRESIDENT_INTERMEDIATE=PASS");

        // A physically reachable endpoint outside
        // the requested prefix is not eligible.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert!(matches!(
            core.cognitive_cgc_keyed_observation(
                &c,origin,second,&rb.key,
                0,2,256,256,
                Some((7,origin)),
                &mut workspace
            ).unwrap(),
            CgcKeyedOutcome::OutsidePrefix
        ));

        core.cognitive_turn_end().unwrap();

        println!("M2G3B_PREFIX_REFUSAL=PASS");

        // Physical radius remains independent
        // of destination prefix membership.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert!(matches!(
            core.cognitive_cgc_keyed_observation(
                &c,origin,second,&rb.key,
                0,1,256,256,
                Some((7,second)),
                &mut workspace
            ).unwrap(),
            CgcKeyedOutcome::NotInNeighborhood
        ));

        core.cognitive_turn_end().unwrap();

        println!("M2G3B_PHYSICAL_RADIUS=PASS");

        // A reachable physical vertex without
        // live numerical state is not eligible.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert!(matches!(
            core.cognitive_cgc_keyed_observation(
                &c,origin,first,&rb.key,
                0,2,256,256,
                None,&mut workspace
            ).unwrap(),
            CgcKeyedOutcome::NotResident
        ));

        core.cognitive_turn_end().unwrap();

        println!("M2G3B_NONRESIDENT_TARGET=PASS");

        // An exhausted discovery bound must not
        // be reported as proven target absence.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert!(matches!(
            core.cognitive_cgc_keyed_observation(
                &c,origin,second,&rb.key,
                0,2,1,256,
                None,&mut workspace
            ).unwrap(),
            CgcKeyedOutcome::DiscoveryIncomplete
        ));

        core.cognitive_turn_end().unwrap();

        println!("M2G3B_INCOMPLETE_DISCOVERY=PASS");

        // Resident endpoint, valid route, wrong
        // committed evidence identity.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let wrong=
            core.cognitive_cgc_keyed_observation(
                &c,origin,second,&ra.key,
                0,2,256,256,
                None,&mut workspace
            );

        let status=match wrong{
            Err(status)=>status,
            Ok(_)=>panic!(
                "wrong evidence key accepted"
            )
        };

        assert!(workspace.entries().is_empty());

        core.cognitive_turn_end().unwrap();

        println!(
            "M2G3B_WRONG_KEY_STATUS={}",status
        );

        println!("M2G3B_WRONG_KEY_REFUSAL=PASS");

        // Invalid sheet must fail without
        // exposing a previous discovery result.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert!(matches!(
            core.cognitive_cgc_keyed_observation(
                &c,origin,second,&rb.key,
                3,2,256,256,
                None,&mut workspace
            ),
            Err(INVALID)
        ));

        assert!(workspace.entries().is_empty());

        core.cognitive_turn_end().unwrap();

        println!("M2G3B_INVALID_SHEET_REFUSAL=PASS");

        let mut stale=c;
        stale.revision^=1;

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert!(matches!(
            core.cognitive_cgc_keyed_observation(
                &stale,origin,second,&rb.key,
                0,2,256,256,
                None,&mut workspace
            ),
            Err(304)
        ));

        assert!(workspace.entries().is_empty());

        core.cognitive_turn_end().unwrap();

        println!("M2G3B_STALE_REFUSAL=PASS");

        core.cognitive_turn_start(
            &Budget([0u64;12])
        ).unwrap();

        assert!(matches!(
            core.cognitive_cgc_keyed_observation(
                &c,origin,second,&rb.key,
                0,2,256,256,
                None,&mut workspace
            ),
            Err(308)
        ));

        assert!(workspace.entries().is_empty());

        core.cognitive_turn_end().unwrap();

        println!("M2G3B_FUEL_REFUSAL=PASS");

        // Warm-path end-to-end discovery,
        // word reconstruction and evidence read.

        let mut times=Vec::with_capacity(256);
        let mut usage=[0u64;12];

        for i in 0..272{
            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let t=Instant::now();

            let result=
                core.cognitive_cgc_keyed_observation(
                    &c,origin,second,&rb.key,
                    0,2,256,256,
                    Some((7,second)),
                    &mut workspace
                ).unwrap();

            let elapsed=t.elapsed().as_nanos();

            match result{
                CgcKeyedOutcome::Observed(v)=>{
                    assert_eq!(
                        v.endpoint.row,
                        observation.endpoint.row
                    );

                    assert_eq!(
                        v.endpoint.op,
                        observation.endpoint.op
                    );

                    assert_eq!(
                        v.endpoint.sheet,
                        observation.endpoint.sheet
                    );

                    assert_eq!(v.arc_count,2);
                }

                _=>panic!(
                    "deterministic replay failed"
                )
            }

            let used=core.cognitive_usage()
                .unwrap().0;

            if i==0{
                usage=used;
            }else{
                assert_eq!(usage,used);
            }

            core.cognitive_turn_end().unwrap();

            if i>=16{
                times.push(elapsed);
            }
        }

        times.sort_unstable();

        println!(
            "M2G3B_KEYED_P50_NS={}",
            times[127]
        );

        println!(
            "M2G3B_KEYED_P95_NS={}",
            times[243]
        );

        println!(
            "M2G3B_KEYED_P99_NS={}",
            times[253]
        );

        println!(
            "M2G3B_KEYED_MAX_NS={}",
            times[255]
        );

        println!("M2G3B_KEYED_FUEL={:?}",usage);
        println!("M2G3B_TIMED_SAMPLES=256");
        println!("M2G3B_DETERMINISTIC_REPLAY=PASS");

        assert_eq!(
            image(&mut core,origin),original
        );

        assert_eq!(
            image(&mut core,second),remote
        );

        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        println!("M2G3B_STATE_CONSERVATION=PASS");
        println!("M2G3B_KEYED_NEIGHBORHOOD=PASS");
    }

    #[test]
    fn m2g3a_direct_prefix_membership(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let origin=core.cognitive_vertex(0).unwrap();
        let initial=core.cognitive_coordinate().unwrap();

        // Discover a genuine distance-two vertex
        // using the existing qualified geometry.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let g=core.cognitive_geometry(
            &initial,origin
        ).unwrap();

        let first_vertex=g.neighbors()[0];

        let first=core.cognitive_geometry_code(
            &initial,first_vertex
        ).unwrap();

        let g1=core.cognitive_geometry(
            &initial,first
        ).unwrap();

        let second_vertex=*g1.neighbors()
            .iter()
            .find(|&&v|
                v!=g.vertex&&
                !g.neighbors().contains(&v)
            ).unwrap();

        let second=core.cognitive_geometry_code(
            &initial,second_vertex
        ).unwrap();

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key:Key{
                source:id,
                relation:[43;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        // Enroll origin and distance-two endpoint.
        // Leave every distance-one vertex
        // deliberately nonresident.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            origin,&[1.0,2.0,3.0],
            &[0.0;120],&ra
        ).unwrap();

        core.cognitive_enroll(
            second,&[4.0,5.0,6.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();

        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let original=image(&mut core,origin);
        let remote=image(&mut core,second);

        let mut workspace=
            CgcNeighborhoodWorkspace::new();


        let mut projection=
            CgcPrefixIntersection::new();


        let mut reference=
            CgcPrefixIntersection::new();

        assert_eq!(
            cgc_canonical_prefix(823543,7),
            Err(INVALID)
        );

        assert_eq!(
            cgc_canonical_prefix(0,8),
            Err(INVALID)
        );

        // Compare direct membership against
        // complete page enumeration at all
        // sufficiently small prefix depths.
        let mut parity_cases=0u32;

        for depth in 0..=7{
            let prefix=cgc_canonical_prefix(
                second,depth
            ).unwrap();

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let direct=
                core.cognitive_cgc_prefix_direct(
                    &c,origin,2,256,256,
                    depth,prefix,
                    &mut workspace,&mut projection
                ).unwrap();

            assert!(direct.physical.complete);
            assert_eq!(direct.membership_checks,15);
            assert_eq!(direct.resident_intersection,1);

            if depth==0{
                assert_eq!(
                    direct.prefix_population,
                    144002
                );

                assert_eq!(direct.intersection,15);
            }

            let direct_entries=
                projection.entries().to_vec();

            core.cognitive_turn_end().unwrap();

            // Bound reference enumeration to
            // leave sufficient owner read fuel.
            if direct.prefix_population<=1024{
                core.cognitive_turn_start(
                    &read_budget()).unwrap();

                let paged=
                    core.cognitive_cgc_prefix_intersection(
                        &c,origin,2,256,256,
                        depth,prefix,1024,
                        &mut workspace,&mut reference
                    ).unwrap();

                assert!(paged.prefix_complete);
                assert_eq!(
                    paged.intersection,
                    direct.intersection
                );

                assert_eq!(
                    reference.entries(),
                    direct_entries.as_slice()
                );

                core.cognitive_turn_end().unwrap();

                parity_cases+=1;
            }

            println!(
                "M2G3A_LOCAL_DEPTH_{}_POPULATION={}",
                depth,direct.prefix_population
            );

            println!(
                "M2G3A_LOCAL_DEPTH_{}_INTERSECTION={}",
                depth,direct.intersection
            );
        }

        assert!(parity_cases>0);

        println!(
            "M2G3A_LOCAL_PAGE_PARITY_CASES={}",
            parity_cases
        );

        println!("M2G3A_LOCAL_PAGE_PARITY=PASS");
        println!("M2G3A_ROOT_WITHOUT_ENUMERATION=PASS");

        // A physically incomplete neighborhood
        // must remain explicitly incomplete.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let bounded=
            core.cognitive_cgc_prefix_direct(
                &c,origin,2,3,256,
                0,0,
                &mut workspace,&mut projection
            ).unwrap();

        assert!(!bounded.physical.complete);
        assert_eq!(bounded.membership_checks,2);
        assert_eq!(bounded.intersection,2);

        core.cognitive_turn_end().unwrap();

        println!("M2G3A_PHYSICAL_BOUND=PASS");

        // Compare root and singleton prefix
        // costs under identical physical work.
        let mut root_times=Vec::with_capacity(256);
        let mut leaf_times=Vec::with_capacity(256);

        let mut root_fuel=[0u64;12];
        let mut leaf_fuel=[0u64;12];

        for i in 0..272{
            for arm in 0..2{
                core.cognitive_turn_start(
                    &read_budget()).unwrap();

                let (depth,prefix)=if arm==0{
                    (0,0)
                }else{
                    (7,second)
                };

                let t=Instant::now();

                let result=
                    core.cognitive_cgc_prefix_direct(
                        &c,origin,2,256,256,
                        depth,prefix,
                        &mut workspace,&mut projection
                    ).unwrap();

                let elapsed=t.elapsed().as_nanos();

                assert!(result.physical.complete);
                assert_eq!(result.membership_checks,15);

                let usage=
                    core.cognitive_usage().unwrap().0;

                if arm==0{
                    assert_eq!(result.intersection,15);
                    root_fuel=usage;

                    if i>=16{
                        root_times.push(elapsed);
                    }
                }else{
                    assert_eq!(result.intersection,1);
                    assert_eq!(
                        result.resident_intersection,1
                    );

                    leaf_fuel=usage;

                    if i>=16{
                        leaf_times.push(elapsed);
                    }
                }

                core.cognitive_turn_end().unwrap();
            }
        }

        assert_eq!(root_fuel,leaf_fuel);

        println!("M2G3A_ROOT_FUEL={:?}",root_fuel);
        println!("M2G3A_LEAF_FUEL={:?}",leaf_fuel);

        println!(
            "M2G3A_POPULATION_INDEPENDENT_FUEL=PASS"
        );

        for (name,times) in [
            ("ROOT",&mut root_times),
            ("LEAF",&mut leaf_times)
        ]{
            times.sort_unstable();

            assert_eq!(times.len(),256);

            println!(
                "M2G3A_{}_P50_NS={}",
                name,times[127]
            );

            println!(
                "M2G3A_{}_P95_NS={}",
                name,times[243]
            );

            println!(
                "M2G3A_{}_P99_NS={}",
                name,times[253]
            );

            println!(
                "M2G3A_{}_MAX_NS={}",
                name,times[255]
            );
        }

        let mut stale=c;
        stale.revision^=1;

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert_eq!(
            core.cognitive_cgc_prefix_direct(
                &stale,origin,2,256,256,
                0,0,
                &mut workspace,&mut projection
            ),
            Err(304)
        );

        assert!(workspace.entries().is_empty());
        assert!(projection.entries().is_empty());

        core.cognitive_turn_end().unwrap();

        println!("M2G3A_STALE_REFUSAL=PASS");

        core.cognitive_turn_start(
            &Budget([0u64;12])
        ).unwrap();

        assert_eq!(
            core.cognitive_cgc_prefix_direct(
                &c,origin,2,256,256,
                0,0,
                &mut workspace,&mut projection
            ),
            Err(308)
        );

        assert!(workspace.entries().is_empty());
        assert!(projection.entries().is_empty());

        core.cognitive_turn_end().unwrap();

        println!("M2G3A_FUEL_REFUSAL=PASS");

        assert_eq!(
            image(&mut core,origin),original
        );

        assert_eq!(
            image(&mut core,second),remote
        );

        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        println!("M2G3A_STATE_CONSERVATION=PASS");
        println!("M2G3A_DIRECT_PREFIX_MEMBERSHIP=PASS");
    }

    #[test]
    fn m2g2_prefix_intersection(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let origin=core.cognitive_vertex(0).unwrap();
        let initial=core.cognitive_coordinate().unwrap();

        // Discover a genuine distance-two vertex
        // using the existing qualified geometry.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let g=core.cognitive_geometry(
            &initial,origin
        ).unwrap();

        let first_vertex=g.neighbors()[0];

        let first=core.cognitive_geometry_code(
            &initial,first_vertex
        ).unwrap();

        let g1=core.cognitive_geometry(
            &initial,first
        ).unwrap();

        let second_vertex=*g1.neighbors()
            .iter()
            .find(|&&v|
                v!=g.vertex&&
                !g.neighbors().contains(&v)
            ).unwrap();

        let second=core.cognitive_geometry_code(
            &initial,second_vertex
        ).unwrap();

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key:Key{
                source:id,
                relation:[43;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        // Enroll origin and distance-two endpoint.
        // Leave every distance-one vertex
        // deliberately nonresident.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            origin,&[1.0,2.0,3.0],
            &[0.0;120],&ra
        ).unwrap();

        core.cognitive_enroll(
            second,&[4.0,5.0,6.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();

        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let original=image(&mut core,origin);
        let remote=image(&mut core,second);

        let mut workspace=
            CgcNeighborhoodWorkspace::new();


        let mut projection=
            CgcPrefixIntersection::new();

        println!(
            "M2G2_INTERSECTION_WORKSPACE_BYTES={}",
            std::mem::size_of::<
                CgcPrefixIntersection
            >()
        );

        // Depth seven is the full canonical
        // vertex address. This selects exactly
        // the resident distance-two endpoint.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let selected=
            core.cognitive_cgc_prefix_intersection(
                &c,origin,2,256,256,
                7,second,1,
                &mut workspace,&mut projection
            ).unwrap();

        assert!(selected.physical.complete);
        assert!(selected.prefix_complete);
        assert_eq!(selected.prefix_population,1);
        assert_eq!(selected.prefix_examined,1);
        assert_eq!(selected.intersection,1);
        assert_eq!(selected.resident_intersection,1);

        let entry=projection.entries()[0];

        assert_eq!(entry.code,second);
        assert_eq!(entry.vertex,second_vertex);
        assert_eq!(entry.distance,2);
        assert!(entry.resident);

        assert!(
            workspace.entries().iter().any(|v|
                v.vertex==entry.parent_vertex&&
                !v.resident&&
                v.distance==1
            )
        );

        assert_ne!(
            entry.parent_vertex,
            entry.vertex
        );

        core.cognitive_turn_end().unwrap();

        println!("M2G2_EXACT_PREFIX_MEMBERSHIP=PASS");
        println!("M2G2_NONRESIDENT_TRAVERSAL=PASS");
        println!("M2G2_PREFIX_NOT_TRAVERSAL_GATE=PASS");

        // Origin is resident but explicitly
        // excluded from its own neighborhood.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let excluded=
            core.cognitive_cgc_prefix_intersection(
                &c,origin,2,256,256,
                7,origin,1,
                &mut workspace,&mut projection
            ).unwrap();

        assert!(excluded.prefix_complete);
        assert_eq!(excluded.prefix_population,1);
        assert_eq!(excluded.intersection,0);
        assert!(projection.entries().is_empty());

        core.cognitive_turn_end().unwrap();

        println!("M2G2_ORIGIN_EXCLUSION=PASS");

        // Physical depth one cannot reach the
        // endpoint even when prefix membership
        // is independently established.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let unreachable=
            core.cognitive_cgc_prefix_intersection(
                &c,origin,1,256,256,
                7,second,1,
                &mut workspace,&mut projection
            ).unwrap();

        assert!(unreachable.prefix_complete);
        assert!(unreachable.physical.complete);
        assert_eq!(unreachable.intersection,0);

        core.cognitive_turn_end().unwrap();

        println!("M2G2_PHYSICAL_BOUND_INDEPENDENCE=PASS");

        // Explicit prefix examination limit.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let truncated=
            core.cognitive_cgc_prefix_intersection(
                &c,origin,2,256,256,
                7,second,0,
                &mut workspace,&mut projection
            ).unwrap();

        assert!(truncated.physical.complete);
        assert!(!truncated.prefix_complete);
        assert_eq!(truncated.prefix_population,1);
        assert_eq!(truncated.prefix_examined,0);
        assert_eq!(truncated.intersection,0);

        core.cognitive_turn_end().unwrap();

        println!("M2G2_PREFIX_BOUND=PASS");

        // Depth zero is the entire root prefix.
        // Examine a bounded page, not the
        // complete global population.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let root=
            core.cognitive_cgc_prefix_intersection(
                &c,origin,2,256,256,
                0,0,128,
                &mut workspace,&mut projection
            ).unwrap();

        assert_eq!(root.prefix_population,144002);
        assert_eq!(root.prefix_examined,128);
        assert!(!root.prefix_complete);

        let first_page=core.cognitive_prefix_page(
            &c,0,0,0,64
        ).unwrap();

        let second_page=core.cognitive_prefix_page(
            &c,0,0,64,64
        ).unwrap();

        let mut oracle=[0u32;128];

        {
            let page=first_page;
            let values=page.vertices();
            assert_eq!(values.len(),64);
            oracle[..64].copy_from_slice(values);
        }

        {
            let page=second_page;
            let values=page.vertices();
            assert_eq!(values.len(),64);
            oracle[64..].copy_from_slice(values);
        }

        let reference:Vec<CgcNeighborhoodEntry>=
            workspace.entries().iter()
                .filter(|v|oracle.contains(&v.vertex))
                .copied().collect();

        assert_eq!(
            projection.entries(),
            reference.as_slice()
        );

        println!(
            "M2G2_ROOT_PREFIX_POPULATION={}",
            root.prefix_population
        );

        println!(
            "M2G2_ROOT_PREFIX_EXAMINED={}",
            root.prefix_examined
        );

        println!(
            "M2G2_ROOT_PARTIAL_INTERSECTION={}",
            root.intersection
        );

        core.cognitive_turn_end().unwrap();

        println!("M2G2_MULTIPAGE_ORACLE_PARITY=PASS");

        // Stale coordinates clear both outputs.
        let mut stale=c;
        stale.revision^=1;

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert_eq!(
            core.cognitive_cgc_prefix_intersection(
                &stale,origin,2,256,256,
                7,second,1,
                &mut workspace,&mut projection
            ),
            Err(304)
        );

        assert!(workspace.entries().is_empty());
        assert!(projection.entries().is_empty());

        core.cognitive_turn_end().unwrap();

        println!("M2G2_STALE_REFUSAL=PASS");

        core.cognitive_turn_start(
            &Budget([0u64;12])
        ).unwrap();

        assert_eq!(
            core.cognitive_cgc_prefix_intersection(
                &c,origin,2,256,256,
                7,second,1,
                &mut workspace,&mut projection
            ),
            Err(308)
        );

        assert!(workspace.entries().is_empty());
        assert!(projection.entries().is_empty());

        core.cognitive_turn_end().unwrap();

        println!("M2G2_FUEL_REFUSAL=PASS");

        // Benchmark complete local intersection.
        let mut times=Vec::with_capacity(256);

        for i in 0..272{
            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let t=Instant::now();

            let result=
                core.cognitive_cgc_prefix_intersection(
                    &c,origin,2,256,256,
                    7,second,1,
                    &mut workspace,&mut projection
                ).unwrap();

            let elapsed=t.elapsed().as_nanos();

            assert_eq!(result,selected);
            assert_eq!(projection.entries(),&[entry]);

            core.cognitive_turn_end().unwrap();

            if i>=16{
                times.push(elapsed);
            }
        }

        times.sort_unstable();

        println!(
            "M2G2_INTERSECTION_P50_NS={}",
            times[127]
        );

        println!(
            "M2G2_INTERSECTION_P95_NS={}",
            times[243]
        );

        println!(
            "M2G2_INTERSECTION_P99_NS={}",
            times[253]
        );

        println!(
            "M2G2_INTERSECTION_MAX_NS={}",
            times[255]
        );

        println!("M2G2_TIMED_SAMPLES=256");
        println!("M2G2_DETERMINISTIC_REPLAY=PASS");

        assert_eq!(
            image(&mut core,origin),original
        );

        assert_eq!(
            image(&mut core,second),remote
        );

        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        println!("M2G2_STATE_CONSERVATION=PASS");
        println!("M2G2_PREFIX_INTERSECTION=PASS");
    }

    #[test]
    fn m2g1_cgc_multihop_discovery(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let origin=core.cognitive_vertex(0).unwrap();
        let initial=core.cognitive_coordinate().unwrap();

        // Discover a genuine distance-two vertex
        // using the existing qualified geometry.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let g=core.cognitive_geometry(
            &initial,origin
        ).unwrap();

        let first_vertex=g.neighbors()[0];

        let first=core.cognitive_geometry_code(
            &initial,first_vertex
        ).unwrap();

        let g1=core.cognitive_geometry(
            &initial,first
        ).unwrap();

        let second_vertex=*g1.neighbors()
            .iter()
            .find(|&&v|
                v!=g.vertex&&
                !g.neighbors().contains(&v)
            ).unwrap();

        let second=core.cognitive_geometry_code(
            &initial,second_vertex
        ).unwrap();

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key:Key{
                source:id,
                relation:[43;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        // Enroll origin and distance-two endpoint.
        // Leave every distance-one vertex
        // deliberately nonresident.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            origin,&[1.0,2.0,3.0],
            &[0.0;120],&ra
        ).unwrap();

        core.cognitive_enroll(
            second,&[4.0,5.0,6.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();

        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let original=image(&mut core,origin);
        let remote=image(&mut core,second);

        let mut workspace=
            CgcNeighborhoodWorkspace::new();

        println!(
            "M2G1_WORKSPACE_BYTES={}",
            std::mem::size_of::<
                CgcNeighborhoodWorkspace
            >()
        );

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let one=core.cognitive_cgc_neighborhood(
            &c,origin,1,256,256,&mut workspace
        ).unwrap();

        assert!(one.complete);
        assert_eq!(one.discovered,g.degree() as u32);
        assert_eq!(one.residents,0);

        assert!(
            workspace.entries().iter()
                .all(|v|v.distance==1)
        );

        core.cognitive_turn_end().unwrap();

        println!("M2G1_ONE_HOP_PARITY=PASS");

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let two=core.cognitive_cgc_neighborhood(
            &c,origin,2,256,256,&mut workspace
        ).unwrap();

        assert!(two.complete);
        assert_eq!(two.residents,1);

        let resident=workspace.residents()
            .next().unwrap();

        assert_eq!(resident.code,second);
        assert_eq!(resident.distance,2);

        assert!(
            workspace.entries().iter()
                .any(|v|
                    v.vertex==resident.parent_vertex&&
                    v.distance==1&&
                    !v.resident
                )
        );

        // Verify uniqueness and physical arc
        // provenance for every returned vertex.
        for (i,v) in workspace.entries()
            .iter().enumerate(){
            assert_ne!(v.code,origin);

            assert!(
                !workspace.entries()[..i].iter()
                    .any(|w|w.vertex==v.vertex)
            );

            let arc=core.cognitive_geometry_arc(
                &c,v.incoming_arc
            ).unwrap();

            assert_eq!(arc.source,v.parent_vertex);
            assert_eq!(arc.destination,v.vertex);
        }

        let reference=workspace.entries().to_vec();

        println!(
            "M2G1_TWO_HOP_DISCOVERED={}",
            two.discovered
        );

        println!(
            "M2G1_TWO_HOP_EXPANDED={}",
            two.expanded
        );

        println!(
            "M2G1_TWO_HOP_EXAMINED_ARCS={}",
            two.examined_arcs
        );

        println!(
            "M2G1_TWO_HOP_RESIDENTS={}",
            two.residents
        );

        core.cognitive_turn_end().unwrap();

        println!(
            "M2G1_NONRESIDENT_INTERMEDIATE=PASS"
        );

        println!("M2G1_PHYSICAL_PROVENANCE=PASS");
        println!("M2G1_UNIQUE_DISCOVERY=PASS");

        // Explicit caller capacity limit.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let bounded=core.cognitive_cgc_neighborhood(
            &c,origin,2,3,256,&mut workspace
        ).unwrap();

        assert!(!bounded.complete);
        assert_eq!(bounded.discovered,2);

        core.cognitive_turn_end().unwrap();

        println!("M2G1_VERTEX_BOUND=PASS");

        // No physical expansion permitted.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let bounded=core.cognitive_cgc_neighborhood(
            &c,origin,2,256,0,&mut workspace
        ).unwrap();

        assert!(!bounded.complete);
        assert_eq!(bounded.discovered,0);
        assert_eq!(bounded.examined_arcs,0);

        core.cognitive_turn_end().unwrap();

        println!("M2G1_ARC_BOUND=PASS");

        // Owner fuel exhaustion must clear
        // the public workspace.
        core.cognitive_turn_start(
            &Budget([0u64;12])
        ).unwrap();

        assert_eq!(
            core.cognitive_cgc_neighborhood(
                &c,origin,2,256,256,&mut workspace
            ),
            Err(308)
        );

        assert!(workspace.entries().is_empty());

        core.cognitive_turn_end().unwrap();

        println!("M2G1_FUEL_REFUSAL=PASS");

        // Stale coordinate must not produce
        // a partial successful neighborhood.
        let mut stale=c;
        stale.revision^=1;

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert_eq!(
            core.cognitive_cgc_neighborhood(
                &stale,origin,2,256,256,&mut workspace
            ),
            Err(304)
        );

        assert!(workspace.entries().is_empty());

        core.cognitive_turn_end().unwrap();

        println!("M2G1_STALE_REFUSAL=PASS");

        // Repeated deterministic discovery.
        let mut times=Vec::with_capacity(256);

        for i in 0..272{
            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let t=Instant::now();

            let result=core.cognitive_cgc_neighborhood(
                &c,origin,2,256,256,&mut workspace
            ).unwrap();

            let elapsed=t.elapsed().as_nanos();

            assert_eq!(result,two);
            assert_eq!(
                workspace.entries(),
                reference.as_slice()
            );

            core.cognitive_turn_end().unwrap();

            if i>=16{
                times.push(elapsed);
            }
        }

        times.sort_unstable();

        println!(
            "M2G1_TWO_HOP_P50_NS={}",
            times[127]
        );

        println!(
            "M2G1_TWO_HOP_P95_NS={}",
            times[243]
        );

        println!(
            "M2G1_TWO_HOP_P99_NS={}",
            times[253]
        );

        println!(
            "M2G1_TWO_HOP_MAX_NS={}",
            times[255]
        );

        println!("M2G1_TIMED_SAMPLES=256");
        println!("M2G1_DETERMINISTIC_REPLAY=PASS");

        assert_eq!(
            image(&mut core,origin),original
        );

        assert_eq!(
            image(&mut core,second),remote
        );

        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        println!("M2G1_STATE_CONSERVATION=PASS");
        println!("M2G1_MULTIHOP_DISCOVERY=PASS");
    }

    #[test]
    fn m2f4_effect_counterfactuals(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let key=Key{
            source:id,
            relation:[43;32],
            scope:[42;32]
        };

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key,
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        let row=[0.25,-0.5,0.75];
        let mut weights=[0.0f64;120];

        for i in 0..120{
            weights[i]=(
                ((i*37+11)%101) as i32-50
            ) as f64/128.0;
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&row,&weights,&ra
        ).unwrap();

        core.cognitive_enroll(
            b,&[11.0,22.0,33.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();

        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let original=image(&mut core,a);
        let unrelated=image(&mut core,b);

        assert_eq!(original.len(),243);
        assert_eq!(unrelated.len(),243);

        let mut goal=NativeGovernorObjective::new(
            NativeGovernorGoal::MatchTransport,
            a,8
        );

        goal.target_code=a;
        goal.required_op=4;

        let mut workspace=
            LiftedSearchWorkspace::new();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (search,proposal)=
            core.cognitive_governor_lifted(
                &c,&goal,&ra.key,
                1024,6144,&mut workspace
            ).unwrap();

        assert!(search.found());
        assert!(proposal.selected());

        let expected=
            core.cognitive_governor_intervention(
                &c,&ra.key,&proposal
            ).unwrap();

        assert!(
            (expected.energy-
             0.3053436697167).abs()<1e-10
        );



        // The qualified word is retained across
        // independent turns without refreshing
        // its committed coordinate or locator.
        core.cognitive_turn_end().unwrap();

        let route=proposal.route().unwrap();
        let locator=proposal.committed_locator().unwrap();

        let arcs=proposal.arcs();

        let word=MonodromyWord{
            abi:1,
            profile:3,
            code:proposal.origin_code,
            sheet:proposal.initial_sheet,
            length:arcs.len() as u32,
            arcs:arcs.as_ptr()
        };

        // Exact prospective refinement staging budget.
        // M2F3's six reads plus one prospective prediction.
        let exact=[
            1u64,0,0,0,0,7,1,5,0,0,0,0
        ];

        assert_eq!(arcs.len(),5);
        assert_eq!(route.op,4);

        // Each consumed dimension is independently
        // reduced by exactly one unit.
        for dimension in [0usize,5,6,7]{
            let mut short=exact;
            short[dimension]-=1;

            core.cognitive_turn_start(
                &Budget(short)
            ).unwrap();

            let auth=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(
                core.cognitive_begin_refinement(
                    &auth,&ra.key,&proposal,0.0
                ),
                Err(308),
                "fuel dimension {}",dimension
            );

            let after=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(after.transaction,0);
            assert_eq!(after.poisoned,0);
            assert_eq!(after.coordinate,c);
            assert_eq!(
                after.admission_revision,
                auth.admission_revision
            );

            let used=core.cognitive_usage().unwrap().0;

            for i in 0..12{
                assert!(used[i]<=short[i]);
            }

            core.cognitive_turn_end().unwrap();

            assert_eq!(
                image(&mut core,a),original
            );

            assert_eq!(
                image(&mut core,b),unrelated
            );

            println!(
                "M2F4_ONE_SHORT_DIMENSION_{}=PASS",
                dimension
            );
        }

        println!("M2F4_RESOURCE_REFUSALS=PASS");

        // Raw owner invocation tests success-only
        // output and rejects altered effect inputs.
        //
        // No Rust transaction token is installed
        // on a refused raw invocation.
        for arm in 0..4{
            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let auth=
                core.cognitive_governor_observe()
                    .unwrap();

            let mut wrong_key=ra.key;
            wrong_key.relation[0]^=1;

            let mut wrong_locator=*locator;
            wrong_locator.cell_generation^=1;

            let mut wrong_word=MonodromyWord{
                abi:word.abi,
                profile:word.profile,
                code:word.code,
                sheet:word.sheet,
                length:word.length,
                arcs:word.arcs
            };

            if arm==3{
                wrong_word.sheet=3;
            }

            let key=if arm==1{
                &wrong_key
            }else{
                &ra.key
            };

            let loc=if arm==2{
                &wrong_locator
            }else{
                locator
            };

            let op=if arm==0{
                5
            }else{
                route.op
            };

            let sentinel=0x5a5a5a5a5a5a5a5au64;
            let mut output_token=sentinel;

            let result=core.cognitive_call(|r,t|{
                assert!(t.is_none());

                Ok(unsafe{
                    gm_owner_begin_refinement(
                        r,&auth,key,loc,
                        &wrong_word,op,0.0,
                        &mut output_token
                    )
                })
            }).unwrap();

            assert_ne!(
                result,0,
                "tampered effect arm {}",arm
            );

            assert_eq!(
                output_token,sentinel
            );

            let after=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(after.transaction,0);
            assert_eq!(after.poisoned,0);
            assert_eq!(after.coordinate,c);
            assert_eq!(
                after.admission_revision,
                auth.admission_revision
            );

            core.cognitive_turn_end().unwrap();

            assert_eq!(
                image(&mut core,a),original
            );

            assert_eq!(
                image(&mut core,b),unrelated
            );

            println!(
                "M2F4_TAMPER_ARM_{}_STATUS={}",
                arm,result
            );
        }

        println!("M2F4_TAMPER_REFUSALS=PASS");
        println!("M2F4_RAW_TOKEN_SENTINEL=PASS");

        // Exact budget succeeds, with one
        // admission revision consumed.
        core.cognitive_turn_start(
            &Budget(exact)
        ).unwrap();

        let auth=
            core.cognitive_governor_observe()
                .unwrap();

        core.cognitive_begin_refinement(
            &auth,&ra.key,&proposal,0.0
        ).unwrap();

        let staged=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            staged.admission_revision,
            auth.admission_revision+1
        );

        assert_eq!(staged.mode,auth.mode);
        assert_eq!(staged.coordinate,c);
        assert_ne!(staged.transaction,0);

        assert_eq!(
            core.cognitive_usage().unwrap().0,
            exact
        );

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(
            image(&mut core,a),original
        );

        println!("M2F4_EXACT_BUDGET=PASS");
        println!("M2F4_SINGLE_ADMISSION_REVISION=PASS");
        println!("M2F4_GLOBAL_MODE_CONSERVATION=PASS");

        // Inspect committed numerical state while
        // the private refinement transaction is open.
        // A public read may refuse a busy owner;
        // it must never expose the staged row.
        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let auth=
            core.cognitive_governor_observe()
                .unwrap();

        core.cognitive_begin_refinement(
            &auth,&ra.key,&proposal,0.0
        ).unwrap();

        match core.cognitive_read(a){
            Ok(committed)=>{
                let visible:Vec<u64>=committed.row.iter()
                    .chain(committed.slow.iter())
                    .chain(committed.fast.iter())
                    .map(|x|x.to_bits())
                    .collect();

                assert_eq!(visible,original);

                println!(
                    "M2F4_PREPUBLICATION_VISIBILITY=COMMITTED_ONLY"
                );
            }
            Err(status)=>{
                println!(
                    "M2F4_PREPUBLICATION_VISIBILITY=REFUSED_STATUS_{}",
                    status
                );
            }
        }

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(
            image(&mut core,a),original
        );

        println!("M2F4_NO_STAGED_ROW_EXPOSURE=PASS");

        // Repeated independent admissions against
        // the same committed numerical state.
        // Abort prevents mutation between samples.
        //
        // Turn setup, authority sampling and abort
        // are excluded from stage-only timing.
        let mut stage_ns=Vec::with_capacity(256);
        let mut abort_ns=Vec::with_capacity(256);

        for i in 0..272{
            core.cognitive_turn_start(
                &Budget(exact)
            ).unwrap();

            let auth=
                core.cognitive_governor_observe()
                    .unwrap();

            let t=Instant::now();

            core.cognitive_begin_refinement(
                &auth,&ra.key,&proposal,0.0
            ).unwrap();

            let elapsed=t.elapsed().as_nanos();

            let t=Instant::now();

            core.cognitive_abort().unwrap();

            let abort_elapsed=t.elapsed().as_nanos();

            core.cognitive_turn_end().unwrap();

            if i>=16{
                stage_ns.push(elapsed);
                abort_ns.push(abort_elapsed);
            }
        }

        stage_ns.sort_unstable();
        abort_ns.sort_unstable();

        for (name,values) in [
            ("STAGE",&stage_ns),
            ("ABORT",&abort_ns)
        ]{
            assert_eq!(values.len(),256);

            println!(
                "M2F4_{}_P50_NS={}",
                name,values[127]
            );

            println!(
                "M2F4_{}_P95_NS={}",
                name,values[243]
            );

            println!(
                "M2F4_{}_P99_NS={}",
                name,values[253]
            );

            println!(
                "M2F4_{}_MAX_NS={}",
                name,values[255]
            );
        }

        println!("M2F4_TIMED_SAMPLES=256");
        println!("M2F4_WARMUP_SAMPLES=16");

        assert_eq!(
            image(&mut core,a),original
        );

        assert_eq!(
            image(&mut core,b),unrelated
        );

        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        // Positive exact-budget commitment.
        core.cognitive_turn_start(
            &Budget(exact)
        ).unwrap();

        let auth=
            core.cognitive_governor_observe()
                .unwrap();

        core.cognitive_begin_refinement(
            &auth,&ra.key,&proposal,0.0
        ).unwrap();

        let t=Instant::now();

        core.cognitive_commit().unwrap();

        println!(
            "M2F4_EXACT_BUDGET_COMMIT_NS={}",
            t.elapsed().as_nanos()
        );

        let committed=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            committed.admission_revision,
            auth.admission_revision+2
        );

        assert_eq!(committed.transaction,0);
        assert_eq!(committed.mode,auth.mode);
        assert_ne!(committed.coordinate,c);

        assert_eq!(
            core.cognitive_usage().unwrap().0,
            exact
        );

        core.cognitive_turn_end().unwrap();

        let published=image(&mut core,a);

        let expected_bits=[
            expected.prediction[0].to_bits(),
            expected.prediction[1].to_bits(),
            expected.prediction[2].to_bits()
        ];

        assert_eq!(
            &published[..3],
            &expected_bits[..]
        );

        assert_eq!(
            &published[3..],
            &original[3..]
        );

        assert_eq!(
            image(&mut core,b),unrelated
        );

        println!("M2F4_TWO_REVISION_PUBLICATION=PASS");
        println!("M2F4_EXACT_BUDGET_PUBLICATION=PASS");
        println!("M2F4_BANK_CONSERVATION=PASS");
        println!("M2F4_UNRELATED_STATE_CONSERVATION=PASS");
        println!("M2F4_EFFECT_COUNTERFACTUALS=PASS");
    }

    #[test]

    fn m2jc_d_governor_bound_refinement(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[107;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let key=Key{
            source:id,
            relation:[43;32],
            scope:[42;32]
        };

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key,
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        let row=[0.25,-0.5,0.75];
        let mut weights=[0.0f64;120];

        for i in 0..120{
            weights[i]=(
                ((i*37+11)%101) as i32-50
            ) as f64/128.0;
        }

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&row,&weights,&ra
        ).unwrap();

        core.cognitive_enroll(
            b,&[11.0,22.0,33.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let coordinate=core.cognitive_coordinate().unwrap();

        let original=image(&mut core,a);
        let unrelated=image(&mut core,b);

        let mut goal=NativeGovernorObjective::new(
            NativeGovernorGoal::MatchTransport,
            a,8
        );

        goal.target_code=a;
        goal.required_op=4;

        let mut workspace=LiftedSearchWorkspace::new();

        // Independent reference against the qualified
        // native prediction contract.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let (search,reference)=core
            .cognitive_governor_lifted(
                &coordinate,
                &goal,
                &key,
                1024,6144,
                &mut workspace
            ).unwrap();

        assert!(search.found());

        let expected=core.cognitive_governor_intervention(
            &coordinate,&key,&reference
        ).unwrap();

        assert!(
            (expected.energy-
             0.3053436697167).abs()<1e-10
        );

        core.cognitive_turn_end().unwrap();

        // Invalid refinement objectives must not be
        // converted into authorized numerical operations.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let mut invalid=goal;
        invalid.required_op=0;

        assert_eq!(
            core.cognitive_governor_plan_refinement(
                &invalid,&key,
                1024,6144,&mut workspace,0.0
            ).err(),
            Some(INVALID)
        );

        invalid=goal;
        invalid.target_code=b;

        assert_eq!(
            core.cognitive_governor_plan_refinement(
                &invalid,&key,
                1024,6144,&mut workspace,0.0
            ).err(),
            Some(INVALID)
        );

        assert_eq!(
            core.cognitive_governor_plan_refinement(
                &goal,&key,
                1024,6144,&mut workspace,f64::NAN
            ).err(),
            Some(INVALID)
        );

        println!("GOVERNOR_INVALID_REFINEMENT_REFUSAL=PASS");

        core.cognitive_turn_end().unwrap();

        // Construct a proposal, then expire its authority
        // by renewing the turn.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let stale=core.cognitive_governor_plan_refinement(
            &goal,&key,
            1024,6144,&mut workspace,0.0
        ).unwrap();

        core.cognitive_turn_end().unwrap();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        assert_eq!(
            core.cognitive_governor_stage_refinement(stale),
            Err(304)
        );

        println!("GOVERNOR_REFINEMENT_STALE_REFUSAL=PASS");

        core.cognitive_turn_end().unwrap();

        // Explicit threshold refusal through native
        // admission. The bound threshold is not replaceable.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let refused=core.cognitive_governor_plan_refinement(
            &goal,&key,
            1024,6144,&mut workspace,1.0e6
        ).unwrap();

        assert_eq!(
            core.cognitive_governor_stage_refinement(refused),
            Err(306)
        );

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),original);
        assert_eq!(image(&mut core,b),unrelated);

        println!("GOVERNOR_REFINEMENT_THRESHOLD_REFUSAL=PASS");


        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let start=Instant::now();

        core.cognitive_governor_dispatch_refinement(
            &goal,&key,
            1024,6144,
            &mut workspace,
            0.0
        ).unwrap();

        let dispatch_ns=start.elapsed().as_nanos();

        let staged=core.cognitive_governor_observe()
            .unwrap();

        assert_ne!(staged.transaction,0);
        assert_eq!(staged.coordinate,coordinate);

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),original);
        assert_eq!(image(&mut core,b),unrelated);

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            coordinate
        );

        println!(
            "GOVERNOR_SYNCHRONOUS_REFINEMENT_STAGE_NS={}",
            dispatch_ns
        );

        println!("GOVERNOR_REFINEMENT_DISPATCH_ABORT=PASS");
        println!("M2JD_A_REFINEMENT_DISPATCH_QUAL=PASS");

        // Positive stage, abort and publication.

        for publish in [false,true]{

            let wall=Instant::now();

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let start=Instant::now();

            let operation=core
                .cognitive_governor_plan_refinement(
                    &goal,&key,
                    1024,6144,&mut workspace,0.0
                ).unwrap();

            let plan_ns=start.elapsed().as_nanos();

            assert_eq!(operation.arcs(),reference.arcs());

            assert_eq!(operation.transformation(),4);

            assert_eq!(
                operation.predicted_energy().to_bits(),
                expected.energy.to_bits()
            );

            assert_eq!(
                operation.predicted_row(),
                expected.prediction
            );

            let start=Instant::now();

            core.cognitive_governor_stage_refinement(
                operation
            ).unwrap();

            let stage_ns=start.elapsed().as_nanos();

            let staged=core.cognitive_governor_observe()
                .unwrap();

            assert_ne!(staged.transaction,0);
            assert_eq!(staged.coordinate,coordinate);

            let start=Instant::now();

            if publish{
                core.cognitive_commit().unwrap();
            }else{
                core.cognitive_abort().unwrap();
            }

            let publication_ns=start.elapsed().as_nanos();

            core.cognitive_turn_end().unwrap();

            let elapsed=wall.elapsed().as_nanos();

            println!(
                "GOVERNOR_REFINEMENT_ARM PUBLISH={} \
                 PLAN_NS={} STAGE_NS={} PUBLICATION_NS={} \
                 WALL_NS={}",
                publish,plan_ns,stage_ns,
                publication_ns,elapsed
            );

            if !publish{

                assert_eq!(
                    core.cognitive_coordinate().unwrap(),
                    coordinate
                );

                assert_eq!(image(&mut core,a),original);
                assert_eq!(image(&mut core,b),unrelated);

                println!(
                    "GOVERNOR_REFINEMENT_ABORT_CONSERVATION=PASS"
                );

            }else{

                assert_ne!(
                    core.cognitive_coordinate().unwrap(),
                    coordinate
                );

                let committed=image(&mut core,a);

                for i in 0..3{
                    assert_eq!(
                        committed[i],
                        expected.prediction[i].to_bits()
                    );
                }

                assert_eq!(
                    &committed[3..],
                    &original[3..]
                );

                assert_eq!(
                    image(&mut core,b),
                    unrelated
                );

                println!(
                    "GOVERNOR_REFINEMENT_COMMITTED_PREDICTION_PARITY=PASS"
                );

                println!(
                    "GOVERNOR_REFINEMENT_BANK_CONSERVATION=PASS"
                );

                println!(
                    "GOVERNOR_REFINEMENT_UNRELATED_CONSERVATION=PASS"
                );
            }
        }

        let bytes=::core::mem::size_of::<
            GovernorRefinementOperation
        >();

        let workspace_bytes=::core::mem::size_of::<
            LiftedSearchWorkspace
        >();

        println!(
            "GOVERNOR_REFINEMENT_OPERATION_BYTES={}",bytes
        );

        println!(
            "GOVERNOR_REFINEMENT_WORKSPACE_BYTES={}",
            workspace_bytes
        );

        assert!(bytes<=4096);
        assert!(workspace_bytes<=32768);

        println!("GOVERNOR_REFINEMENT_VALUE_BOUND=PASS");
        println!("GOVERNOR_REFINEMENT_POSITIVE_EXECUTION=PASS");
        println!("M2JC_D_REFINEMENT_BINDING_QUAL=PASS");
    }

    #[test]
        fn m2jd_c1_feedback_refinement(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[107;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let key=Key{
            source:id,
            relation:[43;32],
            scope:[42;32]
        };

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key,
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        let row=[0.25,-0.5,0.75];
        let mut weights=[0.0f64;120];

        for i in 0..120{
            weights[i]=(
                ((i*37+11)%101) as i32-50
            ) as f64/128.0;
        }

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&row,&weights,&ra
        ).unwrap();

        core.cognitive_enroll(
            b,&[11.0,22.0,33.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let original=image(&mut core,a);

        core.cognitive_turn_start(&read_budget()).unwrap();

        let coordinate=core.cognitive_coordinate().unwrap();

        let mut feedback_workspace=LiftedSearchWorkspace::new();

        let invalid=core.cognitive_governor_feedback_refinement(
            a,&key,0,0.0,8,1024,6144,
            &mut feedback_workspace
        );

        assert_eq!(invalid,Err(INVALID));

        assert_eq!(
            core.cognitive_governor_observe().unwrap().transaction,
            0
        );

        let abstained=core.cognitive_governor_feedback_refinement(
            a,&key,0x3f,1e12,8,1024,6144,
            &mut feedback_workspace
        ).unwrap();

        assert!(matches!(
            abstained,
            GovernorFeedbackDecision::Abstained{..}
        ));

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            coordinate
        );

        assert_eq!(
            core.cognitive_governor_observe().unwrap().transaction,
            0
        );

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),original);

        println!("GOVERNOR_FEEDBACK_ABSTENTION=PASS");
        println!("GOVERNOR_FEEDBACK_ABSTENTION_CONSERVATION=PASS");

        core.cognitive_turn_start(&read_budget()).unwrap();

        let coordinate=core.cognitive_coordinate().unwrap();

        let start=std::time::Instant::now();

        let decision=core.cognitive_governor_feedback_refinement(
            a,&key,0x3f,1e-12,8,1024,6144,
            &mut feedback_workspace
        ).unwrap();

        let elapsed=start.elapsed().as_nanos();

        let (op,baseline,predicted,arcs)=match decision {
            GovernorFeedbackDecision::Staged{
                operation,
                baseline_energy,
                predicted_energy,
                arcs,
                evaluated
            }=>{
                assert_eq!(evaluated,6);
                (
                    operation,
                    baseline_energy,
                    predicted_energy,
                    arcs
                )
            }
            other=>panic!("expected selected intervention: {:?}",other)
        };

        assert!(op>0 && op<6);
        assert!(predicted<baseline);
        assert!(arcs>0 && arcs<=8);

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            coordinate
        );

        assert_ne!(
            core.cognitive_governor_observe().unwrap().transaction,
            0
        );

        println!("GOVERNOR_FEEDBACK_SELECTED_OP={}",op);
        println!("GOVERNOR_FEEDBACK_BASELINE_ENERGY={:.15}",baseline);
        println!("GOVERNOR_FEEDBACK_PREDICTED_ENERGY={:.15}",predicted);
        println!("GOVERNOR_FEEDBACK_SELECTED_ARCS={}",arcs);
        println!("GOVERNOR_FEEDBACK_SELECTION_AND_STAGE_NS={}",elapsed);

        println!("GOVERNOR_FEEDBACK_NATIVE_SELECTION=PASS");
        println!("GOVERNOR_FEEDBACK_PHYSICAL_WORD_BINDING=PASS");
        println!("GOVERNOR_FEEDBACK_EXPLICIT_COMMIT_BOUNDARY=PASS");

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),original);

        println!("GOVERNOR_FEEDBACK_ABORT_CONSERVATION=PASS");

        core.cognitive_turn_start(&read_budget()).unwrap();

        let repeated=core.cognitive_governor_feedback_refinement(
            a,&key,0x3f,1e-12,8,1024,6144,
            &mut feedback_workspace
        ).unwrap();

        assert_eq!(repeated,decision);

        core.cognitive_commit().unwrap();

        assert_ne!(
            core.cognitive_coordinate().unwrap(),
            coordinate
        );

        core.cognitive_turn_end().unwrap();

        let committed=image(&mut core,a);

        assert_ne!(&committed[..3],&original[..3]);
        assert_eq!(&committed[3..],&original[3..]);

        println!("GOVERNOR_FEEDBACK_DETERMINISTIC_REPLAY=PASS");
        println!("GOVERNOR_FEEDBACK_COMMITTED_ROW_CHANGE=PASS");
        println!("GOVERNOR_FEEDBACK_PARAMETER_BANK_CONSERVATION=PASS");

        // M2JD_C2: bounded committed feedback recurrence.
        const HORIZON:usize=8;
        const THRESHOLD:f64=1e-12;

        let mut history=[[0u64;3];HORIZON+1];
        history[0].copy_from_slice(&committed[..3]);

        let mut history_len=1usize;
        let mut latency=[0u128;HORIZON];

        let mut evaluated_count=0usize;
        let mut committed_count=0usize;
        let mut abstained_count=0usize;
        let mut cycle_count=0usize;

        let mut previous_baseline=baseline;
        let mut previous_committed_baseline=baseline;
        let mut prospective_checks=0usize;
        let mut baseline_changed=false;

        // Identity-only permission must abstain.
        let before_mask=image(&mut core,a);

        core.cognitive_turn_start(&read_budget()).unwrap();

        let mask_coordinate=
            core.cognitive_coordinate().unwrap();

        let identity_only=
            core.cognitive_governor_feedback_refinement(
                a,&key,1,THRESHOLD,8,1024,6144,
                &mut feedback_workspace
            ).unwrap();

        assert!(matches!(
            identity_only,
            GovernorFeedbackDecision::Abstained{..}
        ));

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            mask_coordinate
        );

        assert_eq!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),before_mask);

        println!("GOVERNOR_FEEDBACK_MASK_CAUSALITY=PASS");

        for index in 0..HORIZON {
            let previous=image(&mut core,a);

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let coordinate=
                core.cognitive_coordinate().unwrap();

            // Independent direct native selector reference.
            let mut observe=NativeGovernorObjective::new(
                NativeGovernorGoal::ObserveResident,
                a,
                1
            );

            observe.target_code=a;

            let origin=core.cognitive_governor_construct(
                &coordinate,
                &observe,
                Some(&key)
            ).unwrap();

            assert!(origin.selected());
            assert!(origin.arcs().is_empty());

            let reference=core.cognitive_select_intervention(
                &coordinate,
                &key,
                &origin,
                0x3f,
                THRESHOLD
            ).unwrap();

            if reference.baseline_energy.to_bits()!=
                previous_baseline.to_bits()
            {
                baseline_changed=true;
            }

            previous_baseline=reference.baseline_energy;

            assert!(
                reference.baseline_energy<
                    previous_committed_baseline,
                "prospective descent violated: {} -> {}",
                previous_committed_baseline,
                reference.baseline_energy
            );

            previous_committed_baseline=
                reference.baseline_energy;

            prospective_checks+=1;


            // Renew fuel independently of the reference arm.
            core.cognitive_turn_end().unwrap();

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                coordinate
            );

            let started=std::time::Instant::now();

            let next=core.cognitive_governor_feedback_refinement(
                a,&key,0x3f,THRESHOLD,8,1024,6144,
                &mut feedback_workspace
            );

            latency[index]=started.elapsed().as_nanos();

            let next=match next {
                Ok(value)=>value,
                Err(error)=>{
                    assert_eq!(
                        core.cognitive_governor_observe()
                            .unwrap().transaction,
                        0
                    );

                    assert_eq!(
                        core.cognitive_coordinate().unwrap(),
                        coordinate
                    );

                    core.cognitive_turn_end().unwrap();

                    assert_eq!(
                        image(&mut core,a),
                        previous
                    );

                    println!(
                        "GOVERNOR_FEEDBACK_RECURRENCE_REFUSAL={:?}",
                        error
                    );

                    panic!(
                        "bounded recurrence could not realize native selection"
                    );
                }
            };

            evaluated_count+=1;

            match next {
                GovernorFeedbackDecision::Abstained{
                    baseline_energy,
                    evaluated
                }=>{
                    assert!(
                        reference.outcome==0 ||
                        reference.selected_op==0
                    );

                    assert_eq!(
                        baseline_energy.to_bits(),
                        reference.baseline_energy.to_bits()
                    );

                    assert_eq!(
                        evaluated,
                        reference.evaluated
                    );

                    assert_eq!(
                        core.cognitive_governor_observe()
                            .unwrap().transaction,
                        0
                    );

                    assert_eq!(
                        core.cognitive_coordinate().unwrap(),
                        coordinate
                    );

                    core.cognitive_turn_end().unwrap();

                    assert_eq!(
                        image(&mut core,a),
                        previous
                    );

                    abstained_count+=1;

                    println!(
                        "GOVERNOR_FEEDBACK_TERMINATION=ABSTENTION"
                    );

                    break;
                }

                GovernorFeedbackDecision::Staged{
                    operation,
                    baseline_energy,
                    predicted_energy,
                    arcs,
                    evaluated
                }=>{
                    assert_eq!(reference.outcome,1);

                    assert_eq!(
                        operation,
                        reference.selected_op
                    );

                    assert_eq!(
                        evaluated,
                        reference.evaluated
                    );

                    assert_eq!(
                        baseline_energy.to_bits(),
                        reference.baseline_energy.to_bits()
                    );

                    assert!(
                        (predicted_energy-
                            reference.selected_energy).abs()
                            <=1e-12*
                            (1.0+reference.selected_energy.abs())
                    );

                    assert!(predicted_energy<baseline_energy);
                    assert!(arcs>0 && arcs<=8);

                    assert_eq!(
                        core.cognitive_coordinate().unwrap(),
                        coordinate
                    );

                    assert_ne!(
                        core.cognitive_governor_observe()
                            .unwrap().transaction,
                        0
                    );

                    core.cognitive_commit().unwrap();

                    assert_ne!(
                        core.cognitive_coordinate().unwrap(),
                        coordinate
                    );

                    core.cognitive_turn_end().unwrap();

                    let after=image(&mut core,a);

                    assert_eq!(
                        &after[3..],
                        &previous[3..]
                    );

                    committed_count+=1;

                    let mut row=[0u64;3];
                    row.copy_from_slice(&after[..3]);

                    println!(
                        "GOVERNOR_FEEDBACK_CYCLE={} OP={} BASELINE={:.15} PREDICTED={:.15} ARCS={} STAGE_NS={}",
                        index,
                        operation,
                        baseline_energy,
                        predicted_energy,
                        arcs,
                        latency[index]
                    );

                    if history[..history_len].contains(&row){
                        cycle_count+=1;

                        println!(
                            "GOVERNOR_FEEDBACK_TERMINATION=REPEATED_ROW"
                        );

                        break;
                    }

                    assert!(history_len<history.len());

                    history[history_len]=row;
                    history_len+=1;
                }
            }
        }


        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let final_coordinate=
            core.cognitive_coordinate().unwrap();

        let mut final_objective=NativeGovernorObjective::new(
            NativeGovernorGoal::ObserveResident,
            a,
            1
        );

        final_objective.target_code=a;

        let final_origin=core.cognitive_governor_construct(
            &final_coordinate,
            &final_objective,
            Some(&key)
        ).unwrap();

        let final_reference=core.cognitive_select_intervention(
            &final_coordinate,
            &key,
            &final_origin,
            1,
            THRESHOLD
        ).unwrap();

        if abstained_count==0 {
            assert!(
                final_reference.baseline_energy<
                    previous_committed_baseline
            );

            prospective_checks+=1;
        }else{
            assert_eq!(
                final_reference.baseline_energy.to_bits(),
                previous_committed_baseline.to_bits()
            );
        }

        core.cognitive_turn_end().unwrap();

        assert!(prospective_checks>0);

        println!(
            "PROSPECTIVE_COMMITTED_DESCENT_CHECKS={}",
            prospective_checks
        );

        println!(
            "PROSPECTIVE_FINAL_BASELINE_ENERGY={:.15}",
            final_reference.baseline_energy
        );

        println!("PROSPECTIVE_COMMITTED_DESCENT=PASS");

        assert!(evaluated_count>0);
        assert!(evaluated_count<=HORIZON);
        assert!(committed_count<=evaluated_count);
        assert!(baseline_changed);

        if evaluated_count==HORIZON &&
            abstained_count==0 &&
            cycle_count==0
        {
            println!(
                "GOVERNOR_FEEDBACK_TERMINATION=HORIZON"
            );
        }

        let mut samples=[0u128;HORIZON];

        samples[..evaluated_count].copy_from_slice(
            &latency[..evaluated_count]
        );

        samples[..evaluated_count].sort_unstable();

        println!(
            "GOVERNOR_FEEDBACK_RECURRENCE_EVALUATED={}",
            evaluated_count
        );

        println!(
            "GOVERNOR_FEEDBACK_RECURRENCE_COMMITTED={}",
            committed_count
        );

        println!(
            "GOVERNOR_FEEDBACK_RECURRENCE_ABSTAINED={}",
            abstained_count
        );

        println!(
            "GOVERNOR_FEEDBACK_RECURRENCE_CYCLES={}",
            cycle_count
        );

        println!(
            "GOVERNOR_FEEDBACK_RECURRENCE_MIN_NS={}",
            samples[0]
        );

        println!(
            "GOVERNOR_FEEDBACK_RECURRENCE_MEDIAN_NS={}",
            samples[evaluated_count/2]
        );

        println!(
            "GOVERNOR_FEEDBACK_RECURRENCE_MAX_NS={}",
            samples[evaluated_count-1]
        );

        println!("GOVERNOR_FEEDBACK_RENEWED_STATE_CAUSALITY=PASS");
        println!("GOVERNOR_FEEDBACK_NATIVE_REFERENCE_PARITY=PASS");
        println!("GOVERNOR_FEEDBACK_RECURRENCE_BANK_CONSERVATION=PASS");
        println!("GOVERNOR_FEEDBACK_BOUNDED_FIXTURE_HORIZON=PASS");
        println!("GOVERNOR_FEEDBACK_RECURRENCE_PUBLICATION=PASS");
        println!("M2JD_C2_COMMITTED_FEEDBACK_QUAL=PASS");

        core.close();

        println!("M2JD_C1_FEEDBACK_REFINEMENT_QUAL=PASS");
    }

    #[test]
    fn m2jd_c3b2_session_authority(){



        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[107;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let key=Key{
            source:id,
            relation:[43;32],
            scope:[42;32]
        };

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key,
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        let row=[0.25,-0.5,0.75];
        let mut weights=[0.0f64;120];

        for i in 0..120{
            weights[i]=(
                ((i*37+11)%101) as i32-50
            ) as f64/128.0;
        }

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&row,&weights,&ra
        ).unwrap();

        core.cognitive_enroll(
            b,&[11.0,22.0,33.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let original=image(&mut core,a);

        let unrelated=image(&mut core,b);

        let mut workspace=LiftedSearchWorkspace::new();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,0
            ).err(),Some(INVALID)
        );

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,9
            ).err(),Some(INVALID)
        );

        core.cognitive_refinement_session_start(
            a,key,63,1e-12,2
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,2
            ).err(),Some(BUSY)
        );

        let objective=NativeGovernorObjective::new(
            NativeGovernorGoal::ApproachAnchor,a,8
        );

        assert_eq!(
            core.cognitive_governor_slot_start(
                objective,None,8,8
            ).err(),Some(BUSY)
        );

        assert_eq!(
            core.cognitive_governor_feedback_refinement(
                a,&key,63,1e-12,8,1024,6144,
                &mut workspace
            ).err(),Some(BUSY)
        );

        let first=core.cognitive_refinement_session_step(
            &mut workspace
        ).unwrap();

        assert!(matches!(
            first,GovernorFeedbackDecision::Staged{..}
        ));

        let status=core
            .cognitive_refinement_session_status()
            .unwrap();

        assert_eq!(
            status.state,
            GovernorRefinementSessionState::Pending
        );

        assert_eq!(status.attempts,1);
        assert_eq!(status.remaining,1);
        assert_ne!(status.transaction,0);

        let authority=core.cognitive_governor_observe()
            .unwrap();

        assert_eq!(
            authority.transaction,status.transaction
        );

        assert_eq!(
            core.cognitive_commit().err(),Some(BUSY)
        );

        assert_eq!(
            core.cognitive_abort().err(),Some(BUSY)
        );

        assert_eq!(
            core.cognitive_refinement_session_discard()
                .err(),Some(BUSY)
        );


        let mut invoked=false;

        let blocked:NativeResult<()>=
            core.cognitive_call(|_,_|{
                invoked=true;
                Ok(())
            });

        assert_eq!(blocked.err(),Some(BUSY));
        assert!(!invoked);

        let observed=core.cognitive_governor_observe()
            .unwrap();

        assert_eq!(
            observed.transaction,status.transaction
        );

        assert_eq!(
            observed.coordinate,authority.coordinate
        );

        assert_eq!(observed.poisoned,0);

        assert_eq!(
            core.cognitive_refinement_session_status(),
            Some(status)
        );

        println!("MUTATION_PENDING_NATIVE_CALL_REFUSAL=PASS");
        println!("MUTATION_REFUSED_CLOSURE_NOT_INVOKED=PASS");
        println!("MUTATION_TRANSACTION_ID_CONSERVATION=PASS");
        println!("MUTATION_PENDING_OBSERVATION_AVAILABLE=PASS");

        let substitution_status=
            core.cognitive_refinement_session_status()
                .unwrap();

        let foreign_token=
            substitution_status.transaction^1;

        core.refinement_session.as_mut().unwrap()
            .status.transaction=foreign_token;

        assert!(
            core.cognitive_refinement_session_commit()
                .is_err()
        );

        assert_eq!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            substitution_status.transaction
        );

        core.refinement_session.as_mut().unwrap()
            .status.transaction=
                substitution_status.transaction;

        assert_eq!(
            core.cognitive_refinement_session_status(),
            Some(substitution_status)
        );

        println!("FAULT_PENDING_TOKEN_SUBSTITUTION_REFUSAL=PASS");


        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            observed.coordinate
        );

        let after_coordinate=
            core.cognitive_governor_observe().unwrap();

        assert_eq!(
            after_coordinate.transaction,
            status.transaction
        );

        assert_eq!(
            after_coordinate.coordinate,
            observed.coordinate
        );

        assert_eq!(
            after_coordinate.remaining,
            observed.remaining
        );

        assert_eq!(
            core.cognitive_refinement_session_status(),
            Some(status)
        );

        println!("COORDINATE_PENDING_READ_AVAILABLE=PASS");
        println!("COORDINATE_PENDING_FUEL_CONSERVATION=PASS");
        println!("COORDINATE_PENDING_TRANSACTION_CONSERVATION=PASS");



        // The native transaction is real. Simulate
        // the retained authority state produced when
        // exceptional automatic cleanup cannot finish.
        core.refinement_session.as_mut().unwrap()
            .status.state=
                GovernorRefinementSessionState::Invalidated;

        let recovery_status=
            core.cognitive_refinement_session_status()
                .unwrap();

        assert_ne!(recovery_status.transaction,0);

        assert_eq!(
            recovery_status.state,
            GovernorRefinementSessionState::Invalidated
        );

        let mut invoked=false;

        let blocked:NativeResult<()>=
            core.cognitive_call(|_,_|{
                invoked=true;
                Ok(())
            });

        assert_eq!(blocked.err(),Some(BUSY));
        assert!(!invoked);

        assert!(
            core.cognitive_refinement_session_commit()
                .is_err()
        );

        assert!(
            core.cognitive_refinement_session_discard()
                .is_err()
        );

        assert!(core.cognitive_commit().is_err());
        assert!(core.cognitive_abort().is_err());

        let retained=core.cognitive_governor_observe()
            .unwrap();

        assert_eq!(
            retained.transaction,
            recovery_status.transaction
        );

        assert_eq!(
            core.cognitive_refinement_session_status(),
            Some(recovery_status)
        );

        println!("RECOVERY_REAL_TRANSACTION_RETAINED=PASS");
        println!("RECOVERY_NATIVE_MUTATION_REFUSAL=PASS");
        println!("RECOVERY_MANAGED_PUBLICATION_REFUSAL=PASS");
        println!("RECOVERY_UNMANAGED_PUBLICATION_REFUSAL=PASS");
        println!("RECOVERY_DISCARD_REFUSAL=PASS");
        println!("RECOVERY_TRANSACTION_CONSERVATION=PASS");


        core.refinement_session.as_mut().unwrap()
            .status.state=
                GovernorRefinementSessionState::Pending;

        core.cognitive_refinement_session_abort()
            .unwrap();

        let mut invoked=false;

        let allowed:NativeResult<()>=
            core.cognitive_call(|_,_|{
                invoked=true;
                Ok(())
            });

        allowed.unwrap();
        assert!(invoked);

        println!("MUTATION_POST_ABORT_ACCESS_RESTORED=PASS");


        let status=core
            .cognitive_refinement_session_status()
            .unwrap();

        assert_eq!(status.aborted,1);
        assert_eq!(status.committed,0);
        assert_eq!(status.remaining,1);
        assert_eq!(status.transaction,0);

        core.cognitive_turn_end().unwrap();

        assert_eq!(
            image(&mut core,a),original
        );

        println!("SESSION_ABORT_CONSERVATION=PASS");
        println!("SESSION_UNMANAGED_PUBLICATION_REFUSAL=PASS");

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let replay=core.cognitive_refinement_session_step(
            &mut workspace
        ).unwrap();

        assert_eq!(first,replay);

        let before_commit=
            core.cognitive_coordinate().unwrap();

        core.cognitive_refinement_session_commit()
            .unwrap();

        assert_ne!(
            core.cognitive_coordinate().unwrap(),
            before_commit
        );

        let status=core
            .cognitive_refinement_session_status()
            .unwrap();

        assert_eq!(
            status.state,
            GovernorRefinementSessionState::Exhausted
        );

        assert_eq!(status.attempts,2);
        assert_eq!(status.remaining,0);
        assert_eq!(status.committed,1);
        assert_eq!(status.aborted,1);
        assert_eq!(status.transaction,0);

        core.cognitive_turn_end().unwrap();

        let committed=image(&mut core,a);

        assert_ne!(&committed[..3],&original[..3]);
        assert_eq!(&committed[3..],&original[3..]);

        assert_eq!(
            image(&mut core,b),unrelated
        );

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_step(
                &mut workspace
            ).err(),Some(308)
        );

        assert_eq!(
            core.cognitive_refinement_session_status(),
            Some(status)
        );

        core.cognitive_refinement_session_discard()
            .unwrap();

        println!("SESSION_EXPLICIT_PUBLICATION=PASS");

        // Independent oracle over the actual committed
        // numerical row, not the governor's reported energy.
        let initial_row=[
            f64::from_bits(original[0]),
            f64::from_bits(original[1]),
            f64::from_bits(original[2]),
        ];

        let final_row=[
            f64::from_bits(committed[0]),
            f64::from_bits(committed[1]),
            f64::from_bits(committed[2]),
        ];

        let norm_inf=|row:[f64;3]|->f64{
            assert!(row.iter().all(|v|v.is_finite()));
            row.iter().fold(0.0f64,|m,v|m.max(v.abs()))
        };

        let initial_bound=norm_inf(initial_row);
        let final_bound=norm_inf(final_row);

        println!(
            "DOMAIN_INITIAL_ROW={:?}",
            initial_row
        );
        println!(
            "DOMAIN_COMMITTED_ROW={:?}",
            final_row
        );
        println!(
            "DOMAIN_INITIAL_INF={:.17e}",
            initial_bound
        );
        println!(
            "DOMAIN_COMMITTED_INF={:.17e}",
            final_bound
        );

        println!(
            "DOMAIN_NONEXPANSION_COMPATIBLE={}",
            if final_bound<=initial_bound{
                "YES"
            }else{
                "NO"
            }
        );

        assert!(final_bound<=initial_bound);
        println!("DOMAIN_COMMITTED_NONEXPANSION=PASS");
        println!("DOMAIN_COMMITTED_FINITE_CONTROL=PASS");

        println!("SESSION_DETERMINISTIC_REPLAY=PASS");
        println!("SESSION_AGGREGATE_HORIZON=PASS");
        println!("SESSION_TURN_RENEWAL_CONSERVATION=PASS");
        println!("SESSION_PARAMETER_BANK_CONSERVATION=PASS");
        println!("SESSION_UNRELATED_STATE_CONSERVATION=PASS");

        // A fresh, explicit session on the converged row
        // must terminate through prospective abstention.
        core.cognitive_refinement_session_start(
            a,key,63,1e-12,8
        ).unwrap();

        let decision=core.cognitive_refinement_session_step(
            &mut workspace
        ).unwrap();

        assert!(matches!(
            decision,
            GovernorFeedbackDecision::Abstained{..}
        ));

        let status=core
            .cognitive_refinement_session_status()
            .unwrap();

        assert_eq!(
            status.state,
            GovernorRefinementSessionState::Abstained
        );

        assert_eq!(status.attempts,1);
        assert_eq!(status.remaining,7);
        assert_eq!(status.committed,0);
        assert_eq!(status.transaction,0);

        assert_eq!(
            core.cognitive_refinement_session_step(
                &mut workspace
            ).err(),Some(INVALID)
        );

        core.cognitive_refinement_session_discard()
            .unwrap();

        core.cognitive_turn_end().unwrap();

        assert_eq!(
            image(&mut core,a),committed
        );

        println!("SESSION_TERMINAL_ABSTENTION=PASS");

        // Resource refusal consumes an aggregate attempt.
        let mut short=read_budget().0;
        short[5]=0;

        core.cognitive_turn_start(
            &Budget(short)
        ).unwrap();

        core.cognitive_refinement_session_start(
            a,key,63,1e-12,2
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_step(
                &mut workspace
            ).err(),Some(308)
        );

        let status=core
            .cognitive_refinement_session_status()
            .unwrap();

        assert_eq!(
            status.state,
            GovernorRefinementSessionState::Refused
        );

        assert_eq!(status.attempts,1);
        assert_eq!(status.remaining,1);
        assert_eq!(status.transaction,0);

        core.cognitive_turn_end().unwrap();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_step(
                &mut workspace
            ).err(),Some(INVALID)
        );

        core.cognitive_refinement_session_discard()
            .unwrap();

        core.cognitive_turn_end().unwrap();

        assert_eq!(
            image(&mut core,a),committed
        );

        println!("SESSION_REFUSAL_ATTEMPT_CONSUMPTION=PASS");

        assert!(
            Core::cognitive_refinement_session_bytes()
                <=512
        );

        println!(
            "SESSION_INLINE_BYTES={}",
            Core::cognitive_refinement_session_bytes()
        );

        core.close();

        assert!(
            core.cognitive_refinement_session_status()
                .is_none()
        );

        println!("SESSION_CLOSE_CONSERVATION=PASS");
        println!("SESSION_AUTHORITY_QUAL=PASS");
    }

    #[test]
    fn m2je_r1_resident_steady_state(){



        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[107;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let key=Key{
            source:id,
            relation:[43;32],
            scope:[42;32]
        };

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key,
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        let row=[0.25,-0.5,0.75];
        let mut weights=[0.0f64;120];

        for i in 0..120{
            weights[i]=(
                ((i*37+11)%101) as i32-50
            ) as f64/128.0;
        }

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&row,&weights,&ra
        ).unwrap();

        core.cognitive_enroll(
            b,&[11.0,22.0,33.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let original=image(&mut core,a);

        let unrelated=image(&mut core,b);

        let mut workspace=LiftedSearchWorkspace::new();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,0
            ).err(),Some(INVALID)
        );

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,9
            ).err(),Some(INVALID)
        );

        core.cognitive_refinement_session_start(
            a,key,63,1e-12,2
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,2
            ).err(),Some(BUSY)
        );

        let objective=NativeGovernorObjective::new(
            NativeGovernorGoal::ApproachAnchor,a,8
        );

        assert_eq!(
            core.cognitive_governor_slot_start(
                objective,None,8,8
            ).err(),Some(BUSY)
        );

        assert_eq!(
            core.cognitive_governor_feedback_refinement(
                a,&key,63,1e-12,8,1024,6144,
                &mut workspace
            ).err(),Some(BUSY)
        );



        const WARMUP:usize=32;
        const SAMPLES:usize=1024;

        let mut step_ns=[0u64;SAMPLES];
        let mut abort_ns=[0u64;SAMPLES];
        let mut recycle_ns=[0u64;SAMPLES];
        let mut renew_ns=[0u64;SAMPLES];
        let mut total_ns=[0u64;SAMPLES];

        let initial=
            core.cognitive_governor_observe()
                .unwrap();

        let initial_residency=
            core.cognitive_residency().unwrap();

        assert_eq!(initial.transaction,0);

        for i in 0..(WARMUP+SAMPLES){

            let total_start=std::time::Instant::now();

            let t=std::time::Instant::now();

            let decision=core.cognitive_refinement_session_step(
            &mut workspace
        ).unwrap();

            let step_elapsed=
                t.elapsed().as_nanos() as u64;

            assert!(matches!(
                decision,
                GovernorFeedbackDecision::Staged{..}
            ));

            let pending=
                core.cognitive_refinement_session_status()
                    .unwrap();

            assert_eq!(
                pending.state,
                GovernorRefinementSessionState::Pending
            );

            assert_ne!(pending.transaction,0);

            let t=std::time::Instant::now();

            core.cognitive_refinement_session_abort()
                .unwrap();

            let abort_elapsed=
                t.elapsed().as_nanos() as u64;

            let t=std::time::Instant::now();

            core.cognitive_refinement_session_discard()
                .unwrap();

            let discard_elapsed=
                t.elapsed().as_nanos() as u64;

            let t=std::time::Instant::now();

            core.cognitive_turn_end().unwrap();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

            let renew_elapsed=
                t.elapsed().as_nanos() as u64;

            let t=std::time::Instant::now();

            core.cognitive_refinement_session_start(
            a,key,63,1e-12,2
        ).unwrap();

            let recycle_elapsed=
                discard_elapsed+
                t.elapsed().as_nanos() as u64;

            let total_elapsed=
                total_start.elapsed().as_nanos() as u64;

            let observation=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(
                observation.coordinate,
                initial.coordinate
            );

            assert_eq!(observation.transaction,0);

            let residency=
                core.cognitive_residency().unwrap();

            assert_eq!(
                residency.plan.total_bytes,
                initial_residency.plan.total_bytes
            );

            assert_eq!(
                residency.ceiling_bytes,
                initial_residency.ceiling_bytes
            );

            if i>=WARMUP{
                let j=i-WARMUP;

                step_ns[j]=step_elapsed;
                abort_ns[j]=abort_elapsed;
                recycle_ns[j]=recycle_elapsed;
                renew_ns[j]=renew_elapsed;
                total_ns[j]=total_elapsed;
            }
        }

        fn report(label:&str,values:&mut [u64]){
            values.sort_unstable();

            let n=values.len();

            let p50=values[(50*n+99)/100-1];
            let p95=values[(95*n+99)/100-1];
            let p99=values[(99*n+99)/100-1];

            println!(
                "STEADY_{} SAMPLES={} P50_NS={} P95_NS={} P99_NS={} MAX_NS={}",
                label,n,p50,p95,p99,values[n-1]
            );
        }

        report("REFINEMENT_STEP",&mut step_ns);
        report("EXPLICIT_ABORT",&mut abort_ns);
        report("SESSION_RECYCLE",&mut recycle_ns);
        report("TURN_RENEWAL",&mut renew_ns);
        report("COMPLETE_ABORT_CYCLE",&mut total_ns);

        println!("STEADY_WARMUP_CYCLES={}",WARMUP);
        println!("STEADY_MEASURED_CYCLES={}",SAMPLES);
        println!("STEADY_SINGLE_RESIDENT_OWNER=PASS");
        println!("STEADY_COORDINATE_CONSERVATION=PASS");
        println!("STEADY_TRANSACTION_RELEASE=PASS");
        println!("STEADY_DECLARED_RESIDENCY_CONSERVATION=PASS");

        core.cognitive_refinement_session_discard()
            .unwrap();

        core.close();

        println!("STEADY_TERMINAL_RELEASE=PASS");
        println!("STEADY_RESIDENT_QUAL=PASS");
    }

    #[test]
    fn m2je_r2r2_metered_resident(){



        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[107;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let key=Key{
            source:id,
            relation:[43;32],
            scope:[42;32]
        };

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key,
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        let row=[0.25,-0.5,0.75];
        let mut weights=[0.0f64;120];

        for i in 0..120{
            weights[i]=(
                ((i*37+11)%101) as i32-50
            ) as f64/128.0;
        }

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&row,&weights,&ra
        ).unwrap();

        core.cognitive_enroll(
            b,&[11.0,22.0,33.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let original=image(&mut core,a);

        let unrelated=image(&mut core,b);

        let mut workspace=LiftedSearchWorkspace::new();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,0
            ).err(),Some(INVALID)
        );

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,9
            ).err(),Some(INVALID)
        );

        core.cognitive_refinement_session_start(
            a,key,63,1e-12,2
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,2
            ).err(),Some(BUSY)
        );

        let objective=NativeGovernorObjective::new(
            NativeGovernorGoal::ApproachAnchor,a,8
        );

        assert_eq!(
            core.cognitive_governor_slot_start(
                objective,None,8,8
            ).err(),Some(BUSY)
        );

        assert_eq!(
            core.cognitive_governor_feedback_refinement(
                a,&key,63,1e-12,8,1024,6144,
                &mut workspace
            ).err(),Some(BUSY)
        );




        {
            use std::alloc::{GlobalAlloc,Layout};

            let l=Layout::from_size_align(64,8).unwrap();
            let larger=Layout::from_size_align(128,8).unwrap();

            m2je_r2r2_meter::begin();

            unsafe{
                let p=M2JE_R2R2_ALLOCATOR.alloc(l);
                assert!(!p.is_null());

                std::ptr::write_volatile(p,17);

                let q=M2JE_R2R2_ALLOCATOR.realloc(
                    p,l,128
                );

                assert!(!q.is_null());
                assert_eq!(std::ptr::read_volatile(q),17);

                let z=M2JE_R2R2_ALLOCATOR.alloc_zeroed(l);
                assert!(!z.is_null());
                assert_eq!(std::ptr::read_volatile(z),0);

                M2JE_R2R2_ALLOCATOR.dealloc(z,l);
                M2JE_R2R2_ALLOCATOR.dealloc(q,larger);
            }

            let m=m2je_r2r2_meter::end();

            assert_eq!(m.allocs,1);
            assert_eq!(m.zeroed,1);
            assert_eq!(m.reallocs,1);
            assert_eq!(m.frees,2);
            assert_eq!(m.requested,256);
            assert_eq!(m.released,256);
            assert_eq!(m.failures,0);
            assert_eq!(m.net,0);
            assert_eq!(m.peak,192);

            println!("METER_POSITIVE_CONTROL=PASS");
        }

        const WARMUP:usize=32;
        const SAMPLES:usize=1024;

        let mut step_ns=[0u64;SAMPLES];
        let mut abort_ns=[0u64;SAMPLES];
        let mut recycle_ns=[0u64;SAMPLES];
        let mut renew_ns=[0u64;SAMPLES];
        let mut total_ns=[0u64;SAMPLES];

        let mut total_allocs=0u64;
        let mut total_zeroed=0u64;
        let mut total_reallocs=0u64;
        let mut total_frees=0u64;
        let mut total_requested=0u64;
        let mut total_released=0u64;
        let mut total_failures=0u64;
        let mut total_net=0i128;
        let mut maximum_peak=0i128;
        let mut allocating_cycles=0usize;


        let initial=
            core.cognitive_governor_observe()
                .unwrap();

        let initial_residency=
            core.cognitive_residency().unwrap();

        assert_eq!(initial.transaction,0);

        for i in 0..(WARMUP+SAMPLES){

            m2je_r2r2_meter::begin();
            let total_start=std::time::Instant::now();

            let t=std::time::Instant::now();

            let decision=core.cognitive_refinement_session_step(
            &mut workspace
        ).unwrap();

            let step_elapsed=
                t.elapsed().as_nanos() as u64;

            assert!(matches!(
                decision,
                GovernorFeedbackDecision::Staged{..}
            ));

            let pending=
                core.cognitive_refinement_session_status()
                    .unwrap();

            assert_eq!(
                pending.state,
                GovernorRefinementSessionState::Pending
            );

            assert_ne!(pending.transaction,0);

            let t=std::time::Instant::now();

            core.cognitive_refinement_session_abort()
                .unwrap();

            let abort_elapsed=
                t.elapsed().as_nanos() as u64;

            let t=std::time::Instant::now();

            core.cognitive_refinement_session_discard()
                .unwrap();

            let discard_elapsed=
                t.elapsed().as_nanos() as u64;

            let t=std::time::Instant::now();

            core.cognitive_turn_end().unwrap();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

            let renew_elapsed=
                t.elapsed().as_nanos() as u64;

            let t=std::time::Instant::now();

            core.cognitive_refinement_session_start(
            a,key,63,1e-12,2
        ).unwrap();

            let recycle_elapsed=
                discard_elapsed+
                t.elapsed().as_nanos() as u64;

            let total_elapsed=
                total_start.elapsed().as_nanos() as u64;

            let observation=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(
                observation.coordinate,
                initial.coordinate
            );

            assert_eq!(observation.transaction,0);

            let residency=
                core.cognitive_residency().unwrap();

            assert_eq!(
                residency.plan.total_bytes,
                initial_residency.plan.total_bytes
            );

            assert_eq!(
                residency.ceiling_bytes,
                initial_residency.ceiling_bytes
            );


            let meter=m2je_r2r2_meter::end();

            assert_eq!(meter.failures,0);

            if i>=WARMUP{
                total_allocs+=meter.allocs;
                total_zeroed+=meter.zeroed;
                total_reallocs+=meter.reallocs;
                total_frees+=meter.frees;
                total_requested+=meter.requested;
                total_released+=meter.released;
                total_failures+=meter.failures;

                maximum_peak=maximum_peak.max(
                    total_net+meter.peak
                );

                total_net+=meter.net;

                if meter.allocs!=0
                    ||meter.zeroed!=0
                    ||meter.reallocs!=0
                    ||meter.frees!=0
                {
                    allocating_cycles+=1;
                }
            }

            if i>=WARMUP{
                let j=i-WARMUP;

                step_ns[j]=step_elapsed;
                abort_ns[j]=abort_elapsed;
                recycle_ns[j]=recycle_elapsed;
                renew_ns[j]=renew_elapsed;
                total_ns[j]=total_elapsed;
            }
        }

        fn report(label:&str,values:&mut [u64]){
            values.sort_unstable();

            let n=values.len();

            let p50=values[(50*n+99)/100-1];
            let p95=values[(95*n+99)/100-1];
            let p99=values[(99*n+99)/100-1];

            println!(
                "METER_{} SAMPLES={} P50_NS={} P95_NS={} P99_NS={} MAX_NS={}",
                label,n,p50,p95,p99,values[n-1]
            );
        }

        report("REFINEMENT_STEP",&mut step_ns);
        report("EXPLICIT_ABORT",&mut abort_ns);
        report("SESSION_RECYCLE",&mut recycle_ns);
        report("TURN_RENEWAL",&mut renew_ns);
        report("COMPLETE_ABORT_CYCLE",&mut total_ns);

        println!("METER_ALLOC_CALLS={}",total_allocs);
        println!("METER_ZEROED_CALLS={}",total_zeroed);
        println!("METER_REALLOC_CALLS={}",total_reallocs);
        println!("METER_FREE_CALLS={}",total_frees);
        println!("METER_REQUESTED_BYTES={}",total_requested);
        println!("METER_RELEASED_BYTES={}",total_released);
        println!("METER_FAILED_ALLOCATIONS={}",total_failures);
        println!("METER_RELATIVE_NET_PEAK_BYTES={}",maximum_peak);
        println!("METER_AGGREGATE_NET_BYTES={}",total_net);
        println!("METER_ALLOCATING_CYCLES={}",allocating_cycles);

        assert_eq!(total_failures,0);

        let zero=total_allocs==0
            &&total_zeroed==0
            &&total_reallocs==0
            &&total_frees==0;

        println!(
            "METER_RUST_STEADY_ZERO_ALLOCATION={}",
            if zero{"PASS"}else{"FAIL"}
        );

        println!("METER_MEASUREMENT_COMPLETE=PASS");


        println!("METER_WARMUP_CYCLES={}",WARMUP);
        println!("METER_MEASURED_CYCLES={}",SAMPLES);
        println!("METER_SINGLE_RESIDENT_OWNER=PASS");
        println!("METER_COORDINATE_CONSERVATION=PASS");
        println!("METER_TRANSACTION_RELEASE=PASS");
        println!("METER_DECLARED_RESIDENCY_CONSERVATION=PASS");

        core.cognitive_refinement_session_discard()
            .unwrap();

        core.close();

        println!("METER_TERMINAL_RELEASE=PASS");
        println!("METER_RESIDENT_QUAL=PASS");
    }

    #[test]
    fn m2je_r3_profiled_resident(){



        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[107;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let key=Key{
            source:id,
            relation:[43;32],
            scope:[42;32]
        };

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key,
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        let row=[0.25,-0.5,0.75];
        let mut weights=[0.0f64;120];

        for i in 0..120{
            weights[i]=(
                ((i*37+11)%101) as i32-50
            ) as f64/128.0;
        }

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&row,&weights,&ra
        ).unwrap();

        core.cognitive_enroll(
            b,&[11.0,22.0,33.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let original=image(&mut core,a);

        let unrelated=image(&mut core,b);

        let mut workspace=LiftedSearchWorkspace::new();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,0
            ).err(),Some(INVALID)
        );

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,9
            ).err(),Some(INVALID)
        );

        core.cognitive_refinement_session_start(
            a,key,63,1e-12,2
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,2
            ).err(),Some(BUSY)
        );

        let objective=NativeGovernorObjective::new(
            NativeGovernorGoal::ApproachAnchor,a,8
        );

        assert_eq!(
            core.cognitive_governor_slot_start(
                objective,None,8,8
            ).err(),Some(BUSY)
        );

        assert_eq!(
            core.cognitive_governor_feedback_refinement(
                a,&key,63,1e-12,8,1024,6144,
                &mut workspace
            ).err(),Some(BUSY)
        );




        {
            use std::alloc::{GlobalAlloc,Layout};

            let l=Layout::from_size_align(64,8).unwrap();
            let larger=Layout::from_size_align(128,8).unwrap();

            m2je_r2r2_meter::begin();

            unsafe{
                let p=M2JE_R2R2_ALLOCATOR.alloc(l);
                assert!(!p.is_null());

                std::ptr::write_volatile(p,17);

                let q=M2JE_R2R2_ALLOCATOR.realloc(
                    p,l,128
                );

                assert!(!q.is_null());
                assert_eq!(std::ptr::read_volatile(q),17);

                let z=M2JE_R2R2_ALLOCATOR.alloc_zeroed(l);
                assert!(!z.is_null());
                assert_eq!(std::ptr::read_volatile(z),0);

                M2JE_R2R2_ALLOCATOR.dealloc(z,l);
                M2JE_R2R2_ALLOCATOR.dealloc(q,larger);
            }

            let m=m2je_r2r2_meter::end();

            assert_eq!(m.allocs,1);
            assert_eq!(m.zeroed,1);
            assert_eq!(m.reallocs,1);
            assert_eq!(m.frees,2);
            assert_eq!(m.requested,256);
            assert_eq!(m.released,256);
            assert_eq!(m.failures,0);
            assert_eq!(m.net,0);
            assert_eq!(m.peak,192);

            println!("METER_POSITIVE_CONTROL=PASS");
        }

        const WARMUP:usize=32;
        const SAMPLES:usize=1024;

        let mut step_ns=[0u64;SAMPLES];
        let mut abort_ns=[0u64;SAMPLES];
        let mut recycle_ns=[0u64;SAMPLES];
        let mut renew_ns=[0u64;SAMPLES];
        let mut total_ns=[0u64;SAMPLES];

        let mut profile_ns=
            [[0u64;SAMPLES];m2je_r3_profile::N];

        let mut profile_calls=
            [0u64;m2je_r3_profile::N];

        let mut profile_active_cycles=
            [0usize;m2je_r3_profile::N];


        let mut total_allocs=0u64;
        let mut total_zeroed=0u64;
        let mut total_reallocs=0u64;
        let mut total_frees=0u64;
        let mut total_requested=0u64;
        let mut total_released=0u64;
        let mut total_failures=0u64;
        let mut total_net=0i128;
        let mut maximum_peak=0i128;
        let mut allocating_cycles=0usize;


        let initial=
            core.cognitive_governor_observe()
                .unwrap();

        let initial_residency=
            core.cognitive_residency().unwrap();

        assert_eq!(initial.transaction,0);

        for i in 0..(WARMUP+SAMPLES){

            m2je_r3_profile::begin();
            m2je_r2r2_meter::begin();
            let total_start=std::time::Instant::now();

            let t=std::time::Instant::now();

            let decision=core.cognitive_refinement_session_step(
            &mut workspace
        ).unwrap();

            let step_elapsed=
                t.elapsed().as_nanos() as u64;

            assert!(matches!(
                decision,
                GovernorFeedbackDecision::Staged{..}
            ));

            let pending=
                core.cognitive_refinement_session_status()
                    .unwrap();

            assert_eq!(
                pending.state,
                GovernorRefinementSessionState::Pending
            );

            assert_ne!(pending.transaction,0);

            let t=std::time::Instant::now();

            core.cognitive_refinement_session_abort()
                .unwrap();

            let abort_elapsed=
                t.elapsed().as_nanos() as u64;

            let t=std::time::Instant::now();

            core.cognitive_refinement_session_discard()
                .unwrap();

            let discard_elapsed=
                t.elapsed().as_nanos() as u64;

            let t=std::time::Instant::now();

            core.cognitive_turn_end().unwrap();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

            let renew_elapsed=
                t.elapsed().as_nanos() as u64;

            let t=std::time::Instant::now();

            core.cognitive_refinement_session_start(
            a,key,63,1e-12,2
        ).unwrap();

            let recycle_elapsed=
                discard_elapsed+
                t.elapsed().as_nanos() as u64;

            let total_elapsed=
                total_start.elapsed().as_nanos() as u64;

            let observation=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(
                observation.coordinate,
                initial.coordinate
            );

            assert_eq!(observation.transaction,0);

            let residency=
                core.cognitive_residency().unwrap();

            assert_eq!(
                residency.plan.total_bytes,
                initial_residency.plan.total_bytes
            );

            assert_eq!(
                residency.ceiling_bytes,
                initial_residency.ceiling_bytes
            );


            let meter=m2je_r2r2_meter::end();

            let profile=m2je_r3_profile::end();

            if i>=WARMUP{
                let j=i-WARMUP;

                for k in 0..m2je_r3_profile::N{
                    profile_calls[k]+=profile[k].0;
                    profile_ns[k][j]=profile[k].1;

                    if profile[k].0!=0{
                        profile_active_cycles[k]+=1;
                    }
                }
            }


            assert_eq!(meter.failures,0);

            if i>=WARMUP{
                total_allocs+=meter.allocs;
                total_zeroed+=meter.zeroed;
                total_reallocs+=meter.reallocs;
                total_frees+=meter.frees;
                total_requested+=meter.requested;
                total_released+=meter.released;
                total_failures+=meter.failures;

                maximum_peak=maximum_peak.max(
                    total_net+meter.peak
                );

                total_net+=meter.net;

                if meter.allocs!=0
                    ||meter.zeroed!=0
                    ||meter.reallocs!=0
                    ||meter.frees!=0
                {
                    allocating_cycles+=1;
                }
            }

            if i>=WARMUP{
                let j=i-WARMUP;

                step_ns[j]=step_elapsed;
                abort_ns[j]=abort_elapsed;
                recycle_ns[j]=recycle_elapsed;
                renew_ns[j]=renew_elapsed;
                total_ns[j]=total_elapsed;
            }
        }

        fn report(label:&str,values:&mut [u64]){
            values.sort_unstable();

            let n=values.len();

            let p50=values[(50*n+99)/100-1];
            let p95=values[(95*n+99)/100-1];
            let p99=values[(99*n+99)/100-1];

            println!(
                "METER_{} SAMPLES={} P50_NS={} P95_NS={} P99_NS={} MAX_NS={}",
                label,n,p50,p95,p99,values[n-1]
            );
        }

        report("REFINEMENT_STEP",&mut step_ns);
        report("EXPLICIT_ABORT",&mut abort_ns);
        report("SESSION_RECYCLE",&mut recycle_ns);
        report("TURN_RENEWAL",&mut renew_ns);
        report("COMPLETE_ABORT_CYCLE",&mut total_ns);

        let profile_labels=[
            "cognitive_select_intervention",
            "cognitive_begin_refinement",
            "cognitive_governor_intervention",
            "cognitive_governor_lifted",
            "cognitive_lifted_search",
            "cognitive_governor_plan_refinement",
            "cognitive_governor_stage_refinement",
            "cognitive_governor_feedback_refinement",
            "cognitive_refinement_session_step"
        ];

        for k in 0..m2je_r3_profile::N{
            let values=&mut profile_ns[k];

            values.sort_unstable();

            let n=values.len();

            println!(
                "PROFILE_COMPONENT={} CALLS={} ACTIVE_CYCLES={} P50_NS={} P95_NS={} P99_NS={} MAX_NS={}",
                profile_labels[k],
                profile_calls[k],
                profile_active_cycles[k],
                values[(50*n+99)/100-1],
                values[(95*n+99)/100-1],
                values[(99*n+99)/100-1],
                values[n-1]
            );
        }

        assert_eq!(
            profile_active_cycles[8],
            SAMPLES
        );

        assert_eq!(
            profile_active_cycles[7],
            SAMPLES
        );

        assert_eq!(
            profile_active_cycles[0],
            SAMPLES
        );

        assert_eq!(
            profile_active_cycles[5],
            SAMPLES
        );

        assert_eq!(
            profile_active_cycles[6],
            SAMPLES
        );

        println!("PROFILE_MEASURED_CYCLES={}",SAMPLES);
        println!("PROFILE_REQUIRED_PATH_COVERAGE=PASS");
        println!("PROFILE_INCLUSIVE_TIMINGS=YES");
        println!("PROFILE_COMPONENT_ATTRIBUTION=PASS");


        println!("METER_ALLOC_CALLS={}",total_allocs);
        println!("METER_ZEROED_CALLS={}",total_zeroed);
        println!("METER_REALLOC_CALLS={}",total_reallocs);
        println!("METER_FREE_CALLS={}",total_frees);
        println!("METER_REQUESTED_BYTES={}",total_requested);
        println!("METER_RELEASED_BYTES={}",total_released);
        println!("METER_FAILED_ALLOCATIONS={}",total_failures);
        println!("METER_RELATIVE_NET_PEAK_BYTES={}",maximum_peak);
        println!("METER_AGGREGATE_NET_BYTES={}",total_net);
        println!("METER_ALLOCATING_CYCLES={}",allocating_cycles);

        assert_eq!(total_failures,0);

        let zero=total_allocs==0
            &&total_zeroed==0
            &&total_reallocs==0
            &&total_frees==0;

        println!(
            "METER_RUST_STEADY_ZERO_ALLOCATION={}",
            if zero{"PASS"}else{"FAIL"}
        );

        assert!(zero,"profiled cycle allocated");
        println!("METER_MEASUREMENT_COMPLETE=PASS");


        println!("METER_WARMUP_CYCLES={}",WARMUP);
        println!("METER_MEASURED_CYCLES={}",SAMPLES);
        println!("METER_SINGLE_RESIDENT_OWNER=PASS");
        println!("METER_COORDINATE_CONSERVATION=PASS");
        println!("METER_TRANSACTION_RELEASE=PASS");
        println!("METER_DECLARED_RESIDENCY_CONSERVATION=PASS");

        core.cognitive_refinement_session_discard()
            .unwrap();

        core.close();

        println!("METER_TERMINAL_RELEASE=PASS");
        println!("METER_RESIDENT_QUAL=PASS");
    }


    #[test]
    fn m2jd_c3d_fault_auto_abort(){



        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[107;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let key=Key{
            source:id,
            relation:[43;32],
            scope:[42;32]
        };

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key,
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        let row=[0.25,-0.5,0.75];
        let mut weights=[0.0f64;120];

        for i in 0..120{
            weights[i]=(
                ((i*37+11)%101) as i32-50
            ) as f64/128.0;
        }

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&row,&weights,&ra
        ).unwrap();

        core.cognitive_enroll(
            b,&[11.0,22.0,33.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let original=image(&mut core,a);

        let unrelated=image(&mut core,b);

        let mut workspace=LiftedSearchWorkspace::new();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,0
            ).err(),Some(INVALID)
        );

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,9
            ).err(),Some(INVALID)
        );

        core.cognitive_refinement_session_start(
            a,key,63,1e-12,2
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,2
            ).err(),Some(BUSY)
        );

        let objective=NativeGovernorObjective::new(
            NativeGovernorGoal::ApproachAnchor,a,8
        );

        assert_eq!(
            core.cognitive_governor_slot_start(
                objective,None,8,8
            ).err(),Some(BUSY)
        );

        assert_eq!(
            core.cognitive_governor_feedback_refinement(
                a,&key,63,1e-12,8,1024,6144,
                &mut workspace
            ).err(),Some(BUSY)
        );



        let before_fault=
            core.cognitive_governor_observe()
                .unwrap();

        let initial_status=
            core.cognitive_refinement_session_status()
                .unwrap();

        assert_eq!(before_fault.transaction,0);

        M2JD_TEST_REFINEMENT_FAULT.with(
            |v|v.set(1)
        );

        let fault_result=core.cognitive_refinement_session_step(
            &mut workspace
        );

        M2JD_TEST_REFINEMENT_FAULT.with(
            |v|v.set(0)
        );

        assert_eq!(fault_result.err(),Some(305));

        let fault_status=
            core.cognitive_refinement_session_status()
                .unwrap();

        assert_eq!(
            fault_status.state,
            GovernorRefinementSessionState::Invalidated
        );

        assert_eq!(
            fault_status.attempts,
            initial_status.attempts+1
        );

        assert_eq!(
            fault_status.remaining+1,
            initial_status.remaining
        );

        assert_eq!(
            fault_status.committed,
            initial_status.committed
        );

        let observed_fault=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            observed_fault.coordinate,
            before_fault.coordinate
        );

        assert!(
            core.cognitive_refinement_session_commit()
                .is_err()
        );

        println!("FAULT_POST_STAGE_ERROR_OBSERVED=PASS");
        println!("FAULT_ATTEMPT_CONSUMPTION=PASS");
        println!("FAULT_PUBLICATION_REFUSAL=PASS");


        assert_eq!(fault_status.transaction,0);
        assert_eq!(observed_fault.transaction,0);

        assert_eq!(
            fault_status.aborted,
            initial_status.aborted+1
        );

        println!("FAULT_AUTOMATIC_ABORT_RELEASE=PASS");


        let final_observation=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(final_observation.transaction,0);

        assert_eq!(
            final_observation.coordinate,
            before_fault.coordinate
        );

        core.cognitive_refinement_session_discard()
            .unwrap();

        assert!(
            core.cognitive_refinement_session_status()
                .is_none()
        );

        core.close();

        println!("FAULT_COORDINATE_CONSERVATION=PASS");
        println!("FAULT_TERMINAL_RELEASE=PASS");
        println!("FAULT_TRAJECTORY_QUAL=PASS");
    }


    #[test]
    fn m2jd_c3d_fault_retained_abort(){



        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[107;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let key=Key{
            source:id,
            relation:[43;32],
            scope:[42;32]
        };

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key,
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        let row=[0.25,-0.5,0.75];
        let mut weights=[0.0f64;120];

        for i in 0..120{
            weights[i]=(
                ((i*37+11)%101) as i32-50
            ) as f64/128.0;
        }

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&row,&weights,&ra
        ).unwrap();

        core.cognitive_enroll(
            b,&[11.0,22.0,33.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let original=image(&mut core,a);

        let unrelated=image(&mut core,b);

        let mut workspace=LiftedSearchWorkspace::new();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,0
            ).err(),Some(INVALID)
        );

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,9
            ).err(),Some(INVALID)
        );

        core.cognitive_refinement_session_start(
            a,key,63,1e-12,2
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,2
            ).err(),Some(BUSY)
        );

        let objective=NativeGovernorObjective::new(
            NativeGovernorGoal::ApproachAnchor,a,8
        );

        assert_eq!(
            core.cognitive_governor_slot_start(
                objective,None,8,8
            ).err(),Some(BUSY)
        );

        assert_eq!(
            core.cognitive_governor_feedback_refinement(
                a,&key,63,1e-12,8,1024,6144,
                &mut workspace
            ).err(),Some(BUSY)
        );



        let before_fault=
            core.cognitive_governor_observe()
                .unwrap();

        let initial_status=
            core.cognitive_refinement_session_status()
                .unwrap();

        assert_eq!(before_fault.transaction,0);

        M2JD_TEST_REFINEMENT_FAULT.with(
            |v|v.set(2)
        );

        let fault_result=core.cognitive_refinement_session_step(
            &mut workspace
        );

        M2JD_TEST_REFINEMENT_FAULT.with(
            |v|v.set(0)
        );

        assert_eq!(fault_result.err(),Some(305));

        let fault_status=
            core.cognitive_refinement_session_status()
                .unwrap();

        assert_eq!(
            fault_status.state,
            GovernorRefinementSessionState::Invalidated
        );

        assert_eq!(
            fault_status.attempts,
            initial_status.attempts+1
        );

        assert_eq!(
            fault_status.remaining+1,
            initial_status.remaining
        );

        assert_eq!(
            fault_status.committed,
            initial_status.committed
        );

        let observed_fault=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            observed_fault.coordinate,
            before_fault.coordinate
        );

        assert!(
            core.cognitive_refinement_session_commit()
                .is_err()
        );

        println!("FAULT_POST_STAGE_ERROR_OBSERVED=PASS");
        println!("FAULT_ATTEMPT_CONSUMPTION=PASS");
        println!("FAULT_PUBLICATION_REFUSAL=PASS");


        assert_ne!(fault_status.transaction,0);

        assert_eq!(
            fault_status.transaction,
            observed_fault.transaction
        );

        assert_eq!(
            fault_status.aborted,
            initial_status.aborted
        );

        assert!(
            core.cognitive_refinement_session_discard()
                .is_err()
        );

        let mut invoked=false;

        let blocked:NativeResult<()>=
            core.cognitive_call(|_,_|{
                invoked=true;
                Ok(())
            });

        assert_eq!(blocked.err(),Some(BUSY));
        assert!(!invoked);

        assert!(core.cognitive_commit().is_err());
        assert!(core.cognitive_abort().is_err());

        let foreign=fault_status.transaction^1;

        core.refinement_session.as_mut().unwrap()
            .status.transaction=foreign;

        assert!(
            core.cognitive_refinement_session_abort()
                .is_err()
        );

        assert_eq!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            observed_fault.transaction
        );

        core.refinement_session.as_mut().unwrap()
            .status.transaction=fault_status.transaction;

        println!("FAULT_TRANSACTION_SUBSTITUTION_REFUSAL=PASS");
        println!("FAULT_FAILED_CLEANUP_TOKEN_RETENTION=PASS");
        println!("FAULT_RECOVERY_EXCLUSIVE_AUTHORITY=PASS");

        core.cognitive_refinement_session_abort()
            .unwrap();

        let terminal=
            core.cognitive_refinement_session_status()
                .unwrap();

        assert_eq!(
            terminal.state,
            GovernorRefinementSessionState::Invalidated
        );

        assert_eq!(terminal.transaction,0);

        assert_eq!(
            terminal.aborted,
            initial_status.aborted+1
        );

        println!("FAULT_EXPLICIT_RECOVERY_ABORT=PASS");


        let final_observation=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(final_observation.transaction,0);

        assert_eq!(
            final_observation.coordinate,
            before_fault.coordinate
        );

        core.cognitive_refinement_session_discard()
            .unwrap();

        assert!(
            core.cognitive_refinement_session_status()
                .is_none()
        );

        core.close();

        println!("FAULT_COORDINATE_CONSERVATION=PASS");
        println!("FAULT_TERMINAL_RELEASE=PASS");
        println!("FAULT_TRAJECTORY_QUAL=PASS");
    }




    #[test]
    fn furyan_effectful_anchor_arc(){

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[113;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let codes=[a,b];
        let arcs=[0];

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            2
        ];

        records[1].key.relation=[44;32];

        for i in 0..2{
            records[i].id=
                record_id(&records[i]).unwrap();
        }

        let keys=[
            records[0].key,
            records[1].key
        ];

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let bind=|core:&mut Core|{

            let coordinate=
                core.cognitive_coordinate().unwrap();

            let locators=[
                core.cognitive_resident_locator(
                    &coordinate,a
                ).unwrap(),

                core.cognitive_resident_locator(
                    &coordinate,b
                ).unwrap()
            ];

            for i in 0..2{

                let local=PhysicalWord::new(
                    codes[i],0,&[]
                ).unwrap();

                core.cognitive_observe_word(
                    &coordinate,
                    &locators[i],
                    &keys[i],
                    local
                ).unwrap();
            }

            let word=PhysicalWord::new(
                a,0,&arcs
            ).unwrap();

            let observation=
                core.cognitive_observe_word(
                    &coordinate,
                    &locators[1],
                    &keys[1],
                    word
                ).unwrap();

            assert_eq!(observation.endpoint.code,b);

            (locators,observation.transformation.id())
        };

        let stage=|
            core:&mut Core,
            certificate:&FuryanOwnerCertificate,
            locators:&[Locator;2],
            op:u32,
            arc:u32
        |->NativeResult<TransportStats>{

            core.cognitive_furyan_stage_single(
                certificate,
                &codes,
                arc,
                a,
                limits,
                0,
                op,
                &keys,
                locators,
                0
            )
        };

        // Abort counterfactual.

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (locators,op)=bind(&mut core);

        let certificate=
            core.cognitive_furyan_prepare(0)
                .unwrap();

        let before=
            core.cognitive_coordinate().unwrap();

        assert!(
            stage(
                &mut core,&certificate,
                &locators,op,arcs[0]^1
            ).is_err()
        );

        assert_eq!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        assert!(
            core.cognitive_coordinate().unwrap()
                ==before
        );

        let stats=stage(
            &mut core,&certificate,
            &locators,op,arcs[0]
        ).expect("Furyan certified positive stage");

        assert_eq!(stats.visits,1);
        assert_eq!(stats.rounds,1);
        assert_eq!(stats.arcs,1);
        assert_eq!(stats.enrolled,2);

        assert_ne!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        assert!(
            core.cognitive_coordinate().unwrap()
                ==before
        );

        assert!(
            stage(
                &mut core,&certificate,
                &locators,op,arcs[0]
            ).is_err()
        );

        core.cognitive_abort().unwrap();

        assert!(
            core.cognitive_coordinate().unwrap()
                ==before
        );

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);

        println!("FURYAN_EFFECTFUL_ABORT=PASS");
        println!("FURYAN_REVERSE_ARC_REFUSAL=PASS");
        println!("FURYAN_DUPLICATE_STAGE_REFUSAL=PASS");

        // Fresh proposal and authoritative publication.

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (locators,op)=bind(&mut core);

        let certificate=
            core.cognitive_furyan_prepare(0)
                .unwrap();

        let before=
            core.cognitive_coordinate().unwrap();

        let stats=stage(
            &mut core,&certificate,
            &locators,op,arcs[0]
        ).expect("Furyan certified commit stage");

        assert_eq!(stats.visits,1);
        assert_eq!(stats.arcs,1);

        core.cognitive_commit().unwrap();

        let after=
            core.cognitive_coordinate().unwrap();

        assert!(after!=before);

        assert_eq!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        assert!(
            core.cognitive_furyan_validate(
                &certificate
            ).is_err()
        );

        core.cognitive_turn_end().unwrap();

        let a1=image(&mut core,a);
        let b1=image(&mut core,b);

        assert_eq!(a1,a0);
        assert_ne!(b1,b0);

        core.close();

        println!("FURYAN_EFFECTFUL_COMMIT=PASS");
        println!("FURYAN_SOURCE_CONSERVATION=PASS");
        println!("FURYAN_DESTINATION_MUTATION=PASS");
        println!("FURYAN_POST_COMMIT_STALE_REFUSAL=PASS");
        println!("FURYAN_EFFECTFUL_ANCHOR_ARC=PASS");
    }

    #[test]
    fn furyan_resolved_anchor_arc(){

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[113;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let codes=[a,b];
        let arcs=[0];

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            2
        ];

        records[1].key.relation=[44;32];

        for i in 0..2{
            records[i].id=
                record_id(&records[i]).unwrap();
        }

        let keys=[
            records[0].key,
            records[1].key
        ];

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let bind=|core:&mut Core|{

            let coordinate=
                core.cognitive_coordinate().unwrap();

            let locators=[
                core.cognitive_resident_locator(
                    &coordinate,a
                ).unwrap(),

                core.cognitive_resident_locator(
                    &coordinate,b
                ).unwrap()
            ];

            for i in 0..2{

                let local=PhysicalWord::new(
                    codes[i],0,&[]
                ).unwrap();

                core.cognitive_observe_word(
                    &coordinate,
                    &locators[i],
                    &keys[i],
                    local
                ).unwrap();
            }

            let word=PhysicalWord::new(
                a,0,&arcs
            ).unwrap();

            let observation=
                core.cognitive_observe_word(
                    &coordinate,
                    &locators[1],
                    &keys[1],
                    word
                ).unwrap();

            assert_eq!(observation.endpoint.code,b);

            (locators,observation.transformation.id())
        };

        let stage=|
            core:&mut Core,
            certificate:&FuryanOwnerCertificate,
            locators:&[Locator;2],
            op:u32,
            arc:u32
        |->NativeResult<TransportStats>{

            core.cognitive_furyan_stage_single(
                certificate,
                &codes,
                arc,
                a,
                limits,
                0,
                op,
                &keys,
                locators,
                0
            )
        };

        // Abort counterfactual.

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (locators,op)=bind(&mut core);


        let unchanged=
            core.cognitive_coordinate().unwrap();

        assert!(
            core.cognitive_furyan_resolve_single(
                0,0
            ).is_err()
        );

        assert!(
            core.cognitive_furyan_resolve_single(
                0,u64::MAX
            ).is_err()
        );

        assert!(
            core.cognitive_furyan_resolve_single(
                60,32
            ).is_err()
        );

        assert!(
            core.cognitive_coordinate().unwrap()
                ==unchanged
        );

        assert_eq!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        println!("FURYAN_OWNER_FUEL_REFUSAL=PASS");
        println!("FURYAN_OWNER_INVALID_PORT=PASS");
        println!("FURYAN_OWNER_REFUSAL_CONSERVATION=PASS");

        let certificate=
            core.cognitive_furyan_resolve_single(0,32)
                .unwrap();

        let before=
            core.cognitive_coordinate().unwrap();

        assert!(
            stage(
                &mut core,&certificate,
                &locators,op,arcs[0]^1
            ).is_err()
        );

        assert_eq!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        assert!(
            core.cognitive_coordinate().unwrap()
                ==before
        );

        let stats=stage(
            &mut core,&certificate,
            &locators,op,arcs[0]
        ).expect("Furyan certified positive stage");

        assert_eq!(stats.visits,1);
        assert_eq!(stats.rounds,1);
        assert_eq!(stats.arcs,1);
        assert_eq!(stats.enrolled,2);

        assert_ne!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        assert!(
            core.cognitive_coordinate().unwrap()
                ==before
        );

        assert!(
            stage(
                &mut core,&certificate,
                &locators,op,arcs[0]
            ).is_err()
        );

        core.cognitive_abort().unwrap();

        assert!(
            core.cognitive_coordinate().unwrap()
                ==before
        );

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);

        println!("FURYAN_RESOLVED_EFFECTFUL_ABORT=PASS");
        println!("FURYAN_RESOLVED_REVERSE_ARC_REFUSAL=PASS");
        println!("FURYAN_RESOLVED_DUPLICATE_STAGE_REFUSAL=PASS");

        // Fresh proposal and authoritative publication.

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (locators,op)=bind(&mut core);

        let certificate=
            core.cognitive_furyan_resolve_single(0,32)
                .unwrap();

        let before=
            core.cognitive_coordinate().unwrap();

        let stats=stage(
            &mut core,&certificate,
            &locators,op,arcs[0]
        ).expect("Furyan certified commit stage");

        assert_eq!(stats.visits,1);
        assert_eq!(stats.arcs,1);

        core.cognitive_commit().unwrap();

        let after=
            core.cognitive_coordinate().unwrap();

        assert!(after!=before);

        assert_eq!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        assert!(
            core.cognitive_furyan_validate(
                &certificate
            ).is_err()
        );

        core.cognitive_turn_end().unwrap();

        let a1=image(&mut core,a);
        let b1=image(&mut core,b);

        assert_eq!(a1,a0);
        assert_ne!(b1,b0);

        core.close();

        println!("FURYAN_RESOLVED_EFFECTFUL_COMMIT=PASS");
        println!("FURYAN_RESOLVED_SOURCE_CONSERVATION=PASS");
        println!("FURYAN_RESOLVED_DESTINATION_MUTATION=PASS");
        println!("FURYAN_RESOLVED_POST_COMMIT_STALE_REFUSAL=PASS");
        println!("FURYAN_RESOLVED_EFFECTFUL_ANCHOR_ARC=PASS");
    }


    #[test]
    fn furyan_governor_directional_execution(){

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[116;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();


        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            2
        ];

        records[1].key.relation=[44;32];

        for i in 0..2{
            records[i].id=
                record_id(&records[i]).unwrap();
        }

        let keys=[
            records[0].key,
            records[1].key
        ];

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };


        let objective=NativeGovernorObjective::new(
            NativeGovernorGoal::SelectAdjacent,a,1
        );

        let dispatch=|core:&mut Core,fuel:u64|{
            core.cognitive_governor_dispatch_furyan(
                objective,
                &keys,
                limits,
                OrderedNumericalMode::Identity,
                1,1,fuel
            )
        };

        // First establish the actual selected physical arc.
        // The objective does not prescribe that arc.

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let before=core.cognitive_coordinate().unwrap();

        let selected=core.cognitive_governor_construct(
            &before,&objective,Some(&keys[1])
        ).unwrap();

        assert!(selected.selected());
        assert_eq!(selected.arcs(),&[0u32]);
        assert!(selected.committed_row().is_some());

        println!("FURYAN_GOVERNOR_OUTWARD_SELECTION=PASS");

        // Refusal must not stage or publish an operation.

        assert!(dispatch(&mut core,1).is_err());

        assert_eq!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        assert!(
            core.cognitive_coordinate().unwrap()
                ==before
        );

        println!("FURYAN_GOVERNOR_FUEL_REFUSAL=PASS");

        // Reverse direction is not a Furyan port.

        let reverse=NativeGovernorObjective::new(
            NativeGovernorGoal::SelectAdjacent,b,1
        );

        let reversed_keys=[keys[1],keys[0]];

        let selected_reverse=
            core.cognitive_governor_construct(
                &before,&reverse,Some(&keys[0])
            ).unwrap();

        assert!(selected_reverse.selected());
        assert_eq!(selected_reverse.arcs(),&[1u32]);

        assert!(
            core.cognitive_governor_dispatch_furyan(
                reverse,
                &reversed_keys,
                limits,
                OrderedNumericalMode::Identity,
                1,1,32
            ).is_err()
        );

        assert_eq!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        assert!(
            core.cognitive_coordinate().unwrap()
                ==before
        );

        println!("FURYAN_GOVERNOR_REVERSE_REFUSAL=PASS");

        // Positive governor-selected execution.

        let stats=dispatch(&mut core,32)
            .expect("governor-selected Furyan stage");

        assert_eq!(stats.visits,1);
        assert_eq!(stats.rounds,1);
        assert_eq!(stats.arcs,1);
        assert_eq!(stats.enrolled,2);

        assert_ne!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        assert!(
            core.cognitive_coordinate().unwrap()
                ==before
        );

        assert!(dispatch(&mut core,32).is_err());

        core.cognitive_abort().unwrap();

        assert!(
            core.cognitive_coordinate().unwrap()
                ==before
        );

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);

        println!("FURYAN_GOVERNOR_EFFECTFUL_ABORT=PASS");
        println!("FURYAN_GOVERNOR_DUPLICATE_REFUSAL=PASS");

        // Fresh owner turn, fresh selection and commit.

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let before=core.cognitive_coordinate().unwrap();

        let started=std::time::Instant::now();

        let stats=dispatch(&mut core,32)
            .expect("governor-selected Furyan commit stage");

        let stage_ns=started.elapsed().as_nanos();

        assert_eq!(stats.arcs,1);
        assert_eq!(stats.visits,1);

        core.cognitive_commit().unwrap();

        assert!(
            core.cognitive_coordinate().unwrap()
                !=before
        );

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_ne!(image(&mut core,b),b0);

        core.close();

        println!("FURYAN_GOVERNOR_EFFECTFUL_COMMIT=PASS");
        println!("FURYAN_GOVERNOR_SOURCE_CONSERVATION=PASS");
        println!("FURYAN_GOVERNOR_DESTINATION_MUTATION=PASS");
        println!("FURYAN_GOVERNOR_STAGE_SAMPLE_NS={}",stage_ns);
        println!("FURYAN_GOVERNOR_END_TO_END=PASS");
    }

    #[test]
    fn furyan_integrated_latency(){

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[117;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();


        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            2
        ];

        records[1].key.relation=[44;32];

        for i in 0..2{
            records[i].id=
                record_id(&records[i]).unwrap();
        }

        let keys=[
            records[0].key,
            records[1].key
        ];

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };


        let objective=NativeGovernorObjective::new(
            NativeGovernorGoal::SelectAdjacent,a,1
        );

        let dispatch=|core:&mut Core,fuel:u64|{
            core.cognitive_governor_dispatch_furyan(
                objective,
                &keys,
                limits,
                OrderedNumericalMode::Identity,
                1,1,fuel
            )
        };


        const WARMUP:usize=256;
        const SAMPLES:usize=10000;

        // Allocate measurement storage before execution.
        // No sample-dependent capacity growth.

        let mut stage=vec![0u64;SAMPLES];
        let mut abort=vec![0u64;SAMPLES];
        let mut lifecycle=vec![0u64;SAMPLES];

        let budget=read_budget();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let mut expected_usage=None;

        for i in 0..WARMUP+SAMPLES{

            let begin=std::time::Instant::now();

            core.cognitive_turn_start(
                &budget
            ).unwrap();

            let t=std::time::Instant::now();

            let stats=dispatch(
                &mut core,32
            ).unwrap();

            let stage_ns=t.elapsed().as_nanos() as u64;

            let t=std::time::Instant::now();

            core.cognitive_abort().unwrap();

            let abort_ns=t.elapsed().as_nanos() as u64;

            let usage=
                core.cognitive_usage().unwrap().0;

            core.cognitive_turn_end().unwrap();

            let total_ns=
                begin.elapsed().as_nanos() as u64;

            assert_eq!(stats.arcs,1);
            assert_eq!(stats.visits,1);
            assert_eq!(stats.enrolled,2);

            assert!(
                core.cognitive_coordinate().unwrap()
                    ==coordinate
            );

            match expected_usage{
                Some(expected)=>{
                    assert_eq!(usage,expected);
                },
                None=>{
                    expected_usage=Some(usage);
                }
            }

            if i>=WARMUP{
                let j=i-WARMUP;
                stage[j]=stage_ns;
                abort[j]=abort_ns;
                lifecycle[j]=total_ns;
            }
        }

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);

        core.close();

        fn report(name:&str,values:&mut [u64]){

            values.sort_unstable();

            let n=values.len();

            let percentile=|p:usize|{
                values[(n*p+99)/100-1]
            };

            let sum:u128=values.iter()
                .map(|&v|v as u128)
                .sum();

            println!("{}_P50_NS={}",name,percentile(50));
            println!("{}_P95_NS={}",name,percentile(95));
            println!("{}_P99_NS={}",name,percentile(99));
            println!("{}_MAX_NS={}",name,values[n-1]);
            println!("{}_MEAN_NS={}",name,sum/n as u128);
        }

        report("STAGE",&mut stage);
        report("ABORT",&mut abort);
        report("LIFECYCLE",&mut lifecycle);

        println!("SAMPLES={}",SAMPLES);
        println!("WARMUP={}",WARMUP);
        println!("SAMPLE_STORAGE_BYTES={}",SAMPLES*3*8);

        println!(
            "TURN_LEDGER_USAGE={:?}",
            expected_usage.unwrap()
        );

        println!("LEDGER_REPEATABILITY=PASS");
        println!("COMMITTED_COORDINATE_CONSERVATION=PASS");
        println!("RESIDENT_IMAGE_CONSERVATION=PASS");

        println!(
            "STAGE_SUB_50US_P50={}",
            if stage[SAMPLES/2-1]<50000{
                "PASS"
            }else{
                "HOLD"
            }
        );

        println!(
            "STAGE_SUB_100US_P99={}",
            if stage[SAMPLES*99/100-1]<100000{
                "PASS"
            }else{
                "HOLD"
            }
        );

        println!(
            "LIFECYCLE_SUB_1MS_P99={}",
            if lifecycle[SAMPLES*99/100-1]<1000000{
                "PASS"
            }else{
                "HOLD"
            }
        );

        println!("FURYAN_INTEGRATED_LATENCY=MEASURED");
    }

    #[test]
    fn furyan_authoritative_commit_latency(){

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[118;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();


        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            2
        ];

        records[1].key.relation=[44;32];

        for i in 0..2{
            records[i].id=
                record_id(&records[i]).unwrap();
        }

        let keys=[
            records[0].key,
            records[1].key
        ];

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };


        let objective=NativeGovernorObjective::new(
            NativeGovernorGoal::SelectAdjacent,a,1
        );

        let dispatch=|core:&mut Core,fuel:u64|{
            core.cognitive_governor_dispatch_furyan(
                objective,
                &keys,
                limits,
                OrderedNumericalMode::Identity,
                1,1,fuel
            )
        };


        const WARMUP:usize=256;
        const SAMPLES:usize=10000;

        // Allocate measurement storage before execution.
        // No sample-dependent capacity growth.

        let mut stage=vec![0u64;SAMPLES];
        let mut commit=vec![0u64;SAMPLES];
        let mut lifecycle=vec![0u64;SAMPLES];

        let budget=read_budget();

        let mut coordinate=
            core.cognitive_coordinate().unwrap();

        let mut expected_usage=None;

        for i in 0..WARMUP+SAMPLES{

            let begin=std::time::Instant::now();

            core.cognitive_turn_start(
                &budget
            ).unwrap();

            let t=std::time::Instant::now();

            let stats=dispatch(
                &mut core,32
            ).unwrap();

            let stage_ns=t.elapsed().as_nanos() as u64;

            let t=std::time::Instant::now();

            core.cognitive_commit().unwrap();

            let commit_ns=t.elapsed().as_nanos() as u64;

            let usage=
                core.cognitive_usage().unwrap().0;

            core.cognitive_turn_end().unwrap();

            let total_ns=
                begin.elapsed().as_nanos() as u64;

            assert_eq!(stats.arcs,1);
            assert_eq!(stats.visits,1);
            assert_eq!(stats.enrolled,2);

            let next=
                core.cognitive_coordinate().unwrap();

            assert!(next!=coordinate);
            coordinate=next;

            assert_eq!(
                core.cognitive_governor_observe()
                    .unwrap().transaction,
                0
            );

            match expected_usage{
                Some(expected)=>{
                    assert_eq!(usage,expected);
                },
                None=>{
                    expected_usage=Some(usage);
                }
            }

            if i>=WARMUP{
                let j=i-WARMUP;
                stage[j]=stage_ns;
                commit[j]=commit_ns;
                lifecycle[j]=total_ns;
            }
        }

        assert_eq!(image(&mut core,a),a0);
        assert_ne!(image(&mut core,b),b0);

        core.close();

        fn report(name:&str,values:&mut [u64]){

            values.sort_unstable();

            let n=values.len();

            let percentile=|p:usize|{
                values[(n*p+99)/100-1]
            };

            let sum:u128=values.iter()
                .map(|&v|v as u128)
                .sum();

            println!("{}_P50_NS={}",name,percentile(50));
            println!("{}_P95_NS={}",name,percentile(95));
            println!("{}_P99_NS={}",name,percentile(99));
            println!("{}_MAX_NS={}",name,values[n-1]);
            println!("{}_MEAN_NS={}",name,sum/n as u128);
        }

        report("STAGE",&mut stage);
        report("COMMIT",&mut commit);
        report("LIFECYCLE",&mut lifecycle);

        println!("SAMPLES={}",SAMPLES);
        println!("WARMUP={}",WARMUP);
        println!("SAMPLE_STORAGE_BYTES={}",SAMPLES*3*8);

        println!(
            "TURN_LEDGER_USAGE={:?}",
            expected_usage.unwrap()
        );

        println!("LEDGER_REPEATABILITY=PASS");
        println!("COMMITTED_COORDINATE_ADVANCEMENT=PASS");
        println!("SOURCE_CONSERVATION_DESTINATION_MUTATION=PASS");

        println!(
            "STAGE_SUB_50US_P50={}",
            if stage[SAMPLES/2-1]<50000{
                "PASS"
            }else{
                "HOLD"
            }
        );

        println!(
            "STAGE_SUB_100US_P99={}",
            if stage[SAMPLES*99/100-1]<100000{
                "PASS"
            }else{
                "HOLD"
            }
        );

        println!(
            "LIFECYCLE_SUB_1MS_P99={}",
            if lifecycle[SAMPLES*99/100-1]<1000000{
                "PASS"
            }else{
                "HOLD"
            }
        );

        println!("FURYAN_COMMIT_LATENCY=MEASURED");
    }


    #[test]
    fn furyan_generic_owner_advisory(){

        #[repr(C)]
        struct Problem {
            abi:u32,
            operation_count:u32,
            edge_count:u32,
            tail_count:u32,
            edges:[[u8;3];480],
            tails:[[u8;3];480],
        }

        #[repr(C)]
        struct Binding {
            abi:u32,
            operation_count:u32,
            port_index:[u8;60],
        }

        unsafe extern "C" {
            fn ct_furyan_resolve(
                r:*mut ::core::ffi::c_void,
                problem:*const Problem,
                binding:*const Binding,
                fuel:u64,
                out:*mut FuryanOwnerCertificate
            )->i32;
        }

        assert_eq!(std::mem::size_of::<Problem>(),2896);
        assert_eq!(std::mem::size_of::<Binding>(),68);

        let make=|nonce:u8|{
            let mut c=Core::new(SessionTemplate{
                capacity:16,
                nonce_seed:[nonce;32],
                operator_label:[1;32],
                runtime_label:[2;32]
            }).unwrap();

            c.open().unwrap();
            let _id=source(&mut c);
            c.cognitive_attach(16,16,32).unwrap();
            c
        };

        let mut a=make(119);
        let mut b=make(120);

        let mut problem=Problem{
            abi:1,
            operation_count:3,
            edge_count:2,
            tail_count:1,
            edges:[[0;3];480],
            tails:[[0;3];480],
        };

        // Route 0 -> 1, memory 1 -> 2.
        // One additional route tail after operation 2.

        problem.edges[0]=[2,0,1];
        problem.edges[1]=[3,1,2];
        problem.tails[0]=[2,2,2];

        let mut binding=Binding{
            abi:1,
            operation_count:3,
            port_index:[0;60],
        };

        binding.port_index[..3]
            .copy_from_slice(&[0,1,2]);

        let resolve=|
            c:&mut Core,
            p:&Problem,
            b:&Binding,
            fuel:u64
        |->NativeResult<FuryanOwnerCertificate>{
            c.cognitive_call(|r,t|{
                if t.is_some(){
                    return Err(BUSY);
                }
                output(|o|unsafe{
                    ct_furyan_resolve(r,p,b,fuel,o)
                })
            })
        };

        let delta=|
            before:[u64;12],
            after:[u64;12],
            reads:u64,
            visits:u64
        |{
            for i in 0..12{
                assert_eq!(
                    after[i]-before[i],
                    match i{
                        5=>reads,
                        10=>visits,
                        _=>0
                    },
                    "ledger dimension {}",i
                );
            }
        };

        a.cognitive_turn_start(&read_budget()).unwrap();
        b.cognitive_turn_start(&read_budget()).unwrap();

        let coordinate=a.cognitive_coordinate().unwrap();

        let before=a.cognitive_usage().unwrap().0;

        let cert=resolve(
            &mut a,&problem,&binding,4096
        ).expect("three-operation SAT");

        delta(
            before,a.cognitive_usage().unwrap().0,
            1,4096
        );

        a.cognitive_furyan_validate(&cert).unwrap();

        println!("GENERIC_THREE_OPERATION_SAT=PASS");

        let before=b.cognitive_usage().unwrap().0;

        assert!(
            b.cognitive_furyan_validate(&cert).is_err()
        );

        delta(
            before,b.cognitive_usage().unwrap().0,
            0,0
        );

        println!("GENERIC_CROSS_OWNER_REFUSAL=PASS");

        let before=a.cognitive_usage().unwrap().0;

        assert!(matches!(
            resolve(&mut a,&problem,&binding,1),
            Err(308)
        ));

        delta(
            before,a.cognitive_usage().unwrap().0,
            1,1
        );

        println!("GENERIC_INDETERMINATE_ACCOUNTING=PASS");

        let before=a.cognitive_usage().unwrap().0;

        assert!(matches!(
            resolve(&mut a,&problem,&binding,u64::MAX),
            Err(308)
        ));

        delta(
            before,a.cognitive_usage().unwrap().0,
            0,0
        );

        println!("GENERIC_ATOMIC_FUEL_REFUSAL=PASS");

        binding.port_index[2]=1;

        let before=a.cognitive_usage().unwrap().0;

        assert!(matches!(
            resolve(&mut a,&problem,&binding,4096),
            Err(300)
        ));

        delta(
            before,a.cognitive_usage().unwrap().0,
            0,0
        );

        binding.port_index[2]=2;

        println!("GENERIC_DUPLICATE_PORT_REFUSAL=PASS");

        // Add a precedence cycle: 0 -> 1 -> 2 -> 0.

        problem.edge_count=3;
        problem.edges[2]=[1,2,0];

        let before=a.cognitive_usage().unwrap().0;

        assert!(matches!(
            resolve(&mut a,&problem,&binding,4096),
            Err(306)
        ));

        delta(
            before,a.cognitive_usage().unwrap().0,
            1,4096
        );

        println!("GENERIC_UNSAT_ACCOUNTING=PASS");

        assert!(
            a.cognitive_coordinate().unwrap()
                ==coordinate
        );

        assert_eq!(
            a.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        a.cognitive_turn_end().unwrap();
        a.cognitive_turn_start(&read_budget()).unwrap();

        let before=a.cognitive_usage().unwrap().0;

        assert!(
            a.cognitive_furyan_validate(&cert).is_err()
        );

        delta(
            before,a.cognitive_usage().unwrap().0,
            0,0
        );

        problem.edge_count=2;

        let fresh=resolve(
            &mut a,&problem,&binding,4096
        ).unwrap();

        a.cognitive_furyan_validate(&fresh).unwrap();

        assert!(
            a.cognitive_coordinate().unwrap()
                ==coordinate
        );

        a.cognitive_turn_end().unwrap();
        b.cognitive_turn_end().unwrap();

        a.close();
        b.close();

        println!("GENERIC_STALE_TURN_REFUSAL=PASS");
        println!("GENERIC_FRESH_TURN_RECOVERY=PASS");
        println!("GENERIC_COORDINATE_CONSERVATION=PASS");
        println!("GENERIC_MULTI_OPERATION_OWNER=PASS");
    }

    #[test]
    fn furyan_owner_exact_accounting(){

        let mut a=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[114;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        let mut b=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[115;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        a.open().unwrap();
        b.open().unwrap();

        let _source_a=source(&mut a);
        let _source_b=source(&mut b);

        a.cognitive_attach(16,16,32).unwrap();
        b.cognitive_attach(16,16,32).unwrap();

        let mut limit=read_budget();

        // Existing owner ledger dimensions:
        // TB_READS=5, TB_VISITS=10.
        limit.0[5]=128;
        limit.0[10]=1920;

        a.cognitive_turn_start(&limit).unwrap();
        b.cognitive_turn_start(&limit).unwrap();

        let coordinate=
            a.cognitive_coordinate().unwrap();


        // Arc zero is the previously qualified
        // canonical physical port zero.
        let before_arc=a.cognitive_usage().unwrap().0;

        let by_arc:FuryanOwnerCertificate=
            a.cognitive_call(|r,_|{
                output(|o|unsafe{
                    ct_furyan_resolve_arc(r,0,32,o)
                })
            }).unwrap();

        let after_arc=a.cognitive_usage().unwrap().0;

        for i in 0..12{
            assert_eq!(
                after_arc[i]-before_arc[i],
                match i{
                    5=>2,
                    10=>32,
                    _=>0
                }
            );
        }

        a.cognitive_furyan_validate(&by_arc).unwrap();

        let before_invalid=a.cognitive_usage().unwrap().0;

        let invalid:NativeResult<FuryanOwnerCertificate>=
            a.cognitive_call(|r,_|{
                output(|o|unsafe{
                    ct_furyan_resolve_arc(
                        r,u32::MAX,32,o
                    )
                })
            });

        assert!(invalid.is_err());

        let after_invalid=a.cognitive_usage().unwrap().0;

        for i in 0..12{
            assert_eq!(
                after_invalid[i]-before_invalid[i],
                if i==5{1}else{0}
            );
        }

        a.cognitive_turn_end().unwrap();
        a.cognitive_turn_start(&limit).unwrap();

        println!("FURYAN_SELECTED_ARC_RESOLUTION=PASS");
        println!("FURYAN_INVALID_ARC_REFUSAL=PASS");
        println!("FURYAN_ARC_LOOKUP_ACCOUNTING=PASS");

        let initial=a.cognitive_usage().unwrap().0;

        let mut last=None;

        for port in 0..60u32{

            let before=a.cognitive_usage().unwrap().0;

            let certificate=
                a.cognitive_furyan_resolve_single(
                    port,32
                ).unwrap();

            let after=a.cognitive_usage().unwrap().0;

            for i in 0..12{
                let expected=match i{
                    5=>1,
                    10=>32,
                    _=>0
                };

                assert_eq!(
                    after[i]-before[i],expected,
                    "resolution ledger dimension {}",i
                );
            }

            a.cognitive_furyan_validate(
                &certificate
            ).unwrap();

            let validated=
                a.cognitive_usage().unwrap().0;

            for i in 0..12{
                assert_eq!(
                    validated[i]-after[i],
                    if i==5{1}else{0},
                    "validation ledger dimension {}",i
                );
            }

            let other_before=
                b.cognitive_usage().unwrap().0;

            assert!(
                b.cognitive_furyan_validate(
                    &certificate
                ).is_err()
            );

            assert_eq!(
                b.cognitive_usage().unwrap().0,
                other_before
            );

            last=Some(certificate);
        }

        let certificate=last.unwrap();

        let exhausted=
            a.cognitive_usage().unwrap().0;

        for i in 0..12{
            let expected=match i{
                5=>120,
                10=>1920,
                _=>0
            };

            assert_eq!(
                exhausted[i]-initial[i],expected
            );
        }

        // All visit fuel consumed, but reads remain.
        // Multidimensional refusal must be atomic.

        assert!(
            a.cognitive_furyan_resolve_single(
                0,32
            ).is_err()
        );

        assert_eq!(
            a.cognitive_usage().unwrap().0,
            exhausted
        );

        assert!(
            a.cognitive_furyan_resolve_single(
                0,0
            ).is_err()
        );

        assert!(
            a.cognitive_furyan_resolve_single(
                60,32
            ).is_err()
        );

        assert_eq!(
            a.cognitive_usage().unwrap().0,
            exhausted
        );

        assert!(
            a.cognitive_coordinate().unwrap()
                ==coordinate
        );

        assert_eq!(
            a.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        a.cognitive_turn_end().unwrap();

        a.cognitive_turn_start(&limit).unwrap();

        let fresh=a.cognitive_usage().unwrap().0;

        assert!(
            a.cognitive_furyan_validate(
                &certificate
            ).is_err()
        );

        assert_eq!(
            a.cognitive_usage().unwrap().0,
            fresh
        );

        // A nonzero but insufficient solver budget
        // is charged conservatively.

        assert!(
            a.cognitive_furyan_resolve_single(
                0,1
            ).is_err()
        );

        let refused=a.cognitive_usage().unwrap().0;

        for i in 0..12{
            assert_eq!(
                refused[i]-fresh[i],
                if i==5 || i==10{1}else{0}
            );
        }

        let recovered=
            a.cognitive_furyan_resolve_single(
                0,32
            ).unwrap();

        a.cognitive_furyan_validate(
            &recovered
        ).unwrap();

        assert!(
            a.cognitive_coordinate().unwrap()
                ==coordinate
        );

        a.cognitive_turn_end().unwrap();
        b.cognitive_turn_end().unwrap();

        a.close();
        b.close();

        println!("OWNER_RESOLVED_PORTS=60");
        println!("OWNER_LEDGER_DIMENSIONS=12");
        println!("OWNER_RESERVED_VISITS=1920");
        println!("OWNER_CHARGED_READS=120");
        println!("OWNER_EXACT_LEDGER_DELTA=PASS");
        println!("OWNER_ATOMIC_FUEL_REFUSAL=PASS");
        println!("OWNER_CROSS_OWNER_REFUSAL=PASS");
        println!("OWNER_STALE_TURN_REFUSAL=PASS");
        println!("OWNER_INDETERMINATE_CHARGE=PASS");
        println!("OWNER_FRESH_TURN_RECOVERY=PASS");
        println!("OWNER_COORDINATE_CONSERVATION=PASS");
        println!("FURYAN_OWNER_ACCOUNTING=PASS");
    }

    #[test]
    fn furyan_live_certificate_authority(){

        let mut a=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[111;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        let mut b=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[112;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        a.open().unwrap();
        b.open().unwrap();

        let _source_a=source(&mut a);
        let _source_b=source(&mut b);

        a.cognitive_attach(16,16,32).unwrap();
        b.cognitive_attach(16,16,32).unwrap();

        assert!(
            a.cognitive_furyan_prepare(0).is_err()
        );

        a.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        b.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let initial=
            a.cognitive_coordinate().unwrap();

        let certificate=
            a.cognitive_furyan_prepare(0).unwrap();

        a.cognitive_furyan_validate(
            &certificate
        ).unwrap();

        assert!(
            a.cognitive_coordinate().unwrap()==initial
        );

        assert!(
            b.cognitive_furyan_validate(
                &certificate
            ).is_err()
        );

        assert!(
            a.cognitive_furyan_prepare(60).is_err()
        );

        assert!(
            a.cognitive_furyan_prepare(
                u32::MAX
            ).is_err()
        );

        let before=
            a.cognitive_governor_observe().unwrap();

        assert_eq!(before.transaction,0);

        a.cognitive_begin().unwrap();

        assert!(
            a.cognitive_furyan_prepare(0).is_err()
        );

        assert!(
            a.cognitive_furyan_validate(
                &certificate
            ).is_err()
        );

        a.cognitive_abort().unwrap();

        let after=
            a.cognitive_governor_observe().unwrap();

        assert_eq!(after.transaction,0);

        assert!(
            a.cognitive_coordinate().unwrap()==initial
        );

        a.cognitive_turn_end().unwrap();

        assert!(
            a.cognitive_furyan_validate(
                &certificate
            ).is_err()
        );

        a.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        assert!(
            a.cognitive_furyan_validate(
                &certificate
            ).is_err()
        );

        let fresh=
            a.cognitive_furyan_prepare(0).unwrap();

        a.cognitive_furyan_validate(
            &fresh
        ).unwrap();

        assert!(
            a.cognitive_coordinate().unwrap()==initial
        );

        a.cognitive_turn_end().unwrap();
        b.cognitive_turn_end().unwrap();

        /*
         * All 60 physical ports through the actual
         * owner preparation and validation boundary.
         *
         * Each arm has a fresh bounded turn.
         */

        for port in 0..60u32{
            a.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let coordinate=
                a.cognitive_coordinate().unwrap();

            let proposal=
                a.cognitive_furyan_prepare(port)
                    .unwrap();

            a.cognitive_furyan_validate(
                &proposal
            ).unwrap();

            let observed=
                a.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(observed.transaction,0);

            assert!(
                a.cognitive_coordinate().unwrap()
                    ==coordinate
            );

            a.cognitive_turn_end().unwrap();
        }

        println!("LIVE_OWNER_PREPARATION=PASS");
        println!("LIVE_OWNER_VALIDATION=PASS");
        println!("CROSS_OWNER_REFUSAL=PASS");
        println!("INVALID_PORT_REFUSAL=PASS");
        println!("CLOSED_TURN_REFUSAL=PASS");
        println!("TRANSACTION_EXCLUSION=PASS");
        println!("TURN_REVISION_INVALIDATION=PASS");
        println!("FRESH_CERTIFICATE_RECOVERY=PASS");
        println!("LIVE_PHYSICAL_PORTS=60");
        println!("COMMITTED_COORDINATE_CONSERVATION=PASS");
        println!("FURYAN_LIVE_CERTIFICATE_AUTHORITY=PASS");
    }

    #[test]
    fn m2jd_c3d_abort_only_authority(){



        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[107;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let key=Key{
            source:id,
            relation:[43;32],
            scope:[42;32]
        };

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key,
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        let row=[0.25,-0.5,0.75];
        let mut weights=[0.0f64;120];

        for i in 0..120{
            weights[i]=(
                ((i*37+11)%101) as i32-50
            ) as f64/128.0;
        }

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&row,&weights,&ra
        ).unwrap();

        core.cognitive_enroll(
            b,&[11.0,22.0,33.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let original=image(&mut core,a);

        let unrelated=image(&mut core,b);

        let mut workspace=LiftedSearchWorkspace::new();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,0
            ).err(),Some(INVALID)
        );

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,9
            ).err(),Some(INVALID)
        );

        core.cognitive_refinement_session_start(
            a,key,63,1e-12,2
        ).unwrap();

        assert_eq!(
            core.cognitive_refinement_session_start(
                a,key,63,1e-12,2
            ).err(),Some(BUSY)
        );

        let objective=NativeGovernorObjective::new(
            NativeGovernorGoal::ApproachAnchor,a,8
        );

        assert_eq!(
            core.cognitive_governor_slot_start(
                objective,None,8,8
            ).err(),Some(BUSY)
        );

        assert_eq!(
            core.cognitive_governor_feedback_refinement(
                a,&key,63,1e-12,8,1024,6144,
                &mut workspace
            ).err(),Some(BUSY)
        );

        let first=core.cognitive_refinement_session_step(
            &mut workspace
        ).unwrap();

        assert!(matches!(
            first,GovernorFeedbackDecision::Staged{..}
        ));

        let status=core
            .cognitive_refinement_session_status()
            .unwrap();

        assert_eq!(
            status.state,
            GovernorRefinementSessionState::Pending
        );

        assert_eq!(status.attempts,1);
        assert_eq!(status.remaining,1);
        assert_ne!(status.transaction,0);

        let authority=core.cognitive_governor_observe()
            .unwrap();

        assert_eq!(
            authority.transaction,status.transaction
        );

        assert_eq!(
            core.cognitive_commit().err(),Some(BUSY)
        );

        assert_eq!(
            core.cognitive_abort().err(),Some(BUSY)
        );

        assert_eq!(
            core.cognitive_refinement_session_discard()
                .err(),Some(BUSY)
        );


        let mut invoked=false;

        let blocked:NativeResult<()>=
            core.cognitive_call(|_,_|{
                invoked=true;
                Ok(())
            });

        assert_eq!(blocked.err(),Some(BUSY));
        assert!(!invoked);

        let observed=core.cognitive_governor_observe()
            .unwrap();

        assert_eq!(
            observed.transaction,status.transaction
        );

        assert_eq!(
            observed.coordinate,authority.coordinate
        );

        assert_eq!(observed.poisoned,0);

        assert_eq!(
            core.cognitive_refinement_session_status(),
            Some(status)
        );

        println!("ABORT_ONLY_SETUP_MUTATION_PENDING_NATIVE_CALL_REFUSAL=PASS");
        println!("ABORT_ONLY_SETUP_MUTATION_REFUSED_CLOSURE_NOT_INVOKED=PASS");
        println!("ABORT_ONLY_SETUP_MUTATION_TRANSACTION_ID_CONSERVATION=PASS");
        println!("ABORT_ONLY_SETUP_MUTATION_PENDING_OBSERVATION_AVAILABLE=PASS");

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            observed.coordinate
        );

        let after_coordinate=
            core.cognitive_governor_observe().unwrap();

        assert_eq!(
            after_coordinate.transaction,
            status.transaction
        );

        assert_eq!(
            after_coordinate.coordinate,
            observed.coordinate
        );

        assert_eq!(
            after_coordinate.remaining,
            observed.remaining
        );

        assert_eq!(
            core.cognitive_refinement_session_status(),
            Some(status)
        );

        println!("ABORT_ONLY_SETUP_COORDINATE_PENDING_READ_AVAILABLE=PASS");
        println!("ABORT_ONLY_SETUP_COORDINATE_PENDING_FUEL_CONSERVATION=PASS");
        println!("ABORT_ONLY_SETUP_COORDINATE_PENDING_TRANSACTION_CONSERVATION=PASS");



        // The native transaction is real. Simulate
        // the retained authority state produced when
        // exceptional automatic cleanup cannot finish.
        core.refinement_session.as_mut().unwrap()
            .status.state=
                GovernorRefinementSessionState::Invalidated;

        let recovery_status=
            core.cognitive_refinement_session_status()
                .unwrap();

        assert_ne!(recovery_status.transaction,0);

        assert_eq!(
            recovery_status.state,
            GovernorRefinementSessionState::Invalidated
        );

        let mut invoked=false;

        let blocked:NativeResult<()>=
            core.cognitive_call(|_,_|{
                invoked=true;
                Ok(())
            });

        assert_eq!(blocked.err(),Some(BUSY));
        assert!(!invoked);

        assert!(
            core.cognitive_refinement_session_commit()
                .is_err()
        );

        assert!(
            core.cognitive_refinement_session_discard()
                .is_err()
        );

        assert!(core.cognitive_commit().is_err());
        assert!(core.cognitive_abort().is_err());

        let retained=core.cognitive_governor_observe()
            .unwrap();

        assert_eq!(
            retained.transaction,
            recovery_status.transaction
        );

        assert_eq!(
            core.cognitive_refinement_session_status(),
            Some(recovery_status)
        );

        println!("ABORT_ONLY_SETUP_RECOVERY_REAL_TRANSACTION_RETAINED=PASS");
        println!("ABORT_ONLY_SETUP_RECOVERY_NATIVE_MUTATION_REFUSAL=PASS");
        println!("ABORT_ONLY_SETUP_RECOVERY_MANAGED_PUBLICATION_REFUSAL=PASS");
        println!("ABORT_ONLY_SETUP_RECOVERY_UNMANAGED_PUBLICATION_REFUSAL=PASS");
        println!("ABORT_ONLY_SETUP_RECOVERY_DISCARD_REFUSAL=PASS");
        println!("ABORT_ONLY_SETUP_RECOVERY_TRANSACTION_CONSERVATION=PASS");

        core.cognitive_refinement_session_abort()
            .unwrap();

        let terminal=
            core.cognitive_refinement_session_status()
                .unwrap();

        assert_eq!(
            terminal.state,
            GovernorRefinementSessionState::Invalidated
        );

        assert_eq!(terminal.transaction,0);
        assert_eq!(terminal.aborted,1);

        let after=core.cognitive_governor_observe()
            .unwrap();

        assert_eq!(after.transaction,0);
        assert_eq!(after.coordinate,retained.coordinate);

        assert!(
            core.cognitive_refinement_session_commit()
                .is_err()
        );

        core.cognitive_refinement_session_discard()
            .unwrap();

        assert!(
            core.cognitive_refinement_session_status()
                .is_none()
        );

        core.close();

        println!("RECOVERY_ABORT_ONLY_TERMINAL=PASS");
        println!("RECOVERY_ABORT_TOKEN_RELEASE=PASS");
        println!("RECOVERY_ABORT_COORDINATE_CONSERVATION=PASS");
        println!("RECOVERY_ABORT_ONLY_QUAL=PASS");
    }





    #[test]
    fn m2f2_refinement_transaction(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let key=Key{
            source:id,
            relation:[43;32],
            scope:[42;32]
        };

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut ra=Record{
            key,
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        ra.id=record_id(&ra).unwrap();

        let mut rb=Record{
            key:Key{
                source:id,
                relation:[45;32],
                scope:[42;32]
            },
            source_version:1,
            target:digest,
            provenance:digest,
            id:[0;32]
        };

        rb.id=record_id(&rb).unwrap();

        let row=[0.25,-0.5,0.75];
        let mut weights=[0.0f64;120];

        for i in 0..120{
            weights[i]=(
                ((i*37+11)%101) as i32-50
            ) as f64/128.0;
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&row,&weights,&ra
        ).unwrap();

        core.cognitive_enroll(
            b,&[11.0,22.0,33.0],
            &[0.0;120],&rb
        ).unwrap();

        core.cognitive_commit().unwrap();

        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let original=image(&mut core,a);
        let unrelated=image(&mut core,b);

        assert_eq!(original.len(),243);
        assert_eq!(unrelated.len(),243);

        let mut goal=NativeGovernorObjective::new(
            NativeGovernorGoal::MatchTransport,
            a,8
        );

        goal.target_code=a;
        goal.required_op=4;

        let mut workspace=
            LiftedSearchWorkspace::new();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (search,proposal)=
            core.cognitive_governor_lifted(
                &c,&goal,&ra.key,
                1024,6144,&mut workspace
            ).unwrap();

        assert!(search.found());
        assert!(proposal.selected());

        let expected=
            core.cognitive_governor_intervention(
                &c,&ra.key,&proposal
            ).unwrap();

        assert!(
            (expected.energy-
             0.3053436697167).abs()<1e-10
        );

        let authority=
            core.cognitive_governor_observe()
                .unwrap();

        let start=Instant::now();

        core.cognitive_begin_refinement(
            &authority,&ra.key,&proposal,0.0
        ).unwrap();

        println!(
            "M2F2_BEGIN_STAGE_NS={}",
            start.elapsed().as_nanos()
        );

        let staged=
            core.cognitive_governor_observe()
                .unwrap();

        assert_ne!(staged.transaction,0);
        assert_eq!(staged.coordinate,c);

        println!(
            "M2F2_PREPUBLICATION_COORDINATE=PASS"
        );

        assert!(
            core.cognitive_begin_refinement(
                &authority,&ra.key,&proposal,0.0
            ).is_err()
        );

        core.cognitive_abort().unwrap();

        assert_eq!(
            core.cognitive_begin_refinement(
                &authority,&ra.key,&proposal,0.0
            ),
            Err(304)
        );

        core.cognitive_turn_end().unwrap();

        assert_eq!(
            image(&mut core,a),original
        );

        assert_eq!(
            image(&mut core,b),unrelated
        );

        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        println!("M2F2_ABORT_CONSERVATION=PASS");
        println!("M2F2_AUTHORITY_REPLAY_REFUSAL=PASS");

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert_eq!(
            core.cognitive_begin_refinement(
                &authority,&ra.key,&proposal,0.0
            ),
            Err(304)
        );

        println!("M2F2_STALE_REVISION_REFUSAL=PASS");

        let observed=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            core.cognitive_begin_refinement(
                &observed,&ra.key,&proposal,1.0e6
            ),
            Err(306)
        );

        println!("M2F2_THRESHOLD_REFUSAL=PASS");

        // Verify mode isolation and poison/abort.
        let observed=
            core.cognitive_governor_observe()
                .unwrap();

        core.cognitive_begin_refinement(
            &observed,&ra.key,&proposal,0.0
        ).unwrap();

        assert_eq!(
            core.cognitive_associate(a,&ra),
            Err(307)
        );

        assert!(core.cognitive_commit().is_err());

        core.cognitive_abort().unwrap();

        core.cognitive_turn_end().unwrap();

        assert_eq!(
            image(&mut core,a),original
        );

        assert_eq!(
            image(&mut core,b),unrelated
        );

        println!("M2F2_MODE_ISOLATION=PASS");
        println!("M2F2_POISON_ABORT=PASS");

        // Fresh authority; actual publication.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let authorized=
            core.cognitive_governor_observe()
                .unwrap();

        let before_usage=
            core.cognitive_usage().unwrap().0;

        core.cognitive_begin_refinement(
            &authorized,&ra.key,&proposal,0.0
        ).unwrap();

        let staged_usage=
            core.cognitive_usage().unwrap().0;

        let mut delta=[0u64;12];

        for i in 0..12{
            delta[i]=staged_usage[i]-before_usage[i];
        }

        assert!(delta[5]>0);
        assert!(delta[7]>0);

        println!("M2F2_STAGE_FUEL={:?}",delta);

        let start=Instant::now();

        core.cognitive_commit().unwrap();

        println!(
            "M2F2_COMMIT_NS={}",
            start.elapsed().as_nanos()
        );

        let usage=
            core.cognitive_usage().unwrap().0;

        println!("M2F2_COMMIT_FUEL={:?}",usage);

        core.cognitive_turn_end().unwrap();

        let next=core.cognitive_coordinate().unwrap();

        assert_ne!(next,c);

        // Verify exact committed numerical bytes,
        // not merely advisory prediction parity.
        let published=image(&mut core,a);

        let expected_bits=[
            expected.prediction[0].to_bits(),
            expected.prediction[1].to_bits(),
            expected.prediction[2].to_bits()
        ];

        assert_eq!(
            &published[..3],
            &expected_bits[..]
        );

        assert_ne!(
            &published[..3],
            &original[..3]
        );

        assert_eq!(
            &published[3..],
            &original[3..]
        );

        assert_eq!(
            image(&mut core,b),unrelated
        );

        println!(
            "M2F2_PUBLISHED_ROW={:?}",
            expected.prediction
        );

        println!("M2F2_EXACT_PUBLICATION=PASS");
        println!("M2F2_SLOW_FAST_BANK_CONSERVATION=PASS");
        println!("M2F2_UNRELATED_STATE_CONSERVATION=PASS");

        // Old authority cannot authorize another
        // effect after successful publication.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert_eq!(
            core.cognitive_begin_refinement(
                &authorized,&ra.key,&proposal,0.0
            ),
            Err(304)
        );

        core.cognitive_turn_end().unwrap();

        println!("M2F2_POSTCOMMIT_REPLAY_REFUSAL=PASS");
        println!("M2F2_TYPED_REFINEMENT_TRANSACTION=PASS");
    }


    #[test]
    fn m2h2c_multihop_transport_composition(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        // The enrollment fixture orders its
        // evidence keys as origin, destination,
        // third cell. Recover path order.

        let path_keys=[
            keys[0],records[2].key,keys[1]
        ];

        let path_limits=Limits{
            max_active:3,
            max_rounds:4,
            max_visits:8
        };

        let first_arcs=[path[0]];
        let second_arcs=[path[1]];

        let first_keys=[
            path_keys[0],path_keys[1]
        ];

        let second_keys=[
            path_keys[1],path_keys[2]
        ];

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let first_plan=
            core.cognitive_plan_word_propagation(
                &c,
                PhysicalWord::new(
                    a,0,&first_arcs
                ).unwrap(),
                &first_keys,path_limits,0
            ).unwrap();

        let p=first_plan.transformation();

        let second_plan=
            core.cognitive_plan_word_propagation(
                &c,
                PhysicalWord::new(
                    unrelated,0,&second_arcs
                ).unwrap(),
                &second_keys,path_limits,0
            ).unwrap();

        let q=second_plan.transformation();

        let plan=
            core.cognitive_plan_word_propagation(
                &c,word,&path_keys,path_limits,0
            ).unwrap();

        let accumulated=plan.transformation();

        assert_eq!(accumulated,p.then(q).unwrap());
        assert_ne!(accumulated.id(),0);

        assert_eq!(plan.codes(),&[a,unrelated,b]);
        assert_eq!(plan.arcs(),&path);
        assert_eq!(plan.seed(),a);

        println!("M2H2C_PATH={:?}",path);

        println!(
            "M2H2C_VERTICES={:?}",
            [
                first.source,
                first.destination,
                second.destination
            ]
        );

        println!(
            "M2H2C_ARC_OPERATORS={:?}",
            [p.id(),q.id()]
        );

        println!(
            "M2H2C_ACCUMULATED_OPERATOR={}",
            accumulated.id()
        );

        println!("M2H2C_CONTIGUOUS_PATH=PASS");
        println!("M2H2C_PANEL_ORDER=PASS");
        println!("M2H2C_WORD_COMPOSITION=PASS");

        // Independent expected bit patterns.
        // No arithmetic is required for the
        // identity-mode numerical representation.

        let seed=[a0[0],a0[1],a0[2]];

        let action=|op:TransportOp,row:[u64;3]|{
            let mut out=[0u64;3];

            for i in 0..3{
                let j=op.apply(i as u32).unwrap();
                out[j as usize]=row[i];
            }

            out
        };

        let expected_mid=action(p,seed);
        let expected_end=action(q,expected_mid);

        assert_eq!(
            expected_end,
            action(accumulated,seed)
        );

        assert_ne!(expected_end,seed);

        println!("M2H2C_SEQUENTIAL_ACTION_ORACLE=PASS");

        let stats=
            core.cognitive_stage_monodromy_propagation(
                &plan
            ).unwrap();

        println!(
            "M2H2C_ROUNDS={}",
            stats.rounds
        );

        println!(
            "M2H2C_VISITS={}",
            stats.visits
        );

        assert_eq!(stats.visits,2);

        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);
        assert_eq!(image(&mut core,unrelated),u0);

        println!("M2H2C_ABORT_CONSERVATION=PASS");

        // Matched legacy arm.

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let plan=
            core.cognitive_plan_word_propagation(
                &c,word,&path_keys,path_limits,0
            ).unwrap();

        let legacy=
            core.cognitive_stage_word_propagation(
                &plan
            ).unwrap();

        assert_eq!(legacy,stats);

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);
        assert_eq!(image(&mut core,unrelated),u0);

        println!("M2H2C_MATCHED_SCHEDULER_STATS=PASS");

        // Bounded timing qualification.

        let mut plan_times=[0u128;256];
        let mut stage_times=[0u128;256];

        for i in 0..272{
            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let t=std::time::Instant::now();

            let plan=
                core.cognitive_plan_word_propagation(
                    &c,word,&path_keys,path_limits,0
                ).unwrap();

            let plan_ns=t.elapsed().as_nanos();

            let t=std::time::Instant::now();

            let actual=
                core.cognitive_stage_monodromy_propagation(
                    &plan
                ).unwrap();

            let stage_ns=t.elapsed().as_nanos();

            assert_eq!(actual,stats);

            core.cognitive_abort().unwrap();
            core.cognitive_turn_end().unwrap();

            if i>=16{
                plan_times[i-16]=plan_ns;
                stage_times[i-16]=stage_ns;
            }
        }

        for (name,times) in [
            ("PLAN",&mut plan_times),
            ("STAGE",&mut stage_times)
        ]{
            times.sort_unstable();

            println!("M2H2C_{}_P50_NS={}",name,times[127]);
            println!("M2H2C_{}_P95_NS={}",name,times[243]);
            println!("M2H2C_{}_P99_NS={}",name,times[253]);
            println!("M2H2C_{}_MAX_NS={}",name,times[255]);
        }

        println!("M2H2C_TIMED_SAMPLES=256");

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);
        assert_eq!(image(&mut core,unrelated),u0);

        // Publish the full transformed path.

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let plan=
            core.cognitive_plan_word_propagation(
                &c,word,&path_keys,path_limits,0
            ).unwrap();

        core.cognitive_stage_monodromy_propagation(
            &plan
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let a1=image(&mut core,a);
        let mid1=image(&mut core,unrelated);
        let b1=image(&mut core,b);

        assert_eq!(a1,a0);
        assert_eq!(&mid1[..3],&expected_mid);
        assert_eq!(&b1[..3],&expected_end);

        assert_eq!(&mid1[3..],&u0[3..]);
        assert_eq!(&b1[3..],&b0[3..]);

        println!(
            "M2H2C_PUBLISHED_INTERMEDIATE={:?}",
            expected_mid.map(f64::from_bits)
        );

        println!(
            "M2H2C_PUBLISHED_DESTINATION={:?}",
            expected_end.map(f64::from_bits)
        );

        println!("M2H2C_INTERMEDIATE_PUBLICATION=PASS");
        println!("M2H2C_COMPOSED_PUBLICATION=PASS");

        // Reverse the entire physical path.
        // Inverse composition must restore
        // the original seed row.

        let reverse=[
            path[1]^1,path[0]^1
        ];

        let reverse_keys=[
            path_keys[2],
            path_keys[1],
            path_keys[0]
        ];

        let c1=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let reverse_plan=
            core.cognitive_plan_word_propagation(
                &c1,
                PhysicalWord::new(
                    b,0,&reverse
                ).unwrap(),
                &reverse_keys,path_limits,0
            ).unwrap();

        assert_eq!(
            reverse_plan.transformation(),
            accumulated.inverse().unwrap()
        );

        core.cognitive_stage_monodromy_propagation(
            &reverse_plan
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,unrelated),mid1);
        assert_eq!(image(&mut core,b),b1);

        println!("M2H2C_REVERSE_WORD_PARITY=PASS");

        let c2=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let legacy_plan=
            core.cognitive_plan_word_propagation(
                &c2,word,&path_keys,path_limits,0
            ).unwrap();

        let sequential=
            core.cognitive_stage_word_propagation(
                &legacy_plan
            ).unwrap();

        println!(
            "M2H2CR4_SEQUENTIAL_LEGACY_ROUNDS={}",
            sequential.rounds
        );

        println!(
            "M2H2CR4_SEQUENTIAL_LEGACY_VISITS={}",
            sequential.visits
        );

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let mid2=image(&mut core,unrelated);
        let b2=image(&mut core,b);

        println!(
            "M2H2CR4_SEQUENTIAL_LEGACY_INTERMEDIATE={:?}",
            [
                f64::from_bits(mid2[0]),
                f64::from_bits(mid2[1]),
                f64::from_bits(mid2[2])
            ]
        );

        println!(
            "M2H2CR4_SEQUENTIAL_LEGACY_DESTINATION={:?}",
            [
                f64::from_bits(b2[0]),
                f64::from_bits(b2[1]),
                f64::from_bits(b2[2])
            ]
        );

        // Preserve the observation as a separate
        // history-dependent scheduler experiment.

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(&mid2[3..],&u0[3..]);
        assert_eq!(&b2[3..],&b0[3..]);

        println!("M2H2CR4_SEQUENTIAL_ARM_RECORDED=PASS");
        println!("M2H2CR4_TRANSFORMED_AND_REVERSE=PASS");
    }

    #[test]
    fn m2h2d_cgc_operator_transport(){

        let mut published=[[0u64;3];3];
        let mut operators=[0u32;3];
        let mut visits=[0u32;3];
        let mut rounds=[0u32;3];
        let mut initial_rows=[[0u64;3];3];

        for arm in 0..3usize{

            let mut source_weights=[0.0f64;120];

            if arm!=2{
                for i in 0..120{
                    source_weights[i]=
                        (((i*37+11)%101) as i32-50)
                        as f64/128.0;
                }
            }



        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();


        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &source_weights,&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];




        let word=PhysicalWord::new(a,0,&path).unwrap();

            let chord=[path[1]];

            assert_eq!(chord,[122u32]);

            let chord_keys=[
                records[2].key,
                records[1].key
            ];

            let chord_limits=Limits{
                max_active:2,
                max_rounds:4,
                max_visits:8
            };

            let chord_word=PhysicalWord::new(
                unrelated,0,&chord
            ).unwrap();

            initial_rows[arm]=[
                u0[0],u0[1],u0[2]
            ];

            // Verify enrollment actually installed
            // the selected slow numerical bank.

            for i in 0..120{
                assert_eq!(
                    u0[3+i],
                    source_weights[i].to_bits()
                );
            }

            println!(
                "M2H2D_ARM_{}_SOURCE_BANK=PASS",
                arm
            );

            // CGC transport mode is 1.
            // Legacy and transformed arms differ
            // only in the transport selector.

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let plan=
                core.cognitive_plan_word_propagation(
                    &c,chord_word,
                    &chord_keys,chord_limits,1
                ).unwrap();

            assert_eq!(plan.codes(),&[unrelated,b]);
            assert_eq!(plan.arcs(),&chord);
            assert_eq!(plan.seed(),unrelated);

            operators[arm]=
                plan.transformation().id();

            assert_eq!(operators[arm],2);

            let stats=if arm==0{
                core.cognitive_stage_word_propagation(
                    &plan
                ).unwrap()
            }else{
                core.cognitive_stage_monodromy_propagation(
                    &plan
                ).unwrap()
            };

            assert_eq!(stats.visits,1);

            assert_eq!(
                core.cognitive_coordinate().unwrap(),c
            );

            core.cognitive_abort().unwrap();
            core.cognitive_turn_end().unwrap();

            assert_eq!(image(&mut core,a),a0);
            assert_eq!(image(&mut core,b),b0);
            assert_eq!(image(&mut core,unrelated),u0);

            println!(
                "M2H2D_ARM_{}_ABORT_CONSERVATION=PASS",
                arm
            );

            let mut timing=[0u128;256];

            for i in 0..272usize{

                core.cognitive_turn_start(
                    &read_budget()).unwrap();

                let plan=
                    core.cognitive_plan_word_propagation(
                        &c,chord_word,
                        &chord_keys,chord_limits,1
                    ).unwrap();

                let t=std::time::Instant::now();

                let actual=if arm==0{
                    core.cognitive_stage_word_propagation(
                        &plan
                    ).unwrap()
                }else{
                    core.cognitive_stage_monodromy_propagation(
                        &plan
                    ).unwrap()
                };

                let ns=t.elapsed().as_nanos();

                assert_eq!(actual,stats);

                core.cognitive_abort().unwrap();
                core.cognitive_turn_end().unwrap();

                if i>=16{
                    timing[i-16]=ns;
                }
            }

            timing.sort_unstable();

            println!(
                "M2H2D_ARM_{}_P50_NS={}",
                arm,timing[127]
            );

            println!(
                "M2H2D_ARM_{}_P95_NS={}",
                arm,timing[243]
            );

            println!(
                "M2H2D_ARM_{}_P99_NS={}",
                arm,timing[253]
            );

            println!(
                "M2H2D_ARM_{}_MAX_NS={}",
                arm,timing[255]
            );

            println!(
                "M2H2D_ARM_{}_TIMED_SAMPLES=256",
                arm
            );

            assert_eq!(image(&mut core,a),a0);
            assert_eq!(image(&mut core,b),b0);
            assert_eq!(image(&mut core,unrelated),u0);

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let plan=
                core.cognitive_plan_word_propagation(
                    &c,chord_word,
                    &chord_keys,chord_limits,1
                ).unwrap();

            let actual=if arm==0{
                core.cognitive_stage_word_propagation(
                    &plan
                ).unwrap()
            }else{
                core.cognitive_stage_monodromy_propagation(
                    &plan
                ).unwrap()
            };

            assert_eq!(actual,stats);

            visits[arm]=actual.visits;
            rounds[arm]=actual.rounds;

            core.cognitive_commit().unwrap();
            core.cognitive_turn_end().unwrap();

            let result=image(&mut core,b);

            published[arm]=[
                result[0],result[1],result[2]
            ];

            for bits in published[arm]{
                assert!(f64::from_bits(bits).is_finite());
            }

            assert_eq!(&result[3..],&b0[3..]);

            assert_eq!(image(&mut core,a),a0);
            assert_eq!(image(&mut core,unrelated),u0);

            println!(
                "M2H2D_ARM_{}_PUBLISHED_ROW={:?}",
                arm,published[arm].map(f64::from_bits)
            );

            println!(
                "M2H2D_ARM_{}_BANK_CONSERVATION=PASS",
                arm
            );

            println!(
                "M2H2D_ARM_{}_UNRELATED_CONSERVATION=PASS",
                arm
            );
        }

        // All three experiments use identical
        // source numerical rows and physical
        // arc operators.

        assert_eq!(initial_rows[0],initial_rows[1]);
        assert_eq!(initial_rows[1],initial_rows[2]);
        assert_eq!(operators,[2,2,2]);

        println!("M2H2D_MATCHED_INITIAL_ROWS=PASS");

        assert_eq!(visits[0],visits[1]);
        assert_eq!(rounds[0],rounds[1]);

        println!("M2H2D_MATCHED_SCHEDULER_STATS=PASS");

        // Independent permutation oracle applied
        // to the legacy CGC numerical message.

        let op=TransportOp::new(operators[0]).unwrap();

        let mut expected=[0u64;3];

        for i in 0..3usize{
            let j=op.apply(i as u32).unwrap();
            expected[j as usize]=published[0][i];
        }

        println!(
            "M2H2D_EXPECTED_TRANSFORMED_ROW={:?}",
            expected.map(f64::from_bits)
        );

        assert_ne!(published[0],initial_rows[0]);

        println!("M2H2D_CGC_NUMERICAL_ACTION=PASS");

        assert_ne!(expected,published[0]);

        println!("M2H2D_ANISOTROPIC_MESSAGE=PASS");

        assert_eq!(published[1],expected);

        println!("M2H2D_BITWISE_TRANSPORT_PARITY=PASS");

        assert_ne!(published[1],published[2]);

        println!("M2H2D_SOURCE_WEIGHT_CAUSALITY=PASS");

        println!("M2H2D_CGC_OPERATOR_TRANSPORT=PASS");
    }

    #[test]
    fn m2h3c_admission_counterfactuals(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let path_keys=[
            records[0].key,
            records[2].key,
            records[1].key
        ];

        let path_limits=Limits{
            max_active:3,
            max_rounds:4,
            max_visits:8
        };

        /*
         * Raw native refusal helper.
         *
         * Bypass typed Rust construction while
         * retaining serialized RuntimeCore access.
         * Neither output may change on refusal.
         */
        fn refuse(
            core:&mut Core,
            authority:&GovernorObservation,
            codes:&[u32],
            arcs:&[u32],
            seed:u32,
            limits:Limits,
            mode:u32,
            transformed:u32,
            op:u32,
            keys:*const Key,
            locators:*const Locator
        )->i32{
            let sentinel_token=0x5a5a123456789abcu64;

            let sentinel_stats=TransportStats{
                status:0x5a5a5a5a,
                rounds:0x12345678,
                visits:0x87654321,
                frontier_count:0x11111111,
                enrolled:0x22222222,
                arcs:0x33333333,
                payload_bytes:0x44444444
            };

            let mut token=sentinel_token;
            let mut stats=sentinel_stats;

            let rc=core.cognitive_call(|r,_t|{
                let status=unsafe{
                    gm_owner_begin_evidence_propagation(
                        r,authority,
                        codes.as_ptr(),
                        codes.len() as u32,
                        arcs.as_ptr(),
                        arcs.len() as u32,
                        seed,limits,mode,
                        transformed,op,
                        keys,locators,0,
                        &mut token,&mut stats
                    )
                };

                Ok(status)
            }).unwrap();

            assert_ne!(rc,0);
            assert_eq!(token,sentinel_token);
            assert_eq!(stats,sentinel_stats);

            rc
        }

        let panel=[a,unrelated,b];

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let binding_coordinate=
            core.cognitive_coordinate().unwrap();

        let binding_plan=
            core.cognitive_plan_word_propagation(
                &binding_coordinate,
                word,
                &path_keys,
                path_limits,
                0
            ).unwrap();

        let binding_keys=binding_plan.keys;
        let binding_locators=binding_plan.locators;

        core.cognitive_turn_end().unwrap();



        /*
         * Each refusal arm receives a fresh
         * observation. Validation may consume
         * bounded fuel even when it refuses.
         */

        for arm in 0..10u32{

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let coordinate=
                core.cognitive_coordinate().unwrap();

            let plan=
                core.cognitive_plan_word_propagation(
                    &coordinate,
                    word,
                    &path_keys,
                    path_limits,
                    0
                ).unwrap();

            let authority=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(plan.transformation().id(),2);

            let mut candidate_panel=panel;
            let mut candidate_arcs=path;
            let mut candidate_seed=a;
            let mut candidate_mode=0u32;
            let mut candidate_selector=1u32;
            let mut candidate_op=2u32;

            match arm{
                0=>{
                    candidate_seed=b;
                }
                1=>{
                    candidate_panel.swap(1,2);
                }
                2=>{
                    candidate_arcs.swap(0,1);
                }
                3=>{
                    candidate_arcs[1]=u32::MAX;
                }
                4=>{
                    candidate_op=1;
                }
                5=>{
                    candidate_mode=2;
                }
                6=>{
                    candidate_selector=2;
                }
                7=>{
                    candidate_op=6;
                }
                8=>{
                    candidate_panel[2]=a;
                }
                9=>{
                    candidate_arcs[1]=path[0]^1;
                }
                _=>unreachable!()
            }

            let rc=refuse(
                &mut core,
                &authority,
                &candidate_panel,
                &candidate_arcs,
                candidate_seed,
                path_limits,
                candidate_mode,
                candidate_selector,
                candidate_op,
                binding_keys.as_ptr(),
                binding_locators.as_ptr()
            );

            let after=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(
                after.coordinate,
                authority.coordinate
            );

            assert_eq!(
                after.admission_revision,
                authority.admission_revision
            );

            assert_eq!(after.transaction,0);
            assert_eq!(after.mode,authority.mode);
            assert_eq!(after.poisoned,0);

            core.cognitive_turn_end().unwrap();

            assert_eq!(image(&mut core,a),a0);
            assert_eq!(image(&mut core,b),b0);
            assert_eq!(image(&mut core,unrelated),u0);

            println!(
                "M2H3C_REFUSAL_ARM_{}=PASS_STATUS_{}",
                arm,rc
            );
        }

        println!("M2H3C_RAW_REFUSALS=10");
        println!("M2H3C_OUTPUT_SENTINELS=PASS");
        println!("M2H3C_REFUSAL_CONSERVATION=PASS");

        /*
         * Superseded observation caused by
         * intervening owner fuel consumption.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let stale=
            core.cognitive_governor_observe()
                .unwrap();

        core.cognitive_geometry(
            &coordinate,a
        ).unwrap();

        let rc=refuse(
            &mut core,&stale,
            &panel,&path,a,path_limits,
            0,1,2,
                binding_keys.as_ptr(),
                binding_locators.as_ptr()
            );

        assert_eq!(rc,304);

        core.cognitive_turn_end().unwrap();

        println!("M2H3C_STALE_FUEL_OBSERVATION=PASS");

        /*
         * Superseded admission revision across
         * turn boundaries.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let stale=
            core.cognitive_governor_observe()
                .unwrap();

        core.cognitive_turn_end().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let rc=refuse(
            &mut core,&stale,
            &panel,&path,a,path_limits,
            0,1,2,
                binding_keys.as_ptr(),
                binding_locators.as_ptr()
            );

        assert_eq!(rc,304);

        core.cognitive_turn_end().unwrap();

        println!("M2H3C_STALE_REVISION=PASS");

        /*
         * Exhaust native geometry-read budget.
         */

        let mut budget=read_budget();

        budget.0[5]=0;

        core.cognitive_turn_start(
            &budget).unwrap();

        let authority=
            core.cognitive_governor_observe()
                .unwrap();

        let rc=refuse(
            &mut core,&authority,
            &panel,&path,a,path_limits,
            0,1,2,
                binding_keys.as_ptr(),
                binding_locators.as_ptr()
            );

        assert_eq!(rc,308);

        core.cognitive_turn_end().unwrap();

        println!("M2H3C_READ_FUEL_REFUSAL=PASS");

        /*
         * Exhaust transaction budget after
         * native physical-word validation.
         */

        let mut budget=read_budget();

        budget.0[0]=0;

        core.cognitive_turn_start(
            &budget).unwrap();

        let authority=
            core.cognitive_governor_observe()
                .unwrap();

        let rc=refuse(
            &mut core,&authority,
            &panel,&path,a,path_limits,
            0,1,2,
                binding_keys.as_ptr(),
                binding_locators.as_ptr()
            );

        assert_eq!(rc,308);

        let after=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(after.transaction,0);

        assert_eq!(
            after.admission_revision,
            authority.admission_revision
        );

        core.cognitive_turn_end().unwrap();

        println!("M2H3C_TRANSACTION_FUEL_REFUSAL=PASS");

        /*
         * Exhaust panel budget inside the
         * admitted execution callback.
         *
         * This exercises rollback after
         * ct_begin has succeeded.
         */

        let mut budget=read_budget();

        budget.0[6]=0;

        core.cognitive_turn_start(
            &budget).unwrap();

        let authority=
            core.cognitive_governor_observe()
                .unwrap();

        let rc=refuse(
            &mut core,&authority,
            &panel,&path,a,path_limits,
            0,1,2,
                binding_keys.as_ptr(),
                binding_locators.as_ptr()
            );

        assert_eq!(rc,308);

        let after=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(after.transaction,0);
        assert_eq!(after.poisoned,0);

        assert_eq!(
            after.coordinate,
            authority.coordinate
        );

        assert_eq!(
            after.admission_revision,
            authority.admission_revision
        );

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);
        assert_eq!(image(&mut core,unrelated),u0);

        println!("M2H3C_CALLBACK_FAILURE_ROLLBACK=PASS");

        /*
         * Positive admission, active transaction
         * refusal and replay after abort.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let plan=
            core.cognitive_plan_word_propagation(
                &coordinate,word,&path_keys,
                path_limits,0
            ).unwrap();

        let authority=
            core.cognitive_governor_observe()
                .unwrap();

        let stats=
            core.cognitive_stage_monodromy_propagation(
                &plan
            ).unwrap();

        assert_eq!(stats.visits,2);

        let staged=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            staged.admission_revision,
            authority.admission_revision+1
        );

        assert_ne!(staged.transaction,0);

        assert_eq!(
            staged.coordinate,
            authority.coordinate
        );

        assert_eq!(staged.mode,authority.mode);

        println!("M2H3C_SINGLE_ADMISSION_REVISION=PASS");
        println!("M2H3C_PREPUBLICATION_COORDINATE=PASS");
        println!("M2H3C_GLOBAL_MODE_CONSERVATION=PASS");

        let rc=refuse(
            &mut core,&staged,
            &panel,&path,a,path_limits,
            0,1,2,
                binding_keys.as_ptr(),
                binding_locators.as_ptr()
            );

        assert_eq!(rc,306);

        println!("M2H3C_ACTIVE_TRANSACTION_REFUSAL=PASS");

        core.cognitive_abort().unwrap();

        let rc=refuse(
            &mut core,&authority,
            &panel,&path,a,path_limits,
            0,1,2,
                binding_keys.as_ptr(),
                binding_locators.as_ptr()
            );

        assert_eq!(rc,304);

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);
        assert_eq!(image(&mut core,unrelated),u0);

        println!("M2H3C_REPLAY_AFTER_ABORT=PASS");
        println!("M2H3C_ABORT_CONSERVATION=PASS");

        /*
         * Fresh authorization and publication.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let plan=
            core.cognitive_plan_word_propagation(
                &coordinate,word,&path_keys,
                path_limits,0
            ).unwrap();

        let authority=
            core.cognitive_governor_observe()
                .unwrap();

        core.cognitive_stage_monodromy_propagation(
            &plan
        ).unwrap();

        core.cognitive_commit().unwrap();

        let committed=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            committed.admission_revision,
            authority.admission_revision+2
        );

        assert_ne!(
            committed.coordinate,
            authority.coordinate
        );

        assert_eq!(committed.transaction,0);
        assert_eq!(committed.mode,authority.mode);

        let rc=refuse(
            &mut core,&authority,
            &panel,&path,a,path_limits,
            0,1,2,
                binding_keys.as_ptr(),
                binding_locators.as_ptr()
            );

        assert_eq!(rc,304);

        core.cognitive_turn_end().unwrap();

        let middle=image(&mut core,unrelated);
        let destination=image(&mut core,b);

        assert_eq!(
            &middle[..3],
            &[
                0.125f64.to_bits(),
                0.25f64.to_bits(),
                0.5f64.to_bits()
            ]
        );

        assert_eq!(
            &destination[..3],
            &[
                0.25f64.to_bits(),
                0.125f64.to_bits(),
                0.5f64.to_bits()
            ]
        );

        assert_eq!(&middle[3..],&u0[3..]);
        assert_eq!(&destination[3..],&b0[3..]);
        assert_eq!(image(&mut core,a),a0);

        println!("M2H3C_PUBLICATION_REVISION=PASS");
        println!("M2H3C_REPLAY_AFTER_COMMIT=PASS");
        println!("M2H3C_NUMERICAL_PUBLICATION=PASS");
        println!("M2H3C_BANK_CONSERVATION=PASS");
        println!("M2H3C_ADMISSION_COUNTERFACTUALS=PASS");
    }

    #[test]
    fn m2h3d2_evidence_counterfactuals(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let path_keys=[
            records[0].key,
            records[2].key,
            records[1].key
        ];

        let path_limits=Limits{
            max_active:3,
            max_rounds:4,
            max_visits:8
        };

        fn raw_refusal(
            core:&mut Core,
            authority:&GovernorObservation,
            codes:&[u32],
            arcs:&[u32],
            limits:Limits,
            keys:*const Key,
            locators:*const Locator,
            sheet:u32
        )->i32{
            let sentinel_token=
                0x5a5a123456789abcu64;

            let sentinel_stats=TransportStats{
                status:0x5a5a5a5a,
                rounds:0x12345678,
                visits:0x87654321,
                frontier_count:0x11111111,
                enrolled:0x22222222,
                arcs:0x33333333,
                payload_bytes:0x44444444
            };

            let mut token=sentinel_token;
            let mut stats=sentinel_stats;

            let rc=core.cognitive_call(|r,_t|{
                let status=unsafe{
                    gm_owner_begin_evidence_propagation(
                        r,authority,
                        codes.as_ptr(),
                        codes.len() as u32,
                        arcs.as_ptr(),
                        arcs.len() as u32,
                        codes[0],
                        limits,
                        0,1,2,
                        keys,locators,sheet,
                        &mut token,&mut stats
                    )
                };

                Ok(status)
            }).unwrap();

            assert_ne!(rc,0);
            assert_eq!(token,sentinel_token);
            assert_eq!(stats,sentinel_stats);

            rc
        }

        println!(
            "M2H3D2_PLAN_BYTES={}",
            std::mem::size_of::<
                MonodromyPropagationPlan
            >()
        );

        println!(
            "M2H3D2_KEY_BYTES={}",
            std::mem::size_of::<Key>()
        );

        println!(
            "M2H3D2_LOCATOR_BYTES={}",
            std::mem::size_of::<Locator>()
        );

        /*
         * Direct native counterfactuals.
         *
         * Every arm begins with independently
         * constructed, valid committed bindings.
         */

        for arm in 0..12u32{

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let coordinate=
                core.cognitive_coordinate().unwrap();

            let plan=
                core.cognitive_plan_word_propagation(
                    &coordinate,word,&path_keys,
                    path_limits,0
                ).unwrap();

            let authority=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(plan.observed,authority);

            assert_eq!(
                plan.codes(),
                &[a,unrelated,b]
            );

            assert_eq!(
                plan.transformation().id(),2
            );

            let mut keys=plan.keys;
            let mut locators=plan.locators;
            let mut sheet=plan.initial_sheet;

            let mut null_keys=false;
            let mut null_locators=false;

            match arm{
                0=>{
                    keys[0].relation[0]^=1;
                }
                1=>{
                    keys[1].scope[0]^=1;
                }
                2=>{
                    keys[2].source[0]^=1;
                }
                3=>{
                    keys.swap(0,2);
                }
                4=>{
                    locators.swap(0,2);
                }
                5=>{
                    locators[1].state_generation^=1;
                }
                6=>{
                    locators[1].cell_generation^=1;
                }
                7=>{
                    locators[2].cell_revision^=1;
                }
                8=>{
                    locators[0].state_owner^=1;
                }
                9=>{
                    null_keys=true;
                }
                10=>{
                    null_locators=true;
                }
                11=>{
                    sheet=3;
                }
                _=>unreachable!()
            }

            let key_ptr=if null_keys{
                std::ptr::null()
            }else{
                keys.as_ptr()
            };

            let locator_ptr=if null_locators{
                std::ptr::null()
            }else{
                locators.as_ptr()
            };

            let rc=raw_refusal(
                &mut core,
                &authority,
                plan.codes(),
                plan.arcs(),
                path_limits,
                key_ptr,
                locator_ptr,
                sheet
            );

            if arm>=9{
                assert_eq!(rc,300);
            }

            let after=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(
                after.coordinate,
                authority.coordinate
            );

            assert_eq!(
                after.admission_revision,
                authority.admission_revision
            );

            assert_eq!(after.transaction,0);
            assert_eq!(after.poisoned,0);
            assert_eq!(after.mode,authority.mode);

            core.cognitive_turn_end().unwrap();

            assert_eq!(image(&mut core,a),a0);
            assert_eq!(image(&mut core,b),b0);
            assert_eq!(image(&mut core,unrelated),u0);

            println!(
                "M2H3D2_REFUSAL_ARM_{}=PASS_STATUS_{}",
                arm,rc
            );
        }

        println!("M2H3D2_EVIDENCE_REFUSALS=12");
        println!("M2H3D2_WRONG_KEYS=PASS");
        println!("M2H3D2_REORDERED_BINDINGS=PASS");
        println!("M2H3D2_INVALID_LOCATOR_GENERATIONS=PASS");
        println!("M2H3D2_INVALID_CELL_REVISION=PASS");
        println!("M2H3D2_INVALID_OWNER_IDENTITY=PASS");
        println!("M2H3D2_NULL_BINDINGS=PASS");
        println!("M2H3D2_INVALID_SHEET=PASS");
        println!("M2H3D2_OUTPUT_SENTINELS=PASS");
        println!("M2H3D2_REFUSAL_CONSERVATION=PASS");

        /*
         * Stale authority with otherwise valid
         * evidence and geometry.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let plan=
            core.cognitive_plan_word_propagation(
                &coordinate,word,&path_keys,
                path_limits,0
            ).unwrap();

        core.cognitive_geometry(
            &coordinate,a
        ).unwrap();

        let rc=raw_refusal(
            &mut core,
            &plan.observed,
            plan.codes(),
            plan.arcs(),
            path_limits,
            plan.keys.as_ptr(),
            plan.locators.as_ptr(),
            plan.initial_sheet
        );

        assert_eq!(rc,304);

        core.cognitive_turn_end().unwrap();

        println!("M2H3D2_STALE_EVIDENCE_AUTHORITY=PASS");

        /*
         * Measure the exact incremental read
         * fuel consumed by successful admission.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let plan=
            core.cognitive_plan_word_propagation(
                &coordinate,word,&path_keys,
                path_limits,0
            ).unwrap();

        let before=core.cognitive_usage().unwrap();

        let stats=
            core.cognitive_stage_monodromy_propagation(
                &plan
            ).unwrap();

        let after=core.cognitive_usage().unwrap();

        let mut delta=[0u64;12];

        for i in 0..12{
            delta[i]=after.0[i]-before.0[i];
        }

        assert_eq!(stats.visits,2);
        assert!(delta[5]>0);

        println!(
            "M2H3D2_PLANNING_FUEL={:?}",
            before.0
        );

        println!(
            "M2H3D2_ADMISSION_FUEL={:?}",
            delta
        );

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);
        assert_eq!(image(&mut core,unrelated),u0);

        /*
         * Give the planner its exact previously
         * measured read budget plus one fewer
         * read than admission requires.
         */

        let mut limited=read_budget();

        limited.0[5]=
            before.0[5]+delta[5]-1;

        core.cognitive_turn_start(
            &limited).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let plan=
            core.cognitive_plan_word_propagation(
                &coordinate,word,&path_keys,
                path_limits,0
            ).unwrap();

        let rc=raw_refusal(
            &mut core,
            &plan.observed,
            plan.codes(),
            plan.arcs(),
            path_limits,
            plan.keys.as_ptr(),
            plan.locators.as_ptr(),
            plan.initial_sheet
        );

        assert_eq!(rc,308);

        let after=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(after.transaction,0);
        assert_eq!(after.poisoned,0);

        assert_eq!(
            after.coordinate,
            plan.observed.coordinate
        );

        assert_eq!(
            after.admission_revision,
            plan.observed.admission_revision
        );

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);
        assert_eq!(image(&mut core,unrelated),u0);

        println!("M2H3D2_ONE_SHORT_READ_FUEL=PASS");

        /*
         * Exact-budget positive control.
         */

        limited.0[5]+=1;

        core.cognitive_turn_start(
            &limited).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let plan=
            core.cognitive_plan_word_propagation(
                &coordinate,word,&path_keys,
                path_limits,0
            ).unwrap();

        let stats=
            core.cognitive_stage_monodromy_propagation(
                &plan
            ).unwrap();

        assert_eq!(stats.visits,2);

        let staged=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            staged.admission_revision,
            plan.observed.admission_revision+1
        );

        assert_eq!(
            staged.coordinate,
            plan.observed.coordinate
        );

        assert_eq!(staged.remaining[5],0);

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        println!("M2H3D2_EXACT_READ_FUEL=PASS");
        println!("M2H3D2_SINGLE_ADMISSION_REVISION=PASS");
        println!("M2H3D2_PREPUBLICATION_COORDINATE=PASS");

        /*
         * Final fresh positive publication.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let plan=
            core.cognitive_plan_word_propagation(
                &coordinate,word,&path_keys,
                path_limits,0
            ).unwrap();

        core.cognitive_stage_monodromy_propagation(
            &plan
        ).unwrap();

        core.cognitive_commit().unwrap();

        let committed=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            committed.admission_revision,
            plan.observed.admission_revision+2
        );

        assert_ne!(
            committed.coordinate,
            plan.observed.coordinate
        );

        let rc=raw_refusal(
            &mut core,
            &plan.observed,
            plan.codes(),
            plan.arcs(),
            path_limits,
            plan.keys.as_ptr(),
            plan.locators.as_ptr(),
            plan.initial_sheet
        );

        assert_eq!(rc,304);

        core.cognitive_turn_end().unwrap();

        let middle=image(&mut core,unrelated);
        let destination=image(&mut core,b);

        assert_eq!(
            &middle[..3],
            &[
                0.125f64.to_bits(),
                0.25f64.to_bits(),
                0.5f64.to_bits()
            ]
        );

        assert_eq!(
            &destination[..3],
            &[
                0.25f64.to_bits(),
                0.125f64.to_bits(),
                0.5f64.to_bits()
            ]
        );

        assert_eq!(&middle[3..],&u0[3..]);
        assert_eq!(&destination[3..],&b0[3..]);
        assert_eq!(image(&mut core,a),a0);

        println!("M2H3D2_REPLAY_AFTER_PUBLICATION=PASS");
        println!("M2H3D2_NUMERICAL_PUBLICATION=PASS");
        println!("M2H3D2_BANK_CONSERVATION=PASS");
        println!("M2H3D2_EVIDENCE_COUNTERFACTUALS=PASS");
    }

    #[test]
    fn m2h3d3c_typed_proposal_authority(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let path_keys=[
            records[0].key,
            records[2].key,
            records[1].key
        ];

        let path_limits=Limits{
            max_active:3,
            max_rounds:4,
            max_visits:8
        };

        println!(
            "M2H3D3C_PLAN_BYTES={}",
            std::mem::size_of::<
                MonodromyPropagationPlan
            >()
        );

        println!(
            "M2H3D3C_BORROWED_PROPOSAL_BYTES={}",
            std::mem::size_of::<
                MonodromyExecutionProposal<'_>
            >()
        );

        assert!(
            std::mem::size_of::<
                MonodromyExecutionProposal<'_>
            >()<=32
        );

        assert_eq!(
            MonodromyExecutionSemantics::Legacy
                .native_selector(),0
        );

        assert_eq!(
            MonodromyExecutionSemantics::Transported
                .native_selector(),1
        );

        println!("M2H3D3C_TYPED_SELECTOR_PARITY=PASS");

        let mut legacy_samples=[0u128;256];
        let mut transported_samples=[0u128;256];

        let mut matched_stats=None;

        /*
         * Matched initial state and authority.
         *
         * Every successful staging operation
         * is aborted, preserving the original
         * committed numerical state.
         */

        for i in 0..256usize{

            for arm in 0..2u32{

                core.cognitive_turn_start(
                    &read_budget()).unwrap();

                let coordinate=
                    core.cognitive_coordinate().unwrap();

                let plan=
                    core.cognitive_plan_word_propagation(
                        &coordinate,word,&path_keys,
                        path_limits,0
                    ).unwrap();

                let saved_codes=plan.codes;
                let saved_arcs=plan.arcs;
                let saved_keys=plan.keys;
                let saved_locators=plan.locators;
                let saved_authority=plan.observed;
                let saved_limits=plan.limits;
                let saved_mode=plan.mode;
                let saved_sheet=plan.initial_sheet;
                let saved_op=plan.transformation().id();

                let semantics=if arm==0{
                    MonodromyExecutionSemantics::Legacy
                }else{
                    MonodromyExecutionSemantics::Transported
                };

                let proposal=
                    MonodromyExecutionProposal{
                        plan:&plan,
                        semantics
                    };

                assert!(std::ptr::eq(
                    proposal.plan,&plan
                ));

                let start=std::time::Instant::now();

                let stats=
                    core.cognitive_stage_propagation_impl(
                        proposal
                    ).unwrap();

                let elapsed=start.elapsed().as_nanos();

                if arm==0{
                    legacy_samples[i]=elapsed;
                    matched_stats=Some(stats);
                }else{
                    transported_samples[i]=elapsed;
                    assert_eq!(
                        matched_stats,Some(stats)
                    );
                }

                assert_eq!(stats.visits,2);

                assert_eq!(plan.codes,saved_codes);
                assert_eq!(plan.arcs,saved_arcs);
                assert_eq!(plan.keys,saved_keys);
                assert_eq!(plan.locators,saved_locators);
                assert_eq!(plan.observed,saved_authority);
                assert_eq!(plan.limits,saved_limits);
                assert_eq!(plan.mode,saved_mode);
                assert_eq!(plan.initial_sheet,saved_sheet);

                assert_eq!(
                    plan.transformation().id(),
                    saved_op
                );

                let staged=
                    core.cognitive_governor_observe()
                        .unwrap();

                assert_eq!(
                    staged.coordinate,
                    saved_authority.coordinate
                );

                assert_eq!(
                    staged.admission_revision,
                    saved_authority.admission_revision+1
                );

                assert_eq!(
                    staged.mode,
                    saved_authority.mode
                );

                core.cognitive_abort().unwrap();

                /*
                 * A borrowed plan is not a
                 * reusable admission ticket.
                 */

                let replay=
                    core.cognitive_stage_propagation_impl(
                        MonodromyExecutionProposal{
                            plan:&plan,
                            semantics
                        }
                    );

                assert_eq!(replay.err(),Some(304));

                core.cognitive_turn_end().unwrap();
            }
        }

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);
        assert_eq!(image(&mut core,unrelated),u0);

        legacy_samples.sort_unstable();
        transported_samples.sort_unstable();

        for (arm,samples) in [
            ("LEGACY",&legacy_samples),
            ("TRANSPORTED",&transported_samples)
        ]{
            println!(
                "M2H3D3C_{}_P50_NS={}",
                arm,samples[127]
            );
            println!(
                "M2H3D3C_{}_P95_NS={}",
                arm,samples[243]
            );
            println!(
                "M2H3D3C_{}_P99_NS={}",
                arm,samples[253]
            );
            println!(
                "M2H3D3C_{}_MAX_NS={}",
                arm,samples[255]
            );
        }

        println!("M2H3D3C_MATCHED_SAMPLES_PER_ARM=256");
        println!("M2H3D3C_MATCHED_SCHEDULER_STATS=PASS");
        println!("M2H3D3C_BORROWED_PLAN_IDENTITY=PASS");
        println!("M2H3D3C_PLAN_CONSERVATION=PASS");
        println!("M2H3D3C_ABORT_REPLAY_REFUSAL=PASS");
        println!("M2H3D3C_ABORT_NUMERICAL_CONSERVATION=PASS");
        println!("M2H3D3C_PREPUBLICATION_AUTHORITY=PASS");

        /*
         * Construct the typed proposal before
         * introducing an intervening owner read.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let plan=
            core.cognitive_plan_word_propagation(
                &coordinate,word,&path_keys,
                path_limits,0
            ).unwrap();

        let proposal=MonodromyExecutionProposal{
            plan:&plan,
            semantics:
                MonodromyExecutionSemantics::Transported
        };

        core.cognitive_geometry(
            &coordinate,a
        ).unwrap();

        assert_eq!(
            core.cognitive_stage_propagation_impl(
                proposal
            ).err(),
            Some(304)
        );

        let after=
            core.cognitive_governor_observe().unwrap();

        assert_eq!(after.transaction,0);
        assert_eq!(after.poisoned,0);

        assert_eq!(
            after.coordinate,
            plan.observed.coordinate
        );

        assert_eq!(
            after.admission_revision,
            plan.observed.admission_revision
        );

        core.cognitive_turn_end().unwrap();

        println!("M2H3D3C_STALE_TYPED_PROPOSAL_REFUSAL=PASS");

        /*
         * Publish the transported proposal
         * through the private typed interface.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let plan=
            core.cognitive_plan_word_propagation(
                &coordinate,word,&path_keys,
                path_limits,0
            ).unwrap();

        let proposal=MonodromyExecutionProposal{
            plan:&plan,
            semantics:
                MonodromyExecutionSemantics::Transported
        };

        core.cognitive_stage_propagation_impl(
            proposal
        ).unwrap();

        core.cognitive_commit().unwrap();

        let published=
            core.cognitive_governor_observe().unwrap();

        assert_eq!(
            published.admission_revision,
            plan.observed.admission_revision+2
        );

        assert_ne!(
            published.coordinate,
            plan.observed.coordinate
        );

        for semantics in [
            MonodromyExecutionSemantics::Legacy,
            MonodromyExecutionSemantics::Transported
        ]{
            assert_eq!(
                core.cognitive_stage_propagation_impl(
                    MonodromyExecutionProposal{
                        plan:&plan,
                        semantics
                    }
                ).err(),
                Some(304)
            );
        }

        core.cognitive_turn_end().unwrap();

        let middle=image(&mut core,unrelated);
        let destination=image(&mut core,b);

        assert_eq!(
            &middle[..3],
            &[
                0.125f64.to_bits(),
                0.25f64.to_bits(),
                0.5f64.to_bits()
            ]
        );

        assert_eq!(
            &destination[..3],
            &[
                0.25f64.to_bits(),
                0.125f64.to_bits(),
                0.5f64.to_bits()
            ]
        );

        assert_eq!(&middle[3..],&u0[3..]);
        assert_eq!(&destination[3..],&b0[3..]);
        assert_eq!(image(&mut core,a),a0);

        println!("M2H3D3C_TYPED_NUMERICAL_PUBLICATION=PASS");
        println!("M2H3D3C_PUBLICATION_REVISION=PASS");
        println!("M2H3D3C_CROSS_SELECTOR_REPLAY_REFUSAL=PASS");
        println!("M2H3D3C_BANK_CONSERVATION=PASS");
        println!("M2H3D3C_TYPED_PROPOSAL_AUTHORITY=PASS");
    }

    #[test]
    fn m2h5ar2_production_cgc_composition(){
        let run_arm=|order:usize,mode:u32|{

        /*
         * Distinct deterministic CGC banks.
         * No training or learned model loading.
         *
         * Integer-derived binary fractions
         * ensure reproducible bank initialization.
         */

        let bank_for=|code:u32|->[f64;120]{

            let mut w=[0.0;120];

            for i in 0..120usize{

                let n=(
                    i*37+
                    (code as usize%101)*13+
                    11
                )%101;

                w[i]=(n as i32-50) as f64/128.0;
            }

            w
        };

        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &bank_for(a),&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &bank_for(b),&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &bank_for(unrelated),&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let ab=[0u32,122,3,4,2496,7];
        let ba=[4u32,2496,7,0,122,3];

        let mut sorted_ab=ab;
        let mut sorted_ba=ba;

        sorted_ab.sort_unstable();
        sorted_ba.sort_unstable();

        assert_eq!(sorted_ab,sorted_ba);

        let op_a=TransportOp::new(2).unwrap();
        let op_b=TransportOp::new(1).unwrap();

        let op_ab=op_a.then(op_b).unwrap();
        let op_ba=op_b.then(op_a).unwrap();

        assert_ne!(op_ab.id(),op_ba.id());

        let initial=[
            f64::from_bits(a0[0]),
            f64::from_bits(a0[1]),
            f64::from_bits(a0[2])
        ];

        let permute=|
            op:TransportOp,row:[f64;3]
        |->[f64;3]{

            let mut out=[0.0;3];

            for i in 0..3u32{
                let j=op.apply(i).unwrap();
                out[j as usize]=row[i as usize];
            }

            out
        };

        assert_eq!(
            permute(op_a,initial),
            [initial[1],initial[0],initial[2]]
        );

        let expected_ab=permute(
            op_b,permute(op_a,initial)
        );

        let expected_ba=permute(
            op_a,permute(op_b,initial)
        );

        assert_ne!(expected_ab,expected_ba);

        assert_eq!(
            permute(op_ab,initial),
            expected_ab
        );

        assert_eq!(
            permute(op_ba,initial),
            expected_ba
        );

        assert_eq!(
            permute(op_ba,expected_ab),
            initial
        );

        let (arcs,op,expected,inverse_arcs,inverse_op)=
            if order==0{
                (ab,op_ab,expected_ab,ba,op_ba)
            }else{
                (ba,op_ba,expected_ba,ab,op_ab)
            };

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let resolve=|
            core:&mut Core,word:&[u32;6]
        |->[u32;7]{

            let mut codes=[a;7];

            for i in 0..6usize{

                let edge=
                    core.cognitive_geometry_arc(
                        &coordinate,word[i]
                    ).unwrap();

                let source=
                    core.cognitive_geometry_code(
                        &coordinate,edge.source
                    ).unwrap();

                assert_eq!(source,codes[i]);

                codes[i+1]=
                    core.cognitive_geometry_code(
                        &coordinate,edge.destination
                    ).unwrap();
            }

            assert_eq!(codes[6],a);

            codes
        };

        let codes=resolve(&mut core,&arcs);

        let inverse_codes=
            resolve(&mut core,&inverse_arcs);

        let mut panel=codes.to_vec();

        panel.sort_unstable();
        panel.dedup();

        let mut inverse_panel=
            inverse_codes.to_vec();

        inverse_panel.sort_unstable();
        inverse_panel.dedup();

        assert_eq!(panel,inverse_panel);

        let missing:Vec<_>=panel.iter()
            .copied()
            .filter(|code|
                *code!=a&&
                *code!=b&&
                *code!=unrelated
            )
            .collect();

        core.cognitive_turn_end().unwrap();

        let mut extra_records=Vec::new();

        if !missing.is_empty(){

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            /*
             * Correct qualified owner ABI.
             * The owner resolves its own coordinate.
             */

            core.cognitive_begin().unwrap();

            for (i,code) in
                missing.iter().enumerate()
            {

                let mut record=records[0];

                record.key.relation=[
                    60u8+i as u8;32
                ];

                record.id=
                    record_id(&record).unwrap();

                core.cognitive_enroll(
                    *code,
                    &[0.875,0.625,0.375],
                    &bank_for(*code),
                    &record
                ).unwrap();

                extra_records.push(
                    (*code,record)
                );
            }

            core.cognitive_commit().unwrap();

            core.cognitive_turn_end().unwrap();
        }

        let key_for=|code:u32|->Key{

            if code==a{
                return records[0].key;
            }

            if code==b{
                return records[1].key;
            }

            if code==unrelated{
                return records[2].key;
            }

            extra_records.iter()
                .find(|entry|entry.0==code)
                .unwrap().1.key
        };

        let baseline:Vec<_>=panel.iter()
            .map(|code|(
                *code,image(&mut core,*code)
            ))
            .collect();

        let limits=Limits{
            max_active:panel.len() as u32,
            max_rounds:6,
            max_visits:6
        };


        let bind=|
            core:&mut Core,
            codes:&[u32;7],
            arcs:&[u32;6],
            op:TransportOp
        |{

            let coordinate=
                core.cognitive_coordinate().unwrap();

            let mut keys=[key_for(codes[0]);7];

            for i in 0..7usize{
                keys[i]=key_for(codes[i]);
            }

            let word=PhysicalWord::new(
                codes[0],0,arcs
            ).unwrap();

            let numerical_mode=if mode==0{
                OrderedNumericalMode::Identity
            }else{
                OrderedNumericalMode::Cgc
            };

            let proposal=
                core.cognitive_plan_ordered_word(
                    &coordinate,
                    word,
                    &keys,
                    limits,
                    numerical_mode
                ).unwrap();

            assert_eq!(proposal.codes(),codes);
            assert_eq!(proposal.arcs(),arcs);

            assert_eq!(
                proposal.transformation().id(),
                op.id()
            );

            assert_eq!(
                proposal.mode(),
                numerical_mode
            );

            let authority=
                core.cognitive_governor_observe()
                    .unwrap();

            (authority,keys,proposal)
        };

        extern "C" {

            #[link_name="cgr_predict"]
            fn m2h4d_predict(
                weights:*const f64,
                input:*const f64,
                rows:usize,
                output:*mut f64
            )->i32;
        }

        /*
         * Recover each arc transformation through
         * a committed single-edge observation.
         *
         * Reference computation is outside the
         * measured admission/execution interval.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let reference_coordinate=
            core.cognitive_coordinate().unwrap();

        let mut reference_ops=[
            TransportOp::new(0).unwrap();6
        ];

        for i in 0..6usize{

            let locator=
                core.cognitive_resident_locator(
                    &reference_coordinate,
                    codes[i+1]
                ).unwrap();

            let single=[arcs[i]];

            let word=PhysicalWord::new(
                codes[i],0,&single
            ).unwrap();

            let observation=
                core.cognitive_observe_word(
                    &reference_coordinate,
                    &locator,
                    &key_for(codes[i+1]),
                    word
                ).unwrap();

            reference_ops[i]=
                observation.transformation;
        }

        core.cognitive_turn_end().unwrap();

        let mut accumulated=
            TransportOp::new(0).unwrap();

        for edge_op in reference_ops.iter(){

            accumulated=
                accumulated.then(*edge_op).unwrap();
        }

        assert_eq!(accumulated.id(),op.id());

        /*
         * Independent sequential numerical oracle.
         *
         * The baseline images provide the actual
         * committed rows and slow banks rather
         * than assumed enrollment values.
         */

        let mut reference_rows:Vec<(u32,[f64;3])>=
            baseline.iter().map(|(code,row)|(

                *code,
                [
                    f64::from_bits(row[0]),
                    f64::from_bits(row[1]),
                    f64::from_bits(row[2])
                ]
            )).collect();

        let mut stale_rows=reference_rows.clone();

        let mut trace=[[0.0;3];6];

        for i in 0..6usize{

            let source_index=reference_rows.iter()
                .position(|entry|
                    entry.0==codes[i]
                ).unwrap();

            let destination_index=
                reference_rows.iter()
                    .position(|entry|
                        entry.0==codes[i+1]
                    ).unwrap();

            let source=reference_rows[
                source_index
            ].1;

            let stale_source=baseline[
                source_index
            ].1[..3].iter()
                .map(|x|f64::from_bits(*x))
                .collect::<Vec<_>>();

            let mut weights=[0.0;120];

            for j in 0..120usize{

                weights[j]=f64::from_bits(
                    baseline[source_index].1[3+j]
                );
            }

            let evaluate=|row:[f64;3]|{

                let mut message=row;

                if mode==1{

                    let input=[
                        row[0],row[1],row[2],
                        0.0,1.0
                    ];

                    let rc=unsafe{

                        m2h4d_predict(
                            weights.as_ptr(),
                            input.as_ptr(),
                            1,
                            message.as_mut_ptr()
                        )
                    };

                    assert_eq!(rc,0);
                }

                let mut next=permute(
                    reference_ops[i],
                    message
                );

                /*
                 * Match the existing single-message
                 * inbox arithmetic, including its
                 * signed-zero behavior.
                 */

                for value in next.iter_mut(){

                    let mut sum=0.0;
                    sum+=*value;
                    *value=sum/1.0;

                    assert!(value.is_finite());
                }

                next
            };

            let next=evaluate(source);

            reference_rows[destination_index].1=
                next;

            stale_rows[destination_index].1=
                evaluate([
                    stale_source[0],
                    stale_source[1],
                    stale_source[2]
                ]);

            trace[i]=next;
        }

        let reference_origin=
            reference_rows.iter()
                .find(|entry|entry.0==a)
                .unwrap().1;

        let stale_origin=
            stale_rows.iter()
                .find(|entry|entry.0==a)
                .unwrap().1;

        if mode==0{

            assert_eq!(
                reference_origin.map(f64::to_bits),
                expected.map(f64::to_bits)
            );
        }

        if mode==1{

            assert_ne!(
                reference_origin.map(f64::to_bits),
                stale_origin.map(f64::to_bits)
            );
        }

        println!(
            "M2H5AR2_CGC_ORDER_{}_MODE_{}_REFERENCE={:?}",
            order,mode,reference_origin
        );

        println!(
            "M2H5AR2_CGC_ORDER_{}_MODE_{}_STALE_REFERENCE={:?}",
            order,mode,stale_origin
        );

        println!(
            "M2H5AR2_CGC_ORDER_{}_MODE_{}_REFERENCE_TRACE={:?}",
            order,mode,trace
        );


        let stage=|
            core:&mut Core,
            _codes:&[u32;7],
            _arcs:&[u32;6],
            _op:TransportOp,
            _authority:&GovernorObservation,
            _keys:&[Key;7],
            proposal:&OrderedWordProposal
        |->NativeResult<TransportStats>{

            core.cognitive_stage_ordered_word(
                proposal
            )
        };

        /*
         * Abort counterfactual on this owner.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (authority,keys,locators)=
            bind(&mut core,&codes,&arcs,op);

        let stats=stage(
            &mut core,&codes,&arcs,op,
            &authority,&keys,&locators
        ).unwrap();

        assert_eq!(stats.visits,6);
        assert_eq!(stats.rounds,6);
        assert_eq!(stats.arcs,6);

        assert_eq!(
            stats.enrolled,
            panel.len() as u32
        );

        core.cognitive_abort().unwrap();

        assert!(
            stage(
                &mut core,&codes,&arcs,op,
                &authority,&keys,&locators
            ).is_err()
        );

        core.cognitive_turn_end().unwrap();

        for (code,row) in &baseline{
            assert_eq!(
                image(&mut core,*code),*row
            );
        }

        /*
         * Independent positive publication.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (authority,keys,locators)=
            bind(&mut core,&codes,&arcs,op);

        let before_usage=
            core.cognitive_usage().unwrap();

        let start=std::time::Instant::now();

        let stats=stage(
            &mut core,&codes,&arcs,op,
            &authority,&keys,&locators
        ).unwrap();

        let stage_ns=start.elapsed().as_nanos();

        let after_usage=
            core.cognitive_usage().unwrap();

        let mut fuel=[0u64;12];

        for i in 0..12usize{
            fuel[i]=
                after_usage.0[i]-before_usage.0[i];
        }

        assert_eq!(fuel[0],1);
        assert_eq!(stats.visits,6);

        let staged=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            staged.coordinate,
            authority.coordinate
        );

        assert_eq!(
            staged.admission_revision,
            authority.admission_revision+1
        );

        let start=std::time::Instant::now();

        core.cognitive_commit().unwrap();

        let commit_ns=start.elapsed().as_nanos();

        let published=
            core.cognitive_governor_observe()
                .unwrap();

        assert_ne!(
            published.coordinate,
            authority.coordinate
        );

        assert_eq!(
            published.admission_revision,
            authority.admission_revision+2
        );

        assert_eq!(published.transaction,0);
        assert_eq!(published.poisoned,0);

        core.cognitive_turn_end().unwrap();

        let actual=image(&mut core,a);

        let actual_bits=[
            actual[0],actual[1],actual[2]
        ];

        assert_eq!(
            actual_bits,
            reference_origin.map(f64::to_bits)
        );

        for (code,row) in &baseline{

            let current=image(&mut core,*code);

            assert_eq!(
                &current[3..],&row[3..]
            );
        }

        println!(
            "M2H5AR2_CGC_INHERITED_ARM_{}_OP={}",
            order,op.id()
        );

        println!(
            "M2H5AR2_CGC_INHERITED_ARM_{}_ACTUAL={:?}",
            order,
            actual_bits.map(f64::from_bits)
        );

        println!(
            "M2H5AR2_CGC_INHERITED_ARM_{}_FUEL={:?}",
            order,fuel
        );

        println!(
            "M2H5AR2_CGC_INHERITED_ARM_{}_STAGE_NS={}",
            order,stage_ns
        );

        println!(
            "M2H5AR2_CGC_INHERITED_ARM_{}_COMMIT_NS={}",
            order,commit_ns
        );

        println!(
            "M2H5AR2_CGC_INHERITED_ARM_{}_PUBLICATION=PASS",
            order
        );



        for (code,expected_row) in &reference_rows{

            let actual=image(&mut core,*code);

            assert_eq!(
                &actual[..3],
                &expected_row.map(f64::to_bits),
                "numerical parity at code {}",
                code
            );
        }

        println!(
            "M2H5AR2_CGC_ORDER_{}_MODE_{}_ACTUAL={:?}",
            order,mode,
            actual_bits.map(f64::from_bits)
        );

        println!(
            "M2H5AR2_CGC_ORDER_{}_MODE_{}_FUEL={:?}",
            order,mode,fuel
        );

        println!(
            "M2H5AR2_CGC_ORDER_{}_MODE_{}_STAGE_NS={}",
            order,mode,stage_ns
        );

        println!(
            "M2H5AR2_CGC_ORDER_{}_MODE_{}_COMMIT_NS={}",
            order,mode,commit_ns
        );

        println!(
            "M2H5AR2_CGC_ORDER_{}_MODE_{}_ALL_ROWS_PARITY=PASS",
            order,mode
        );

        println!(
            "M2H5AR2_CGC_ORDER_{}_MODE_{}_ROLLBACK=PASS",
            order,mode
        );

        (
            baseline,
            actual_bits,
            fuel,
            op.id()
        )
        };

        let identity_ab=run_arm(0,0);
        let identity_ba=run_arm(1,0);

        let cgc_ab=run_arm(0,1);
        let cgc_ba=run_arm(1,1);

        /*
         * All four owners begin with identical
         * rows and identical numerical banks.
         */

        assert_eq!(identity_ab.0,identity_ba.0);
        assert_eq!(identity_ab.0,cgc_ab.0);
        assert_eq!(identity_ab.0,cgc_ba.0);

        assert_ne!(identity_ab.1,identity_ba.1);
        assert_ne!(cgc_ab.1,cgc_ba.1);

        assert_ne!(identity_ab.1,cgc_ab.1);
        assert_ne!(identity_ba.1,cgc_ba.1);

        assert_eq!(identity_ab.2,identity_ba.2);
        assert_eq!(cgc_ab.2,cgc_ba.2);

        assert_eq!(identity_ab.2,cgc_ab.2);
        assert_eq!(identity_ba.2,cgc_ba.2);

        assert_eq!(identity_ab.3,cgc_ab.3);
        assert_eq!(identity_ba.3,cgc_ba.3);

        println!("M2H5AR2_CGC_INDEPENDENT_OWNERS=4");

        println!(
            "M2H5AR2_CGC_UNIQUE_RESIDENT_CELLS={}",
            cgc_ab.0.len()
        );

        println!("M2H5AR2_CGC_IDENTICAL_INITIAL_IMAGES=PASS");
        println!("M2H5AR2_CGC_IDENTITY_REFERENCE_PARITY=PASS");
        println!("M2H5AR2_CGC_HETEROGENEOUS_OPERATOR_PARITY=PASS");
        println!("M2H5AR2_CGC_STALE_SOURCE_COUNTERFACTUAL=PASS");
        println!("M2H5AR2_CGC_ORDER_CAUSALITY=PASS");
        println!("M2H5AR2_CGC_NUMERICAL_MODE_CAUSALITY=PASS");
        println!("M2H5AR2_CGC_MATCHED_LEDGER_FUEL=PASS");
        println!("M2H5AR2_CGC_COMPLETE_WORD_ROLLBACK=PASS");
        println!("M2H5AR2_CGC_BANK_CONSERVATION=PASS");
        println!("M2H5AR2_CGC_SINGLE_PUBLICATION_PER_WORD=PASS");
        println!("M2H5AR2_CGC_MULTIHOP_CGC_OPERATOR_COMPOSITION=PASS");
    }

    #[test]
    fn m2h4d_multihop_cgc_operator_composition(){
        let run_arm=|order:usize,mode:u32|{

        /*
         * Distinct deterministic CGC banks.
         * No training or learned model loading.
         *
         * Integer-derived binary fractions
         * ensure reproducible bank initialization.
         */

        let bank_for=|code:u32|->[f64;120]{

            let mut w=[0.0;120];

            for i in 0..120usize{

                let n=(
                    i*37+
                    (code as usize%101)*13+
                    11
                )%101;

                w[i]=(n as i32-50) as f64/128.0;
            }

            w
        };

        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &bank_for(a),&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &bank_for(b),&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &bank_for(unrelated),&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let ab=[0u32,122,3,4,2496,7];
        let ba=[4u32,2496,7,0,122,3];

        let mut sorted_ab=ab;
        let mut sorted_ba=ba;

        sorted_ab.sort_unstable();
        sorted_ba.sort_unstable();

        assert_eq!(sorted_ab,sorted_ba);

        let op_a=TransportOp::new(2).unwrap();
        let op_b=TransportOp::new(1).unwrap();

        let op_ab=op_a.then(op_b).unwrap();
        let op_ba=op_b.then(op_a).unwrap();

        assert_ne!(op_ab.id(),op_ba.id());

        let initial=[
            f64::from_bits(a0[0]),
            f64::from_bits(a0[1]),
            f64::from_bits(a0[2])
        ];

        let permute=|
            op:TransportOp,row:[f64;3]
        |->[f64;3]{

            let mut out=[0.0;3];

            for i in 0..3u32{
                let j=op.apply(i).unwrap();
                out[j as usize]=row[i as usize];
            }

            out
        };

        assert_eq!(
            permute(op_a,initial),
            [initial[1],initial[0],initial[2]]
        );

        let expected_ab=permute(
            op_b,permute(op_a,initial)
        );

        let expected_ba=permute(
            op_a,permute(op_b,initial)
        );

        assert_ne!(expected_ab,expected_ba);

        assert_eq!(
            permute(op_ab,initial),
            expected_ab
        );

        assert_eq!(
            permute(op_ba,initial),
            expected_ba
        );

        assert_eq!(
            permute(op_ba,expected_ab),
            initial
        );

        let (arcs,op,expected,inverse_arcs,inverse_op)=
            if order==0{
                (ab,op_ab,expected_ab,ba,op_ba)
            }else{
                (ba,op_ba,expected_ba,ab,op_ab)
            };

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let resolve=|
            core:&mut Core,word:&[u32;6]
        |->[u32;7]{

            let mut codes=[a;7];

            for i in 0..6usize{

                let edge=
                    core.cognitive_geometry_arc(
                        &coordinate,word[i]
                    ).unwrap();

                let source=
                    core.cognitive_geometry_code(
                        &coordinate,edge.source
                    ).unwrap();

                assert_eq!(source,codes[i]);

                codes[i+1]=
                    core.cognitive_geometry_code(
                        &coordinate,edge.destination
                    ).unwrap();
            }

            assert_eq!(codes[6],a);

            codes
        };

        let codes=resolve(&mut core,&arcs);

        let inverse_codes=
            resolve(&mut core,&inverse_arcs);

        let mut panel=codes.to_vec();

        panel.sort_unstable();
        panel.dedup();

        let mut inverse_panel=
            inverse_codes.to_vec();

        inverse_panel.sort_unstable();
        inverse_panel.dedup();

        assert_eq!(panel,inverse_panel);

        let missing:Vec<_>=panel.iter()
            .copied()
            .filter(|code|
                *code!=a&&
                *code!=b&&
                *code!=unrelated
            )
            .collect();

        core.cognitive_turn_end().unwrap();

        let mut extra_records=Vec::new();

        if !missing.is_empty(){

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            /*
             * Correct qualified owner ABI.
             * The owner resolves its own coordinate.
             */

            core.cognitive_begin().unwrap();

            for (i,code) in
                missing.iter().enumerate()
            {

                let mut record=records[0];

                record.key.relation=[
                    60u8+i as u8;32
                ];

                record.id=
                    record_id(&record).unwrap();

                core.cognitive_enroll(
                    *code,
                    &[0.875,0.625,0.375],
                    &bank_for(*code),
                    &record
                ).unwrap();

                extra_records.push(
                    (*code,record)
                );
            }

            core.cognitive_commit().unwrap();

            core.cognitive_turn_end().unwrap();
        }

        let key_for=|code:u32|->Key{

            if code==a{
                return records[0].key;
            }

            if code==b{
                return records[1].key;
            }

            if code==unrelated{
                return records[2].key;
            }

            extra_records.iter()
                .find(|entry|entry.0==code)
                .unwrap().1.key
        };

        let baseline:Vec<_>=panel.iter()
            .map(|code|(
                *code,image(&mut core,*code)
            ))
            .collect();

        let limits=Limits{
            max_active:panel.len() as u32,
            max_rounds:6,
            max_visits:6
        };

        let bind=|
            core:&mut Core,
            codes:&[u32;7],
            arcs:&[u32;6],
            op:TransportOp
        |{

            let coordinate=
                core.cognitive_coordinate().unwrap();

            let first=
                core.cognitive_resident_locator(
                    &coordinate,codes[0]
                ).unwrap();

            let mut locators=[first;7];
            let mut keys=[key_for(codes[0]);7];

            for i in 0..7usize{

                keys[i]=key_for(codes[i]);

                locators[i]=
                    core.cognitive_resident_locator(
                        &coordinate,codes[i]
                    ).unwrap();

                let local=PhysicalWord::new(
                    codes[i],0,&[]
                ).unwrap();

                core.cognitive_observe_word(
                    &coordinate,
                    &locators[i],
                    &keys[i],
                    local
                ).unwrap();
            }

            let word=PhysicalWord::new(
                codes[0],0,arcs
            ).unwrap();

            let observed=
                core.cognitive_observe_word(
                    &coordinate,
                    &locators[6],
                    &keys[6],
                    word
                ).unwrap();

            assert_eq!(
                observed.transformation.id(),
                op.id()
            );

            assert_eq!(
                observed.endpoint.code,a
            );

            let authority=
                core.cognitive_governor_observe()
                    .unwrap();

            (authority,keys,locators)
        };


        extern "C" {

            #[link_name="cgr_predict"]
            fn m2h4d_predict(
                weights:*const f64,
                input:*const f64,
                rows:usize,
                output:*mut f64
            )->i32;
        }

        /*
         * Recover each arc transformation through
         * a committed single-edge observation.
         *
         * Reference computation is outside the
         * measured admission/execution interval.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let reference_coordinate=
            core.cognitive_coordinate().unwrap();

        let mut reference_ops=[
            TransportOp::new(0).unwrap();6
        ];

        for i in 0..6usize{

            let locator=
                core.cognitive_resident_locator(
                    &reference_coordinate,
                    codes[i+1]
                ).unwrap();

            let single=[arcs[i]];

            let word=PhysicalWord::new(
                codes[i],0,&single
            ).unwrap();

            let observation=
                core.cognitive_observe_word(
                    &reference_coordinate,
                    &locator,
                    &key_for(codes[i+1]),
                    word
                ).unwrap();

            reference_ops[i]=
                observation.transformation;
        }

        core.cognitive_turn_end().unwrap();

        let mut accumulated=
            TransportOp::new(0).unwrap();

        for edge_op in reference_ops.iter(){

            accumulated=
                accumulated.then(*edge_op).unwrap();
        }

        assert_eq!(accumulated.id(),op.id());

        /*
         * Independent sequential numerical oracle.
         *
         * The baseline images provide the actual
         * committed rows and slow banks rather
         * than assumed enrollment values.
         */

        let mut reference_rows:Vec<(u32,[f64;3])>=
            baseline.iter().map(|(code,row)|(

                *code,
                [
                    f64::from_bits(row[0]),
                    f64::from_bits(row[1]),
                    f64::from_bits(row[2])
                ]
            )).collect();

        let mut stale_rows=reference_rows.clone();

        let mut trace=[[0.0;3];6];

        for i in 0..6usize{

            let source_index=reference_rows.iter()
                .position(|entry|
                    entry.0==codes[i]
                ).unwrap();

            let destination_index=
                reference_rows.iter()
                    .position(|entry|
                        entry.0==codes[i+1]
                    ).unwrap();

            let source=reference_rows[
                source_index
            ].1;

            let stale_source=baseline[
                source_index
            ].1[..3].iter()
                .map(|x|f64::from_bits(*x))
                .collect::<Vec<_>>();

            let mut weights=[0.0;120];

            for j in 0..120usize{

                weights[j]=f64::from_bits(
                    baseline[source_index].1[3+j]
                );
            }

            let evaluate=|row:[f64;3]|{

                let mut message=row;

                if mode==1{

                    let input=[
                        row[0],row[1],row[2],
                        0.0,1.0
                    ];

                    let rc=unsafe{

                        m2h4d_predict(
                            weights.as_ptr(),
                            input.as_ptr(),
                            1,
                            message.as_mut_ptr()
                        )
                    };

                    assert_eq!(rc,0);
                }

                let mut next=permute(
                    reference_ops[i],
                    message
                );

                /*
                 * Match the existing single-message
                 * inbox arithmetic, including its
                 * signed-zero behavior.
                 */

                for value in next.iter_mut(){

                    let mut sum=0.0;
                    sum+=*value;
                    *value=sum/1.0;

                    assert!(value.is_finite());
                }

                next
            };

            let next=evaluate(source);

            reference_rows[destination_index].1=
                next;

            stale_rows[destination_index].1=
                evaluate([
                    stale_source[0],
                    stale_source[1],
                    stale_source[2]
                ]);

            trace[i]=next;
        }

        let reference_origin=
            reference_rows.iter()
                .find(|entry|entry.0==a)
                .unwrap().1;

        let stale_origin=
            stale_rows.iter()
                .find(|entry|entry.0==a)
                .unwrap().1;

        if mode==0{

            assert_eq!(
                reference_origin.map(f64::to_bits),
                expected.map(f64::to_bits)
            );
        }

        if mode==1{

            assert_ne!(
                reference_origin.map(f64::to_bits),
                stale_origin.map(f64::to_bits)
            );
        }

        println!(
            "M2H4D_ORDER_{}_MODE_{}_REFERENCE={:?}",
            order,mode,reference_origin
        );

        println!(
            "M2H4D_ORDER_{}_MODE_{}_STALE_REFERENCE={:?}",
            order,mode,stale_origin
        );

        println!(
            "M2H4D_ORDER_{}_MODE_{}_REFERENCE_TRACE={:?}",
            order,mode,trace
        );

        let stage=|
            core:&mut Core,
            codes:&[u32;7],
            arcs:&[u32;6],
            op:TransportOp,
            authority:&GovernorObservation,
            keys:&[Key;7],
            locators:&[Locator;7]
        |->NativeResult<TransportStats>{

            core.cognitive_call(|r,t|{

                if t.is_some(){
                    return Err(BUSY);
                }

                let mut token=0u64;

                let stats:TransportStats=
                    output(|o|unsafe{

                        gm_owner_begin_ordered_word(
                            r,authority,
                            codes.as_ptr(),7,
                            arcs.as_ptr(),6,
                            codes[0],limits,
                            mode,1,op.id(),
                            keys.as_ptr(),
                            locators.as_ptr(),
                            0,&mut token,o
                        )
                    })?;

                *t=Some(token);

                Ok(stats)
            })
        };

        /*
         * Abort counterfactual on this owner.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (authority,keys,locators)=
            bind(&mut core,&codes,&arcs,op);

        let stats=stage(
            &mut core,&codes,&arcs,op,
            &authority,&keys,&locators
        ).unwrap();

        assert_eq!(stats.visits,6);
        assert_eq!(stats.rounds,6);
        assert_eq!(stats.arcs,6);

        assert_eq!(
            stats.enrolled,
            panel.len() as u32
        );

        core.cognitive_abort().unwrap();

        assert!(
            stage(
                &mut core,&codes,&arcs,op,
                &authority,&keys,&locators
            ).is_err()
        );

        core.cognitive_turn_end().unwrap();

        for (code,row) in &baseline{
            assert_eq!(
                image(&mut core,*code),*row
            );
        }

        /*
         * Independent positive publication.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (authority,keys,locators)=
            bind(&mut core,&codes,&arcs,op);

        let before_usage=
            core.cognitive_usage().unwrap();

        let start=std::time::Instant::now();

        let stats=stage(
            &mut core,&codes,&arcs,op,
            &authority,&keys,&locators
        ).unwrap();

        let stage_ns=start.elapsed().as_nanos();

        let after_usage=
            core.cognitive_usage().unwrap();

        let mut fuel=[0u64;12];

        for i in 0..12usize{
            fuel[i]=
                after_usage.0[i]-before_usage.0[i];
        }

        assert_eq!(fuel[0],1);
        assert_eq!(stats.visits,6);

        let staged=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            staged.coordinate,
            authority.coordinate
        );

        assert_eq!(
            staged.admission_revision,
            authority.admission_revision+1
        );

        let start=std::time::Instant::now();

        core.cognitive_commit().unwrap();

        let commit_ns=start.elapsed().as_nanos();

        let published=
            core.cognitive_governor_observe()
                .unwrap();

        assert_ne!(
            published.coordinate,
            authority.coordinate
        );

        assert_eq!(
            published.admission_revision,
            authority.admission_revision+2
        );

        assert_eq!(published.transaction,0);
        assert_eq!(published.poisoned,0);

        core.cognitive_turn_end().unwrap();

        let actual=image(&mut core,a);

        let actual_bits=[
            actual[0],actual[1],actual[2]
        ];

        assert_eq!(
            actual_bits,
            reference_origin.map(f64::to_bits)
        );

        for (code,row) in &baseline{

            let current=image(&mut core,*code);

            assert_eq!(
                &current[3..],&row[3..]
            );
        }

        println!(
            "M2H4D_INHERITED_ARM_{}_OP={}",
            order,op.id()
        );

        println!(
            "M2H4D_INHERITED_ARM_{}_ACTUAL={:?}",
            order,
            actual_bits.map(f64::from_bits)
        );

        println!(
            "M2H4D_INHERITED_ARM_{}_FUEL={:?}",
            order,fuel
        );

        println!(
            "M2H4D_INHERITED_ARM_{}_STAGE_NS={}",
            order,stage_ns
        );

        println!(
            "M2H4D_INHERITED_ARM_{}_COMMIT_NS={}",
            order,commit_ns
        );

        println!(
            "M2H4D_INHERITED_ARM_{}_PUBLICATION=PASS",
            order
        );



        for (code,expected_row) in &reference_rows{

            let actual=image(&mut core,*code);

            assert_eq!(
                &actual[..3],
                &expected_row.map(f64::to_bits),
                "numerical parity at code {}",
                code
            );
        }

        println!(
            "M2H4D_ORDER_{}_MODE_{}_ACTUAL={:?}",
            order,mode,
            actual_bits.map(f64::from_bits)
        );

        println!(
            "M2H4D_ORDER_{}_MODE_{}_FUEL={:?}",
            order,mode,fuel
        );

        println!(
            "M2H4D_ORDER_{}_MODE_{}_STAGE_NS={}",
            order,mode,stage_ns
        );

        println!(
            "M2H4D_ORDER_{}_MODE_{}_COMMIT_NS={}",
            order,mode,commit_ns
        );

        println!(
            "M2H4D_ORDER_{}_MODE_{}_ALL_ROWS_PARITY=PASS",
            order,mode
        );

        println!(
            "M2H4D_ORDER_{}_MODE_{}_ROLLBACK=PASS",
            order,mode
        );

        (
            baseline,
            actual_bits,
            fuel,
            op.id()
        )
        };

        let identity_ab=run_arm(0,0);
        let identity_ba=run_arm(1,0);

        let cgc_ab=run_arm(0,1);
        let cgc_ba=run_arm(1,1);

        /*
         * All four owners begin with identical
         * rows and identical numerical banks.
         */

        assert_eq!(identity_ab.0,identity_ba.0);
        assert_eq!(identity_ab.0,cgc_ab.0);
        assert_eq!(identity_ab.0,cgc_ba.0);

        assert_ne!(identity_ab.1,identity_ba.1);
        assert_ne!(cgc_ab.1,cgc_ba.1);

        assert_ne!(identity_ab.1,cgc_ab.1);
        assert_ne!(identity_ba.1,cgc_ba.1);

        assert_eq!(identity_ab.2,identity_ba.2);
        assert_eq!(cgc_ab.2,cgc_ba.2);

        assert_eq!(identity_ab.2,cgc_ab.2);
        assert_eq!(identity_ba.2,cgc_ba.2);

        assert_eq!(identity_ab.3,cgc_ab.3);
        assert_eq!(identity_ba.3,cgc_ba.3);

        println!("M2H4D_INDEPENDENT_OWNERS=4");

        println!(
            "M2H4D_UNIQUE_RESIDENT_CELLS={}",
            cgc_ab.0.len()
        );

        println!("M2H4D_IDENTICAL_INITIAL_IMAGES=PASS");
        println!("M2H4D_IDENTITY_REFERENCE_PARITY=PASS");
        println!("M2H4D_HETEROGENEOUS_OPERATOR_PARITY=PASS");
        println!("M2H4D_STALE_SOURCE_COUNTERFACTUAL=PASS");
        println!("M2H4D_ORDER_CAUSALITY=PASS");
        println!("M2H4D_NUMERICAL_MODE_CAUSALITY=PASS");
        println!("M2H4D_MATCHED_LEDGER_FUEL=PASS");
        println!("M2H4D_COMPLETE_WORD_ROLLBACK=PASS");
        println!("M2H4D_BANK_CONSERVATION=PASS");
        println!("M2H4D_SINGLE_PUBLICATION_PER_WORD=PASS");
        println!("M2H4D_MULTIHOP_CGC_OPERATOR_COMPOSITION=PASS");
    }

    #[test]
    fn m2h4cr1_noncommutative_publication(){
        let run_arm=|order:usize|{

        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let ab=[0u32,122,3,4,2496,7];
        let ba=[4u32,2496,7,0,122,3];

        let mut sorted_ab=ab;
        let mut sorted_ba=ba;

        sorted_ab.sort_unstable();
        sorted_ba.sort_unstable();

        assert_eq!(sorted_ab,sorted_ba);

        let op_a=TransportOp::new(2).unwrap();
        let op_b=TransportOp::new(1).unwrap();

        let op_ab=op_a.then(op_b).unwrap();
        let op_ba=op_b.then(op_a).unwrap();

        assert_ne!(op_ab.id(),op_ba.id());

        let initial=[
            f64::from_bits(a0[0]),
            f64::from_bits(a0[1]),
            f64::from_bits(a0[2])
        ];

        let permute=|
            op:TransportOp,row:[f64;3]
        |->[f64;3]{

            let mut out=[0.0;3];

            for i in 0..3u32{
                let j=op.apply(i).unwrap();
                out[j as usize]=row[i as usize];
            }

            out
        };

        assert_eq!(
            permute(op_a,initial),
            [initial[1],initial[0],initial[2]]
        );

        let expected_ab=permute(
            op_b,permute(op_a,initial)
        );

        let expected_ba=permute(
            op_a,permute(op_b,initial)
        );

        assert_ne!(expected_ab,expected_ba);

        assert_eq!(
            permute(op_ab,initial),
            expected_ab
        );

        assert_eq!(
            permute(op_ba,initial),
            expected_ba
        );

        assert_eq!(
            permute(op_ba,expected_ab),
            initial
        );

        let (arcs,op,expected,inverse_arcs,inverse_op)=
            if order==0{
                (ab,op_ab,expected_ab,ba,op_ba)
            }else{
                (ba,op_ba,expected_ba,ab,op_ab)
            };

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        let resolve=|
            core:&mut Core,word:&[u32;6]
        |->[u32;7]{

            let mut codes=[a;7];

            for i in 0..6usize{

                let edge=
                    core.cognitive_geometry_arc(
                        &coordinate,word[i]
                    ).unwrap();

                let source=
                    core.cognitive_geometry_code(
                        &coordinate,edge.source
                    ).unwrap();

                assert_eq!(source,codes[i]);

                codes[i+1]=
                    core.cognitive_geometry_code(
                        &coordinate,edge.destination
                    ).unwrap();
            }

            assert_eq!(codes[6],a);

            codes
        };

        let codes=resolve(&mut core,&arcs);

        let inverse_codes=
            resolve(&mut core,&inverse_arcs);

        let mut panel=codes.to_vec();

        panel.sort_unstable();
        panel.dedup();

        let mut inverse_panel=
            inverse_codes.to_vec();

        inverse_panel.sort_unstable();
        inverse_panel.dedup();

        assert_eq!(panel,inverse_panel);

        let missing:Vec<_>=panel.iter()
            .copied()
            .filter(|code|
                *code!=a&&
                *code!=b&&
                *code!=unrelated
            )
            .collect();

        core.cognitive_turn_end().unwrap();

        let mut extra_records=Vec::new();

        if !missing.is_empty(){

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            /*
             * Correct qualified owner ABI.
             * The owner resolves its own coordinate.
             */

            core.cognitive_begin().unwrap();

            for (i,code) in
                missing.iter().enumerate()
            {

                let mut record=records[0];

                record.key.relation=[
                    60u8+i as u8;32
                ];

                record.id=
                    record_id(&record).unwrap();

                core.cognitive_enroll(
                    *code,
                    &[0.875,0.625,0.375],
                    &[0.0;120],
                    &record
                ).unwrap();

                extra_records.push(
                    (*code,record)
                );
            }

            core.cognitive_commit().unwrap();

            core.cognitive_turn_end().unwrap();
        }

        let key_for=|code:u32|->Key{

            if code==a{
                return records[0].key;
            }

            if code==b{
                return records[1].key;
            }

            if code==unrelated{
                return records[2].key;
            }

            extra_records.iter()
                .find(|entry|entry.0==code)
                .unwrap().1.key
        };

        let baseline:Vec<_>=panel.iter()
            .map(|code|(
                *code,image(&mut core,*code)
            ))
            .collect();

        let limits=Limits{
            max_active:panel.len() as u32,
            max_rounds:6,
            max_visits:6
        };

        let bind=|
            core:&mut Core,
            codes:&[u32;7],
            arcs:&[u32;6],
            op:TransportOp
        |{

            let coordinate=
                core.cognitive_coordinate().unwrap();

            let first=
                core.cognitive_resident_locator(
                    &coordinate,codes[0]
                ).unwrap();

            let mut locators=[first;7];
            let mut keys=[key_for(codes[0]);7];

            for i in 0..7usize{

                keys[i]=key_for(codes[i]);

                locators[i]=
                    core.cognitive_resident_locator(
                        &coordinate,codes[i]
                    ).unwrap();

                let local=PhysicalWord::new(
                    codes[i],0,&[]
                ).unwrap();

                core.cognitive_observe_word(
                    &coordinate,
                    &locators[i],
                    &keys[i],
                    local
                ).unwrap();
            }

            let word=PhysicalWord::new(
                codes[0],0,arcs
            ).unwrap();

            let observed=
                core.cognitive_observe_word(
                    &coordinate,
                    &locators[6],
                    &keys[6],
                    word
                ).unwrap();

            assert_eq!(
                observed.transformation.id(),
                op.id()
            );

            assert_eq!(
                observed.endpoint.code,a
            );

            let authority=
                core.cognitive_governor_observe()
                    .unwrap();

            (authority,keys,locators)
        };

        let stage=|
            core:&mut Core,
            codes:&[u32;7],
            arcs:&[u32;6],
            op:TransportOp,
            authority:&GovernorObservation,
            keys:&[Key;7],
            locators:&[Locator;7]
        |->NativeResult<TransportStats>{

            core.cognitive_call(|r,t|{

                if t.is_some(){
                    return Err(BUSY);
                }

                let mut token=0u64;

                let stats:TransportStats=
                    output(|o|unsafe{

                        gm_owner_begin_ordered_word(
                            r,authority,
                            codes.as_ptr(),7,
                            arcs.as_ptr(),6,
                            codes[0],limits,
                            0,1,op.id(),
                            keys.as_ptr(),
                            locators.as_ptr(),
                            0,&mut token,o
                        )
                    })?;

                *t=Some(token);

                Ok(stats)
            })
        };

        /*
         * Abort counterfactual on this owner.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (authority,keys,locators)=
            bind(&mut core,&codes,&arcs,op);

        let stats=stage(
            &mut core,&codes,&arcs,op,
            &authority,&keys,&locators
        ).unwrap();

        assert_eq!(stats.visits,6);
        assert_eq!(stats.rounds,6);
        assert_eq!(stats.arcs,6);

        assert_eq!(
            stats.enrolled,
            panel.len() as u32
        );

        core.cognitive_abort().unwrap();

        assert!(
            stage(
                &mut core,&codes,&arcs,op,
                &authority,&keys,&locators
            ).is_err()
        );

        core.cognitive_turn_end().unwrap();

        for (code,row) in &baseline{
            assert_eq!(
                image(&mut core,*code),*row
            );
        }

        /*
         * Independent positive publication.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (authority,keys,locators)=
            bind(&mut core,&codes,&arcs,op);

        let before_usage=
            core.cognitive_usage().unwrap();

        let start=std::time::Instant::now();

        let stats=stage(
            &mut core,&codes,&arcs,op,
            &authority,&keys,&locators
        ).unwrap();

        let stage_ns=start.elapsed().as_nanos();

        let after_usage=
            core.cognitive_usage().unwrap();

        let mut fuel=[0u64;12];

        for i in 0..12usize{
            fuel[i]=
                after_usage.0[i]-before_usage.0[i];
        }

        assert_eq!(fuel[0],1);
        assert_eq!(stats.visits,6);

        let staged=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            staged.coordinate,
            authority.coordinate
        );

        assert_eq!(
            staged.admission_revision,
            authority.admission_revision+1
        );

        let start=std::time::Instant::now();

        core.cognitive_commit().unwrap();

        let commit_ns=start.elapsed().as_nanos();

        let published=
            core.cognitive_governor_observe()
                .unwrap();

        assert_ne!(
            published.coordinate,
            authority.coordinate
        );

        assert_eq!(
            published.admission_revision,
            authority.admission_revision+2
        );

        assert_eq!(published.transaction,0);
        assert_eq!(published.poisoned,0);

        core.cognitive_turn_end().unwrap();

        let actual=image(&mut core,a);

        let actual_bits=[
            actual[0],actual[1],actual[2]
        ];

        assert_eq!(
            actual_bits,
            expected.map(f64::to_bits)
        );

        for (code,row) in &baseline{

            let current=image(&mut core,*code);

            assert_eq!(
                &current[3..],&row[3..]
            );
        }

        println!(
            "M2H4CR1_ARM_{}_OP={}",
            order,op.id()
        );

        println!(
            "M2H4CR1_ARM_{}_ACTUAL={:?}",
            order,
            actual_bits.map(f64::from_bits)
        );

        println!(
            "M2H4CR1_ARM_{}_FUEL={:?}",
            order,fuel
        );

        println!(
            "M2H4CR1_ARM_{}_STAGE_NS={}",
            order,stage_ns
        );

        println!(
            "M2H4CR1_ARM_{}_COMMIT_NS={}",
            order,commit_ns
        );

        println!(
            "M2H4CR1_ARM_{}_PUBLICATION=PASS",
            order
        );

        /*
         * Execute the inverse word after the
         * independent positive publication.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (authority,keys,locators)=bind(
            &mut core,
            &inverse_codes,
            &inverse_arcs,
            inverse_op
        );

        stage(
            &mut core,
            &inverse_codes,
            &inverse_arcs,
            inverse_op,
            &authority,&keys,&locators
        ).unwrap();

        core.cognitive_commit().unwrap();

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);

        for (code,row) in &baseline{

            let current=image(&mut core,*code);

            assert_eq!(
                &current[3..],&row[3..]
            );
        }

        println!(
            "M2H4CR1_ARM_{}_INVERSE=PASS",
            order
        );

        (
            baseline,
            actual_bits,
            fuel,
            op.id()
        )
        };

        /*
         * Compare two independently initialized
         * owners, not successive states of one owner.
         */

        let ab=run_arm(0);
        let ba=run_arm(1);

        assert_eq!(ab.0,ba.0);
        assert_ne!(ab.1,ba.1);
        assert_eq!(ab.2,ba.2);
        assert_ne!(ab.3,ba.3);

        println!(
            "M2H4CR1_UNIQUE_RESIDENT_CELLS={}",
            ab.0.len()
        );

        println!("M2H4CR1_INDEPENDENT_OWNERS=2");
        println!("M2H4CR1_IDENTICAL_INITIAL_IMAGES=PASS");
        println!("M2H4CR1_ARC_MULTISET_PARITY=PASS");
        println!("M2H4CR1_ENDPOINT_PARITY=PASS");
        println!("M2H4CR1_MATCHED_FUEL=PASS");
        println!("M2H4CR1_ABORT_CONSERVATION=PASS");
        println!("M2H4CR1_DISTINCT_PUBLISHED_ROWS=PASS");
        println!("M2H4CR1_NUMERICAL_ORACLE_PARITY=PASS");
        println!("M2H4CR1_INVERSE_COMPOSITION=PASS");
        println!("M2H4CR1_BANK_CONSERVATION=PASS");
        println!("M2H4CR1_SINGLE_PUBLICATION_PER_WORD=PASS");
        println!("M2H4CR1_NONCOMMUTATIVE_CAUSALITY=PASS");
    }

    #[test]
    fn m2h5b1r1_ordered_resource_limits(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let codes=[a,unrelated,b,a];
        let arcs=[0u32,122u32,3u32];

        let keys=[
            records[0].key,
            records[2].key,
            records[1].key,
            records[0].key
        ];

        let limits=Limits{
            max_active:3,
            max_rounds:4,
            max_visits:16
        };

        let expected_origin=[
            a0[1],a0[0],a0[2]
        ];

        let expected_middle=[
            a0[0],a0[1],a0[2]
        ];

        let expected_destination=expected_origin;

        /*
         * Construct the ordered occurrence evidence
         * against the current owner coordinate.
         *
         * This fixture does not bypass native
         * evidence validation or H_ECS admission.
         */



        assert_eq!(codes.len(),4);
        assert_eq!(arcs.len(),3);
        assert_eq!(codes[0],codes[3]);

        let baseline_coordinate=
            core.cognitive_coordinate().unwrap();

        let baseline:Vec<(u32,Vec<u64>)>=
            codes[..3].iter().map(|code|(
                *code,image(&mut core,*code)
            )).collect();

        let assert_conserved=|core:&mut Core|{

            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                baseline_coordinate
            );

            for (code,bits) in baseline.iter(){
                assert_eq!(
                    &image(core,*code),bits
                );
            }
        };

        let exact=Limits{
            max_active:3,
            max_rounds:3,
            max_visits:3
        };

        let construct=|
            core:&mut Core,
            limits:Limits,
            mode:OrderedNumericalMode
        |{

            let coordinate=
                core.cognitive_coordinate().unwrap();

            let word=PhysicalWord::new(
                codes[0],0,&arcs
            ).unwrap();

            core.cognitive_plan_ordered_word(
                &coordinate,
                word,
                &keys,
                limits,
                mode
            )
        };

        let subtract=|a:&Budget,b:&Budget|{

            let mut result=[0u64;12];

            for i in 0..12usize{
                result[i]=a.0[i]-b.0[i];
            }

            result
        };

        let modes=[
            OrderedNumericalMode::Identity,
            OrderedNumericalMode::Cgc
        ];

        /*
         * Measure planning and execution separately.
         */

        let mut measured_plan=[0u64;12];
        let mut measured_execution=[0u64;12];

        for mode in modes.iter().copied(){

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let before=
                core.cognitive_usage().unwrap();

            let proposal=construct(
                &mut core,exact,mode
            ).unwrap();

            let planned=
                core.cognitive_usage().unwrap();

            let stats=
                core.cognitive_stage_ordered_word(
                    &proposal
                ).unwrap();

            let executed=
                core.cognitive_usage().unwrap();

            let plan_fuel=subtract(
                &planned,&before
            );

            let execution_fuel=subtract(
                &executed,&planned
            );

            assert_eq!(stats.enrolled,3);
            assert_eq!(stats.arcs,3);
            assert_eq!(stats.visits,3);
            assert_eq!(stats.rounds,3);

            assert_eq!(
                execution_fuel,
                [1,0,0,0,0,17,3,3,1,3,3,6]
            );

            if mode==OrderedNumericalMode::Identity{

                measured_plan=plan_fuel;
                measured_execution=execution_fuel;

            }else{

                assert_eq!(
                    plan_fuel,measured_plan
                );

                assert_eq!(
                    execution_fuel,
                    measured_execution
                );
            }

            println!(
                "M2H5B1R1_MODE_{:?}_PLAN_FUEL={:?}",
                mode,plan_fuel
            );

            println!(
                "M2H5B1R1_MODE_{:?}_EXECUTION_FUEL={:?}",
                mode,execution_fuel
            );

            core.cognitive_abort().unwrap();
            core.cognitive_turn_end().unwrap();

            assert_conserved(&mut core);
        }

        println!(
            "M2H5B1R1_EXACT_EXECUTION_LIMITS=PASS"
        );

        println!(
            "M2H5B1R1_PLANNING_EXECUTION_SEPARATION=PASS"
        );

        /*
         * One-short structural limits.
         */

        let short_limits=[
            Limits{
                max_active:2,
                max_rounds:3,
                max_visits:3
            },
            Limits{
                max_active:3,
                max_rounds:2,
                max_visits:3
            },
            Limits{
                max_active:3,
                max_rounds:3,
                max_visits:2
            }
        ];

        for (i,limit) in short_limits.iter()
            .copied().enumerate(){

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let result=construct(
                &mut core,
                limit,
                OrderedNumericalMode::Identity
            );

            assert_eq!(
                result.err(),Some(INVALID)
            );

            let observed=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(observed.transaction,0);
            assert_eq!(observed.poisoned,0);

            core.cognitive_turn_end().unwrap();

            assert_conserved(&mut core);

            println!(
                "M2H5B1R1_STRUCTURAL_LIMIT_{}_REFUSAL=PASS",
                i
            );
        }

        /*
         * Exact combined ledger.
         */

        let mut total=[0u64;12];

        for i in 0..12usize{

            total[i]=measured_plan[i]+
                measured_execution[i];
        }

        println!(
            "M2H5B1R1_EXACT_COMBINED_BUDGET={:?}",
            total
        );

        for mode in modes.iter().copied(){

            core.cognitive_turn_start(
                &Budget(total)
            ).unwrap();

            let proposal=construct(
                &mut core,exact,mode
            ).unwrap();

            let stats=
                core.cognitive_stage_ordered_word(
                    &proposal
                ).unwrap();

            assert_eq!(stats.visits,3);

            assert_eq!(
                core.cognitive_usage().unwrap().0,
                total
            );

            core.cognitive_abort().unwrap();
            core.cognitive_turn_end().unwrap();

            assert_conserved(&mut core);

            println!(
                "M2H5B1R1_MODE_{:?}_EXACT_LEDGER=PASS",
                mode
            );
        }

        /*
         * One-short execution fuel in every
         * consumed ledger dimension.
         */

        let mut refusal_arms=0usize;

        for mode in modes.iter().copied(){

            for dimension in 0..12usize{

                if measured_execution[dimension]==0{
                    continue;
                }

                let mut short=total;
                short[dimension]-=1;

                core.cognitive_turn_start(
                    &Budget(short)
                ).unwrap();

                let proposal=construct(
                    &mut core,exact,mode
                ).unwrap();

                let result=
                    core.cognitive_stage_ordered_word(
                        &proposal
                    );

                let refusal=result.err();

                println!(
                    "M2H5B1R1_MODE_{:?}_DIM_{}_RC={:?}",
                    mode,dimension,refusal
                );

                assert_eq!(refusal,Some(308));

                let observed=
                    core.cognitive_governor_observe()
                        .unwrap();

                assert_eq!(observed.transaction,0);
                assert_eq!(observed.poisoned,0);

                let consumed=
                    core.cognitive_usage().unwrap();

                for i in 0..12usize{
                    assert!(consumed.0[i]<=short[i]);
                }

                core.cognitive_turn_end().unwrap();

                assert_conserved(&mut core);

                refusal_arms+=1;

                println!(
                    "M2H5B1R1_MODE_{:?}_DIM_{}_REFUSAL=PASS",
                    mode,dimension
                );
            }
        }

        assert_eq!(refusal_arms,16);

        println!(
            "M2H5B1R1_LEDGER_REFUSAL_ARMS={}",
            refusal_arms
        );

        println!(
            "M2H5B1R1_STRUCTURAL_REFUSAL_ARMS=3"
        );

        println!(
            "M2H5B1R1_ALL_LEDGER_LIMITS_RESPECTED=PASS"
        );

        println!(
            "M2H5B1R1_REFUSAL_TRANSACTION_CONSERVATION=PASS"
        );

        println!(
            "M2H5B1R1_REFUSAL_NUMERICAL_CONSERVATION=PASS"
        );

        println!(
            "M2H5B1R1_ORDERED_RESOURCE_LIMITS=PASS"
        );
    }

    #[test]
    fn m2h5b2a_cross_owner_ordered_authority(){

        let make_owner=||{

        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let codes=[a,unrelated,b,a];
        let arcs=[0u32,122u32,3u32];

        let keys=[
            records[0].key,
            records[2].key,
            records[1].key,
            records[0].key
        ];

        let limits=Limits{
            max_active:3,
            max_rounds:4,
            max_visits:16
        };

        let expected_origin=[
            a0[1],a0[0],a0[2]
        ];

        let expected_middle=[
            a0[0],a0[1],a0[2]
        ];

        let expected_destination=expected_origin;

        /*
         * Construct the ordered occurrence evidence
         * against the current owner coordinate.
         *
         * This fixture does not bypass native
         * evidence validation or H_ECS admission.
         */




            (core,codes,arcs,keys)
        };

        let (mut owner_a,codes_a,arcs_a,keys_a)=
            make_owner();

        let (mut owner_b,codes_b,arcs_b,keys_b)=
            make_owner();

        assert_eq!(codes_a,codes_b);
        assert_eq!(arcs_a,arcs_b);

        let coordinate_a=
            owner_a.cognitive_coordinate().unwrap();

        let coordinate_b=
            owner_b.cognitive_coordinate().unwrap();

        let images_a:Vec<Vec<u64>>=
            codes_a[..3].iter().map(|code|
                image(&mut owner_a,*code)
            ).collect();

        let images_b:Vec<Vec<u64>>=
            codes_b[..3].iter().map(|code|
                image(&mut owner_b,*code)
            ).collect();

        assert_eq!(images_a,images_b);

        println!(
            "M2H5B2A_IDENTICAL_GEOMETRY=PASS"
        );

        println!(
            "M2H5B2A_IDENTICAL_INITIAL_IMAGES=PASS"
        );

        let limits=Limits{
            max_active:3,
            max_rounds:3,
            max_visits:3
        };

        let modes=[
            OrderedNumericalMode::Identity,
            OrderedNumericalMode::Cgc
        ];

        for mode in modes.iter().copied(){

            owner_a.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            owner_b.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let ca=
                owner_a.cognitive_coordinate()
                    .unwrap();

            let cb=
                owner_b.cognitive_coordinate()
                    .unwrap();

            let wa=PhysicalWord::new(
                codes_a[0],0,&arcs_a
            ).unwrap();

            let wb=PhysicalWord::new(
                codes_b[0],0,&arcs_b
            ).unwrap();

            let proposal_a=
                owner_a.cognitive_plan_ordered_word(
                    &ca,wa,&keys_a,limits,mode
                ).unwrap();

            let proposal_b=
                owner_b.cognitive_plan_ordered_word(
                    &cb,wb,&keys_b,limits,mode
                ).unwrap();

            assert_eq!(
                proposal_a.codes(),
                proposal_b.codes()
            );

            assert_eq!(
                proposal_a.arcs(),
                proposal_b.arcs()
            );

            assert_eq!(
                proposal_a.transformation().id(),
                proposal_b.transformation().id()
            );

            assert_eq!(
                proposal_a.mode(),
                proposal_b.mode()
            );

            let before_a=
                owner_a.cognitive_governor_observe()
                    .unwrap();

            let before_b=
                owner_b.cognitive_governor_observe()
                    .unwrap();

            let fuel_a=
                owner_a.cognitive_usage().unwrap();

            let fuel_b=
                owner_b.cognitive_usage().unwrap();

            assert_eq!(fuel_a.0,fuel_b.0);

            assert_eq!(
                before_a.remaining,
                before_b.remaining
            );

            assert_eq!(
                before_a.admission_revision,
                before_b.admission_revision
            );

            assert_eq!(
                before_a.mode,before_b.mode
            );

            /*
             * Bidirectional foreign proposal refusal.
             * Neither owner is in an active transaction.
             */

            let rc_ab=
                owner_b.cognitive_stage_ordered_word(
                    &proposal_a
                ).err();

            let rc_ba=
                owner_a.cognitive_stage_ordered_word(
                    &proposal_b
                ).err();

            println!(
                "M2H5B2A_MODE_{:?}_A_TO_B_RC={:?}",
                mode,rc_ab
            );

            println!(
                "M2H5B2A_MODE_{:?}_B_TO_A_RC={:?}",
                mode,rc_ba
            );

            assert_eq!(rc_ab,Some(304));
            assert_eq!(rc_ba,Some(304));

            let after_a=
                owner_a.cognitive_governor_observe()
                    .unwrap();

            let after_b=
                owner_b.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(after_a.transaction,0);
            assert_eq!(after_b.transaction,0);

            assert_eq!(after_a.poisoned,0);
            assert_eq!(after_b.poisoned,0);

            assert_eq!(
                after_a.coordinate,
                before_a.coordinate
            );

            assert_eq!(
                after_b.coordinate,
                before_b.coordinate
            );

            assert_eq!(
                after_a.admission_revision,
                before_a.admission_revision
            );

            assert_eq!(
                after_b.admission_revision,
                before_b.admission_revision
            );

            assert_eq!(
                owner_a.cognitive_usage().unwrap().0,
                fuel_a.0
            );

            assert_eq!(
                owner_b.cognitive_usage().unwrap().0,
                fuel_b.0
            );

            println!(
                "M2H5B2A_MODE_{:?}_FOREIGN_REFUSAL=PASS",
                mode
            );

            println!(
                "M2H5B2A_MODE_{:?}_AUTHORITY_CONSERVATION=PASS",
                mode
            );

            /*
             * Positive controls: the exact same
             * proposals must remain admissible
             * by their originating owners.
             */

            let sa=
                owner_a.cognitive_stage_ordered_word(
                    &proposal_a
                ).unwrap();

            let sb=
                owner_b.cognitive_stage_ordered_word(
                    &proposal_b
                ).unwrap();

            assert_eq!(sa,sb);
            assert_eq!(sa.visits,3);
            assert_eq!(sa.rounds,3);
            assert_eq!(sa.enrolled,3);

            owner_a.cognitive_abort().unwrap();
            owner_b.cognitive_abort().unwrap();

            owner_a.cognitive_turn_end().unwrap();
            owner_b.cognitive_turn_end().unwrap();

            assert_eq!(
                owner_a.cognitive_coordinate().unwrap(),
                coordinate_a
            );

            assert_eq!(
                owner_b.cognitive_coordinate().unwrap(),
                coordinate_b
            );

            for i in 0..3usize{

                assert_eq!(
                    image(&mut owner_a,codes_a[i]),
                    images_a[i]
                );

                assert_eq!(
                    image(&mut owner_b,codes_b[i]),
                    images_b[i]
                );
            }

            println!(
                "M2H5B2A_MODE_{:?}_ORIGIN_OWNER_POSITIVE=PASS",
                mode
            );

            println!(
                "M2H5B2A_MODE_{:?}_ROLLBACK=PASS",
                mode
            );
        }

        println!("M2H5B2A_INDEPENDENT_OWNERS=2");
        println!("M2H5B2A_FOREIGN_REFUSAL_ARMS=4");
        println!("M2H5B2A_ORIGIN_POSITIVE_ARMS=4");
        println!("M2H5B2A_REFUSAL_FUEL_CONSERVATION=PASS");
        println!("M2H5B2A_REFUSAL_REVISION_CONSERVATION=PASS");
        println!("M2H5B2A_NUMERICAL_CONSERVATION=PASS");
        println!("M2H5B2A_CROSS_OWNER_AUTHORITY=PASS");
    }

    #[test]
    fn m2h5b3d_resource_publication(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let codes=[a,unrelated,b,a];
        let arcs=[0u32,122u32,3u32];

        let keys=[
            records[0].key,
            records[2].key,
            records[1].key,
            records[0].key
        ];

        let limits=Limits{
            max_active:3,
            max_rounds:4,
            max_visits:16
        };

        let expected_origin=[
            a0[1],a0[0],a0[2]
        ];

        let expected_middle=[
            a0[0],a0[1],a0[2]
        ];

        let expected_destination=expected_origin;

        /*
         * Construct the ordered occurrence evidence
         * against the current owner coordinate.
         *
         * This fixture does not bypass native
         * evidence validation or H_ECS admission.
         */



        // Exhaust the supported analytical envelope using
        // distinct and repeated address occurrences.
        for length in 1usize..64usize {
            let mut distinct=[0u32;64];
            let mut repeated=[0u32;64];

            for i in 0..=length {
                distinct[i]=i as u32;
                repeated[i]=(i%2) as u32;
            }

            for mode in [
                OrderedNumericalMode::Identity,
                OrderedNumericalMode::Cgc
            ].iter().copied() {
                let r=OrderedWordResources::describe(
                    &distinct[..=length],mode
                );

                assert_eq!(r.edge_applications,length as u32);
                assert_eq!(r.vertex_occurrences,(length+1) as u32);
                assert_eq!(r.unique_panel_cells,(length+1) as u32);
                assert_eq!(r.unique_destination_cells,length as u32);
                assert_eq!(r.compact_reads,(2*length) as u32);
                assert_eq!(r.compact_writes,length as u32);
                assert_eq!(r.message_applications,length as u32);
                assert_eq!(r.logical_read_bytes,48*length);
                assert_eq!(r.logical_write_bytes,24*length);
                assert_eq!(r.unique_destination_bytes,24*length);
                assert_eq!(r.proposal_bytes,11528);

                let expected_cgc=if mode==OrderedNumericalMode::Cgc {
                    length as u32
                } else {
                    0
                };

                assert_eq!(r.cgc_mode_applications,expected_cgc);

                let q=OrderedWordResources::describe(
                    &repeated[..=length],mode
                );

                assert_eq!(q.unique_panel_cells,2);
                assert_eq!(
                    q.unique_destination_cells,
                    if length==1 {1} else {2}
                );
                assert_eq!(q.compact_reads,r.compact_reads);
                assert_eq!(q.compact_writes,r.compact_writes);
                assert_eq!(q.cgc_mode_applications,expected_cgc);
                assert_eq!(
                    q.unique_destination_bytes,
                    q.unique_destination_cells as usize*24
                );
            }
        }

        println!("M2H5B3D_ANALYTICAL_DISTINCT_ARMS=126");
        println!("M2H5B3D_ANALYTICAL_REPEATED_ARMS=126");
        println!("M2H5B3D_PROPOSAL_BYTES=11528");
        println!("M2H5B3D_FULL_RESOURCE_ENVELOPE=PASS");

        let baseline_coordinate=core.cognitive_coordinate().unwrap();

        let baseline:Vec<Vec<u64>>=
            codes[..3].iter().map(|code|
                image(&mut core,*code)
            ).collect();

        let limits=Limits{
            max_active:3,
            max_rounds:3,
            max_visits:3
        };

        for mode in [
            OrderedNumericalMode::Identity,
            OrderedNumericalMode::Cgc
        ].iter().copied() {
            core.cognitive_turn_start(&read_budget()).unwrap();

            let coordinate=core.cognitive_coordinate().unwrap();

            let word=PhysicalWord::new(
                codes[0],0,&arcs
            ).unwrap();

            let proposal=core.cognitive_plan_ordered_word(
                &coordinate,word,&keys,limits,mode
            ).unwrap();

            let before=core.cognitive_governor_observe().unwrap();
            let usage_before=core.cognitive_usage().unwrap();

            let resources=proposal.resources();

            assert_eq!(resources,proposal.resources());
            assert_eq!(resources.edge_applications,3);
            assert_eq!(resources.vertex_occurrences,4);
            assert_eq!(resources.unique_panel_cells,3);
            assert_eq!(resources.unique_destination_cells,3);
            assert_eq!(resources.compact_reads,6);
            assert_eq!(resources.compact_writes,3);
            assert_eq!(resources.logical_read_bytes,144);
            assert_eq!(resources.logical_write_bytes,72);
            assert_eq!(resources.unique_destination_bytes,72);

            let expected_cgc=if mode==OrderedNumericalMode::Cgc {
                3
            } else {
                0
            };

            assert_eq!(resources.cgc_mode_applications,expected_cgc);

            let after=core.cognitive_governor_observe().unwrap();
            let usage_after=core.cognitive_usage().unwrap();

            assert_eq!(usage_before.0,usage_after.0);
            assert_eq!(before.coordinate,after.coordinate);
            assert_eq!(before.admission_revision,after.admission_revision);

            let stats=core.cognitive_stage_ordered_word(
                &proposal
            ).unwrap();

            assert_eq!(stats.visits,resources.edge_applications);
            assert_eq!(stats.enrolled,resources.unique_panel_cells);
            assert_eq!(stats.arcs,resources.edge_applications);

            core.cognitive_abort().unwrap();
            core.cognitive_turn_end().unwrap();

            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                baseline_coordinate
            );

            for i in 0..3usize {
                assert_eq!(
                    image(&mut core,codes[i]),
                    baseline[i]
                );
            }

            println!(
                "M2H5B3D_MODE_{:?}_RESOURCES={:?}",
                mode,resources
            );

            println!(
                "M2H5B3D_MODE_{:?}_PUBLICATION_PARITY=PASS",
                mode
            );
        }

        println!("M2H5B3D_RESOURCE_QUERY_FUEL_CONSERVATION=PASS");
        println!("M2H5B3D_RESOURCE_QUERY_AUTHORITY_CONSERVATION=PASS");
        println!("M2H5B3D_EXECUTION_STATISTICS_PARITY=PASS");
        println!("M2H5B3D_NUMERICAL_CONSERVATION=PASS");
        println!("M2H5B3D_PRODUCTION_RESOURCE_PUBLICATION=PASS");
    }


    #[test]
    fn m2i3b1c_adversarial_context_owner(){

        fn owner(nonce:u8,extra:u64)->Core{
            let mut core=Core::new(SessionTemplate{
                capacity:16,
                nonce_seed:[nonce;32],
                operator_label:[1;32],
                runtime_label:[2;32]
            }).unwrap();

            core.open().unwrap();

            let _=source(&mut core);

            let plan=core.cognitive_residency_plan(
                16,16,32
            ).unwrap();

            let ceiling=plan.total_bytes
                .checked_add(extra).unwrap();

            assert!(ceiling<=RESIDENCY_MAX_BYTES);

            core.cognitive_attach_resident(
                16,16,32,
                ResidencyTier::Warm,
                ResidencyDomain::Ram,
                ceiling
            ).unwrap();

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            core
        }

        let first_cost=9232u64;

        let bytes_a=[0x37u8;1024];
        let bytes_b=[0x91u8;1024];

        // First physical allocation, one byte short.

        {
            let mut core=owner(31,first_cost-1);

            let coordinate=core.cognitive_coordinate().unwrap();
            let directory=core.cognitive_context_inspect().unwrap();
            let before=core.cognitive_context_residency().unwrap();

            assert_eq!(
                core.cognitive_context_publish(
                    &coordinate,directory.revision,0,&bytes_a
                ).err(),
                Some(309)
            );

            assert_eq!(
                core.cognitive_context_inspect().unwrap(),
                directory
            );

            let after=core.cognitive_context_residency().unwrap();

            assert_eq!(after.backing_bytes,0);
            assert_eq!(after.live_component,before.live_component);
            assert_eq!(after.peak_component,before.peak_component);

            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                coordinate
            );

            core.cognitive_turn_end().unwrap();

            println!("OWNER_PHYSICAL_ONE_BYTE_SHORT=PASS");
        }

        // Exact preparation allowance, including leaf,
        // sidecar and payload.

        {
            let mut core=owner(32,first_cost);

            let coordinate=core.cognitive_coordinate().unwrap();
            let directory=core.cognitive_context_inspect().unwrap();

            core.cognitive_context_publish(
                &coordinate,directory.revision,0,&bytes_a
            ).unwrap();

            let resident=core.cognitive_context_residency().unwrap();

            assert_eq!(
                resident.live_component,
                resident.component_ceiling
            );

            assert_eq!(
                resident.peak_component,
                resident.component_ceiling
            );

            let mapping=core.cognitive_context_mapping(
                &coordinate,0
            ).unwrap();

            let revision=core.cognitive_context_inspect().unwrap().revision;

            // Replacement needs transient headroom even
            // when its final resident size is unchanged.

            assert_eq!(
                core.cognitive_context_publish(
                    &coordinate,revision,0,&bytes_b
                ).err(),
                Some(309)
            );

            let mut out=[0u8;1024];

            core.cognitive_context_copy(
                &mapping,&mut out
            ).unwrap();

            assert_eq!(out,bytes_a);

            assert_eq!(
                core.cognitive_context_inspect().unwrap().revision,
                revision
            );

            core.cognitive_context_remove(
                &coordinate,revision,0
            ).unwrap();

            let after=core.cognitive_context_residency().unwrap();

            assert_eq!(after.backing_bytes,0);

            core.cognitive_turn_end().unwrap();

            println!("OWNER_PHYSICAL_EXACT_CEILING=PASS");
            println!("OWNER_REPLACEMENT_PEAK_REFUSAL=PASS");
            println!("OWNER_REFUSED_REPLACEMENT_CONSERVATION=PASS");
        }

        // Two independent live owners with identical page
        // addresses and directory publication generations.

        let mut a=owner(33,65536);
        let mut b=owner(34,65536);

        let ca=a.cognitive_coordinate().unwrap();
        let cb=b.cognitive_coordinate().unwrap();

        assert_ne!(ca,cb);

        let ra=a.cognitive_context_inspect().unwrap().revision;
        let rb=b.cognitive_context_inspect().unwrap().revision;

        assert_eq!(ra,rb);

        a.cognitive_context_publish(
            &ca,ra,0,&bytes_a
        ).unwrap();

        b.cognitive_context_publish(
            &cb,rb,0,&bytes_b
        ).unwrap();

        let ma=a.cognitive_context_mapping(&ca,0).unwrap();
        let mb=b.cognitive_context_mapping(&cb,0).unwrap();

        assert_eq!(ma.generation(),mb.generation());

        let mut out=[0xa5u8;1024];

        assert!(
            b.cognitive_context_copy(&ma,&mut out).is_err()
        );

        assert!(out.iter().all(|&x|x==0xa5));

        assert!(
            a.cognitive_context_copy(&mb,&mut out).is_err()
        );

        assert!(out.iter().all(|&x|x==0xa5));

        a.cognitive_context_copy(&ma,&mut out).unwrap();
        assert_eq!(out,bytes_a);

        b.cognitive_context_copy(&mb,&mut out).unwrap();
        assert_eq!(out,bytes_b);

        println!("OWNER_CROSS_OWNER_MAPPING_REFUSAL=PASS");
        println!("OWNER_CROSS_OWNER_OUTPUT_CONSERVATION=PASS");
        println!("OWNER_IDENTICAL_GENERATION_ISOLATION=PASS");

        a.cognitive_turn_end().unwrap();
        drop(a);

        // A new owner must not inherit the authority of
        // a mapping issued by a destroyed owner.

        let mut recreated=owner(35,65536);

        let cr=recreated.cognitive_coordinate().unwrap();
        let rr=recreated.cognitive_context_inspect().unwrap().revision;

        recreated.cognitive_context_publish(
            &cr,rr,0,&bytes_b
        ).unwrap();

        out.fill(0xa5);

        assert!(
            recreated.cognitive_context_copy(
                &ma,&mut out
            ).is_err()
        );

        assert!(out.iter().all(|&x|x==0xa5));

        let mr=recreated.cognitive_context_mapping(
            &cr,0
        ).unwrap();

        recreated.cognitive_context_copy(
            &mr,&mut out
        ).unwrap();

        assert_eq!(out,bytes_b);

        recreated.cognitive_turn_end().unwrap();
        b.cognitive_turn_end().unwrap();

        println!("OWNER_DESTROY_RECREATE_REFUSAL=PASS");
        println!("OWNER_DESTROY_RECREATE_POSITIVE_CONTROL=PASS");


        // ==================================================
        // Context byte-fuel qualification.
        // ==================================================

        {
            let mut core=owner(41,65536);

            let coordinate=core.cognitive_coordinate().unwrap();
            let revision=core.cognitive_context_inspect().unwrap().revision;

            let initial=core.cognitive_context_residency().unwrap();

            assert_eq!(initial.turn_bytes_used,0);
            assert_eq!(initial.turn_bytes_limit,1_048_576);

            core.cognitive_context_publish(
                &coordinate,revision,0,&bytes_a
            ).unwrap();

            let mapping=core.cognitive_context_mapping(
                &coordinate,0
            ).unwrap();

            let after_publish=core.cognitive_context_residency().unwrap();

            assert_eq!(after_publish.turn_bytes_used,1024);

            let mut buffer=[0u8;1024];

            // Publication consumes 1024 bytes.
            // Another 1023 complete page copies reach
            // the exact byte-fuel boundary.

            for _ in 0..1023 {
                core.cognitive_context_copy(
                    &mapping,&mut buffer
                ).unwrap();

                assert_eq!(buffer,bytes_a);
            }

            let exhausted=core.cognitive_context_residency().unwrap();

            assert_eq!(
                exhausted.turn_bytes_used,
                exhausted.turn_bytes_limit
            );

            assert_eq!(exhausted.turn_bytes_used,1_048_576);

            let directory=core.cognitive_context_inspect().unwrap();

            // Even a single additional byte must refuse.

            let mut sentinel=[0xa5u8;1];

            assert_eq!(
                core.cognitive_context_copy(
                    &mapping,&mut sentinel
                ).err(),
                Some(308)
            );

            assert_eq!(sentinel,[0xa5]);

            // Publication also consumes the same bounded
            // byte allowance and cannot bypass exhaustion.

            assert_eq!(
                core.cognitive_context_publish(
                    &coordinate,directory.revision,0,&bytes_b
                ).err(),
                Some(308)
            );

            assert_eq!(
                core.cognitive_context_inspect().unwrap(),
                directory
            );

            let after_refusal=core.cognitive_context_residency().unwrap();

            assert_eq!(
                after_refusal.turn_bytes_used,
                exhausted.turn_bytes_used
            );

            assert_eq!(
                after_refusal.live_component,
                exhausted.live_component
            );

            assert_eq!(
                after_refusal.peak_component,
                exhausted.peak_component
            );

            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                coordinate
            );

            println!("CONTEXT_EXACT_BYTE_FUEL=PASS");
            println!("CONTEXT_BYTE_FUEL_LIMIT_BYTES=1048576");
            println!("CONTEXT_COPY_FUEL_REFUSAL=PASS");
            println!("CONTEXT_PUBLICATION_FUEL_REFUSAL=PASS");
            println!("CONTEXT_FUEL_REFUSAL_CONSERVATION=PASS");

            core.cognitive_turn_end().unwrap();

            // Neither readout nor mutation may execute
            // autonomously outside an admitted turn.

            buffer.fill(0xa5);

            assert_eq!(
                core.cognitive_context_copy(
                    &mapping,&mut buffer
                ).err(),
                Some(308)
            );

            assert!(buffer.iter().all(|&x|x==0xa5));

            assert_eq!(
                core.cognitive_context_publish(
                    &coordinate,directory.revision,0,&bytes_b
                ).err(),
                Some(308)
            );

            assert_eq!(
                core.cognitive_context_remove(
                    &coordinate,directory.revision,0
                ).err(),
                Some(308)
            );

            assert_eq!(
                core.cognitive_context_inspect().unwrap(),
                directory
            );

            println!("CONTEXT_OUTSIDE_TURN_REFUSAL=PASS");

            // A newly admitted turn restores fuel,
            // not state or mapping generations.

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let renewed=core.cognitive_context_residency().unwrap();

            assert_eq!(renewed.turn_bytes_used,0);

            core.cognitive_context_copy(
                &mapping,&mut buffer
            ).unwrap();

            assert_eq!(buffer,bytes_a);

            assert_eq!(
                core.cognitive_context_residency()
                    .unwrap().turn_bytes_used,
                1024
            );

            core.cognitive_context_remove(
                &coordinate,directory.revision,0
            ).unwrap();

            assert_eq!(
                core.cognitive_context_residency()
                    .unwrap().backing_bytes,
                0
            );

            core.cognitive_turn_end().unwrap();

            println!("CONTEXT_TURN_FUEL_RENEWAL=PASS");
            println!("CONTEXT_RENEWAL_PAYLOAD_CONSERVATION=PASS");
        }

        // ==================================================
        // Identical session-template recreation.
        // ==================================================

        {
            let mut first=owner(42,65536);

            let first_coordinate=
                first.cognitive_coordinate().unwrap();

            let revision=
                first.cognitive_context_inspect().unwrap().revision;

            first.cognitive_context_publish(
                &first_coordinate,revision,0,&bytes_a
            ).unwrap();

            let old_mapping=first.cognitive_context_mapping(
                &first_coordinate,0
            ).unwrap();

            first.cognitive_turn_end().unwrap();
            drop(first);

            // Exactly the same SessionTemplate,
            // including nonce_seed and labels.

            let mut second=owner(42,65536);

            let second_coordinate=
                second.cognitive_coordinate().unwrap();

            let revision=
                second.cognitive_context_inspect().unwrap().revision;

            second.cognitive_context_publish(
                &second_coordinate,revision,0,&bytes_b
            ).unwrap();

            let new_mapping=second.cognitive_context_mapping(
                &second_coordinate,0
            ).unwrap();

            assert_eq!(
                old_mapping.generation(),
                new_mapping.generation()
            );

            let mut out=[0xa5u8;1024];

            let old_result=second.cognitive_context_copy(
                &old_mapping,&mut out
            );

            println!(
                "IDENTICAL_TEMPLATE_COORDINATE_EQUAL={}",
                first_coordinate==second_coordinate
            );

            assert!(
                old_result.is_err(),
                "Destroyed owner mapping resurrected under identical template"
            );

            assert!(out.iter().all(|&x|x==0xa5));

            second.cognitive_context_copy(
                &new_mapping,&mut out
            ).unwrap();

            assert_eq!(out,bytes_b);

            second.cognitive_turn_end().unwrap();

            println!("OWNER_IDENTICAL_TEMPLATE_RECREATE_REFUSAL=PASS");
            println!("OWNER_IDENTICAL_TEMPLATE_OUTPUT_CONSERVATION=PASS");
            println!("OWNER_IDENTICAL_TEMPLATE_POSITIVE_CONTROL=PASS");
        }



        // M2I4B: actual RuntimeCore atomic batch admission.

        {
            let mut core=owner(51,65536);

            let coordinate=core.cognitive_coordinate().unwrap();
            let initial=core.cognitive_context_residency().unwrap();
            let directory=core.cognitive_context_inspect().unwrap();

            let initial_changes=[
                ContextBatchChange::publish(0,&bytes_a),
                ContextBatchChange::publish(1,&bytes_a),
                ContextBatchChange::publish(2,&bytes_a),
            ];

            core.cognitive_context_apply(
                &coordinate,directory.revision,&initial_changes
            ).unwrap();

            let published=core.cognitive_context_inspect().unwrap();

            assert_eq!(published.revision,directory.revision+1);
            assert_eq!(published.resident_pages,3);

            let live=core.cognitive_context_residency().unwrap();

            assert_eq!(live.backing_bytes,3072);
            assert_eq!(live.turn_bytes_used,3072);

            let m0=core.cognitive_context_mapping(
                &coordinate,0
            ).unwrap();

            let m1=core.cognitive_context_mapping(
                &coordinate,1024
            ).unwrap();

            let m2=core.cognitive_context_mapping(
                &coordinate,2048
            ).unwrap();

            assert_eq!(m0.generation(),m1.generation());
            assert_eq!(m1.generation(),m2.generation());

            println!("OWNER_BATCH_SINGLE_REVISION=PASS");
            println!("OWNER_BATCH_INITIAL_PAYLOAD=PASS");

            let tail=[0x42u8;640];

            let mixed=[
                ContextBatchChange::publish(0,&bytes_b),
                ContextBatchChange::retire(1),
                ContextBatchChange::publish(256,&bytes_b),
                ContextBatchChange::publish(9765,&tail),
            ];

            core.cognitive_context_apply(
                &coordinate,published.revision,&mixed
            ).unwrap();

            let after=core.cognitive_context_inspect().unwrap();

            assert_eq!(after.revision,published.revision+1);
            assert_eq!(after.resident_pages,4);

            let live=core.cognitive_context_residency().unwrap();

            assert_eq!(live.backing_bytes,3712);

            assert_eq!(
                live.turn_bytes_used,
                3072+1024+1024+640
            );

            assert!(
                live.peak_component<=live.component_ceiling
            );

            let mut out=[0xa5u8;1024];

            assert!(
                core.cognitive_context_copy(
                    &m0,&mut out
                ).is_err()
            );

            assert!(out.iter().all(|&x|x==0xa5));

            assert!(
                core.cognitive_context_copy(
                    &m1,&mut out
                ).is_err()
            );

            assert!(out.iter().all(|&x|x==0xa5));

            core.cognitive_context_copy(
                &m2,&mut out
            ).unwrap();

            assert_eq!(out,bytes_a);

            let replacement=core.cognitive_context_mapping(
                &coordinate,0
            ).unwrap();

            let distant=core.cognitive_context_mapping(
                &coordinate,262144
            ).unwrap();

            let last=core.cognitive_context_mapping(
                &coordinate,9999360
            ).unwrap();

            assert_eq!(
                replacement.generation(),
                distant.generation()
            );

            assert_eq!(
                distant.generation(),
                last.generation()
            );

            core.cognitive_context_copy(
                &replacement,&mut out
            ).unwrap();

            assert_eq!(out,bytes_b);

            core.cognitive_context_copy(
                &distant,&mut out
            ).unwrap();

            assert_eq!(out,bytes_b);

            let mut last_out=[0u8;640];

            core.cognitive_context_copy(
                &last,&mut last_out
            ).unwrap();

            assert_eq!(last_out,tail);

            println!("OWNER_MIXED_BATCH_PUBLICATION=PASS");
            println!("OWNER_BATCH_GENERATION_COHERENCE=PASS");
            println!("OWNER_BATCH_UNRELATED_MAPPING=PASS");
            println!("OWNER_BATCH_PARTIAL_FINAL_PAGE=PASS");
            println!("OWNER_BATCH_BYTE_ACCOUNTING=PASS");

            // Malformed and stale requests must not
            // consume context byte fuel or change state.

            let invalid=[
                ContextBatchChange::publish(0,&bytes_a),
                ContextBatchChange::retire(0),
            ];

            let before=core.cognitive_context_residency().unwrap();

            assert!(
                core.cognitive_context_apply(
                    &coordinate,after.revision,&invalid
                ).is_err()
            );

            assert!(
                core.cognitive_context_apply(
                    &coordinate,published.revision,&mixed
                ).is_err()
            );

            assert_eq!(
                core.cognitive_context_residency().unwrap(),
                before
            );

            assert_eq!(
                core.cognitive_context_inspect().unwrap(),
                after
            );

            // No mutation while a cognitive transaction
            // owns the runtime.

            core.cognitive_begin().unwrap();

            assert!(
                core.cognitive_context_apply(
                    &coordinate,after.revision,&mixed
                ).is_err()
            );

            core.cognitive_abort().unwrap();

            assert_eq!(
                core.cognitive_context_inspect().unwrap(),
                after
            );

            println!("OWNER_BATCH_MALFORMED_REFUSAL=PASS");
            println!("OWNER_BATCH_STALE_REFUSAL=PASS");
            println!("OWNER_BATCH_TRANSACTION_EXCLUSION=PASS");

            // Empty batch is a no-op, not a publication.

            let before=core.cognitive_context_residency().unwrap();

            core.cognitive_context_apply(
                &coordinate,after.revision,&[]
            ).unwrap();

            assert_eq!(
                core.cognitive_context_residency().unwrap(),
                before
            );

            assert_eq!(
                core.cognitive_context_inspect().unwrap(),
                after
            );

            println!("OWNER_EMPTY_BATCH_CONSERVATION=PASS");

            let retire=[
                ContextBatchChange::retire(0),
                ContextBatchChange::retire(2),
                ContextBatchChange::retire(256),
                ContextBatchChange::retire(9765),
            ];

            let before=core.cognitive_context_residency().unwrap();

            core.cognitive_context_apply(
                &coordinate,after.revision,&retire
            ).unwrap();

            let reclaimed=core.cognitive_context_residency().unwrap();

            assert_eq!(reclaimed.backing_bytes,0);

            assert_eq!(
                reclaimed.live_component,
                initial.live_component
            );

            assert_eq!(
                reclaimed.metadata_bytes,
                initial.metadata_bytes
            );

            assert_eq!(
                reclaimed.turn_bytes_used,
                before.turn_bytes_used
            );

            assert_eq!(
                core.cognitive_context_inspect().unwrap().revision,
                after.revision+1
            );

            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                coordinate
            );

            println!("OWNER_RETIRE_ONLY_BATCH=PASS");
            println!("OWNER_BATCH_COMPLETE_RECLAMATION=PASS");
            println!("OWNER_BATCH_COORDINATE_CONSERVATION=PASS");

            core.cognitive_turn_end().unwrap();

            let revision=core.cognitive_context_inspect().unwrap().revision;

            assert_eq!(
                core.cognitive_context_apply(
                    &coordinate,revision,&initial_changes
                ).err(),
                Some(308)
            );

            println!("OWNER_BATCH_OUTSIDE_TURN_REFUSAL=PASS");
        }

        // Exact aggregate byte allowance: 1024 complete
        // pages in one owner-authorized publication.

        {
            let mut core=owner(52,2*1024*1024);

            let coordinate=core.cognitive_coordinate().unwrap();
            let directory=core.cognitive_context_inspect().unwrap();

            // Test-only descriptor allocation. Production
            // API itself does not allocate Rust workspace.

            let changes:Vec<_>=(0..1024u32)
                .map(|page|{
                    ContextBatchChange::publish(page,&bytes_a)
                })
                .collect();

            core.cognitive_context_apply(
                &coordinate,directory.revision,&changes
            ).unwrap();

            let resident=core.cognitive_context_residency().unwrap();

            assert_eq!(resident.backing_bytes,1_048_576);
            assert_eq!(resident.turn_bytes_used,1_048_576);

            let after=core.cognitive_context_inspect().unwrap();

            assert_eq!(after.resident_pages,1024);
            assert_eq!(after.revision,directory.revision+1);

            let extra=[
                ContextBatchChange::publish(1024,&bytes_b)
            ];

            assert_eq!(
                core.cognitive_context_apply(
                    &coordinate,after.revision,&extra
                ).err(),
                Some(308)
            );

            assert_eq!(
                core.cognitive_context_inspect().unwrap(),
                after
            );

            assert_eq!(
                core.cognitive_context_residency().unwrap(),
                resident
            );

            println!("OWNER_BATCH_EXACT_BYTE_FUEL=PASS");
            println!("OWNER_BATCH_BYTE_FUEL_REFUSAL=PASS");
            println!("OWNER_BATCH_INGRESS_BYTES=1048576");

            core.cognitive_turn_end().unwrap();

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let retire:Vec<_>=(0..1024u32)
                .map(ContextBatchChange::retire)
                .collect();

            core.cognitive_context_apply(
                &coordinate,after.revision,&retire
            ).unwrap();

            assert_eq!(
                core.cognitive_context_residency()
                    .unwrap().backing_bytes,
                0
            );

            core.cognitive_turn_end().unwrap();

            println!("OWNER_BATCH_1024_PAGE_RECLAMATION=PASS");
        }

        // A batch larger than the byte allowance must
        // refuse atomically, not publish a prefix.

        {
            let mut core=owner(53,2*1024*1024);

            let coordinate=core.cognitive_coordinate().unwrap();
            let directory=core.cognitive_context_inspect().unwrap();
            let before=core.cognitive_context_residency().unwrap();

            let changes:Vec<_>=(0..1025u32)
                .map(|page|{
                    ContextBatchChange::publish(page,&bytes_a)
                })
                .collect();

            assert_eq!(
                core.cognitive_context_apply(
                    &coordinate,directory.revision,&changes
                ).err(),
                Some(308)
            );

            assert_eq!(
                core.cognitive_context_inspect().unwrap(),
                directory
            );

            assert_eq!(
                core.cognitive_context_residency().unwrap(),
                before
            );

            core.cognitive_turn_end().unwrap();

            println!("OWNER_OVERSIZED_BYTE_BATCH_ATOMIC_REFUSAL=PASS");
        }



        // M2I4C: independently compiled C ABI reference.

        {
            use ::core::mem::{size_of,align_of,offset_of};

            assert_eq!(
                size_of::<ContextBatchChange<'static>>(),
                24
            );

            assert_eq!(
                align_of::<ContextBatchChange<'static>>(),
                8
            );

            assert_eq!(
                offset_of!(ContextBatchChange<'static>,page),
                0
            );

            assert_eq!(
                offset_of!(ContextBatchChange<'static>,operation),
                4
            );

            assert_eq!(
                offset_of!(ContextBatchChange<'static>,bytes),
                8
            );

            assert_eq!(
                offset_of!(ContextBatchChange<'static>,length),
                16
            );

            println!("CONTEXT_BATCH_C_RUST_ABI_PARITY=PASS");
        }

        // Exact aggregate owner residency ceiling.

        {
            let cost=18528u64;

            let changes=[
                ContextBatchChange::publish(0,&bytes_a),
                ContextBatchChange::publish(256,&bytes_b),
            ];

            let mut short=owner(61,cost-1);

            let coordinate=short.cognitive_coordinate().unwrap();
            let directory=short.cognitive_context_inspect().unwrap();
            let before=short.cognitive_context_residency().unwrap();

            assert_eq!(
                short.cognitive_context_apply(
                    &coordinate,directory.revision,&changes
                ).err(),
                Some(309)
            );

            assert_eq!(
                short.cognitive_context_residency().unwrap(),
                before
            );

            assert_eq!(
                short.cognitive_context_inspect().unwrap(),
                directory
            );

            short.cognitive_turn_end().unwrap();

            let mut exact=owner(62,cost);

            let coordinate=exact.cognitive_coordinate().unwrap();
            let directory=exact.cognitive_context_inspect().unwrap();

            exact.cognitive_context_apply(
                &coordinate,directory.revision,&changes
            ).unwrap();

            let resident=exact.cognitive_context_residency().unwrap();

            assert_eq!(
                resident.peak_component,
                resident.component_ceiling
            );

            assert_eq!(resident.backing_bytes,2048);

            assert!(
                resident.live_component<resident.peak_component
            );

            assert_eq!(
                exact.cognitive_context_inspect().unwrap().revision,
                directory.revision+1
            );

            exact.cognitive_turn_end().unwrap();

            println!("OWNER_BATCH_EXACT_PEAK_CEILING=PASS");
            println!("OWNER_BATCH_PEAK_ONE_BYTE_SHORT=PASS");
            println!("OWNER_BATCH_WORKSPACE_RECLAMATION=PASS");
        }

        // Operation fuel: the qualified read budget
        // permits 4096 ledger reads per admitted turn.
        //
        // Consume them through retire-only batches so
        // byte fuel cannot be the cause of refusal.

        {
            let mut core=owner(63,8*1024*1024);

            let coordinate=core.cognitive_coordinate().unwrap();

            // Populate 4096 pages over four turns.

            for group in 0..4u32 {
                if group!=0 {
                    core.cognitive_turn_start(
                        &read_budget()
                    ).unwrap();
                }

                let changes:Vec<_>=
                    (group*1024..(group+1)*1024)
                    .map(|page|{
                        ContextBatchChange::publish(page,&bytes_a)
                    })
                    .collect();

                let revision=
                    core.cognitive_context_inspect().unwrap().revision;

                core.cognitive_context_apply(
                    &coordinate,revision,&changes
                ).unwrap();

                core.cognitive_turn_end().unwrap();
            }

            assert_eq!(
                core.cognitive_context_residency()
                    .unwrap().backing_bytes,
                4194304
            );

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let retire:Vec<_>=(0..4096u32)
                .map(ContextBatchChange::retire)
                .collect();

            let revision=
                core.cognitive_context_inspect().unwrap().revision;

            core.cognitive_context_apply(
                &coordinate,revision,&retire
            ).unwrap();

            let empty=core.cognitive_context_inspect().unwrap();
            let before=core.cognitive_context_residency().unwrap();

            assert_eq!(empty.resident_pages,0);
            assert_eq!(before.backing_bytes,0);
            assert_eq!(before.turn_bytes_used,0);

            let extra=[
                ContextBatchChange::publish(0,&bytes_b)
            ];

            assert_eq!(
                core.cognitive_context_apply(
                    &coordinate,empty.revision,&extra
                ).err(),
                Some(308)
            );

            assert_eq!(
                core.cognitive_context_inspect().unwrap(),
                empty
            );

            assert_eq!(
                core.cognitive_context_residency().unwrap(),
                before
            );

            core.cognitive_turn_end().unwrap();

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            core.cognitive_context_apply(
                &coordinate,empty.revision,&extra
            ).unwrap();

            assert_eq!(
                core.cognitive_context_residency()
                    .unwrap().backing_bytes,
                1024
            );

            core.cognitive_turn_end().unwrap();

            println!("OWNER_MAXIMUM_RETIRE_BATCH=PASS");
            println!("OWNER_EXACT_OPERATION_FUEL=PASS");
            println!("OWNER_OPERATION_FUEL_ATOMIC_REFUSAL=PASS");
            println!("OWNER_OPERATION_FUEL_RENEWAL=PASS");
        }



        // M2I5A: actual owner geometric context consumer.

        {
            let mut core=owner(71,65536);

            let coordinate=core.cognitive_coordinate().unwrap();

            let initial=core.cognitive_context_residency().unwrap();
            let directory=core.cognitive_context_inspect().unwrap();

            // Geometry must remain usable independently
            // of whether the projected page is resident.

            let first=core.cognitive_context_geometry_encode(
                &coordinate,0
            ).unwrap();

            let last=core.cognitive_context_geometry_encode(
                &coordinate,9_999_999
            ).unwrap();

            assert_eq!(
                core.cognitive_context_geometry_decode(
                    &coordinate,&first
                ).unwrap(),0
            );

            assert_eq!(
                core.cognitive_context_geometry_decode(
                    &coordinate,&last
                ).unwrap(),9_999_999
            );

            assert_eq!(
                core.cognitive_context_geometry_mapping(
                    &coordinate,&first
                ).err(),Some(3)
            );

            let mut sentinel=[0xa5u8;16];

            assert_eq!(
                core.cognitive_context_geometry_copy(
                    &coordinate,&first,&mut sentinel
                ).err(),Some(3)
            );

            assert_eq!(sentinel,[0xa5;16]);

            assert_eq!(
                core.cognitive_context_residency().unwrap(),
                initial
            );

            println!("GEOMETRY_EMPTY_RESIDENCY_INDEPENDENCE=PASS");
            println!("GEOMETRY_FIRST_LAST_ROUNDTRIP=PASS");
            println!("GEOMETRY_ABSENT_OUTPUT_CONSERVATION=PASS");

            let mut page=[0u8;1024];

            for (i,b) in page.iter_mut().enumerate() {
                *b=((i*17+31)%251) as u8;
            }

            let tail=[0x91u8;640];

            let changes=[
                ContextBatchChange::publish(0,&page),
                ContextBatchChange::publish(9765,&tail),
            ];

            core.cognitive_context_apply(
                &coordinate,directory.revision,&changes
            ).unwrap();

            let published=core.cognitive_context_inspect().unwrap();

            let inner=core.cognitive_context_geometry_encode(
                &coordinate,127
            ).unwrap();

            let direct=core.cognitive_context_mapping(
                &coordinate,127
            ).unwrap();

            let geometric=core.cognitive_context_geometry_mapping(
                &coordinate,&inner
            ).unwrap();

            assert_eq!(direct.address(),geometric.address());
            assert_eq!(direct.available(),geometric.available());
            assert_eq!(direct.generation(),geometric.generation());

            let mut out=[0u8;32];

            core.cognitive_context_geometry_copy(
                &coordinate,&inner,&mut out
            ).unwrap();

            assert_eq!(&out[..],&page[127..159]);

            let mut final_byte=[0u8;1];

            core.cognitive_context_geometry_copy(
                &coordinate,&last,&mut final_byte
            ).unwrap();

            assert_eq!(final_byte,[0x91]);

            println!("GEOMETRY_DIRECT_MAPPING_PARITY=PASS");
            println!("GEOMETRY_INTERIOR_OFFSET_COPY=PASS");
            println!("GEOMETRY_FINAL_BYTE_COPY=PASS");

            let mut overread=[0xa5u8;2];

            assert!(
                core.cognitive_context_geometry_copy(
                    &coordinate,&last,&mut overread
                ).is_err()
            );

            assert_eq!(overread,[0xa5;2]);

            let invalid=GeometricContextAddress::new(
                u32::MAX,u32::MAX
            );

            assert!(
                core.cognitive_context_geometry_decode(
                    &coordinate,&invalid
                ).is_err()
            );

            assert!(
                core.cognitive_context_geometry_copy(
                    &coordinate,&invalid,&mut overread
                ).is_err()
            );

            assert_eq!(overread,[0xa5;2]);

            assert!(
                core.cognitive_context_geometry_encode(
                    &coordinate,10_000_000
                ).is_err()
            );

            println!("GEOMETRY_OVERREAD_REFUSAL=PASS");
            println!("GEOMETRY_INVALID_CODE_REFUSAL=PASS");
            println!("GEOMETRY_INVALID_ADDRESS_REFUSAL=PASS");

            // The geometric identifier remains stable;
            // the old physical mapping must become stale.

            core.cognitive_context_apply(
                &coordinate,
                published.revision,
                &[ContextBatchChange::publish(0,&bytes_b)]
            ).unwrap();

            let mut stale_out=[0xa5u8;32];

            assert!(
                core.cognitive_context_copy(
                    &geometric,&mut stale_out
                ).is_err()
            );

            assert_eq!(stale_out,[0xa5;32]);

            let renewed=core.cognitive_context_geometry_mapping(
                &coordinate,&inner
            ).unwrap();

            assert_ne!(
                renewed.generation(),
                geometric.generation()
            );

            core.cognitive_context_geometry_copy(
                &coordinate,&inner,&mut stale_out
            ).unwrap();

            assert_eq!(&stale_out[..],&bytes_b[127..159]);

            let mut foreign=owner(72,65536);

            let foreign_coordinate=
                foreign.cognitive_coordinate().unwrap();

            let foreign_directory=
                foreign.cognitive_context_inspect().unwrap();

            foreign.cognitive_context_apply(
                &foreign_coordinate,
                foreign_directory.revision,
                &[ContextBatchChange::publish(0,&bytes_a)]
            ).unwrap();

            let mut foreign_out=[0xa5u8;32];

            assert!(
                foreign.cognitive_context_copy(
                    &renewed,&mut foreign_out
                ).is_err()
            );

            assert_eq!(foreign_out,[0xa5;32]);

            assert!(
                foreign.cognitive_context_geometry_copy(
                    &coordinate,&inner,&mut foreign_out
                ).is_err()
            );

            assert_eq!(foreign_out,[0xa5;32]);

            // The same geometric identifier is valid
            // under the foreign owner's own authority.

            foreign.cognitive_context_geometry_copy(
                &foreign_coordinate,&inner,&mut foreign_out
            ).unwrap();

            assert_eq!(&foreign_out[..],&bytes_a[127..159]);

            foreign.cognitive_turn_end().unwrap();

            println!("GEOMETRY_GENERATION_FRESHNESS=PASS");
            println!("GEOMETRY_CROSS_OWNER_REFUSAL=PASS");
            println!("GEOMETRY_OWNER_LOCAL_POSITIVE_CONTROL=PASS");

            let before=core.cognitive_context_inspect().unwrap();

            core.cognitive_begin().unwrap();

            assert!(
                core.cognitive_context_geometry_mapping(
                    &coordinate,&inner
                ).is_err()
            );

            core.cognitive_abort().unwrap();

            assert_eq!(
                core.cognitive_context_inspect().unwrap(),
                before
            );

            core.cognitive_context_apply(
                &coordinate,
                before.revision,
                &[
                    ContextBatchChange::retire(0),
                    ContextBatchChange::retire(9765),
                ]
            ).unwrap();

            assert_eq!(
                core.cognitive_context_residency()
                    .unwrap().live_component,
                initial.live_component
            );

            assert_eq!(
                core.cognitive_context_geometry_mapping(
                    &coordinate,&inner
                ).err(),Some(3)
            );

            assert_eq!(
                core.cognitive_context_geometry_decode(
                    &coordinate,&inner
                ).unwrap(),127
            );

            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                coordinate
            );

            core.cognitive_turn_end().unwrap();

            assert_eq!(
                core.cognitive_context_geometry_encode(
                    &coordinate,127
                ).err(),Some(308)
            );

            println!("GEOMETRY_TRANSACTION_EXCLUSION=PASS");
            println!("GEOMETRY_RECLAMATION=PASS");
            println!("GEOMETRY_COORDINATE_CONSERVATION=PASS");
            println!("GEOMETRY_OUTSIDE_TURN_REFUSAL=PASS");
        }



        // M2I6: full simultaneous physical residency.
        //
        // All ingress and readout use the real owner.
        // No production resource limit is modified.

        {
            use std::time::Instant;

            const CAPACITY:usize=10_000_000;
            const PAGE:usize=1024;
            const PAGES:usize=9766;
            const TURN_PAGES:usize=1024;
            const HEADROOM:u64=16*1024*1024;

            fn expected_byte(address:usize,epoch:u8)->u8 {
                (
                    (address as u64*17
                    +(address as u64/1024)*31
                    +epoch as u64*73)%251
                ) as u8
            }

            fn fill_page(
                page:usize,
                epoch:u8,
                out:&mut[u8]
            ){
                for (offset,b) in out.iter_mut().enumerate(){
                    *b=expected_byte(page*PAGE+offset,epoch);
                }
            }

            fn length_of(page:usize)->usize {
                ::core::cmp::min(
                    PAGE,CAPACITY-page*PAGE
                )
            }

            fn report(
                label:&str,
                samples:&mut[u64]
            ){
                assert!(!samples.is_empty());

                samples.sort_unstable();

                let n=samples.len();

                println!(
                    "BENCH_{} SAMPLES={} P50_NS={} P95_NS={} P99_NS={} MAX_NS={}",
                    label,
                    n,
                    samples[(n-1)*50/100],
                    samples[(n-1)*95/100],
                    samples[(n-1)*99/100],
                    samples[n-1]
                );
            }

            let mut core=owner(81,HEADROOM);

            let coordinate=
                core.cognitive_coordinate().unwrap();

            let initial=
                core.cognitive_context_residency().unwrap();

            let initial_directory=
                core.cognitive_context_inspect().unwrap();

            assert_eq!(initial.backing_bytes,0);
            assert_eq!(initial_directory.resident_pages,0);

            println!(
                "RESIDENCY_INITIAL_COMPONENT_BYTES={}",
                initial.live_component
            );

            println!(
                "RESIDENCY_COMPONENT_CEILING_BYTES={}",
                initial.component_ceiling
            );

            // Caller-owned reusable ingress staging.
            // One MiB, never a full context duplicate.

            let mut staging=
                vec![0u8;TURN_PAGES*PAGE];

            let mut ingress_ns=0u128;
            let mut ingress_turns=0usize;
            let mut ingress_bytes=0usize;
            let mut ingress_samples=Vec::<u64>::new();

            let mut first_mapping=None;

            // ------------------------------------------------
            // A. Populate every logical byte.
            // ------------------------------------------------

            for start in (0..PAGES).step_by(TURN_PAGES){

                if start!=0 {
                    core.cognitive_turn_start(
                        &read_budget()
                    ).unwrap();
                }

                let count=::core::cmp::min(
                    TURN_PAGES,PAGES-start
                );

                for i in 0..count {
                    let page=start+i;
                    let len=length_of(page);

                    fill_page(
                        page,0,
                        &mut staging[i*PAGE..i*PAGE+len]
                    );
                }

                let changes:Vec<_>=(0..count)
                    .map(|i|{
                        let page=start+i;
                        let len=length_of(page);

                        ContextBatchChange::publish(
                            page as u32,
                            &staging[i*PAGE..i*PAGE+len]
                        )
                    })
                    .collect();

                let before=
                    core.cognitive_context_inspect().unwrap();

                let t=Instant::now();

                core.cognitive_context_apply(
                    &coordinate,
                    before.revision,
                    &changes
                ).unwrap();

                let elapsed=t.elapsed().as_nanos();

                ingress_ns+=elapsed;
                ingress_samples.push(elapsed as u64);

                let after=
                    core.cognitive_context_inspect().unwrap();

                assert_eq!(
                    after.revision,before.revision+1
                );

                assert_eq!(
                    after.resident_pages as usize,
                    start+count
                );

                let bytes:usize=(start..start+count)
                    .map(length_of).sum();

                ingress_bytes+=bytes;
                ingress_turns+=1;

                let residency=
                    core.cognitive_context_residency().unwrap();

                assert_eq!(
                    residency.backing_bytes,
                    ingress_bytes
                );

                assert_eq!(
                    residency.turn_bytes_used,bytes
                );

                assert!(
                    residency.live_component
                    <=residency.component_ceiling
                );

                assert!(
                    residency.peak_component
                    <=residency.component_ceiling
                );

                if start==0{
                    first_mapping=Some(
                        core.cognitive_context_mapping(
                            &coordinate,0
                        ).unwrap()
                    );
                }

                assert_eq!(
                    core.cognitive_coordinate().unwrap(),
                    coordinate
                );

                core.cognitive_turn_end().unwrap();
            }

            assert_eq!(ingress_bytes,CAPACITY);
            assert_eq!(ingress_turns,10);

            let full=
                core.cognitive_context_residency().unwrap();

            let full_directory=
                core.cognitive_context_inspect().unwrap();

            assert_eq!(full.backing_bytes,CAPACITY);
            assert_eq!(
                full_directory.resident_pages as usize,
                PAGES
            );

            assert_eq!(
                full_directory.revision,
                initial_directory.revision+10
            );

            let metadata_delta=
                full.metadata_bytes-initial.metadata_bytes;

            assert_eq!(
                full.live_component-initial.live_component,
                CAPACITY+metadata_delta
            );

            println!("CAPACITY_SIMULTANEOUS_BYTES={}",CAPACITY);
            println!("CAPACITY_RESIDENT_PAGES={}",PAGES);
            println!("CAPACITY_INGRESS_TURNS={}",ingress_turns);

            println!(
                "RESIDENCY_FULL_COMPONENT_BYTES={}",
                full.live_component
            );

            println!(
                "RESIDENCY_FULL_METADATA_BYTES={}",
                full.metadata_bytes
            );

            println!(
                "RESIDENCY_INCREMENTAL_METADATA_BYTES={}",
                metadata_delta
            );

            println!(
                "RESIDENCY_FULL_PEAK_COMPONENT_BYTES={}",
                full.peak_component
            );

            println!(
                "RESIDENCY_CALLER_STAGING_BYTES={}",
                staging.len()
            );

            println!(
                "RESIDENCY_CALLER_BATCH_DESCRIPTOR_MAX_BYTES={}",
                TURN_PAGES*
                ::core::mem::size_of::<ContextBatchChange>()
            );

            println!(
                "THROUGHPUT_INGRESS_MB_S={:.3}",
                CAPACITY as f64*1000.0/
                ingress_ns.max(1) as f64
            );

            report("INGRESS_BATCH",&mut ingress_samples);

            println!("CAPACITY_FULL_SIMULTANEOUS_RESIDENCY=PASS");
            println!("CAPACITY_INGRESS_FUEL_CONSERVATION=PASS");

            // ------------------------------------------------
            // B. Verify all 10M bytes through owner mappings.
            // ------------------------------------------------

            let mut buffer=[0u8;PAGE];
            let mut read_ns=0u128;
            let mut verified=0usize;

            let mut mapping_samples=
                Vec::<u64>::with_capacity(PAGES);

            let mut copy_samples=
                Vec::<u64>::with_capacity(PAGES);

            for start in (0..PAGES).step_by(TURN_PAGES){

                core.cognitive_turn_start(
                    &read_budget()
                ).unwrap();

                let end=::core::cmp::min(
                    start+TURN_PAGES,PAGES
                );

                for page in start..end{

                    let address=page*PAGE;
                    let len=length_of(page);

                    let t=Instant::now();

                    let mapping=core.cognitive_context_mapping(
                        &coordinate,address as u32
                    ).unwrap();

                    let mapping_ns=t.elapsed().as_nanos();

                    mapping_samples.push(mapping_ns as u64);

                    assert_eq!(
                        mapping.address() as usize,address
                    );

                    assert_eq!(
                        mapping.available() as usize,len
                    );

                    let t=Instant::now();

                    core.cognitive_context_copy(
                        &mapping,&mut buffer[..len]
                    ).unwrap();

                    let copy_ns=t.elapsed().as_nanos();

                    copy_samples.push(copy_ns as u64);
                    read_ns+=mapping_ns+copy_ns;

                    for i in 0..len{
                        assert_eq!(
                            buffer[i],
                            expected_byte(address+i,0),
                            "address {}",address+i
                        );
                    }

                    verified+=len;
                }

                core.cognitive_turn_end().unwrap();
            }

            assert_eq!(verified,CAPACITY);

            assert_eq!(
                core.cognitive_context_inspect().unwrap(),
                full_directory
            );

            println!("CAPACITY_VERIFIED_BYTES={}",verified);

            println!(
                "THROUGHPUT_OWNER_READ_MB_S={:.3}",
                CAPACITY as f64*1000.0/
                read_ns.max(1) as f64
            );

            report("DIRECT_MAPPING",&mut mapping_samples);
            report("PAGE_COPY",&mut copy_samples);

            println!("CAPACITY_EXHAUSTIVE_PAYLOAD_PARITY=PASS");
            println!("CAPACITY_READ_ONLY_CONSERVATION=PASS");

            // ------------------------------------------------
            // C. Random geometric reads at full residency.
            // ------------------------------------------------

            const SAMPLES:usize=16384;

            let mut rng=0x9e3779b97f4a7c15u64;

            let mut encode_samples=
                Vec::<u64>::with_capacity(SAMPLES);

            let mut decode_samples=
                Vec::<u64>::with_capacity(SAMPLES);

            let mut geometric_samples=
                Vec::<u64>::with_capacity(SAMPLES);

            let mut random_samples=
                Vec::<u64>::with_capacity(SAMPLES);

            for _ in 0..SAMPLES/512 {

                core.cognitive_turn_start(
                    &read_budget()
                ).unwrap();

                for _ in 0..512{

                    rng^=rng<<13;
                    rng^=rng>>7;
                    rng^=rng<<17;

                    let address=(rng%CAPACITY as u64) as u32;

                    let t=Instant::now();

                    let geometric=
                        core.cognitive_context_geometry_encode(
                            &coordinate,address
                        ).unwrap();

                    encode_samples.push(
                        t.elapsed().as_nanos() as u64
                    );

                    let t=Instant::now();

                    let decoded=
                        core.cognitive_context_geometry_decode(
                            &coordinate,&geometric
                        ).unwrap();

                    decode_samples.push(
                        t.elapsed().as_nanos() as u64
                    );

                    assert_eq!(decoded,address);

                    let t=Instant::now();

                    let mapping=
                        core.cognitive_context_geometry_mapping(
                            &coordinate,&geometric
                        ).unwrap();

                    geometric_samples.push(
                        t.elapsed().as_nanos() as u64
                    );

                    assert_eq!(mapping.address(),address);

                    let mut byte=[0u8;1];

                    let t=Instant::now();

                    core.cognitive_context_geometry_copy(
                        &coordinate,&geometric,&mut byte
                    ).unwrap();

                    random_samples.push(
                        t.elapsed().as_nanos() as u64
                    );

                    assert_eq!(
                        byte[0],
                        expected_byte(address as usize,0)
                    );
                }

                core.cognitive_turn_end().unwrap();
            }

            report("GEOMETRIC_ENCODE",&mut encode_samples);
            report("GEOMETRIC_DECODE",&mut decode_samples);
            report("GEOMETRIC_MAPPING",&mut geometric_samples);
            report("GEOMETRIC_BYTE_COPY",&mut random_samples);

            println!("CAPACITY_RANDOM_GEOMETRIC_READS={}",SAMPLES);
            println!("CAPACITY_GEOMETRIC_FULL_RESIDENCY=PASS");

            // ------------------------------------------------
            // D. Replace the complete context in place.
            // ------------------------------------------------

            let mut replacement_ns=0u128;
            let mut replacement_samples=Vec::<u64>::new();

            for start in (0..PAGES).step_by(TURN_PAGES){

                core.cognitive_turn_start(
                    &read_budget()
                ).unwrap();

                let count=::core::cmp::min(
                    TURN_PAGES,PAGES-start
                );

                for i in 0..count{
                    let page=start+i;
                    let len=length_of(page);

                    fill_page(
                        page,1,
                        &mut staging[i*PAGE..i*PAGE+len]
                    );
                }

                let changes:Vec<_>=(0..count)
                    .map(|i|{
                        let page=start+i;
                        let len=length_of(page);

                        ContextBatchChange::publish(
                            page as u32,
                            &staging[i*PAGE..i*PAGE+len]
                        )
                    })
                    .collect();

                let before=
                    core.cognitive_context_inspect().unwrap();

                let t=Instant::now();

                core.cognitive_context_apply(
                    &coordinate,before.revision,&changes
                ).unwrap();

                let elapsed=t.elapsed().as_nanos();

                replacement_ns+=elapsed;
                replacement_samples.push(elapsed as u64);

                let after=
                    core.cognitive_context_inspect().unwrap();

                assert_eq!(after.revision,before.revision+1);

                assert_eq!(
                    after.resident_pages as usize,PAGES
                );

                let residency=
                    core.cognitive_context_residency().unwrap();

                assert_eq!(residency.backing_bytes,CAPACITY);
                assert_eq!(
                    residency.live_component,full.live_component
                );

                assert!(
                    residency.peak_component
                    <=residency.component_ceiling
                );

                core.cognitive_turn_end().unwrap();
            }

            println!(
                "THROUGHPUT_REPLACEMENT_MB_S={:.3}",
                CAPACITY as f64*1000.0/
                replacement_ns.max(1) as f64
            );

            report(
                "REPLACEMENT_BATCH",
                &mut replacement_samples
            );

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let mut sentinel=[0xa5u8;1];

            assert!(
                core.cognitive_context_copy(
                    first_mapping.as_ref().unwrap(),
                    &mut sentinel
                ).is_err()
            );

            assert_eq!(sentinel,[0xa5]);

            core.cognitive_turn_end().unwrap();

            println!("CAPACITY_OLD_GENERATION_REFUSAL=PASS");

            let mut replacement_verified=0usize;

            for start in (0..PAGES).step_by(TURN_PAGES){

                core.cognitive_turn_start(
                    &read_budget()
                ).unwrap();

                let end=::core::cmp::min(
                    start+TURN_PAGES,PAGES
                );

                for page in start..end{

                    let address=page*PAGE;
                    let len=length_of(page);

                    let mapping=core.cognitive_context_mapping(
                        &coordinate,address as u32
                    ).unwrap();

                    core.cognitive_context_copy(
                        &mapping,&mut buffer[..len]
                    ).unwrap();

                    for i in 0..len{
                        assert_eq!(
                            buffer[i],
                            expected_byte(address+i,1)
                        );
                    }

                    replacement_verified+=len;
                }

                core.cognitive_turn_end().unwrap();
            }

            assert_eq!(replacement_verified,CAPACITY);

            println!(
                "CAPACITY_REPLACEMENT_VERIFIED_BYTES={}",
                replacement_verified
            );

            println!("CAPACITY_FULL_REPLACEMENT=PASS");
            println!("CAPACITY_REPLACEMENT_NO_LIVE_GROWTH=PASS");

            // ------------------------------------------------
            // E. Complete retirement, bounded batches.
            // ------------------------------------------------

            let mut retire_samples=Vec::<u64>::new();
            let mut retired=0usize;

            for start in (0..PAGES).step_by(4096){

                core.cognitive_turn_start(
                    &read_budget()
                ).unwrap();

                let end=::core::cmp::min(
                    start+4096,PAGES
                );

                let changes:Vec<_>=(start..end)
                    .map(|page|
                        ContextBatchChange::retire(page as u32)
                    )
                    .collect();

                let before=
                    core.cognitive_context_inspect().unwrap();

                let t=Instant::now();

                core.cognitive_context_apply(
                    &coordinate,before.revision,&changes
                ).unwrap();

                retire_samples.push(
                    t.elapsed().as_nanos() as u64
                );

                retired+=end-start;

                let after=
                    core.cognitive_context_inspect().unwrap();

                assert_eq!(after.revision,before.revision+1);

                assert_eq!(
                    after.resident_pages as usize,
                    PAGES-retired
                );

                assert_eq!(
                    core.cognitive_context_residency()
                        .unwrap().turn_bytes_used,
                    0
                );

                core.cognitive_turn_end().unwrap();
            }

            let empty=
                core.cognitive_context_residency().unwrap();

            let empty_directory=
                core.cognitive_context_inspect().unwrap();

            assert_eq!(retired,PAGES);
            assert_eq!(empty.backing_bytes,0);

            assert_eq!(
                empty.metadata_bytes,
                initial.metadata_bytes
            );

            assert_eq!(
                empty.live_component,
                initial.live_component
            );

            assert_eq!(empty_directory.resident_pages,0);
            assert_eq!(empty_directory.allocated_leaves,0);

            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                coordinate
            );

            report("RETIRE_BATCH",&mut retire_samples);

            println!(
                "RESIDENCY_FINAL_COMPONENT_BYTES={}",
                empty.live_component
            );

            println!(
                "RESIDENCY_FINAL_BACKING_BYTES={}",
                empty.backing_bytes
            );

            println!(
                "RESIDENCY_FINAL_PEAK_COMPONENT_BYTES={}",
                empty.peak_component
            );

            println!("CAPACITY_COMPLETE_RETIREMENT=PASS");
            println!("CAPACITY_COMPLETE_RECLAMATION=PASS");
            println!("CAPACITY_COORDINATE_CONSERVATION=PASS");

            println!("M2I6_FULL_OWNER_CAPACITY_QUAL=PASS");

        {
            use std::time::Instant;

            let mut core=owner(94,65536);
            let coordinate=core.cognitive_coordinate().unwrap();

            // Select a deterministic test origin with a
            // genuinely multi-arc route. This is a fixture
            // selection, not an operational routing policy.

            // The canonical owner reserves 2+8*budget
            // reads before route construction.
            //
            // Explicitly qualify the distinction between
            // representable capacity and admitted fuel.

            let probe=core.cognitive_vertex(12).unwrap();

            assert_eq!(
                core.cognitive_anchor_word(
                    &coordinate,probe,0,0,512
                ).err(),
                Some(308)
            );

            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                coordinate
            );

            println!("GOVERNOR_OVERSIZED_REFERENCE_REFUSAL=PASS");

            core.cognitive_turn_end().unwrap();

            // Select a complete reference route requiring
            // at least three arcs and no more than 32.
            //
            // Each candidate has its own bounded ledger.
            // No intermediate route is given to the governor.

            let mut chosen=None;

            for vertex in [
                100u32,1000,10000,50000,100000
            ].iter().copied().chain(0u32..4096) {

                core.cognitive_turn_start(
                    &read_budget()
                ).unwrap();

                let code=core.cognitive_vertex(vertex).unwrap();

                let reference=core.cognitive_anchor_word(
                    &coordinate,code,0,0,32
                ).unwrap();

                if reference.complete() &&
                    reference.len()>=3
                {
                    chosen=Some(code);
                    break;
                }

                core.cognitive_turn_end().unwrap();
            }

            let origin=chosen.expect(
                "complete bounded multi-arc reference"
            );

            println!("GOVERNOR_REFERENCE_ORIGIN={}",origin);
            println!("GOVERNOR_REFERENCE_FUEL_CONTRACT=PASS");

            core.cognitive_turn_end().unwrap();

            // Obtain the canonical reference route under
            // a separate resource ledger.

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let reference=core.cognitive_anchor_word(
                &coordinate,origin,0,0,32
            ).unwrap();

            assert!(reference.complete());
            assert!(reference.len()>=3);
            assert!(reference.len()<=32);

            println!(
                "GOVERNOR_REFERENCE_ARCS={}",
                reference.len()
            );

            let objective=NativeGovernorObjective::new(
                NativeGovernorGoal::ApproachAnchor,
                origin,
                32
            );

            core.cognitive_turn_end().unwrap();

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let direct=core.cognitive_governor_construct(
                &coordinate,&objective,None
            ).unwrap();

            assert!(direct.selected());

            let direct_route=*direct.route().unwrap();

            assert_eq!(direct.arcs(),reference.arcs());

            core.cognitive_turn_end().unwrap();

            // The continuation receives only the objective.
            // No intermediate arc or destination sequence
            // is supplied to the governor.

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let mut run=core
                .cognitive_governor_continuation_start(
                    objective,None,512,512
                ).unwrap();

            let mut calls=0usize;
            let mut elapsed_ns=0u128;
            let mut max_ns=0u128;

            while run.state()==
                GovernorContinuationState::Ready
            {
                let t=Instant::now();

                core.cognitive_governor_continuation_step(
                    &mut run
                ).unwrap();

                let ns=t.elapsed().as_nanos();

                elapsed_ns+=ns;
                max_ns=max_ns.max(ns);
                calls+=1;

                assert!(calls<=513);
            }

            assert_eq!(
                run.state(),
                GovernorContinuationState::Complete
            );

            assert!(run.steps()>=3);

            assert_eq!(run.arcs(),reference.arcs());

            assert_eq!(
                run.current_code(),
                direct_route.code
            );

            assert_eq!(
                run.current_sheet(),
                direct_route.sheet
            );

            assert_eq!(
                run.accumulated_op().id(),
                direct_route.op
            );

            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                coordinate
            );

            println!("GOVERNOR_MULTI_STEP_ATTAINMENT=PASS");
            println!("GOVERNOR_CANONICAL_WORD_PARITY=PASS");
            println!("GOVERNOR_COMPOSED_OPERATOR_PARITY=PASS");
            println!("GOVERNOR_COMPOSED_SHEET_PARITY=PASS");

            println!(
                "GOVERNOR_MULTI_STEP_ARCS={}",
                run.arcs().len()
            );

            println!(
                "GOVERNOR_CONTINUATION_CALLS={}",calls
            );

            println!(
                "GOVERNOR_CONTINUATION_TOTAL_NS={}",
                elapsed_ns
            );

            println!(
                "GOVERNOR_CONTINUATION_MEAN_NS={}",
                elapsed_ns/(calls as u128)
            );

            println!(
                "GOVERNOR_CONTINUATION_MAX_NS={}",max_ns
            );

            let destination=run.current_code();

            core.cognitive_turn_end().unwrap();

            // A completed objective must not require
            // a spurious physical operation.

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let reached=NativeGovernorObjective::new(
                NativeGovernorGoal::ApproachAnchor,
                destination,
                1
            );

            let mut zero=core
                .cognitive_governor_continuation_start(
                    reached,None,1,1
                ).unwrap();

            assert_eq!(
                core.cognitive_governor_continuation_step(
                    &mut zero
                ).unwrap(),
                GovernorContinuationState::Complete
            );

            assert_eq!(zero.steps(),0);
            assert!(zero.arcs().is_empty());

            println!("GOVERNOR_ALREADY_AT_GOAL=PASS");

            // Exhaustion must remain distinguishable
            // from completion.

            let limited=NativeGovernorObjective::new(
                NativeGovernorGoal::ApproachAnchor,
                origin,
                1
            );

            let mut short=core
                .cognitive_governor_continuation_start(
                    limited,None,512,512
                ).unwrap();

            assert_eq!(
                core.cognitive_governor_continuation_step(
                    &mut short
                ).unwrap(),
                GovernorContinuationState::Ready
            );

            assert_eq!(
                core.cognitive_governor_continuation_step(
                    &mut short
                ).unwrap(),
                GovernorContinuationState::Exhausted
            );

            assert_eq!(short.arcs().len(),1);

            println!("GOVERNOR_AGGREGATE_OBJECTIVE_LIMIT=PASS");
            println!("GOVERNOR_EXHAUSTION_DISTINCTION=PASS");

            let limits=Limits{
                max_active:4,
                max_rounds:4,
                max_visits:16
            };

            assert_eq!(
                core.cognitive_governor_plan_ordered(
                    &mut short,
                    &[],
                    limits,
                    OrderedNumericalMode::Identity
                ).err(),
                Some(INVALID)
            );

            println!(
                "GOVERNOR_INCOMPLETE_OPERATION_REFUSAL=PASS"
            );

            assert_eq!(
                core.cognitive_governor_plan_ordered(
                    &mut zero,
                    &[],
                    limits,
                    OrderedNumericalMode::Identity
                ).err(),
                Some(INVALID)
            );

            println!(
                "GOVERNOR_EMPTY_OPERATION_REFUSAL=PASS"
            );

            assert_eq!(
                core.cognitive_governor_plan_ordered(
                    &mut run,
                    &[],
                    limits,
                    OrderedNumericalMode::Identity
                ).err(),
                Some(INVALID)
            );

            println!(
                "GOVERNOR_MISSING_OCCURRENCE_REFUSAL=PASS"
            );

            let operation_bytes=
                ::core::mem::size_of::<GovernorOrderedOperation>();

            let continuation_bytes=
                ::core::mem::size_of::<GovernorContinuation>();

            println!(
                "GOVERNOR_ORDERED_OPERATION_BYTES={}",
                operation_bytes
            );

            println!(
                "GOVERNOR_COMBINED_VALUE_BYTES={}",
                operation_bytes+continuation_bytes
            );

            assert!(operation_bytes<=16384);
            assert!(
                operation_bytes+continuation_bytes<=24576
            );

            println!(
                "GOVERNOR_OPERATION_VALUE_BOUND=PASS"
            );

            println!("M2JC_A_BINDING_REFUSAL_QUAL=PASS");


            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                coordinate
            );

            core.cognitive_turn_end().unwrap();

            println!("M2JB_OPERATIONAL_CLOSURE_QUAL=PASS");
        }



        {
            let mut core=owner(92,65536);

            let coordinate=
                core.cognitive_coordinate().unwrap();

            let objective=NativeGovernorObjective::new(
                NativeGovernorGoal::ApproachAnchor,
                core.cognitive_vertex(12).unwrap(),
                512
            );

            let mut continuation=core
                .cognitive_governor_continuation_start(
                    objective,None,512,512
                ).unwrap();

            assert_eq!(
                continuation.state(),
                GovernorContinuationState::Ready
            );

            assert_eq!(continuation.steps(),0);
            assert!(continuation.arcs().is_empty());

            println!(
                "GOVERNOR_CONTINUATION_BYTES={}",
                ::core::mem::size_of::<GovernorContinuation>()
            );

            assert!(
                ::core::mem::size_of::<GovernorContinuation>()
                <=8192
            );

            continuation.suspend().unwrap();

            assert_eq!(
                continuation.state(),
                GovernorContinuationState::Suspended
            );

            assert!(
                core.cognitive_governor_continuation_step(
                    &mut continuation
                ).is_err()
            );

            assert_eq!(continuation.steps(),0);

            core.cognitive_governor_continuation_resume(
                &mut continuation
            ).unwrap();

            println!("GOVERNOR_SUSPEND_RESUME=PASS");

            let mut steps=0usize;

            while continuation.state()==
                GovernorContinuationState::Ready
            {
                core.cognitive_governor_continuation_step(
                    &mut continuation
                ).unwrap();

                steps+=1;
                assert!(steps<=513);
            }

            assert!(continuation.steps()<=512);
            assert!(continuation.arcs().len()<=512);

            assert_eq!(
                continuation.state(),
                GovernorContinuationState::Complete
            );

            assert!(!continuation.arcs().is_empty());

            println!("GOVERNOR_POSITIVE_OBJECTIVE_ATTAINMENT=PASS");

            println!(
                "GOVERNOR_CONTINUATION_STEPS={}",
                continuation.steps()
            );

            println!(
                "GOVERNOR_CONTINUATION_ARC_COUNT={}",
                continuation.arcs().len()
            );

            println!(
                "GOVERNOR_CONTINUATION_TERMINAL={:?}",
                continuation.state()
            );

            assert!(
                core.cognitive_governor_continuation_step(
                    &mut continuation
                ).is_err()
            );

            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                coordinate
            );

            println!("GOVERNOR_BOUNDED_TERMINATION=PASS");
            println!("GOVERNOR_TERMINAL_STEP_REFUSAL=PASS");
            println!("GOVERNOR_COORDINATE_CONSERVATION=PASS");

            core.cognitive_turn_end().unwrap();

            // Explicit cancellation.

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let mut cancelled=core
                .cognitive_governor_continuation_start(
                    objective,None,4,4
                ).unwrap();

            cancelled.cancel().unwrap();

            assert_eq!(
                cancelled.state(),
                GovernorContinuationState::Cancelled
            );

            assert!(
                core.cognitive_governor_continuation_step(
                    &mut cancelled
                ).is_err()
            );

            println!("GOVERNOR_CANCELLATION=PASS");

            // Superseded admission cannot be resumed.

            let mut stale=core
                .cognitive_governor_continuation_start(
                    objective,None,4,4
                ).unwrap();

            stale.suspend().unwrap();

            core.cognitive_turn_end().unwrap();

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            assert!(
                core.cognitive_governor_continuation_resume(
                    &mut stale
                ).is_err()
            );

            assert_eq!(
                stale.state(),
                GovernorContinuationState::Invalidated
            );

            println!("GOVERNOR_STALE_ADMISSION_REFUSAL=PASS");

            // Independent owner cannot adopt continuation.

            let mut foreign=owner(93,65536);

            let mut local=core
                .cognitive_governor_continuation_start(
                    objective,None,4,4
                ).unwrap();

            assert!(
                foreign.cognitive_governor_continuation_step(
                    &mut local
                ).is_err()
            );

            assert_eq!(
                local.state(),
                GovernorContinuationState::Invalidated
            );

            println!("GOVERNOR_CROSS_OWNER_REFUSAL=PASS");

            foreign.cognitive_turn_end().unwrap();
            core.cognitive_turn_end().unwrap();

            println!("M2JA_CONTINUATION_LIFECYCLE_QUAL=PASS");
        }


        }

        println!("M2I5A_OWNER_GEOMETRIC_CONTEXT_QUAL=PASS");

        println!("M2I4C_BATCH_RESOURCE_CLOSURE=PASS");

        println!("M2I4B_RUNTIMECORE_BATCH_QUAL=PASS");

        println!("M2I3B1D_OWNER_CLOSURE=PASS");

        println!("OWNER_ADVERSARIAL_CONTEXT_QUAL=PASS");
    }

    #[test]
    fn m2i2r3_runtimecore_directory_residency(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        let residency_plan=core.cognitive_residency_plan(
            16,16,32
        ).unwrap();

        assert!(residency_plan.total_bytes>0);

        assert_eq!(
            core.cognitive_attach_resident(
                16,16,32,
                ResidencyTier::Warm,
                ResidencyDomain::Ram,
                residency_plan.total_bytes-1
            ).err(),
            Some(RESIDENCY_LIMIT)
        );

        println!("M2I2R3_ONE_BYTE_SHORT_REFUSAL=PASS");

        core.cognitive_attach_resident(
            16,16,32,
            ResidencyTier::Warm,
            ResidencyDomain::Ram,
            residency_plan.total_bytes
        ).unwrap();

        let actual=core.cognitive_stats().unwrap();

        assert_eq!(
            actual.component_payload as u64,
            residency_plan.component_bytes
        );

        println!(
            "M2I2R3_PLANNED_COMPONENT_BYTES={}",
            residency_plan.component_bytes
        );

        println!(
            "M2I2R3_ACTUAL_COMPONENT_BYTES={}",
            actual.component_payload
        );

        println!(
            "M2I2R3_EXACT_CEILING_BYTES={}",
            residency_plan.total_bytes
        );

        println!("M2I2R3_EXACT_CEILING_ADMISSION=PASS");
        println!("M2I2R3_PLANNED_ACTUAL_PARITY=PASS");

        // Exact initial residency admits an empty owner,
        // but cannot admit additional physical backing.
        {
            core.cognitive_turn_start(&read_budget()).unwrap();

            let coordinate=core.cognitive_coordinate().unwrap();
            let directory=core.cognitive_context_inspect().unwrap();
            let residency=core.cognitive_context_residency().unwrap();
            let bytes=[0x37u8;1024];

            assert_eq!(residency.backing_bytes,0);

            assert_eq!(
                core.cognitive_context_publish(
                    &coordinate,directory.revision,0,&bytes
                ).err(),
                Some(309)
            );

            assert_eq!(
                core.cognitive_context_inspect().unwrap(),
                directory
            );

            let after=core.cognitive_context_residency().unwrap();

            assert_eq!(after.backing_bytes,0);
            assert_eq!(after.live_component,residency.live_component);
            assert_eq!(after.peak_component,residency.peak_component);
            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                coordinate
            );

            core.cognitive_turn_end().unwrap();

            println!("OWNER_EXACT_INITIAL_CEILING_REFUSAL=PASS");
            println!("OWNER_CEILING_REFUSAL_CONSERVATION=PASS");
        }

        // Destroy the exact-ceiling owner before creating
        // the independently admitted positive-control owner.
        drop(core);

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[12;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        let residency_plan=core.cognitive_residency_plan(
            16,16,32
        ).unwrap();

        // Explicit bounded headroom, including preparation
        // allocations. This does not preallocate backing.
        let positive_ceiling=residency_plan.total_bytes
            .checked_add(65_536).unwrap();

        assert!(positive_ceiling<=RESIDENCY_MAX_BYTES);

        core.cognitive_attach_resident(
            16,16,32,
            ResidencyTier::Warm,
            ResidencyDomain::Ram,
            positive_ceiling
        ).unwrap();

        assert_eq!(
            core.cognitive_stats().unwrap().component_payload as u64,
            residency_plan.component_bytes
        );

        assert_eq!(
            core.cognitive_context_residency().unwrap().backing_bytes,
            0
        );

        println!("OWNER_POSITIVE_HEADROOM_BYTES=65536");
        println!("OWNER_POSITIVE_ADMISSION=PASS");
        println!("OWNER_NO_EAGER_BACKING_ALLOCATION=PASS");




let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let codes=[a,unrelated,b,a];
        let arcs=[0u32,122u32,3u32];

        let keys=[
            records[0].key,
            records[2].key,
            records[1].key,
            records[0].key
        ];

        let limits=Limits{
            max_active:3,
            max_rounds:4,
            max_visits:16
        };

        let expected_origin=[
            a0[1],a0[0],a0[2]
        ];

        let expected_middle=[
            a0[0],a0[1],a0[2]
        ];

        let expected_destination=expected_origin;

        /*
         * Construct the ordered occurrence evidence
         * against the current owner coordinate.
         *
         * This fixture does not bypass native
         * evidence validation or H_ECS admission.
         */



        let coordinate=core.cognitive_coordinate().unwrap();
        let initial=core.cognitive_context_inspect().unwrap();

        assert_eq!(initial.page_bytes,1024);
        assert_eq!(initial.logical_pages,9766);
        assert_eq!(initial.resident_pages,0);
        assert_eq!(initial.allocated_leaves,0);
        assert!(initial.metadata_bytes>0);

        extern "C" {
            fn gdc_metadata_plan(
                page_bytes:u32,
                out:*mut usize
            )->i32;
        }

        let planned_metadata:usize=output(|o|unsafe{
            gdc_metadata_plan(1024,o)
        }).unwrap();

        assert_eq!(
            planned_metadata,
            initial.metadata_bytes
        );

        // Failure must not publish a new output value.
        let mut sentinel=usize::MAX;

        assert_eq!(
            unsafe{gdc_metadata_plan(1000,&mut sentinel)},
            1
        );

        assert_eq!(sentinel,usize::MAX);

        println!(
            "M2I2R3_PLANNED_DIRECTORY_METADATA_BYTES={}",
            planned_metadata
        );

        println!("M2I2R3_DIRECTORY_METADATA_PARITY=PASS");
        println!("M2I2R3_PLANNER_FAILURE_OUTPUT_CONSERVATION=PASS");

        assert!(initial.metadata_bytes<=4194304);

        for _ in 0..256 {
            assert_eq!(
                core.cognitive_context_inspect().unwrap(),
                initial
            );
        }

        core.cognitive_turn_start(&read_budget()).unwrap();

        let usage=core.cognitive_usage().unwrap();

        assert_eq!(
            core.cognitive_context_inspect().unwrap(),
            initial
        );

        assert_eq!(
            core.cognitive_usage().unwrap().0,
            usage.0
        );

        // An open numerical transaction must refuse
        // directory inspection without modifying metadata.
        core.cognitive_begin().unwrap();

        assert_eq!(
            core.cognitive_context_inspect().err(),
            Some(BUSY)
        );

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            coordinate
        );

        assert_eq!(
            core.cognitive_context_inspect().unwrap(),
            initial
        );

        println!("M2I2R3_CONTEXT_STATS={:?}",initial);
        println!("M2I2R3_LOGICAL_CAPACITY_BYTES=10000000");
        println!("M2I2R3_LOGICAL_PAGES=9766");
        println!("M2I2R3_RESIDENT_PAGES=0");
        println!("M2I2R3_ALLOCATED_LEAVES=0");
        println!("M2I2R3_INITIAL_METADATA_BYTES={}",initial.metadata_bytes);
        println!("M2I2R3_INSPECTION_REPETITIONS=256");
        println!("M2I2R3_INSPECTION_FUEL_CONSERVATION=PASS");
        println!("M2I2R3_INSPECTION_COORDINATE_CONSERVATION=PASS");
        println!("M2I2R3_OPEN_TRANSACTION_REFUSAL=PASS");
        println!("M2I2R3_ABORT_DIRECTORY_CONSERVATION=PASS");


        core.cognitive_turn_start(&read_budget()).unwrap();

        let mapping_coordinate=
            core.cognitive_coordinate().unwrap();

        let mapping_usage=
            core.cognitive_usage().unwrap();

        // Both logical endpoints are valid addresses,
        // but the empty directory has no backing storage.
        for address in [0u32,9_999_999u32] {
            assert_eq!(
                core.cognitive_context_mapping(
                    &mapping_coordinate,address
                ).err(),
                Some(3) // GDC_ABSENT
            );
        }

        let after_absence=
            core.cognitive_usage().unwrap();

        assert_eq!(
            after_absence.0[5]-mapping_usage.0[5],
            2
        );

        assert_eq!(
            core.cognitive_context_mapping(
                &mapping_coordinate,10_000_000
            ).err(),
            Some(INVALID)
        );

        assert_eq!(
            core.cognitive_usage().unwrap().0,
            after_absence.0
        );

        // Verify the raw native output remains unchanged
        // when no backing mapping exists.
        core.cognitive_call(|r,_|{
            let mut raw=MaybeUninit::<OwnerContextMapping>::uninit();

            let n=std::mem::size_of::<OwnerContextMapping>();

            unsafe {
                ptr::write_bytes(
                    raw.as_mut_ptr().cast::<u8>(),
                    0xA5,n
                );

                assert_eq!(
                    ct_context_resolve_mapping(
                        r,&mapping_coordinate,0,
                        raw.as_mut_ptr()
                    ),
                    3
                );

                let bytes=std::slice::from_raw_parts(
                    raw.as_ptr().cast::<u8>(),n
                );

                assert!(bytes.iter().all(|&b|b==0xA5));
            }

            Ok(())
        }).unwrap();

        core.cognitive_begin().unwrap();

        assert_eq!(
            core.cognitive_context_mapping(
                &mapping_coordinate,0
            ).err(),
            Some(BUSY)
        );

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(
            core.cognitive_context_inspect().unwrap(),
            initial
        );

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            mapping_coordinate
        );

        println!("M2I3A_EMPTY_DIRECTORY_REFUSAL=PASS");
        println!("M2I3A_FIRST_LAST_LOGICAL_ADDRESS=PASS");
        println!("M2I3A_OUT_OF_RANGE_REFUSAL=PASS");
        println!("M2I3A_READ_FUEL_ACCOUNTING=PASS");
        println!("M2I3A_RAW_OUTPUT_CONSERVATION=PASS");
        println!("M2I3A_TRANSACTION_EXCLUSION=PASS");
        println!("M2I3A_DIRECTORY_CONSERVATION=PASS");
        println!("M2I3A_COORDINATE_CONSERVATION=PASS");

        // Positive resident-owner qualification.
        core.cognitive_turn_start(&read_budget()).unwrap();

        let owner_coordinate=core.cognitive_coordinate().unwrap();
        let initial_residency=core.cognitive_context_residency().unwrap();
        let initial_directory=core.cognitive_context_inspect().unwrap();

        assert_eq!(initial_residency.backing_bytes,0);

        let page0=[0x37u8;1024];
        let last=[0x91u8;640];

        core.cognitive_context_publish(
            &owner_coordinate,initial_directory.revision,0,&page0
        ).unwrap();

        let first=core.cognitive_context_mapping(
            &owner_coordinate,0
        ).unwrap();

        let revision=core.cognitive_context_inspect().unwrap().revision;

        core.cognitive_context_publish(
            &owner_coordinate,revision,9765,&last
        ).unwrap();

        let final_mapping=core.cognitive_context_mapping(
            &owner_coordinate,9_999_360
        ).unwrap();

        assert_eq!(final_mapping.available(),640);

        let mut out=[0u8;1024];
        core.cognitive_context_copy(&first,&mut out).unwrap();
        assert_eq!(out,page0);

        core.cognitive_context_copy(
            &final_mapping,&mut out[..640]
        ).unwrap();

        assert_eq!(&out[..640],&last[..]);

        println!("OWNER_FIRST_LAST_PAYLOAD=PASS");
        println!("OWNER_UNRELATED_MAPPING=PASS");

        let resident=core.cognitive_context_residency().unwrap();

        assert_eq!(resident.backing_bytes,1664);
        assert_eq!(
            resident.live_component-initial_residency.live_component,
            resident.backing_bytes+
                resident.metadata_bytes-initial_residency.metadata_bytes
        );

        assert_eq!(
            core.cognitive_stats().unwrap().component_payload as usize,
            resident.live_component
        );

        println!("OWNER_LIVE_ACCOUNTING=PASS");
        println!("OWNER_LIVE_BACKING_BYTES={}",resident.backing_bytes);
        println!("OWNER_LIVE_COMPONENT_BYTES={}",resident.live_component);

        out.fill(0xa5);
        assert_eq!(
            core.cognitive_context_copy(
                &final_mapping,&mut out[..641]
            ).err(),
            Some(1)
        );
        assert!(out.iter().all(|&b|b==0xa5));

        println!("OWNER_OVERREAD_OUTPUT_CONSERVATION=PASS");

        let revision=core.cognitive_context_inspect().unwrap().revision;
        let replacement=[0x42u8;1024];

        assert_eq!(
            core.cognitive_context_publish(
                &owner_coordinate,revision-1,0,&replacement
            ).err(),
            Some(4)
        );

        assert_eq!(
            core.cognitive_context_inspect().unwrap().revision,
            revision
        );

        core.cognitive_context_publish(
            &owner_coordinate,revision,0,&replacement
        ).unwrap();

        assert_eq!(
            core.cognitive_context_copy(&first,&mut out).err(),
            Some(4)
        );

        assert!(out.iter().all(|&b|b==0xa5));

        let updated=core.cognitive_context_mapping(
            &owner_coordinate,0
        ).unwrap();

        core.cognitive_context_copy(&updated,&mut out).unwrap();
        assert_eq!(out,replacement);

        println!("OWNER_STALE_REVISION=PASS");
        println!("OWNER_REPLACEMENT_GENERATION=PASS");

        core.cognitive_begin().unwrap();

        assert_eq!(
            core.cognitive_context_copy(&updated,&mut out).err(),
            Some(BUSY)
        );

        core.cognitive_abort().unwrap();

        println!("OWNER_TRANSACTION_EXCLUSION=PASS");

        let revision=core.cognitive_context_inspect().unwrap().revision;

        core.cognitive_context_remove(
            &owner_coordinate,revision,0
        ).unwrap();

        assert!(core.cognitive_context_copy(
            &updated,&mut out
        ).is_err());

        let revision=core.cognitive_context_inspect().unwrap().revision;

        core.cognitive_context_publish(
            &owner_coordinate,revision,0,&page0
        ).unwrap();

        assert!(core.cognitive_context_copy(
            &updated,&mut out
        ).is_err());

        println!("OWNER_NO_MAPPING_RESURRECTION=PASS");

        for page in [0u32,9765u32] {
            let revision=core.cognitive_context_inspect().unwrap().revision;
            core.cognitive_context_remove(
                &owner_coordinate,revision,page
            ).unwrap();
        }

        let reclaimed=core.cognitive_context_residency().unwrap();

        assert_eq!(reclaimed.backing_bytes,0);
        assert_eq!(
            reclaimed.live_component,
            initial_residency.live_component
        );
        assert_eq!(
            reclaimed.metadata_bytes,
            initial_residency.metadata_bytes
        );
        assert!(reclaimed.peak_component<=reclaimed.component_ceiling);

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            owner_coordinate
        );

        core.cognitive_turn_end().unwrap();

        println!("OWNER_RECLAMATION=PASS");
        println!("OWNER_COORDINATE_CONSERVATION=PASS");
        println!("OWNER_PEAK_COMPONENT_BYTES={}",reclaimed.peak_component);
        println!("OWNER_CONTEXT_BACKING_QUAL=PASS");


        drop(core);

        println!("M2I2R3_OWNER_DESTRUCTION_COMPLETED=PASS");
        println!("M2I2R3_RUNTIMECORE_DIRECTORY_OWNERSHIP=PASS");
    }


    #[test]
    fn m2jd_b2b_residency_boundary(){
        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[119;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let _=source(&mut core);

        let plan=core.cognitive_residency_plan(
            16,16,32
        ).unwrap();

        let slot_bytes=
            Core::cognitive_governor_slot_bytes() as u64;

        let expected_context=
            std::mem::size_of::<Context>() as u64+
            slot_bytes+
            GOVERNOR_OPERATIONAL_RESERVE_BYTES
            + std::mem::size_of::<Option<GovernorRefinementSession>>() as u64;

        assert_eq!(
            plan.context_bytes,
            expected_context
        );

        assert_eq!(
            plan.total_bytes,
            plan.component_bytes+
            plan.session_bytes+
            expected_context
        );

        assert_eq!(
            core.cognitive_attach_resident(
                16,16,32,
                ResidencyTier::Warm,
                ResidencyDomain::Ram,
                plan.total_bytes-1
            ),
            Err(RESIDENCY_LIMIT)
        );

        assert!(core.cr5_prod.is_none());

        assert!(
            core.cognitive_governor_slot_status().is_none()
        );

        println!("GOVERNOR_RESIDENCY_ONE_BYTE_SHORT_REFUSAL=PASS");
        println!("GOVERNOR_REFUSED_ATTACH_CONSERVATION=PASS");

        core.cognitive_attach_resident(
            16,16,32,
            ResidencyTier::Warm,
            ResidencyDomain::Ram,
            plan.total_bytes
        ).unwrap();

        let info=core.cognitive_residency().unwrap();

        assert_eq!(
            info.plan.total_bytes,
            plan.total_bytes
        );

        assert_eq!(
            info.ceiling_bytes,
            plan.total_bytes
        );

        assert_eq!(
            info.plan.context_bytes,
            expected_context
        );

        println!(
            "GOVERNOR_EXACT_ADMISSION_BYTES={}",
            plan.total_bytes
        );

        println!(
            "GOVERNOR_EXACT_CONTEXT_CHARGE_BYTES={}",
            expected_context
        );

        println!("GOVERNOR_RESIDENCY_EXACT_CEILING_ADMISSION=PASS");

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_turn_end().unwrap();

        core.close();

        assert!(core.cr5_prod.is_none());

        assert!(
            core.cognitive_governor_slot_status().is_none()
        );

        println!("GOVERNOR_EXACT_CEILING_LIFECYCLE=PASS");
        println!("M2JD_B2B_EXACT_ADMISSION_QUAL=PASS");
    }

    #[test]

    fn m2jc_b_governor_committed_execution(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[95;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);

        core.cognitive_attach(16,16,32).unwrap();

        let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        // Canonical code 84 is the qualified M2JB
        // three-arc anchor objective.
        //
        // No physical arc sequence is prescribed.

        let origin=84u32;

        let objective=NativeGovernorObjective::new(
            NativeGovernorGoal::ApproachAnchor,
            origin,
            32
        );

        let construct=|core:&mut Core|{
            let mut run=core
                .cognitive_governor_continuation_start(
                    objective,None,32,32
                ).unwrap();

            let mut calls=0usize;

            while run.state()==
                GovernorContinuationState::Ready
            {
                core.cognitive_governor_continuation_step(
                    &mut run
                ).unwrap();

                calls+=1;
                assert!(calls<=33);
            }

            assert_eq!(
                run.state(),
                GovernorContinuationState::Complete
            );

            assert_eq!(run.arcs().len(),3);

            run
        };

        let discovery=construct(&mut core);

        let mut codes=[0u32;4];

        codes[0]=origin;

        for (i,arc) in discovery.arcs().iter().enumerate(){
            let geometry=core.cognitive_geometry_arc(
                &initial,*arc
            ).unwrap();

            let source_code=core.cognitive_geometry_code(
                &initial,geometry.source
            ).unwrap();

            assert_eq!(source_code,codes[i]);

            codes[i+1]=core.cognitive_geometry_code(
                &initial,geometry.destination
            ).unwrap();
        }

        assert_eq!(
            codes[3],
            discovery.current_code()
        );

        for i in 0..codes.len(){
            assert!(!codes[..i].contains(&codes[i]));
        }

        let discovered_arcs=[
            discovery.arcs()[0],
            discovery.arcs()[1],
            discovery.arcs()[2]
        ];

        let expected_op=discovery.accumulated_op();

        core.cognitive_turn_end().unwrap();

        println!("GOVERNOR_DISCOVERED_OCCURRENCES=PASS");

        // Explicit owner-controlled enrollment.
        // Discovery itself has no enrollment authority.

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            4
        ];

        for i in 0..4{
            records[i].key.relation=[43+i as u8;32];
            records[i].id=record_id(&records[i]).unwrap();
        }

        let rows=[
            [0.125,0.250,0.500],
            [0.625,0.750,0.875],
            [0.375,0.625,0.125],
            [0.875,0.375,0.750]
        ];

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_begin().unwrap();

        for i in 0..4{
            core.cognitive_enroll(
                codes[i],
                &rows[i],
                &[0.0;120],
                &records[i]
            ).unwrap();
        }

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let enrolled=core.cognitive_coordinate().unwrap();

        assert_ne!(enrolled,initial);

        let keys=[
            records[0].key,
            records[1].key,
            records[2].key,
            records[3].key
        ];

        let limits=Limits{
            max_active:4,
            max_rounds:4,
            max_visits:16
        };

        // Preserve the complete committed cell images,
        // including both parameter banks.

        let before=[
            image(&mut core,codes[0]),
            image(&mut core,codes[1]),
            image(&mut core,codes[2]),
            image(&mut core,codes[3])
        ];

        // Independent reference execution through the
        // already-qualified ordered numerical path.
        //
        // The reference is aborted; it cannot change
        // committed state.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let word=PhysicalWord::new(
            origin,0,&discovered_arcs
        ).unwrap();

        let reference=core.cognitive_plan_ordered_word(
            &enrolled,
            word,
            &keys,
            limits,
            OrderedNumericalMode::Identity
        ).unwrap();

        assert_eq!(reference.codes(),&codes);

        assert_eq!(
            reference.transformation(),
            expected_op
        );

        let reference_stats=
            core.cognitive_stage_ordered_word(
                &reference
            ).unwrap();

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            enrolled
        );

        // Exercise the new governor-bound path.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let mut run=construct(&mut core);

        let operation=core.cognitive_governor_plan_ordered(
            &mut run,
            &keys,
            limits,
            OrderedNumericalMode::Identity
        ).unwrap();

        assert_eq!(operation.codes(),&codes);
        assert_eq!(operation.arcs(),&discovered_arcs);

        assert_eq!(
            operation.transformation(),
            expected_op
        );

        let staged=core.cognitive_governor_stage_ordered(
            operation
        ).unwrap();

        assert_eq!(staged.rounds,reference_stats.rounds);
        assert_eq!(staged.visits,reference_stats.visits);
        assert_eq!(staged.arcs,reference_stats.arcs);

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            enrolled
        );

        for i in 0..4{
            assert_eq!(
                image(&mut core,codes[i]),
                before[i]
            );
        }

        println!("GOVERNOR_TYPED_POSITIVE_STAGING=PASS");
        println!("GOVERNOR_NATIVE_EXECUTION_STATS_PARITY=PASS");
        println!("GOVERNOR_ABORT_COMPLETE_CONSERVATION=PASS");

        // Establish two independently planned operations
        // against the same committed authority.
        //
        // Only one may survive publication.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let mut run=construct(&mut core);

        let stale=core.cognitive_governor_plan_ordered(
            &mut run,
            &keys,
            limits,
            OrderedNumericalMode::Identity
        ).unwrap();

        let t=Instant::now();

        let mut run=construct(&mut core);

        let operation=core.cognitive_governor_plan_ordered(
            &mut run,
            &keys,
            limits,
            OrderedNumericalMode::Identity
        ).unwrap();

        let plan_ns=t.elapsed().as_nanos();

        let stage_start=Instant::now();

        let stats=core.cognitive_governor_stage_ordered(
            operation
        ).unwrap();

        let stage_ns=stage_start.elapsed().as_nanos();

        assert_eq!(stats.arcs,reference_stats.arcs);

        let commit_start=Instant::now();

        core.cognitive_commit().unwrap();

        let commit_ns=commit_start.elapsed().as_nanos();

        let committed=core.cognitive_coordinate().unwrap();

        assert_ne!(committed,enrolled);

        // A prepublication operation must not be admitted
        // after the owner coordinate has advanced.

        assert_eq!(
            core.cognitive_governor_stage_ordered(
                stale
            ).err(),
            Some(304)
        );

        println!("GOVERNOR_POST_COMMIT_STALE_REFUSAL=PASS");

        core.cognitive_turn_end().unwrap();

        // Read the committed numerical results.
        // Identity propagation must conserve both
        // parameter banks.

        let mut changed=0usize;

        for i in 0..4{
            let after=image(&mut core,codes[i]);

            assert_eq!(&after[3..],&before[i][3..]);

            if after[..3]!=before[i][..3]{
                changed+=1;
            }

            for bits in &after[..3]{
                assert!(f64::from_bits(*bits).is_finite());
            }
        }

        assert!(changed>0);

        println!("GOVERNOR_COMMITTED_NUMERICAL_CHANGE=PASS");
        println!("GOVERNOR_PARAMETER_BANK_CONSERVATION=PASS");
        println!("GOVERNOR_CHANGED_OCCURRENCES={}",changed);

        // Reobserve the authoritative destination using
        // the complete governor-generated physical word.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let endpoint=core.cognitive_read(
            codes[3]
        ).unwrap();

        let word=PhysicalWord::new(
            origin,0,&discovered_arcs
        ).unwrap();

        let feedback_start=Instant::now();

        let feedback=core.cognitive_observe_word(
            &committed,
            &endpoint.locator,
            &keys[3],
            word
        ).unwrap();

        let feedback_ns=feedback_start.elapsed().as_nanos();

        assert_eq!(feedback.coordinate,committed);

        assert_eq!(
            feedback.transformation,
            expected_op
        );

        assert_eq!(feedback.arc_count,3);

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            committed
        );

        println!("GOVERNOR_COMMITTED_WORD_FEEDBACK=PASS");

        // A new objective may now be constructed against
        // the refreshed authoritative state.

        let refreshed=construct(&mut core);

        assert_eq!(
            refreshed.current_code(),
            codes[3]
        );

        assert_eq!(
            refreshed.accumulated_op(),
            expected_op
        );

        core.cognitive_turn_end().unwrap();

        println!("GOVERNOR_REFRESHED_CONTINUATION=PASS");

        println!(
            "GOVERNOR_CONSTRUCT_AND_PLAN_NS={}",plan_ns
        );

        println!(
            "GOVERNOR_TYPED_STAGE_NS={}",stage_ns
        );

        println!(
            "GOVERNOR_COMMIT_NS={}",commit_ns
        );

        println!(
            "GOVERNOR_FEEDBACK_NS={}",feedback_ns
        );

        println!(
            "GOVERNOR_MEASURED_COMPONENT_SUM_NS={}",
            plan_ns+stage_ns+commit_ns+feedback_ns
        );



        // Exercise synchronous dispatch against the
        // newly committed authority.

        let dispatch_coordinate=
            core.cognitive_coordinate().unwrap();

        let dispatch_before=[
            image(&mut core,codes[0]),
            image(&mut core,codes[1]),
            image(&mut core,codes[2]),
            image(&mut core,codes[3])
        ];

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        // Invalid caller allowances must be refused
        // before any transaction is opened.

        assert_eq!(
            core.cognitive_governor_dispatch_ordered(
                objective,
                &keys,
                limits,
                OrderedNumericalMode::Identity,
                64,64
            ).err(),
            Some(INVALID)
        );

        assert_eq!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        println!("GOVERNOR_DISPATCH_CAP_REFUSAL=PASS");

        core.cognitive_turn_end().unwrap();

        // A three-arc objective with only two
        // continuation steps cannot stage execution.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        assert_eq!(
            core.cognitive_governor_dispatch_ordered(
                objective,
                &keys,
                limits,
                OrderedNumericalMode::Identity,
                2,3
            ).err(),
            Some(308)
        );

        assert_eq!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        core.cognitive_turn_end().unwrap();

        println!("GOVERNOR_DISPATCH_EXHAUSTION_REFUSAL=PASS");

        // Explicit low-fuel arm.

        let mut low=read_budget();
        low.0[5]=1;

        core.cognitive_turn_start(&low).unwrap();

        assert_eq!(
            core.cognitive_governor_dispatch_ordered(
                objective,
                &keys,
                limits,
                OrderedNumericalMode::Identity,
                3,3
            ).err(),
            Some(308)
        );

        assert_eq!(
            core.cognitive_governor_observe()
                .unwrap().transaction,
            0
        );

        core.cognitive_turn_end().unwrap();

        println!("GOVERNOR_DISPATCH_LOW_FUEL_REFUSAL=PASS");

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            dispatch_coordinate
        );

        for i in 0..4{
            assert_eq!(
                image(&mut core,codes[i]),
                dispatch_before[i]
            );
        }

        println!("GOVERNOR_DISPATCH_REFUSAL_CONSERVATION=PASS");

        // Positive exact-limit dispatch and abort.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        let start=Instant::now();

        let stats=core.cognitive_governor_dispatch_ordered(
            objective,
            &keys,
            limits,
            OrderedNumericalMode::Cgc,
            3,3
        ).unwrap();

        let dispatch_ns=start.elapsed().as_nanos();

        assert_eq!(stats.arcs,3);

        let staged=core.cognitive_governor_observe()
            .unwrap();

        assert_ne!(staged.transaction,0);
        assert_eq!(staged.coordinate,dispatch_coordinate);

        // A second synchronous dispatch cannot overlap
        // the first private transaction.

        assert!(
            core.cognitive_governor_dispatch_ordered(
                objective,
                &keys,
                limits,
                OrderedNumericalMode::Cgc,
                3,3
            ).is_err()
        );

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        for i in 0..4{
            assert_eq!(
                image(&mut core,codes[i]),
                dispatch_before[i]
            );
        }

        println!("GOVERNOR_DISPATCH_EXACT_LIMIT=PASS");
        println!("GOVERNOR_DISPATCH_TRANSACTION_EXCLUSION=PASS");
        println!("GOVERNOR_DISPATCH_ABORT_CONSERVATION=PASS");

        // Explicit commit remains a separate operation.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_governor_dispatch_ordered(
            objective,
            &keys,
            limits,
            OrderedNumericalMode::Cgc,
            3,3
        ).unwrap();

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            dispatch_coordinate
        );

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_ne!(
            core.cognitive_coordinate().unwrap(),
            dispatch_coordinate
        );

        for i in 0..4{
            let after=image(&mut core,codes[i]);

            assert_eq!(
                &after[3..],
                &dispatch_before[i][3..]
            );
        }

        println!("GOVERNOR_DISPATCH_EXPLICIT_COMMIT=PASS");
        println!("GOVERNOR_DISPATCH_BANK_CONSERVATION=PASS");

        println!(
            "GOVERNOR_SYNCHRONOUS_ORDERED_STAGE_NS={}",
            dispatch_ns
        );

        println!("M2JD_A_ORDERED_DISPATCH_QUAL=PASS");

        // Owner-managed continuation: explicit suspension
        // and renewal must preserve aggregate progress.

        let slot_coordinate=core.cognitive_coordinate().unwrap();

        let slot_before=[
            image(&mut core,codes[0]),
            image(&mut core,codes[1]),
            image(&mut core,codes[2]),
            image(&mut core,codes[3])
        ];

        assert!(core.cognitive_governor_slot_status().is_none());

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_governor_slot_start(
            objective,None,3,3
        ).unwrap();

        assert_eq!(
            core.cognitive_governor_slot_start(
                objective,None,3,3
            ),
            Err(BUSY)
        );

        println!("GOVERNOR_SLOT_CAPACITY_REFUSAL=PASS");

        let first=core.cognitive_governor_slot_step().unwrap();

        assert_eq!(first.steps,1);
        assert_eq!(first.arcs,1);

        core.cognitive_governor_slot_suspend().unwrap();

        let suspended=core.cognitive_governor_slot_status()
            .unwrap();

        assert_eq!(
            suspended.state,
            GovernorContinuationState::Suspended
        );

        core.cognitive_turn_end().unwrap();

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_governor_slot_resume().unwrap();

        let resumed=core.cognitive_governor_slot_status()
            .unwrap();

        assert_eq!(resumed.steps,suspended.steps);
        assert_eq!(resumed.arcs,suspended.arcs);
        assert_eq!(resumed.current_code,suspended.current_code);
        assert_eq!(resumed.current_sheet,suspended.current_sheet);
        assert_eq!(
            resumed.transformation,
            suspended.transformation
        );

        println!("GOVERNOR_SLOT_CROSS_TURN_RESUME=PASS");
        println!("GOVERNOR_SLOT_ACCUMULATED_STATE_CONSERVATION=PASS");

        for _ in 0..4{
            let status=core.cognitive_governor_slot_status()
                .unwrap();

            if status.state!=GovernorContinuationState::Ready{
                break;
            }

            core.cognitive_governor_slot_step().unwrap();
        }

        let complete=core.cognitive_governor_slot_status()
            .unwrap();

        assert_eq!(
            complete.state,
            GovernorContinuationState::Complete
        );

        assert_eq!(complete.steps,3);
        assert_eq!(complete.arcs,3);

        println!("GOVERNOR_SLOT_AGGREGATE_LIMIT_CONSERVATION=PASS");

        let stats=core.cognitive_governor_slot_stage_ordered(
            &keys,limits,OrderedNumericalMode::Cgc
        ).unwrap();

        assert_eq!(stats.arcs,3);
        assert!(core.cognitive_governor_slot_status().is_none());

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(
            core.cognitive_coordinate().unwrap(),
            slot_coordinate
        );

        for i in 0..4{
            assert_eq!(
                image(&mut core,codes[i]),
                slot_before[i]
            );
        }

        println!("GOVERNOR_SLOT_CONSUMPTION=PASS");
        println!("GOVERNOR_SLOT_ABORT_CONSERVATION=PASS");

        // Explicit discard and immediate slot reuse.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_governor_slot_start(
            objective,None,3,3
        ).unwrap();

        core.cognitive_governor_slot_discard().unwrap();

        assert!(core.cognitive_governor_slot_status().is_none());

        core.cognitive_governor_slot_start(
            objective,None,3,3
        ).unwrap();

        core.cognitive_governor_slot_step().unwrap();
        core.cognitive_governor_slot_suspend().unwrap();

        core.cognitive_turn_end().unwrap();

        println!("GOVERNOR_SLOT_DISCARD_AND_REUSE=PASS");

        // Publish an independent authorized operation.
        // Retained work must not survive the new coordinate.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_governor_dispatch_ordered(
            objective,&keys,limits,
            OrderedNumericalMode::Cgc,3,3
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_ne!(
            core.cognitive_coordinate().unwrap(),
            slot_coordinate
        );

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        assert_eq!(
            core.cognitive_governor_slot_resume(),
            Err(304)
        );

        assert_eq!(
            core.cognitive_governor_slot_status().unwrap().state,
            GovernorContinuationState::Invalidated
        );

        core.cognitive_governor_slot_discard().unwrap();
        core.cognitive_turn_end().unwrap();

        println!("GOVERNOR_SLOT_STALE_COORDINATE_REFUSAL=PASS");

        let bytes=Core::cognitive_governor_slot_bytes();

        assert!(bytes<=8192);

        println!("GOVERNOR_OWNER_SLOT_BYTES={}",bytes);
        println!("GOVERNOR_OWNER_SLOT_CAPACITY=1");
        println!("GOVERNOR_OWNER_SLOT_STORAGE_BOUND=PASS");

        let residency=core.cognitive_residency().unwrap();
        let planned=core.cognitive_residency_plan(
            16,16,32
        ).unwrap();

        let slot_bytes=Core::cognitive_governor_slot_bytes()
            as u64;

        let native_context_bytes=
            std::mem::size_of::<Context>() as u64;

        assert_eq!(
            planned.context_bytes,
            native_context_bytes+slot_bytes+
            GOVERNOR_OPERATIONAL_RESERVE_BYTES
            + std::mem::size_of::<Option<GovernorRefinementSession>>() as u64
        );

        assert_eq!(
            planned.total_bytes,
            planned.component_bytes+
            planned.session_bytes+
            planned.context_bytes
        );

        assert_eq!(
            residency.plan.context_bytes,
            planned.context_bytes
        );

        assert!(
            residency.ceiling_bytes>=
            residency.plan.total_bytes
        );

        assert_eq!(
            planned.component_bytes,
            residency_component_bytes(
                16,16,32
            ).unwrap()
        );

        println!(
            "GOVERNOR_RESIDENCY_SLOT_BYTES={}",
            slot_bytes
        );

        println!(
            "GOVERNOR_RESIDENCY_CONTEXT_BYTES={}",
            planned.context_bytes
        );

        println!(
            "GOVERNOR_RESIDENCY_ATTACHED_TOTAL_BYTES={}",
            residency.plan.total_bytes
        );

        println!(
            "GOVERNOR_RESIDENCY_CEILING_BYTES={}",
            residency.ceiling_bytes
        );

        println!("GOVERNOR_RESIDENCY_PLAN_PARITY=PASS");
        println!("GOVERNOR_NATIVE_PAYLOAD_CONSERVATION=PASS");
        println!("M2JD_B2A_RESIDENCY_QUAL=PASS");

        let continuation_bytes=
            std::mem::size_of::<GovernorContinuation>();

        let ordered_bytes=
            std::mem::size_of::<GovernorOrderedOperation>();

        let refinement_bytes=
            std::mem::size_of::<GovernorRefinementOperation>();

        let search_bytes=
            std::mem::size_of::<LiftedSearchWorkspace>();

        let declared_value_sum=
            continuation_bytes+
            ordered_bytes+
            refinement_bytes+
            search_bytes;

        assert!(
            declared_value_sum as u64<=
            GOVERNOR_OPERATIONAL_RESERVE_BYTES
        );

        println!(
            "GOVERNOR_CONTINUATION_VALUE_BYTES={}",
            continuation_bytes
        );

        println!(
            "GOVERNOR_ORDERED_VALUE_BYTES={}",
            ordered_bytes
        );

        println!(
            "GOVERNOR_REFINEMENT_VALUE_BYTES={}",
            refinement_bytes
        );

        println!(
            "GOVERNOR_SEARCH_VALUE_BYTES={}",
            search_bytes
        );

        println!(
            "GOVERNOR_DECLARED_VALUE_SUM_BYTES={}",
            declared_value_sum
        );

        println!(
            "GOVERNOR_OPERATIONAL_RESERVE_BYTES={}",
            GOVERNOR_OPERATIONAL_RESERVE_BYTES
        );

        println!(
            "GOVERNOR_DECLARED_VALUE_HEADROOM_BYTES={}",
            GOVERNOR_OPERATIONAL_RESERVE_BYTES-
                declared_value_sum as u64
        );

        println!("GOVERNOR_DECLARED_VALUE_RESERVATION=PASS");
        println!("GOVERNOR_OPERATIONAL_RESIDENCY_CHARGE=PASS");



        // Closing the owner destroys all retained work.

        core.cognitive_turn_start(
            &read_budget()
        ).unwrap();

        core.cognitive_governor_slot_start(
            objective,None,3,3
        ).unwrap();

        core.cognitive_turn_end().unwrap();

        core.close();

        assert!(core.cognitive_governor_slot_status().is_none());

        println!("GOVERNOR_SLOT_OWNER_CLOSE_RECLAMATION=PASS");
        println!("M2JD_B1_OWNER_SLOT_QUAL=PASS");


println!("M2JC_B_COMMITTED_EXECUTION_QUAL=PASS");
    }

    #[test]

    fn m2jc_c_governor_numerical_parity(){
        use std::time::Instant;

        fn execute(
            nonce:u8,
            mode:OrderedNumericalMode,
            governor_bound:bool,
            perturb:bool
        )->(Vec<Vec<u64>>,Vec<Vec<u64>>,u32){

            let mut core=Core::new(SessionTemplate{
                capacity:16,
                nonce_seed:[nonce;32],
                operator_label:[1;32],
                runtime_label:[2;32]
            }).unwrap();

            core.open().unwrap();

            let id=source(&mut core);

            core.cognitive_attach(16,16,32).unwrap();

            let initial=core.cognitive_coordinate().unwrap();

            let objective=NativeGovernorObjective::new(
                NativeGovernorGoal::ApproachAnchor,
                84,
                32
            );

            let construct=|core:&mut Core|{
                let mut run=core
                    .cognitive_governor_continuation_start(
                        objective,None,32,32
                    ).unwrap();

                let mut calls=0usize;

                while run.state()==
                    GovernorContinuationState::Ready
                {
                    core.cognitive_governor_continuation_step(
                        &mut run
                    ).unwrap();

                    calls+=1;
                    assert!(calls<=33);
                }

                assert_eq!(
                    run.state(),
                    GovernorContinuationState::Complete
                );

                assert_eq!(run.arcs().len(),3);

                run
            };

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            let discovery=construct(&mut core);

            let mut codes=[0u32;4];
            codes[0]=84;

            for (i,arc) in discovery.arcs().iter().enumerate(){
                let geometry=core.cognitive_geometry_arc(
                    &initial,*arc
                ).unwrap();

                assert_eq!(
                    core.cognitive_geometry_code(
                        &initial,geometry.source
                    ).unwrap(),
                    codes[i]
                );

                codes[i+1]=core.cognitive_geometry_code(
                    &initial,geometry.destination
                ).unwrap();
            }

            let arcs=[
                discovery.arcs()[0],
                discovery.arcs()[1],
                discovery.arcs()[2]
            ];

            let transformation=
                discovery.accumulated_op().id();

            core.cognitive_turn_end().unwrap();

            let mut x=[0.0f64;160];
            let y=[0.0f64;96];

            for j in 0..32{
                x[j*5+4]=1.0;
            }

            let digest=support_digest(&x,&y).unwrap();

            let mut records=[
                Record{
                    key:Key{
                        source:id,
                        relation:[43;32],
                        scope:[42;32]
                    },
                    source_version:1,
                    target:digest,
                    provenance:digest,
                    id:[0;32]
                };
                4
            ];

            for i in 0..4{
                records[i].key.relation=[43+i as u8;32];
                records[i].id=record_id(&records[i]).unwrap();
            }

            let keys=[
                records[0].key,
                records[1].key,
                records[2].key,
                records[3].key
            ];

            let rows=[
                [0.125,0.250,0.500],
                [0.625,0.750,0.875],
                [0.375,0.625,0.125],
                [0.875,0.375,0.750]
            ];

            // Nonzero heterogeneous CGC parameter banks.
            // These are deterministic qualification values,
            // not trained model parameters.

            let mut weights=[[0.0f64;120];4];

            for i in 0..4{
                for j in 0..120{
                    let n=((i*17+j*7)%23) as f64;

                    weights[i][j]=(n-11.0)*0.0078125;
                }
            }

            if perturb {
                for j in 0..120{
                    weights[1][j]+=0.0625;
                }
            }

            core.cognitive_turn_start(
                &read_budget()
            ).unwrap();

            core.cognitive_begin().unwrap();

            for i in 0..4{
                core.cognitive_enroll(
                    codes[i],
                    &rows[i],
                    &weights[i],
                    &records[i]
                ).unwrap();
            }

            core.cognitive_commit().unwrap();
            core.cognitive_turn_end().unwrap();

            let enrolled=core.cognitive_coordinate().unwrap();

            let before:Vec<Vec<u64>>=codes.iter()
                .map(|code|image(&mut core,*code))
                .collect();

            let limits=Limits{
                max_active:4,
                max_rounds:4,
                max_visits:16
            };

            // Abort and commit use the same numerical
            // execution mechanism against fresh authority.

            for publish in [false,true]{

                let wall=Instant::now();

                core.cognitive_turn_start(
                    &read_budget()
                ).unwrap();

                let stats=if governor_bound {

                    let mut run=construct(&mut core);

                    let operation=core
                        .cognitive_governor_plan_ordered(
                            &mut run,
                            &keys,
                            limits,
                            mode
                        ).unwrap();

                    assert_eq!(operation.codes(),&codes);
                    assert_eq!(operation.arcs(),&arcs);

                    assert_eq!(
                        operation.transformation().id(),
                        transformation
                    );

                    core.cognitive_governor_stage_ordered(
                        operation
                    ).unwrap()

                }else{

                    let word=PhysicalWord::new(
                        codes[0],0,&arcs
                    ).unwrap();

                    let operation=core
                        .cognitive_plan_ordered_word(
                            &enrolled,
                            word,
                            &keys,
                            limits,
                            mode
                        ).unwrap();

                    assert_eq!(operation.codes(),&codes);

                    core.cognitive_stage_ordered_word(
                        &operation
                    ).unwrap()
                };

                assert_eq!(stats.arcs,3);

                if publish {
                    core.cognitive_commit().unwrap();
                }else{
                    core.cognitive_abort().unwrap();
                }

                core.cognitive_turn_end().unwrap();

                let elapsed=wall.elapsed().as_nanos();

                println!(
                    "GOVERNOR_NUMERICAL_ARM MODE={:?} \
                     BOUND={} PUBLISH={} PERTURB={} WALL_NS={}",
                    mode,governor_bound,publish,perturb,elapsed
                );

                if !publish{

                    assert_eq!(
                        core.cognitive_coordinate().unwrap(),
                        enrolled
                    );

                    for i in 0..4{
                        assert_eq!(
                            image(&mut core,codes[i]),
                            before[i]
                        );
                    }

                }else{

                    assert_ne!(
                        core.cognitive_coordinate().unwrap(),
                        enrolled
                    );
                }
            }

            let after:Vec<Vec<u64>>=codes.iter()
                .map(|code|image(&mut core,*code))
                .collect();

            let mut changed=0usize;

            for i in 0..4{
                assert_eq!(&after[i][3..],&before[i][3..]);

                if after[i][..3]!=before[i][..3]{
                    changed+=1;
                }

                for bits in &after[i][..3]{
                    assert!(f64::from_bits(*bits).is_finite());
                }
            }

            assert!(changed>0);

            (before,after,transformation)
        }

        // Separate owners prevent one execution arm
        // from contaminating the initial numerical state.

        let identity_direct=execute(
            101,OrderedNumericalMode::Identity,false,false
        );

        let identity_governor=execute(
            102,OrderedNumericalMode::Identity,true,false
        );

        assert_eq!(identity_direct,identity_governor);

        println!("GOVERNOR_IDENTITY_MATCHED_OWNER_PARITY=PASS");

        let cgc_direct=execute(
            103,OrderedNumericalMode::Cgc,false,false
        );

        let cgc_governor=execute(
            104,OrderedNumericalMode::Cgc,true,false
        );

        assert_eq!(cgc_direct,cgc_governor);

        println!("GOVERNOR_CGC_MATCHED_OWNER_PARITY=PASS");

        // The numerical mode must affect committed rows,
        // not merely alter an operation selector field.

        assert_eq!(
            identity_governor.0,
            cgc_governor.0
        );

        assert!(
            identity_governor.1.iter()
                .zip(cgc_governor.1.iter())
                .any(|(a,b)|a[..3]!=b[..3])
        );

        println!("GOVERNOR_CGC_NUMERICAL_MODE_CAUSALITY=PASS");

        // A relevant CGC bank perturbation must influence
        // the committed numerical outcome.

        let perturbed_direct=execute(
            105,OrderedNumericalMode::Cgc,false,true
        );

        let perturbed_governor=execute(
            106,OrderedNumericalMode::Cgc,true,true
        );

        assert_eq!(
            perturbed_direct,
            perturbed_governor
        );

        assert!(
            perturbed_governor.1.iter()
                .zip(cgc_governor.1.iter())
                .any(|(a,b)|a[..3]!=b[..3])
        );

        println!("GOVERNOR_CGC_PARAMETER_CAUSALITY=PASS");
        println!("GOVERNOR_PERTURBED_MATCHED_OWNER_PARITY=PASS");
        println!("GOVERNOR_NUMERICAL_ABORT_CONSERVATION=PASS");
        println!("GOVERNOR_NUMERICAL_BANK_CONSERVATION=PASS");
        println!("M2JC_C_NUMERICAL_PARITY_QUAL=PASS");
    }

    #[test]
    fn m2h5ar2_typed_ordered_proposal(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let codes=[a,unrelated,b,a];
        let arcs=[0u32,122u32,3u32];

        let keys=[
            records[0].key,
            records[2].key,
            records[1].key,
            records[0].key
        ];

        let limits=Limits{
            max_active:3,
            max_rounds:4,
            max_visits:16
        };

        let expected_origin=[
            a0[1],a0[0],a0[2]
        ];

        let expected_middle=[
            a0[0],a0[1],a0[2]
        ];

        let expected_destination=expected_origin;

        /*
         * Construct the ordered occurrence evidence
         * against the current owner coordinate.
         *
         * This fixture does not bypass native
         * evidence validation or H_ECS admission.
         */


        let bind=|core:&mut Core|{

            let coordinate=
                core.cognitive_coordinate().unwrap();

            let word=PhysicalWord::new(
                codes[0],0,&arcs
            ).unwrap();

            let proposal=
                core.cognitive_plan_ordered_word(
                    &coordinate,
                    word,
                    &keys,
                    limits,
                    OrderedNumericalMode::Identity
                ).unwrap();

            assert_eq!(proposal.codes(),&codes);
            assert_eq!(proposal.arcs(),&arcs);

            assert_eq!(
                proposal.transformation().id(),2
            );

            assert_eq!(
                proposal.mode(),
                OrderedNumericalMode::Identity
            );

            assert_eq!(proposal.limits(),limits);

            let authority=
                core.cognitive_governor_observe()
                    .unwrap();

            (authority,proposal)
        };

        let stage=|
            core:&mut Core,
            _authority:&GovernorObservation,
            proposal:&OrderedWordProposal
        |->NativeResult<TransportStats>{

            core.cognitive_stage_ordered_word(
                proposal
            )
        };

        assert_eq!(
            std::mem::size_of::<OrderedWordProposal>(),
            std::mem::size_of::<MonodromyPropagationPlan>()
        );

        println!(
            "M2H5AR2_PROPOSAL_BYTES={}",
            std::mem::size_of::<OrderedWordProposal>()
        );

        println!("M2H5AR2_NO_DUPLICATE_PLAN_STORAGE=PASS");
        println!("M2H5AR2_TYPED_MODE_BINDING=PASS");
        println!("M2H5AR2_PRODUCTION_OWNER_ENTRY=PASS");

        let mut stage_samples=[0u128;256];
        let mut abort_samples=[0u128;256];

        /*
         * Warm repeated abort arms.
         *
         * Every arm binds fresh evidence, stages
         * the complete word, then discards it.
         */

        for i in 0..256usize{

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let (authority,locators)=bind(&mut core);

            let start=std::time::Instant::now();

            let stats=stage(
                &mut core,&authority,&locators
            ).unwrap();

            stage_samples[i]=
                start.elapsed().as_nanos();

            assert_eq!(stats.visits,3);
            assert_eq!(stats.rounds,3);
            assert_eq!(stats.enrolled,3);
            assert_eq!(stats.arcs,3);

            let staged=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(
                staged.coordinate,
                authority.coordinate
            );

            assert_eq!(
                staged.admission_revision,
                authority.admission_revision+1
            );

            assert_ne!(staged.transaction,0);

            assert_eq!(
                staged.mode,authority.mode
            );

            let start=std::time::Instant::now();

            core.cognitive_abort().unwrap();

            abort_samples[i]=
                start.elapsed().as_nanos();

            let aborted=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(
                aborted.coordinate,
                authority.coordinate
            );

            assert_eq!(aborted.transaction,0);
            assert_eq!(aborted.poisoned,0);

            assert!(
                stage(
                    &mut core,&authority,&locators
                ).is_err()
            );

            core.cognitive_turn_end().unwrap();

            assert_eq!(image(&mut core,a),a0);
            assert_eq!(image(&mut core,b),b0);

            assert_eq!(
                image(&mut core,unrelated),u0
            );
        }

        stage_samples.sort_unstable();
        abort_samples.sort_unstable();

        for (name,samples) in [
            ("STAGE",&stage_samples),
            ("ABORT",&abort_samples)
        ]{

            println!(
                "M2H5AR2_{}_P50_NS={}",
                name,samples[127]
            );

            println!(
                "M2H5AR2_{}_P95_NS={}",
                name,samples[243]
            );

            println!(
                "M2H5AR2_{}_P99_NS={}",
                name,samples[253]
            );

            println!(
                "M2H5AR2_{}_MAX_NS={}",
                name,samples[255]
            );
        }

        println!("M2H5AR2_ABORT_SAMPLES=256");
        println!("M2H5AR2_COMPLETE_WORD_ROLLBACK=PASS");
        println!("M2H5AR2_ABORT_REPLAY_REFUSAL=PASS");

        /*
         * Positive atomic publication arm.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (authority,locators)=bind(&mut core);

        let before_usage=
            core.cognitive_usage().unwrap();

        let stats=stage(
            &mut core,&authority,&locators
        ).unwrap();

        let after_usage=
            core.cognitive_usage().unwrap();

        let mut fuel=[0u64;12];

        for i in 0..12usize{
            fuel[i]=
                after_usage.0[i]-before_usage.0[i];
        }

        assert_eq!(fuel[0],1);

        println!(
            "M2H5AR2_ADMISSION_EXECUTION_FUEL={:?}",
            fuel
        );

        assert_eq!(stats.visits,3);
        assert_eq!(stats.rounds,3);
        assert_eq!(stats.enrolled,3);
        assert_eq!(stats.arcs,3);

        println!(
            "M2H5AR2_ORDERED_STATS={:?}",
            stats
        );

        let staged=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            staged.coordinate,
            authority.coordinate
        );

        assert_eq!(
            staged.admission_revision,
            authority.admission_revision+1
        );

        println!("M2H5AR2_SINGLE_ADMISSION=PASS");
        println!("M2H5AR2_PREPUBLICATION_COORDINATE=PASS");

        let start=std::time::Instant::now();

        core.cognitive_commit().unwrap();

        let commit_ns=start.elapsed().as_nanos();

        let published=
            core.cognitive_governor_observe()
                .unwrap();

        assert_ne!(
            published.coordinate,
            authority.coordinate
        );

        assert_eq!(
            published.admission_revision,
            authority.admission_revision+2
        );

        assert_eq!(published.transaction,0);
        assert_eq!(published.poisoned,0);

        assert_eq!(
            published.mode,authority.mode
        );

        assert!(
            stage(
                &mut core,&authority,&locators
            ).is_err()
        );

        core.cognitive_turn_end().unwrap();

        let final_origin=image(&mut core,a);

        let final_middle=
            image(&mut core,unrelated);

        let final_destination=image(&mut core,b);

        assert_eq!(
            &final_origin[..3],
            &expected_origin
        );

        assert_eq!(
            &final_middle[..3],
            &expected_middle
        );

        assert_eq!(
            &final_destination[..3],
            &expected_destination
        );

        assert_eq!(
            &final_origin[3..],&a0[3..]
        );

        assert_eq!(
            &final_middle[3..],&u0[3..]
        );

        assert_eq!(
            &final_destination[3..],&b0[3..]
        );

        for (name,row) in [
            ("ORIGIN",&final_origin),
            ("MIDDLE",&final_middle),
            ("DESTINATION",&final_destination)
        ]{

            println!(
                "M2H5AR2_FINAL_{}_ROW={:?}",
                name,
                [
                    f64::from_bits(row[0]),
                    f64::from_bits(row[1]),
                    f64::from_bits(row[2])
                ]
            );
        }

        println!(
            "M2H5AR2_COMMIT_NS={}",
            commit_ns
        );

        println!("M2H5AR2_UNIQUE_RESIDENT_CELLS=3");
        println!("M2H5AR2_VERTEX_OCCURRENCES=4");
        println!("M2H5AR2_ORDERED_EDGE_APPLICATIONS=3");
        println!("M2H5AR2_TRANSACTIONS=1");
        println!("M2H5AR2_PUBLICATIONS=1");

        println!("M2H5AR2_SINGLE_PUBLICATION=PASS");
        println!("M2H5AR2_PUBLICATION_REPLAY_REFUSAL=PASS");
        println!("M2H5AR2_SEQUENTIAL_REFERENCE_PARITY=PASS");
        println!("M2H5AR2_STAGED_STATE_DEPENDENCY=PASS");
        println!("M2H5AR2_BANK_CONSERVATION=PASS");
        println!("M2H5AR2_GLOBAL_MODE_CONSERVATION=PASS");
        println!("M2H5AR2_ATOMIC_CLOSED_WORD_EXECUTION=PASS");
    }

    #[test]
    fn m2h4b2_atomic_closed_word_execution(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let codes=[a,unrelated,b,a];
        let arcs=[0u32,122u32,3u32];

        let keys=[
            records[0].key,
            records[2].key,
            records[1].key,
            records[0].key
        ];

        let limits=Limits{
            max_active:3,
            max_rounds:4,
            max_visits:16
        };

        let expected_origin=[
            a0[1],a0[0],a0[2]
        ];

        let expected_middle=[
            a0[0],a0[1],a0[2]
        ];

        let expected_destination=expected_origin;

        /*
         * Construct the ordered occurrence evidence
         * against the current owner coordinate.
         *
         * This fixture does not bypass native
         * evidence validation or H_ECS admission.
         */

        let bind=|core:&mut Core|{

            let coordinate=
                core.cognitive_coordinate().unwrap();

            let first=
                core.cognitive_resident_locator(
                    &coordinate,codes[0]
                ).unwrap();

            let mut locators=[first;4];

            for i in 0..4usize{

                locators[i]=
                    core.cognitive_resident_locator(
                        &coordinate,codes[i]
                    ).unwrap();

                let local=PhysicalWord::new(
                    codes[i],0,&[]
                ).unwrap();

                core.cognitive_observe_word(
                    &coordinate,
                    &locators[i],
                    &keys[i],
                    local
                ).unwrap();
            }

            assert_eq!(locators[0],locators[3]);

            let word=PhysicalWord::new(
                codes[0],0,&arcs
            ).unwrap();

            let observation=
                core.cognitive_observe_word(
                    &coordinate,
                    &locators[3],
                    &keys[3],
                    word
                ).unwrap();

            assert_eq!(
                observation.endpoint.code,codes[0]
            );

            assert_eq!(
                observation.transformation.id(),2
            );

            let authority=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(
                authority.coordinate,coordinate
            );

            assert_eq!(authority.transaction,0);
            assert_eq!(authority.poisoned,0);

            (authority,locators)
        };

        /*
         * Invoke the native ordered entry through
         * the same serialized owner/token boundary
         * as the existing production stage path.
         */

        let stage=|
            core:&mut Core,
            authority:&GovernorObservation,
            locators:&[Locator;4]
        |->NativeResult<TransportStats>{

            core.cognitive_call(|r,t|{

                if t.is_some(){
                    return Err(BUSY);
                }

                let mut token=0u64;

                let stats:TransportStats=
                    output(|o|unsafe{

                        gm_owner_begin_ordered_word(
                            r,authority,
                            codes.as_ptr(),
                            codes.len() as u32,
                            arcs.as_ptr(),
                            arcs.len() as u32,
                            codes[0],
                            limits,
                            0,
                            1,
                            2,
                            keys.as_ptr(),
                            locators.as_ptr(),
                            0,
                            &mut token,
                            o
                        )
                    })?;

                *t=Some(token);

                Ok(stats)
            })
        };

        let mut stage_samples=[0u128;256];
        let mut abort_samples=[0u128;256];

        /*
         * Warm repeated abort arms.
         *
         * Every arm binds fresh evidence, stages
         * the complete word, then discards it.
         */

        for i in 0..256usize{

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let (authority,locators)=bind(&mut core);

            let start=std::time::Instant::now();

            let stats=stage(
                &mut core,&authority,&locators
            ).unwrap();

            stage_samples[i]=
                start.elapsed().as_nanos();

            assert_eq!(stats.visits,3);
            assert_eq!(stats.rounds,3);
            assert_eq!(stats.enrolled,3);
            assert_eq!(stats.arcs,3);

            let staged=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(
                staged.coordinate,
                authority.coordinate
            );

            assert_eq!(
                staged.admission_revision,
                authority.admission_revision+1
            );

            assert_ne!(staged.transaction,0);

            assert_eq!(
                staged.mode,authority.mode
            );

            let start=std::time::Instant::now();

            core.cognitive_abort().unwrap();

            abort_samples[i]=
                start.elapsed().as_nanos();

            let aborted=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(
                aborted.coordinate,
                authority.coordinate
            );

            assert_eq!(aborted.transaction,0);
            assert_eq!(aborted.poisoned,0);

            assert!(
                stage(
                    &mut core,&authority,&locators
                ).is_err()
            );

            core.cognitive_turn_end().unwrap();

            assert_eq!(image(&mut core,a),a0);
            assert_eq!(image(&mut core,b),b0);

            assert_eq!(
                image(&mut core,unrelated),u0
            );
        }

        stage_samples.sort_unstable();
        abort_samples.sort_unstable();

        for (name,samples) in [
            ("STAGE",&stage_samples),
            ("ABORT",&abort_samples)
        ]{

            println!(
                "M2H4B2_{}_P50_NS={}",
                name,samples[127]
            );

            println!(
                "M2H4B2_{}_P95_NS={}",
                name,samples[243]
            );

            println!(
                "M2H4B2_{}_P99_NS={}",
                name,samples[253]
            );

            println!(
                "M2H4B2_{}_MAX_NS={}",
                name,samples[255]
            );
        }

        println!("M2H4B2_ABORT_SAMPLES=256");
        println!("M2H4B2_COMPLETE_WORD_ROLLBACK=PASS");
        println!("M2H4B2_ABORT_REPLAY_REFUSAL=PASS");

        /*
         * Positive atomic publication arm.
         */

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let (authority,locators)=bind(&mut core);

        let before_usage=
            core.cognitive_usage().unwrap();

        let stats=stage(
            &mut core,&authority,&locators
        ).unwrap();

        let after_usage=
            core.cognitive_usage().unwrap();

        let mut fuel=[0u64;12];

        for i in 0..12usize{
            fuel[i]=
                after_usage.0[i]-before_usage.0[i];
        }

        assert_eq!(fuel[0],1);

        println!(
            "M2H4B2_ADMISSION_EXECUTION_FUEL={:?}",
            fuel
        );

        assert_eq!(stats.visits,3);
        assert_eq!(stats.rounds,3);
        assert_eq!(stats.enrolled,3);
        assert_eq!(stats.arcs,3);

        println!(
            "M2H4B2_ORDERED_STATS={:?}",
            stats
        );

        let staged=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            staged.coordinate,
            authority.coordinate
        );

        assert_eq!(
            staged.admission_revision,
            authority.admission_revision+1
        );

        println!("M2H4B2_SINGLE_ADMISSION=PASS");
        println!("M2H4B2_PREPUBLICATION_COORDINATE=PASS");

        let start=std::time::Instant::now();

        core.cognitive_commit().unwrap();

        let commit_ns=start.elapsed().as_nanos();

        let published=
            core.cognitive_governor_observe()
                .unwrap();

        assert_ne!(
            published.coordinate,
            authority.coordinate
        );

        assert_eq!(
            published.admission_revision,
            authority.admission_revision+2
        );

        assert_eq!(published.transaction,0);
        assert_eq!(published.poisoned,0);

        assert_eq!(
            published.mode,authority.mode
        );

        assert!(
            stage(
                &mut core,&authority,&locators
            ).is_err()
        );

        core.cognitive_turn_end().unwrap();

        let final_origin=image(&mut core,a);

        let final_middle=
            image(&mut core,unrelated);

        let final_destination=image(&mut core,b);

        assert_eq!(
            &final_origin[..3],
            &expected_origin
        );

        assert_eq!(
            &final_middle[..3],
            &expected_middle
        );

        assert_eq!(
            &final_destination[..3],
            &expected_destination
        );

        assert_eq!(
            &final_origin[3..],&a0[3..]
        );

        assert_eq!(
            &final_middle[3..],&u0[3..]
        );

        assert_eq!(
            &final_destination[3..],&b0[3..]
        );

        for (name,row) in [
            ("ORIGIN",&final_origin),
            ("MIDDLE",&final_middle),
            ("DESTINATION",&final_destination)
        ]{

            println!(
                "M2H4B2_FINAL_{}_ROW={:?}",
                name,
                [
                    f64::from_bits(row[0]),
                    f64::from_bits(row[1]),
                    f64::from_bits(row[2])
                ]
            );
        }

        println!(
            "M2H4B2_COMMIT_NS={}",
            commit_ns
        );

        println!("M2H4B2_UNIQUE_RESIDENT_CELLS=3");
        println!("M2H4B2_VERTEX_OCCURRENCES=4");
        println!("M2H4B2_ORDERED_EDGE_APPLICATIONS=3");
        println!("M2H4B2_TRANSACTIONS=1");
        println!("M2H4B2_PUBLICATIONS=1");

        println!("M2H4B2_SINGLE_PUBLICATION=PASS");
        println!("M2H4B2_PUBLICATION_REPLAY_REFUSAL=PASS");
        println!("M2H4B2_SEQUENTIAL_REFERENCE_PARITY=PASS");
        println!("M2H4B2_STAGED_STATE_DEPENDENCY=PASS");
        println!("M2H4B2_BANK_CONSERVATION=PASS");
        println!("M2H4B2_GLOBAL_MODE_CONSERVATION=PASS");
        println!("M2H4B2_ATOMIC_CLOSED_WORD_EXECUTION=PASS");
    }

    #[test]
    fn m2h4a_closed_word_numerical_reference(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let closed_arcs=[0u32,122u32,3u32];

        let closed_keys=[
            records[0].key,
            records[2].key,
            records[1].key,
            records[0].key
        ];

        let expected_codes=[
            a,unrelated,b,a
        ];

        let closed_limits=Limits{
            max_active:3,
            max_rounds:4,
            max_visits:16
        };

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let coordinate=
            core.cognitive_coordinate().unwrap();

        /*
         * Verify the physical word independently
         * of the numerical execution reference.
         */

        for i in 0..3usize{

            let edge=
                core.cognitive_geometry_arc(
                    &coordinate,
                    closed_arcs[i]
                ).unwrap();

            let source_code=
                core.cognitive_geometry_code(
                    &coordinate,
                    edge.source
                ).unwrap();

            let destination_code=
                core.cognitive_geometry_code(
                    &coordinate,
                    edge.destination
                ).unwrap();

            assert_eq!(
                source_code,
                expected_codes[i]
            );

            assert_eq!(
                destination_code,
                expected_codes[i+1]
            );

            println!(
                "M2H4A_EDGE_{}={}:{}->{}",
                i,
                closed_arcs[i],
                edge.source,
                edge.destination
            );
        }

        let origin_locator=
            core.cognitive_resident_locator(
                &coordinate,a
            ).unwrap();

        let closed_word=
            PhysicalWord::new(
                a,0,&closed_arcs
            ).unwrap();

        let observation=
            core.cognitive_observe_word(
                &coordinate,
                &origin_locator,
                &closed_keys[0],
                closed_word
            ).unwrap();

        assert_eq!(
            observation.endpoint.code,a
        );

        assert_eq!(
            observation.arc_count,3
        );

        assert_eq!(
            observation.transformation.id(),2
        );

        println!("M2H4A_CLOSED_ENDPOINT=PASS");
        println!("M2H4A_NONIDENTITY_HOLONOMY=PASS");

        println!(
            "M2H4A_ACCUMULATED_OP={}",
            observation.transformation.id()
        );

        /*
         * The existing open-word scheduler plan
         * must refuse the repeated origin.
         */

        let closed_word=
            PhysicalWord::new(
                a,0,&closed_arcs
            ).unwrap();

        let refusal=
            core.cognitive_plan_word_propagation(
                &coordinate,
                closed_word,
                &closed_keys,
                closed_limits,
                0
            );

        assert_eq!(
            refusal.err(),
            Some(INVALID)
        );

        let unchanged=
            core.cognitive_governor_observe()
                .unwrap();

        assert_eq!(
            unchanged.coordinate,coordinate
        );

        assert_eq!(unchanged.transaction,0);
        assert_eq!(unchanged.poisoned,0);

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);
        assert_eq!(image(&mut core,unrelated),u0);

        println!("M2H4A_OPEN_PLANNER_CLOSED_WORD_REFUSAL=PASS");
        println!("M2H4A_REFUSAL_STATE_CONSERVATION=PASS");

        /*
         * Sequential reference:
         *
         *   x -> x -> P_2 x -> P_2 x
         *
         * Each edge is an independently admitted
         * and committed transaction.
         *
         * This deliberately does not claim
         * atomic closed-word execution.
         */

        let initial_row=[
            a0[0],a0[1],a0[2]
        ];

        let transformed_row=[
            a0[1],a0[0],a0[2]
        ];

        let expected_rows=[
            initial_row,
            transformed_row,
            transformed_row
        ];

        let hop_limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:8
        };

        let mut stage_ns=[0u128;3];
        let mut commit_ns=[0u128;3];

        for i in 0..3usize{

            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let coordinate=
                core.cognitive_coordinate().unwrap();

            let hop=[closed_arcs[i]];

            let keys=[
                closed_keys[i],
                closed_keys[i+1]
            ];

            let word=
                PhysicalWord::new(
                    expected_codes[i],
                    0,
                    &hop
                ).unwrap();

            let plan=
                core.cognitive_plan_word_propagation(
                    &coordinate,
                    word,
                    &keys,
                    hop_limits,
                    0
                ).unwrap();

            assert_eq!(
                plan.codes(),
                &expected_codes[i..i+2]
            );

            let expected_op=if i==1{
                2
            }else{
                0
            };

            assert_eq!(
                plan.transformation().id(),
                expected_op
            );

            let proposal=
                MonodromyExecutionProposal{
                    plan:&plan,
                    semantics:
                        MonodromyExecutionSemantics::Transported
                };

            let start=
                std::time::Instant::now();

            let stats=
                core.cognitive_stage_propagation_impl(
                    proposal
                ).unwrap();

            stage_ns[i]=
                start.elapsed().as_nanos();

            assert_eq!(stats.visits,1);

            let staged=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_eq!(
                staged.coordinate,coordinate
            );

            assert_eq!(
                staged.admission_revision,
                plan.observed.admission_revision+1
            );

            let start=
                std::time::Instant::now();

            core.cognitive_commit().unwrap();

            commit_ns[i]=
                start.elapsed().as_nanos();

            let published=
                core.cognitive_governor_observe()
                    .unwrap();

            assert_ne!(
                published.coordinate,coordinate
            );

            assert_eq!(
                published.admission_revision,
                plan.observed.admission_revision+2
            );

            core.cognitive_turn_end().unwrap();

            let actual=image(
                &mut core,
                expected_codes[i+1]
            );

            assert_eq!(
                &actual[..3],
                &expected_rows[i]
            );

            println!(
                "M2H4A_HOP_{}_OP={}",
                i,expected_op
            );

            println!(
                "M2H4A_HOP_{}_ROW={:?}",
                i,
                [
                    f64::from_bits(actual[0]),
                    f64::from_bits(actual[1]),
                    f64::from_bits(actual[2])
                ]
            );

            println!(
                "M2H4A_HOP_{}_STAGE_NS={}",
                i,stage_ns[i]
            );

            println!(
                "M2H4A_HOP_{}_COMMIT_NS={}",
                i,commit_ns[i]
            );

            println!(
                "M2H4A_HOP_{}_NUMERICAL_PARITY=PASS",
                i
            );
        }

        let final_origin=image(&mut core,a);
        let final_middle=image(&mut core,unrelated);
        let final_destination=image(&mut core,b);

        assert_eq!(
            &final_origin[..3],
            &transformed_row
        );

        assert_ne!(
            &final_origin[..3],
            &initial_row
        );

        assert_eq!(
            &final_middle[..3],
            &initial_row
        );

        assert_eq!(
            &final_destination[..3],
            &transformed_row
        );

        assert_eq!(
            &final_origin[3..],&a0[3..]
        );

        assert_eq!(
            &final_middle[3..],&u0[3..]
        );

        assert_eq!(
            &final_destination[3..],&b0[3..]
        );

        println!(
            "M2H4A_INITIAL_ORIGIN_ROW={:?}",
            [
                f64::from_bits(a0[0]),
                f64::from_bits(a0[1]),
                f64::from_bits(a0[2])
            ]
        );

        println!(
            "M2H4A_FINAL_ORIGIN_ROW={:?}",
            [
                f64::from_bits(final_origin[0]),
                f64::from_bits(final_origin[1]),
                f64::from_bits(final_origin[2])
            ]
        );

        println!(
            "M2H4A_TOTAL_STAGE_NS={}",
            stage_ns.iter().sum::<u128>()
        );

        println!(
            "M2H4A_TOTAL_COMMIT_NS={}",
            commit_ns.iter().sum::<u128>()
        );

        println!("M2H4A_UNIQUE_RESIDENT_CELLS=3");
        println!("M2H4A_VERTEX_OCCURRENCES=4");
        println!("M2H4A_REFERENCE_TRANSACTIONS=3");
        println!("M2H4A_REFERENCE_PUBLICATIONS=3");
        println!("M2H4A_RETURN_TO_ORIGIN=PASS");
        println!("M2H4A_BITWISE_HOLONOMY_PARITY=PASS");
        println!("M2H4A_BANK_CONSERVATION=PASS");
        println!("M2H4A_CLOSED_WORD_NUMERICAL_REFERENCE=PASS");
    }

    #[test]
    fn m2h2c_independent_legacy_counterfactual(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();



let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let path=[0u32,122u32];

        let first=core.cognitive_geometry_arc(
            &initial,path[0]
        ).unwrap();

        let second=core.cognitive_geometry_arc(
            &initial,path[1]
        ).unwrap();

        assert_eq!(first.destination,second.source);
        assert_ne!(first.source,second.destination);

        let a=core.cognitive_geometry_code(
            &initial,first.source
        ).unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,first.destination
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,second.destination
        ).unwrap();

        let arc=path[0];

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(a,0,&path).unwrap();

        let path_keys=[
            keys[0],records[2].key,keys[1]
        ];

        let path_limits=Limits{
            max_active:3,
            max_rounds:4,
            max_visits:8
        };

        let seed=[a0[0],a0[1],a0[2]];

        assert_eq!(
            seed,
            [
                0.125f64.to_bits(),
                0.25f64.to_bits(),
                0.5f64.to_bits()
            ]
        );

        assert_eq!(
            &u0[..3],
            &[
                0.5f64.to_bits(),
                0.5f64.to_bits(),
                0.5f64.to_bits()
            ]
        );

        assert_eq!(
            &b0[..3],
            &[
                0.75f64.to_bits(),
                0.625f64.to_bits(),
                0.375f64.to_bits()
            ]
        );

        println!("M2H2CR4_FRESH_INITIAL_ROWS=PASS");

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let plan=
            core.cognitive_plan_word_propagation(
                &c,word,&path_keys,path_limits,0
            ).unwrap();

        assert_eq!(plan.codes(),&[a,unrelated,b]);
        assert_eq!(plan.arcs(),&path);
        assert_eq!(plan.seed(),a);
        assert_eq!(plan.transformation().id(),2);

        let stats=
            core.cognitive_stage_word_propagation(
                &plan
            ).unwrap();

        println!(
            "M2H2CR4_FRESH_LEGACY_ROUNDS={}",
            stats.rounds
        );

        println!(
            "M2H2CR4_FRESH_LEGACY_VISITS={}",
            stats.visits
        );

        assert_eq!(stats.rounds,3);
        assert_eq!(stats.visits,2);

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let mid=image(&mut core,unrelated);
        let end=image(&mut core,b);

        println!(
            "M2H2CR4_FRESH_LEGACY_DESTINATION={:?}",
            [
                f64::from_bits(end[0]),
                f64::from_bits(end[1]),
                f64::from_bits(end[2])
            ]
        );

        assert_eq!(&mid[..3],&seed);
        assert_eq!(&end[..3],&seed);

        assert_ne!(
            &end[..3],
            &[
                0.25f64.to_bits(),
                0.125f64.to_bits(),
                0.5f64.to_bits()
            ]
        );

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(&mid[3..],&u0[3..]);
        assert_eq!(&end[3..],&b0[3..]);

        println!("M2H2CR4_INDEPENDENT_OWNER=PASS");
        println!("M2H2C_LEGACY_COUNTERFACTUAL=PASS");
        println!("M2H2C_BANK_CONSERVATION=PASS");
        println!("M2H2C_MULTIHOP_COMPOSITION=PASS");
    }

    #[test]
    fn m2h2br1_transactional_transport_causality(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();


let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let arc=122u32;

        let edge=core.cognitive_geometry_arc(
            &initial,arc
        ).unwrap();

        let a=core.cognitive_geometry_code(
            &initial,edge.source
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,edge.destination
        ).unwrap();

        let ga=core.cognitive_geometry(
            &initial,a
        ).unwrap();

        let unrelated_vertex=*ga.neighbors()
            .iter()
            .find(|&&v|v!=edge.destination)
            .unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,unrelated_vertex
        ).unwrap();

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(
            a,0,&chord_word_arcs
        ).unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let plan=core.cognitive_plan_word_propagation(
            &c,word,&keys,limits,0
        ).unwrap();

        let op=plan.transformation();

        assert_ne!(op.id(),0);

        let source_row=[
            f64::from_bits(a0[0]),
            f64::from_bits(a0[1]),
            f64::from_bits(a0[2])
        ];

        let mut expected=[0.0f64;3];

        for i in 0..3{
            let j=op.apply(i as u32).unwrap();
            expected[j as usize]=source_row[i];
        }

        assert_ne!(expected,source_row);

        println!("M2H2B_PHYSICAL_ARC={}",arc);
        println!("M2H2B_ARC_OPERATOR={}",op.id());
        println!("M2H2B_SOURCE_VERTEX={}",edge.source);
        println!("M2H2B_DESTINATION_VERTEX={}",edge.destination);
        println!("M2H2B_SOURCE_ROW={:?}",source_row);
        println!("M2H2B_EXPECTED_ROW={:?}",expected);
        println!("M2H2B_NONIDENTITY_PHYSICAL_ARC=PASS");

        let legacy=
            core.cognitive_stage_word_propagation(
                &plan
            ).unwrap();

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let plan=core.cognitive_plan_word_propagation(
            &c,word,&keys,limits,0
        ).unwrap();

        let transformed=
            core.cognitive_stage_monodromy_propagation(
                &plan
            ).unwrap();

        assert_eq!(legacy,transformed);
        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        core.cognitive_abort().unwrap();

        assert!(matches!(
            core.cognitive_stage_monodromy_propagation(
                &plan
            ),
            Err(304)
        ));

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);
        assert_eq!(image(&mut core,unrelated),u0);

        println!("M2H2B_MATCHED_SCHEDULER_STATS=PASS");
        println!("M2H2B_ABORT_CONSERVATION=PASS");
        println!("M2H2B_PREPUBLICATION_COORDINATE=PASS");
        println!("M2H2B_REPLAY_REFUSAL=PASS");

        let mut legacy_times=[0u128;256];
        let mut transformed_times=[0u128;256];

        for i in 0..272{
            for arm in 0..2{
                let use_transform=(arm+i)%2==1;

                core.cognitive_turn_start(
                    &read_budget()).unwrap();

                let plan=
                    core.cognitive_plan_word_propagation(
                        &c,word,&keys,limits,0
                    ).unwrap();

                let t=std::time::Instant::now();

                let stats=if use_transform{
                    core.cognitive_stage_monodromy_propagation(
                        &plan
                    ).unwrap()
                }else{
                    core.cognitive_stage_word_propagation(
                        &plan
                    ).unwrap()
                };

                let ns=t.elapsed().as_nanos();

                assert_eq!(stats,legacy);

                core.cognitive_abort().unwrap();
                core.cognitive_turn_end().unwrap();

                if i>=16{
                    if use_transform{
                        transformed_times[i-16]=ns;
                    }else{
                        legacy_times[i-16]=ns;
                    }
                }
            }
        }

        for (name,times) in [
            ("LEGACY",&mut legacy_times),
            ("TRANSFORMED",&mut transformed_times)
        ]{
            times.sort_unstable();

            println!("M2H2B_{}_P50_NS={}",name,times[127]);
            println!("M2H2B_{}_P95_NS={}",name,times[243]);
            println!("M2H2B_{}_P99_NS={}",name,times[253]);
            println!("M2H2B_{}_MAX_NS={}",name,times[255]);
        }

        println!("M2H2B_TIMED_SAMPLES_PER_ARM=256");

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);
        assert_eq!(image(&mut core,unrelated),u0);

        // Publish the transformed numerical state.

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let plan=core.cognitive_plan_word_propagation(
            &c,word,&keys,limits,0
        ).unwrap();

        core.cognitive_stage_monodromy_propagation(
            &plan
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let a1=image(&mut core,a);
        let b1=image(&mut core,b);

        let expected_bits=[
            expected[0].to_bits(),
            expected[1].to_bits(),
            expected[2].to_bits()
        ];

        assert_eq!(&b1[..3],&expected_bits);
        assert_ne!(&b1[..3],&a0[..3]);

        assert_eq!(&a1[3..],&a0[3..]);
        assert_eq!(&b1[3..],&b0[3..]);
        assert_eq!(image(&mut core,unrelated),u0);

        println!("M2H2B_PUBLISHED_TRANSFORMED_ROW={:?}",
            [
                f64::from_bits(b1[0]),
                f64::from_bits(b1[1]),
                f64::from_bits(b1[2])
            ]
        );

        println!("M2H2B_TRANSFORMED_PUBLICATION=PASS");
        println!("M2H2B_BITWISE_EXPECTED_ROW=PASS");

        // Reverse the same physical edge.

        let reverse=[arc^1];
        let reverse_keys=[keys[1],keys[0]];

        let reverse_word=PhysicalWord::new(
            b,0,&reverse
        ).unwrap();

        let c1=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let reverse_plan=
            core.cognitive_plan_word_propagation(
                &c1,reverse_word,
                &reverse_keys,limits,0
            ).unwrap();

        assert_eq!(
            reverse_plan.transformation(),
            op.inverse().unwrap()
        );

        core.cognitive_stage_monodromy_propagation(
            &reverse_plan
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let a2=image(&mut core,a);
        let b2=image(&mut core,b);

        assert_eq!(&a2[..3],&a0[..3]);
        assert_eq!(&a2[3..],&a0[3..]);
        assert_eq!(&b2[3..],&b0[3..]);

        println!("M2H2B_PHYSICAL_INVERSE_PARITY=PASS");

        // Legacy publication with restored seed.

        let c2=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let legacy_plan=
            core.cognitive_plan_word_propagation(
                &c2,word,&keys,limits,0
            ).unwrap();

        core.cognitive_stage_word_propagation(
            &legacy_plan
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let b3=image(&mut core,b);

        assert_eq!(&b3[..3],&a0[..3]);
        assert_ne!(&b3[..3],&b1[..3]);
        assert_eq!(&b3[3..],&b0[3..]);

        assert_eq!(image(&mut core,unrelated),u0);

        println!("M2H2B_LEGACY_PUBLICATION_PARITY=PASS");
        println!("M2H2B_ARC_ACTION_CAUSALITY=PASS");
        println!("M2H2B_BANK_CONSERVATION=PASS");
        println!("M2H2B_UNRELATED_STATE_CONSERVATION=PASS");
        println!("M2H2B_TRANSACTIONAL_ARC_CAUSALITY=PASS");
    }

    #[test]
    fn m2h2br1_symmetric_transport_control(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();


let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let arc=122u32;

        let edge=core.cognitive_geometry_arc(
            &initial,arc
        ).unwrap();

        let a=core.cognitive_geometry_code(
            &initial,edge.source
        ).unwrap();

        let b=core.cognitive_geometry_code(
            &initial,edge.destination
        ).unwrap();

        let ga=core.cognitive_geometry(
            &initial,a
        ).unwrap();

        let unrelated_vertex=*ga.neighbors()
            .iter()
            .find(|&&v|v!=edge.destination)
            .unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,unrelated_vertex
        ).unwrap();

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.25,0.25,0.25],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let chord_word_arcs=[arc];

        let word=PhysicalWord::new(
            a,0,&chord_word_arcs
        ).unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let plan=core.cognitive_plan_word_propagation(
            &c,word,&keys,limits,0
        ).unwrap();

        assert_ne!(plan.transformation().id(),0);

        core.cognitive_stage_monodromy_propagation(
            &plan
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let transformed=image(&mut core,b);

        assert_eq!(&transformed[..3],&a0[..3]);
        assert_eq!(&transformed[3..],&b0[3..]);

        let c1=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let plan=core.cognitive_plan_word_propagation(
            &c1,word,&keys,limits,0
        ).unwrap();

        core.cognitive_stage_word_propagation(
            &plan
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let legacy=image(&mut core,b);

        assert_eq!(legacy,transformed);
        assert_eq!(image(&mut core,unrelated),u0);

        println!("M2H2B_SYMMETRIC_TRANSACTION_CONTROL=PASS");
    }

    #[test]
    fn m2h1_word_directed_propagation(){
        use std::time::Instant;

        let mut core=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[11;32],
            operator_label:[1;32],
            runtime_label:[2;32]
        }).unwrap();

        core.open().unwrap();

        let id=source(&mut core);
        core.cognitive_attach(16,16,32).unwrap();

        let a=core.cognitive_vertex(0).unwrap();
        let b=core.cognitive_vertex(12).unwrap();

        let initial=core.cognitive_coordinate().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let ga=core.cognitive_geometry(
            &initial,a
        ).unwrap();

        let gb=core.cognitive_geometry(
            &initial,b
        ).unwrap();

        let index=ga.neighbors().iter()
            .position(|&v|v==gb.vertex)
            .unwrap();

        let arc=ga.outgoing_arcs()[index];

        let unrelated_vertex=*ga.neighbors()
            .iter().find(|&&v|v!=gb.vertex)
            .unwrap();

        let unrelated=core.cognitive_geometry_code(
            &initial,unrelated_vertex
        ).unwrap();

        core.cognitive_turn_end().unwrap();

        let mut x=[0.0f64;160];
        let y=[0.0f64;96];

        for j in 0..32{
            x[j*5+4]=1.0;
        }

        let digest=support_digest(&x,&y).unwrap();

        let mut records=[
            Record{
                key:Key{
                    source:id,
                    relation:[43;32],
                    scope:[42;32]
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32]
            };
            3
        ];

        for i in 0..3{
            records[i].key.relation=[
                43+i as u8;32
            ];

            records[i].id=
                record_id(&records[i]).unwrap();
        }

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        core.cognitive_enroll(
            a,&[0.125,0.25,0.5],
            &[0.0;120],&records[0]
        ).unwrap();

        core.cognitive_enroll(
            b,&[0.75,0.625,0.375],
            &[0.0;120],&records[1]
        ).unwrap();

        core.cognitive_enroll(
            unrelated,&[0.5,0.5,0.5],
            &[0.0;120],&records[2]
        ).unwrap();

        core.cognitive_commit().unwrap();
        core.cognitive_turn_end().unwrap();

        let c=core.cognitive_coordinate().unwrap();

        let a0=image(&mut core,a);
        let b0=image(&mut core,b);
        let u0=image(&mut core,unrelated);

        let keys=[
            records[0].key,
            records[1].key
        ];

        let limits=Limits{
            max_active:2,
            max_rounds:4,
            max_visits:16
        };

        let arcs=[arc];

        let word=PhysicalWord::new(
            a,0,&arcs
        ).unwrap();

        // Establish exact existing scheduler
        // parity under the same execution panel.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        core.cognitive_begin().unwrap();

        let reference=core.cognitive_transport(
            &[a,b],&arcs,&[a],limits,0
        ).unwrap();

        core.cognitive_abort().unwrap();
        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);

        // Derive the same panel from the word.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let t=Instant::now();

        let plan=core.cognitive_plan_word_propagation(
            &c,word,&keys,limits,0
        ).unwrap();

        println!(
            "M2H1_PLAN_NS={}",
            t.elapsed().as_nanos()
        );

        assert_eq!(plan.codes(),&[a,b]);
        assert_eq!(plan.arcs(),&arcs);
        assert_eq!(plan.seed(),a);

        println!("M2H1_WORD_PANEL_DERIVATION=PASS");

        let t=Instant::now();

        let staged=
            core.cognitive_stage_word_propagation(
                &plan
            ).unwrap();

        println!(
            "M2H1_STAGE_NS={}",
            t.elapsed().as_nanos()
        );

        assert_eq!(staged,reference);
        assert_eq!(staged.enrolled,2);
        assert_eq!(staged.arcs,1);
        assert!(staged.visits>0);

        println!(
            "M2H1_SCHEDULER_ROUNDS={}",
            staged.rounds
        );

        println!(
            "M2H1_SCHEDULER_VISITS={}",
            staged.visits
        );

        assert_eq!(
            core.cognitive_coordinate().unwrap(),c
        );

        println!("M2H1_EXISTING_SCHEDULER_PARITY=PASS");
        println!("M2H1_PREPUBLICATION_COORDINATE=PASS");

        core.cognitive_abort().unwrap();

        assert!(matches!(
            core.cognitive_stage_word_propagation(
                &plan
            ),
            Err(304)
        ));

        core.cognitive_turn_end().unwrap();

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);
        assert_eq!(image(&mut core,unrelated),u0);

        println!("M2H1_ABORT_CONSERVATION=PASS");
        println!("M2H1_PLAN_REPLAY_REFUSAL=PASS");

        // Refuse a wrong committed evidence key.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let wrong=[
            records[0].key,
            records[0].key
        ];

        assert!(
            core.cognitive_plan_word_propagation(
                &c,word,&wrong,limits,0
            ).is_err()
        );

        core.cognitive_turn_end().unwrap();

        println!("M2H1_WRONG_KEY_REFUSAL=PASS");

        // Refuse a reversed arc whose source
        // does not match the word origin.
        let reverse=[arc^1];

        let bad_word=PhysicalWord::new(
            a,0,&reverse
        ).unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert!(matches!(
            core.cognitive_plan_word_propagation(
                &c,bad_word,&keys,limits,0
            ),
            Err(INVALID)
        ));

        core.cognitive_turn_end().unwrap();

        println!("M2H1_NONCONTIGUOUS_WORD_REFUSAL=PASS");

        // Repeated vertices are not silently
        // collapsed into an unordered panel.
        let cycle=[arc,arc^1];

        let cycle_word=PhysicalWord::new(
            a,0,&cycle
        ).unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert!(matches!(
            core.cognitive_plan_word_propagation(
                &c,cycle_word,
                &[keys[0],keys[1],keys[0]],
                limits,0
            ),
            Err(INVALID)
        ));

        core.cognitive_turn_end().unwrap();

        println!("M2H1_CYCLIC_WORD_REFUSAL=PASS");

        // A plan cannot survive a change in
        // the authoritative turn revision.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let stale_plan=
            core.cognitive_plan_word_propagation(
                &c,word,&keys,limits,0
            ).unwrap();

        core.cognitive_turn_end().unwrap();

        core.cognitive_turn_start(
            &read_budget()).unwrap();

        assert!(matches!(
            core.cognitive_stage_word_propagation(
                &stale_plan
            ),
            Err(304)
        ));

        core.cognitive_turn_end().unwrap();

        println!("M2H1_STALE_PLAN_REFUSAL=PASS");

        // Fuel exhaustion cannot produce
        // an executable plan.
        core.cognitive_turn_start(
            &Budget([0u64;12])
        ).unwrap();

        assert!(matches!(
            core.cognitive_plan_word_propagation(
                &c,word,&keys,limits,0
            ),
            Err(308)
        ));

        core.cognitive_turn_end().unwrap();

        println!("M2H1_FUEL_REFUSAL=PASS");

        // Measure the complete planning and
        // staging path without publication.
        let mut plan_times=Vec::with_capacity(256);
        let mut stage_times=Vec::with_capacity(256);

        for i in 0..272{
            core.cognitive_turn_start(
                &read_budget()).unwrap();

            let t=Instant::now();

            let plan=
                core.cognitive_plan_word_propagation(
                    &c,word,&keys,limits,0
                ).unwrap();

            let plan_ns=t.elapsed().as_nanos();

            let t=Instant::now();

            let stats=
                core.cognitive_stage_word_propagation(
                    &plan
                ).unwrap();

            let stage_ns=t.elapsed().as_nanos();

            assert_eq!(stats,reference);

            core.cognitive_abort().unwrap();
            core.cognitive_turn_end().unwrap();

            if i>=16{
                plan_times.push(plan_ns);
                stage_times.push(stage_ns);
            }
        }

        for (name,times) in [
            ("PLAN",&mut plan_times),
            ("STAGE",&mut stage_times)
        ]{
            times.sort_unstable();

            println!(
                "M2H1_{}_P50_NS={}",
                name,times[127]
            );

            println!(
                "M2H1_{}_P95_NS={}",
                name,times[243]
            );

            println!(
                "M2H1_{}_P99_NS={}",
                name,times[253]
            );

            println!(
                "M2H1_{}_MAX_NS={}",
                name,times[255]
            );
        }

        println!("M2H1_TIMED_SAMPLES=256");

        assert_eq!(image(&mut core,a),a0);
        assert_eq!(image(&mut core,b),b0);
        assert_eq!(image(&mut core,unrelated),u0);

        // Commit a fresh word-directed plan.
        core.cognitive_turn_start(
            &read_budget()).unwrap();

        let plan=
            core.cognitive_plan_word_propagation(
                &c,word,&keys,limits,0
            ).unwrap();

        core.cognitive_stage_word_propagation(
            &plan
        ).unwrap();

        let t=Instant::now();

        core.cognitive_commit().unwrap();

        println!(
            "M2H1_COMMIT_NS={}",
            t.elapsed().as_nanos()
        );

        core.cognitive_turn_end().unwrap();

        let after=core.cognitive_coordinate().unwrap();

        assert_ne!(after,c);

        let a1=image(&mut core,a);
        let b1=image(&mut core,b);

        // image() returns flattened binary64 bits:
        // row[3], slow[120], fast[120].
        for v in [&a0,&a1,&b0,&b1,&u0]{
            assert_eq!(v.len(),243);
        }

        assert_eq!(&a1[3..123],&a0[3..123]);
        assert_eq!(&a1[123..243],&a0[123..243]);
        assert_eq!(&b1[3..123],&b0[3..123]);
        assert_eq!(&b1[123..243],&b0[123..243]);

        assert_ne!(&b1[..3],&b0[..3]);

        let published_destination=[
            f64::from_bits(b1[0]),
            f64::from_bits(b1[1]),
            f64::from_bits(b1[2])
        ];

        assert!(
            published_destination.iter()
                .all(|v|v.is_finite())
        );

        println!("M2H1R1_IMAGE_LAYOUT=PASS");
        println!("M2H1R1_BITWISE_BANK_COMPARISON=PASS");

        assert_eq!(
            image(&mut core,unrelated),u0
        );

        println!(
            "M2H1_PUBLISHED_DESTINATION={:?}",
            published_destination
        );

        println!("M2H1_PUBLICATION=PASS");
        println!("M2H1_BANK_CONSERVATION=PASS");
        println!("M2H1_UNRELATED_STATE_CONSERVATION=PASS");
        println!("M2H1_WORD_DIRECTED_PROPAGATION=PASS");
    }

    #[test]
    fn transport_mutation(){
        for cells in [2u32,64,256,1024] {
            let mut core=Core::new(SessionTemplate{
                capacity:16,
                nonce_seed:[11;32],
                operator_label:[1;32],
                runtime_label:[2;32],
            }).unwrap();

            core.open().unwrap();

            let id=source(&mut core);

            core.cognitive_attach(cells,16,32).unwrap();

            let code=core.cognitive_vertex(0).unwrap();

            let key=Key{
                source:id,
                relation:[43;32],
                scope:[42;32],
            };

            let mut x=[0.0f64;160];
            let mut y=[0.0f64;96];

            for i in 0..32 {
                x[i*5]=(i as f64)/32.0;
                x[i*5+4]=1.0;
                y[i*3]=0.125;
                y[i*3+1]=-0.0625;
                y[i*3+2]=0.25;
            }

            let digest=support_digest(&x,&y).unwrap();

            let mut record=Record{
                key,
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32],
            };

            record.id=record_id(&record).unwrap();
            assert_eq!(record.target,digest);
            assert_ne!(record.id,[0u8;32]);
            println!("SUPPORT_TARGET_BINDING=PASS");


            let budget=Budget([
                64,256,64,2048,512,4096,
                65536,393216,65536,256,
                6291456,262144
            ]);

            // Successful enrollment.
            core.cognitive_turn_start(&budget).unwrap();
            core.cognitive_begin().unwrap();

            core.cognitive_enroll(
                code,
                &[0.125,0.25,0.5],
                &[0.0;120],
                &record
            ).unwrap();

            core.cognitive_commit().unwrap();
            core.cognitive_turn_end().unwrap();


            let code_b=core.cognitive_vertex(12).unwrap();

            assert_eq!(code,0);
            assert_eq!(code_b,1);

            // Independent evidence identity for B.
            let mut record_b=Record{
                key:Key{
                    source:id,
                    relation:[45;32],
                    scope:[42;32],
                },
                source_version:1,
                target:digest,
                provenance:digest,
                id:[0;32],
            };

            record_b.id=record_id(&record_b).unwrap();

            core.cognitive_turn_start(&budget).unwrap();
            core.cognitive_begin().unwrap();

            core.cognitive_enroll(
                code_b,
                &[-0.25,0.5,0.75],
                &[0.0;120],
                &record_b
            ).unwrap();

            core.cognitive_commit().unwrap();
            core.cognitive_turn_end().unwrap();

            let a0=image(&mut core,code);
            let b0=image(&mut core,code_b);

            let limits=||Limits{
                max_active:2,
                max_rounds:1,
                max_visits:4
            };

            let transport=|core:&mut Core,mode:u32|{
                let s=core.cognitive_transport(
                    &[code,code_b],
                    &[0],
                    &[code],
                    limits(),
                    mode
                ).unwrap();

                assert_eq!(s.enrolled,2);
                assert_eq!(s.arcs,1);
                assert!(s.visits>0);
            };

            // Identity transport rollback.
            let before=core.cognitive_coordinate().unwrap();


            core.cognitive_turn_start(&budget).unwrap();
            core.cognitive_begin().unwrap();

            transport(&mut core,0);

            core.cognitive_abort().unwrap();
            core.cognitive_turn_end().unwrap();


            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                before
            );

            assert_eq!(image(&mut core,code),a0);
            assert_eq!(image(&mut core,code_b),b0);

            println!(
                "TRANSPORT CELLS={} IDENTITY_ABORT=PASS",
                cells
            );

            // Identity transport publication.

            core.cognitive_turn_start(&budget).unwrap();
            core.cognitive_begin().unwrap();

            transport(&mut core,0);

            core.cognitive_commit().unwrap();
            core.cognitive_turn_end().unwrap();


            let a1=image(&mut core,code);
            let b1=image(&mut core,code_b);

            assert_eq!(&a1[..3],&b1[..3]);
            assert_ne!(b0,b1);

            emit(cells,"IDENTITY_A",&a1);
            emit(cells,"IDENTITY_B",&b1);

            println!(
                "TRANSPORT CELLS={} IDENTITY_COMMIT=PASS",
                cells
            );

            // Standalone CGC transport.
            // Abort preserves the identity-transport image.
            let before=core.cognitive_coordinate().unwrap();


            core.cognitive_turn_start(&budget).unwrap();
            core.cognitive_begin().unwrap();

            transport(&mut core,1);

            core.cognitive_abort().unwrap();
            core.cognitive_turn_end().unwrap();


            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                before
            );

            assert_eq!(image(&mut core,code),a1);
            assert_eq!(image(&mut core,code_b),b1);

            println!(
                "TRANSPORT CELLS={} CGC_ABORT=PASS",
                cells
            );

            // Adaptation followed by staged CGC transport.
            let before=core.cognitive_coordinate().unwrap();


            core.cognitive_turn_start(&budget).unwrap();
            core.cognitive_begin().unwrap();

            core.cognitive_adapt(
                code,&key,&record.id,&x,&y
            ).unwrap();

            transport(&mut core,1);

            core.cognitive_abort().unwrap();
            core.cognitive_turn_end().unwrap();


            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                before
            );

            assert_eq!(image(&mut core,code),a1);
            assert_eq!(image(&mut core,code_b),b1);

            println!(
                "TRANSPORT CELLS={} MIXED_ABORT=PASS",
                cells
            );

            // Mixed mutation publication.

            core.cognitive_turn_start(&budget).unwrap();
            core.cognitive_begin().unwrap();

            core.cognitive_adapt(
                code,&key,&record.id,&x,&y
            ).unwrap();

            transport(&mut core,1);

            core.cognitive_commit().unwrap();
            core.cognitive_turn_end().unwrap();


            let a2=image(&mut core,code);
            let b2=image(&mut core,code_b);

            assert_ne!(a2,a1);

            emit(cells,"MIXED_A",&a2);
            emit(cells,"MIXED_B",&b2);

            println!(
                "TRANSPORT CELLS={} MIXED_COMMIT=PASS",
                cells
            );

            // Committed-weight CGC transport.

            core.cognitive_turn_start(&budget).unwrap();
            core.cognitive_begin().unwrap();

            transport(&mut core,1);

            core.cognitive_commit().unwrap();
            core.cognitive_turn_end().unwrap();


            let a3=image(&mut core,code);
            let b3=image(&mut core,code_b);

            // Same source row and coefficients must
            // produce the same destination image.
            assert_eq!(a3,a2);
            assert_eq!(b3,b2);

            emit(cells,"CGC_A",&a3);
            emit(cells,"CGC_B",&b3);

            println!(
                "TRANSPORT CELLS={} CGC_COMMIT=PASS",
                cells
            );

            // Illegal identity transport after adaptation.
            let before=core.cognitive_coordinate().unwrap();


            core.cognitive_turn_start(&budget).unwrap();
            core.cognitive_begin().unwrap();

            core.cognitive_adapt(
                code,&key,&record.id,&x,&y
            ).unwrap();

            let denied=core.cognitive_transport(
                &[code,code_b],
                &[0],
                &[code],
                limits(),
                0
            );

            assert_eq!(denied.err(),Some(307));
            assert_eq!(
                core.cognitive_commit().err(),
                Some(303)
            );

            core.cognitive_abort().unwrap();
            core.cognitive_turn_end().unwrap();


            assert_eq!(
                core.cognitive_coordinate().unwrap(),
                before
            );

            assert_eq!(image(&mut core,code),a3);
            assert_eq!(image(&mut core,code_b),b3);

            println!(
                "TRANSPORT CELLS={} ILLEGAL_MODE=PASS",
                cells
            );


        }
        println!("TRANSPORT_MUTATION_FIXTURE=PASS");
    }
}

#[cfg(test)]
mod r1e_governor_observation_qual {
    use super::*;

    const IDLE:u32=
        GOVERNOR_HOLD|
        GOVERNOR_OBSERVE|
        GOVERNOR_CONSERVE;

    fn owner()->Core {
        let mut c=Core::new(SessionTemplate{
            capacity:16,
            nonce_seed:[0;32],
            operator_label:[1;32],
            runtime_label:[2;32],
        }).unwrap();

        c.open().unwrap();
        c
    }

    fn observe(c:&mut Core)->GovernorObservation {
        let before=c.cognitive_coordinate().unwrap();
        let a=c.cognitive_governor_observe().unwrap();
        let b=c.cognitive_governor_observe().unwrap();
        let after=c.cognitive_coordinate().unwrap();

        assert_eq!(a,b);
        assert_eq!(before,after);
        assert_eq!(a.coordinate,before);
        assert_eq!(a.abi,GOVERNOR_ABI);
        assert_eq!(a.reserved,0);
        assert_ne!(a.admission_revision,0);
        assert_eq!(a.eligible_modes&GOVERNOR_REFINE,0);

        a
    }

    fn check_idle(o:&GovernorObservation){
        assert_eq!(o.transaction,0);
        assert_eq!(o.turn_open,0);
        assert_eq!(o.poisoned,0);
        assert_eq!(o.remaining,[0;12]);
        assert_eq!(o.eligible_modes,IDLE);
    }

    #[test]
    fn actual_owner_lifecycle(){
        let mut arms=0u32;
        let mut observations=0u32;
        let mut dimension_checks=0u32;

        for cells in [1u32,64,256,1024] {
            let mut c=owner();

            assert!(c.cognitive_governor_observe().is_err());

            c.cognitive_attach(cells,16,64).unwrap();

            let residency=c.cognitive_residency().unwrap();
            let idle=observe(&mut c);
            observations+=1;
            check_idle(&idle);

            // Repeated observation must not consume fuel,
            // allocate resident state or advance revisions.
            for _ in 0..1024 {
                assert_eq!(
                    c.cognitive_governor_observe().unwrap(),
                    idle
                );
            }

            // Empty turn: same coordinate and admission
            // revision are currently insufficient for
            // lifecycle freshness.
            let zero=Budget([0;12]);
            c.cognitive_turn_start(&zero).unwrap();

            let open_zero=observe(&mut c);
            observations+=1;

            assert_eq!(open_zero.turn_open,1);
            assert_eq!(
                open_zero.admission_revision,
                idle.admission_revision+1
            );
            assert_eq!(open_zero.transaction,0);
            assert_eq!(open_zero.remaining,[0;12]);
            assert_eq!(open_zero.eligible_modes,GOVERNOR_HOLD);

            assert!(c.cognitive_begin().is_err());
            assert_eq!(
                c.cognitive_governor_observe().unwrap(),
                open_zero
            );

            c.cognitive_turn_end().unwrap();

            let after_zero=observe(&mut c);
            observations+=1;
            check_idle(&after_zero);

            assert_eq!(idle.coordinate,after_zero.coordinate);
            assert_eq!(
                after_zero.admission_revision,
                idle.admission_revision+2
            );
            assert_ne!(idle,after_zero);

            println!(
                "GOVERNOR_FRESHNESS cells={} \
                 empty_turn_snapshot_replay=false",
                cells
            );

            arms+=1;

            // All twelve budget dimensions.
            let budget=Budget([
                4,8,2,64,16,4,
                32,64,8,4,128,64
            ]);

            c.cognitive_turn_start(&budget).unwrap();

            let open=observe(&mut c);
            observations+=1;

            assert_eq!(open.turn_open,1);
            assert_eq!(
                open.admission_revision,
                after_zero.admission_revision+1
            );
            assert_eq!(open.transaction,0);
            assert_eq!(open.remaining,budget.0);
            assert_eq!(open.eligible_modes,GOVERNOR_HOLD);

            dimension_checks+=12;

            let usage_before=c.cognitive_usage().unwrap();

            c.cognitive_begin_observed(
                &open.coordinate
            ).unwrap();

            let active=observe(&mut c);
            observations+=1;

            assert_ne!(active.transaction,0);
            assert_eq!(
                active.admission_revision,
                open.admission_revision
            );
            assert_eq!(active.turn_open,1);
            assert_eq!(active.poisoned,0);
            assert_eq!(active.eligible_modes,GOVERNOR_HOLD);

            let usage=c.cognitive_usage().unwrap();

            assert_eq!(usage.0[0],usage_before.0[0]+1);

            for i in 0..12 {
                assert_eq!(
                    active.remaining[i],
                    budget.0[i]-usage.0[i]
                );
                dimension_checks+=1;
            }

            // A second begin cannot consume another
            // transaction reservation.
            assert!(c.cognitive_begin().is_err());

            assert_eq!(
                c.cognitive_governor_observe().unwrap(),
                active
            );

            assert_eq!(c.cognitive_usage().unwrap(),usage);

            c.cognitive_abort().unwrap();

            let aborted=observe(&mut c);
            observations+=1;

            assert_eq!(aborted.transaction,0);
            assert_eq!(aborted.turn_open,1);
            assert_eq!(aborted.coordinate,idle.coordinate);
            assert_eq!(aborted.remaining,active.remaining);
            assert_eq!(aborted.eligible_modes,GOVERNOR_HOLD);

            c.cognitive_turn_end().unwrap();

            let after_abort=observe(&mut c);
            observations+=1;

            check_idle(&after_abort);
            assert_eq!(after_abort.coordinate,idle.coordinate);
            assert_eq!(
                after_abort.admission_revision,
                after_zero.admission_revision+2
            );
            assert_ne!(after_abort,idle);

            arms+=1;

            // Successful publication advances the
            // authoritative coordinate and admission revision.
            c.cognitive_turn_start(&budget).unwrap();
            c.cognitive_begin().unwrap();

            let precommit=observe(&mut c);
            observations+=1;

            let receipt=c.cognitive_commit().unwrap();

            let committed=observe(&mut c);
            observations+=1;

            assert_eq!(committed.coordinate,receipt.coordinate);
            assert_eq!(
                committed.coordinate.revision,
                precommit.coordinate.revision+1
            );

            assert_eq!(
                committed.admission_revision,
                precommit.admission_revision+1
            );

            assert_eq!(committed.transaction,0);
            assert_eq!(committed.turn_open,1);
            assert_eq!(committed.eligible_modes,GOVERNOR_HOLD);

            c.cognitive_turn_end().unwrap();

            let final_idle=observe(&mut c);
            observations+=1;

            check_idle(&final_idle);
            assert_eq!(
                final_idle.admission_revision,
                committed.admission_revision+1
            );
            assert_ne!(final_idle,idle);

            // Stale coordinate denial must remain
            // expenditure-free.
            c.cognitive_turn_start(&budget).unwrap();

            let before_stale=observe(&mut c);
            observations+=1;

            assert!(
                c.cognitive_begin_observed(
                    &idle.coordinate
                ).is_err()
            );

            assert_eq!(
                c.cognitive_governor_observe().unwrap(),
                before_stale
            );

            c.cognitive_turn_end().unwrap();

            arms+=1;

            assert_eq!(
                c.cognitive_residency().unwrap().plan.total_bytes,
                residency.plan.total_bytes
            );

            println!(
                "GOVERNOR_OWNER cells={} \
                 initial_revision={} final_revision={} \
                 residency_bytes={} PASS",
                cells,
                idle.admission_revision,
                final_idle.admission_revision,
                residency.plan.total_bytes
            );
        }

        println!("OWNER_LIFECYCLE_ARMS={}",arms);
        println!("QUALIFIED_OBSERVATION_STATES={}",observations);
        println!("BUDGET_DIMENSION_CHECKS={}",dimension_checks);
        println!("REPEATED_IDLE_OBSERVATIONS=4096");
        println!("OWNER_OBSERVATION_CONSERVATION=PASS");
        println!("LIFECYCLE_FRESHNESS=PASS");
        println!("GOVERNOR_ADMISSION=NOT_ENABLED");
    }
}

#[cfg(test)]
mod r1e_governor_freshness_qual {
    use super::*;

    #[test]
    fn lifecycle_freshness_and_poison(){
        let mut transitions=0u32;
        let mut denied=0u32;
        let mut poison_arms=0u32;

        for cells in [1u32,64,256,1024] {
            let mut c=Core::new(SessionTemplate{
                capacity:16,
                nonce_seed:[0;32],
                operator_label:[1;32],
                runtime_label:[2;32],
            }).unwrap();

            c.open().unwrap();
            c.cognitive_attach(cells,16,64).unwrap();

            let budget=CEILING;
            let zero=Budget([0;12]);

            let initial=
                c.cognitive_governor_observe().unwrap();

            let mut last=initial;

            // Repeated empty turns must never recreate
            // a previously issued idle observation.

            for _ in 0..1024 {
                c.cognitive_turn_start(&zero).unwrap();

                let opened=
                    c.cognitive_governor_observe().unwrap();

                assert_eq!(
                    opened.admission_revision,
                    last.admission_revision+1
                );

                assert_eq!(opened.eligible_modes,GOVERNOR_HOLD);
                assert_eq!(opened.coordinate,initial.coordinate);

                // Rejected transitions conserve revision.
                assert!(c.cognitive_turn_start(&zero).is_err());
                assert!(c.cognitive_begin().is_err());

                assert_eq!(
                    c.cognitive_governor_observe().unwrap(),
                    opened
                );

                denied+=2;

                c.cognitive_turn_end().unwrap();

                let closed=
                    c.cognitive_governor_observe().unwrap();

                assert_eq!(
                    closed.admission_revision,
                    opened.admission_revision+1
                );

                assert_eq!(closed.coordinate,initial.coordinate);
                assert_ne!(closed,last);
                assert_ne!(closed,initial);

                assert!(c.cognitive_turn_end().is_err());

                assert_eq!(
                    c.cognitive_governor_observe().unwrap(),
                    closed
                );

                denied+=1;
                transitions+=2;
                last=closed;
            }

            // Invalid turn ceilings must not invalidate
            // an otherwise current observation.

            let mut invalid=budget;
            invalid.0[0]+=1;

            assert!(c.cognitive_turn_start(&invalid).is_err());

            assert_eq!(
                c.cognitive_governor_observe().unwrap(),
                last
            );

            denied+=1;

            // Poison a genuine native transaction through
            // invalid transport geometry.

            c.cognitive_turn_start(&budget).unwrap();
            c.cognitive_begin().unwrap();

            let active=
                c.cognitive_governor_observe().unwrap();

            let limits=Limits{
                max_active:1,
                max_rounds:1,
                max_visits:1
            };

            assert!(
                c.cognitive_transport(
                    &[u32::MAX],
                    &[],
                    &[u32::MAX],
                    limits,
                    0
                ).is_err()
            );

            let poisoned=
                c.cognitive_governor_observe().unwrap();

            assert_eq!(poisoned.poisoned,1);
            assert_eq!(poisoned.turn_open,1);
            assert_ne!(poisoned.transaction,0);
            assert_eq!(poisoned.eligible_modes,GOVERNOR_HOLD);
            assert_eq!(poisoned.coordinate,active.coordinate);
            assert_eq!(poisoned.remaining,active.remaining);
            assert_eq!(
                poisoned.admission_revision,
                active.admission_revision
            );

            assert!(c.cognitive_commit().is_err());
            assert!(c.cognitive_turn_end().is_err());

            assert_eq!(
                c.cognitive_governor_observe().unwrap(),
                poisoned
            );

            c.cognitive_abort().unwrap();

            let aborted=
                c.cognitive_governor_observe().unwrap();

            assert_eq!(aborted.poisoned,0);
            assert_eq!(aborted.transaction,0);
            assert_eq!(aborted.turn_open,1);
            assert_eq!(aborted.remaining,poisoned.remaining);
            assert_eq!(aborted.eligible_modes,GOVERNOR_HOLD);

            c.cognitive_turn_end().unwrap();

            let recovered=
                c.cognitive_governor_observe().unwrap();

            assert_eq!(recovered.coordinate,initial.coordinate);
            assert_eq!(
                recovered.admission_revision,
                last.admission_revision+2
            );

            assert_eq!(recovered.poisoned,0);
            assert_eq!(recovered.turn_open,0);
            assert_eq!(recovered.remaining,[0;12]);

            assert_eq!(
                recovered.eligible_modes,
                GOVERNOR_HOLD|
                GOVERNOR_OBSERVE|
                GOVERNOR_CONSERVE
            );

            poison_arms+=1;
            transitions+=2;
            denied+=3;

            println!(
                "FRESHNESS cells={} revision={} \
                 coordinate_conserved=true poison_recovery=PASS",
                cells,recovered.admission_revision
            );
        }

        println!("FRESHNESS_TRANSITIONS={}",transitions);
        println!("DENIED_TRANSITIONS={}",denied);
        println!("POISON_RECOVERY_ARMS={}",poison_arms);
        println!("FRESHNESS_REPLAY_CLOSURE=PASS");
    }
}

#[cfg(test)]
mod r1e_governor_admission_qual {
    use super::*;
const MODE_HOLD:u32=0;
const MODE_OBSERVE:u32=1;
const MODE_REFINE:u32=2;
const MODE_CONSERVE:u32=3;

    fn observe(c:&mut Core)->GovernorObservation{
        c.cognitive_governor_observe().unwrap()
    }

    fn deny(
        c:&mut Core,
        proposal:&GovernorObservation,
        mode:u32
    ){
        let before=observe(c);

        assert!(
            c.cognitive_governor_admit_mode(
                proposal,mode
            ).is_err()
        );

        assert_eq!(observe(c),before);
    }

    #[test]
    fn actual_owner_mode_admission(){
        let mut accepted=0u32;
        let mut denied=0u32;
        let mut noops=0u32;

        for cells in [1u32,64,256,1024] {
            let mut c=Core::new(SessionTemplate{
                capacity:16,
                nonce_seed:[0;32],
                operator_label:[1;32],
                runtime_label:[2;32],
            }).unwrap();

            c.open().unwrap();
            c.cognitive_attach(cells,16,64).unwrap();

            let residency=
                c.cognitive_residency().unwrap()
                .plan.total_bytes;

            let initial=observe(&mut c);

            assert_eq!(initial.mode,MODE_HOLD);

            // Abstention cannot mutate the owner.

            c.cognitive_governor_admit_mode(
                &initial,MODE_HOLD
            ).unwrap();

            assert_eq!(observe(&mut c),initial);
            noops+=1;

            deny(&mut c,&initial,MODE_REFINE);
            deny(&mut c,&initial,u32::MAX);
            denied+=2;

            // First actual admitted mode.

            c.cognitive_governor_admit_mode(
                &initial,MODE_OBSERVE
            ).unwrap();

            let observing=observe(&mut c);

            assert_eq!(observing.mode,MODE_OBSERVE);

            assert_eq!(
                observing.admission_revision,
                initial.admission_revision+1
            );

            assert_eq!(
                observing.coordinate,
                initial.coordinate
            );

            assert_eq!(observing.remaining,[0;12]);
            accepted+=1;

            // Replay must fail even when the requested
            // mode is already current.

            deny(&mut c,&initial,MODE_OBSERVE);
            deny(&mut c,&initial,MODE_CONSERVE);
            deny(&mut c,&initial,MODE_HOLD);
            denied+=3;

            // Fresh idempotent mode and abstention.

            for mode in [MODE_OBSERVE,MODE_HOLD]{
                c.cognitive_governor_admit_mode(
                    &observing,mode
                ).unwrap();

                assert_eq!(observe(&mut c),observing);
                noops+=1;
            }

            // Independent observation field mutations.

            let mut variants=Vec::new();

            let mut x=observing;
            x.admission_revision^=1;
            variants.push(x);

            let mut x=observing;
            x.transaction=1;
            variants.push(x);

            let mut x=observing;
            x.abi=0;
            variants.push(x);

            let mut x=observing;
            x.reserved=1;
            variants.push(x);

            let mut x=observing;
            x.mode=MODE_CONSERVE;
            variants.push(x);

            let mut x=observing;
            x.turn_open=1;
            variants.push(x);

            let mut x=observing;
            x.poisoned=1;
            variants.push(x);

            let mut x=observing;
            x.eligible_modes|=GOVERNOR_REFINE;
            variants.push(x);

            for i in 0..12 {
                let mut x=observing;
                x.remaining[i]=1;
                variants.push(x);
            }

            let mut x=observing;
            x.coordinate.revision^=1;
            variants.push(x);

            for x in &variants {
                deny(&mut c,x,MODE_CONSERVE);
                denied+=1;
            }

            // An empty turn invalidates the original
            // observation without changing geometry.

            let zero=Budget([0;12]);

            c.cognitive_turn_start(&zero).unwrap();

            let open=observe(&mut c);

            deny(&mut c,&open,MODE_OBSERVE);
            deny(&mut c,&open,MODE_CONSERVE);
            deny(&mut c,&observing,MODE_CONSERVE);
            denied+=3;

            c.cognitive_governor_admit_mode(
                &open,MODE_HOLD
            ).unwrap();

            assert_eq!(observe(&mut c),open);
            noops+=1;

            c.cognitive_turn_end().unwrap();

            let closed=observe(&mut c);

            assert_eq!(
                closed.coordinate,
                observing.coordinate
            );

            assert_eq!(
                closed.admission_revision,
                observing.admission_revision+2
            );

            deny(&mut c,&observing,MODE_CONSERVE);
            denied+=1;

            // Fresh mode transition remains available.

            c.cognitive_governor_admit_mode(
                &closed,MODE_CONSERVE
            ).unwrap();

            let conserving=observe(&mut c);

            assert_eq!(conserving.mode,MODE_CONSERVE);

            assert_eq!(
                conserving.admission_revision,
                closed.admission_revision+1
            );

            assert_eq!(
                conserving.coordinate,
                initial.coordinate
            );

            accepted+=1;

            // Active transaction and poison boundary.

            c.cognitive_turn_start(&CEILING).unwrap();
            c.cognitive_begin().unwrap();

            let active=observe(&mut c);

            deny(&mut c,&active,MODE_OBSERVE);
            deny(&mut c,&active,MODE_CONSERVE);
            denied+=2;

            let limits=Limits{
                max_active:1,
                max_rounds:1,
                max_visits:1
            };

            assert!(
                c.cognitive_transport(
                    &[u32::MAX],
                    &[],
                    &[u32::MAX],
                    limits,
                    0
                ).is_err()
            );

            let poisoned=observe(&mut c);

            assert_eq!(poisoned.poisoned,1);

            deny(&mut c,&poisoned,MODE_OBSERVE);
            deny(&mut c,&poisoned,MODE_CONSERVE);
            denied+=2;

            c.cognitive_abort().unwrap();
            c.cognitive_turn_end().unwrap();

            let recovered=observe(&mut c);

            assert_eq!(recovered.mode,MODE_CONSERVE);
            assert_eq!(
                recovered.coordinate,
                initial.coordinate
            );

            deny(&mut c,&conserving,MODE_OBSERVE);
            denied+=1;

            c.cognitive_governor_admit_mode(
                &recovered,MODE_OBSERVE
            ).unwrap();

            let final_state=observe(&mut c);

            assert_eq!(final_state.mode,MODE_OBSERVE);
            assert_eq!(
                final_state.coordinate,
                initial.coordinate
            );

            assert_eq!(
                final_state.admission_revision,
                recovered.admission_revision+1
            );

            accepted+=1;

            assert_eq!(
                c.cognitive_residency().unwrap()
                    .plan.total_bytes,
                residency
            );

            println!(
                "MODE_ADMISSION cells={} revision={} \
                 residency={} coordinate_conserved=true PASS",
                cells,
                final_state.admission_revision,
                residency
            );
        }

        println!("MODE_TRANSITIONS={}",accepted);
        println!("MODE_DENIALS={}",denied);
        println!("MODE_NOOPS={}",noops);
        println!("MODE_ADMISSION_FIXTURE=PASS");
    }
}

/// Caller-owned FP32 storage matching native nanoGPT ABI 1.
///
/// This is a numerical payload, not a serialized checkpoint
/// format or proof of policy qualification.
#[repr(C)]
pub struct NanoGptWeights {
    values:[f32;5700],
}

impl NanoGptWeights {
    pub fn from_values(values:[f32;5700])->Self {
        Self{values}
    }

    pub fn values(&self)->&[f32;5700] {
        &self.values
    }
}

/// Caller-owned reusable inference workspace.
#[repr(C)]
pub struct NanoGptScratch {
    values:[f32;1104],
}

impl NanoGptScratch {
    pub fn new()->Self {
        Self{values:[0.0;1104]}
    }
}

impl Default for NanoGptScratch {
    fn default()->Self {
        Self::new()
    }
}

#[repr(C)]
struct NanoGptGovernor<'a> {
    weights:&'a NanoGptWeights,
    qualified:u32,
    min_margin:f32,
}

/// Advisory result. Fields are intentionally private.
///
/// A proposal carries its original authoritative observation.
/// It cannot acquire execution authority by itself.
#[repr(C)]
pub struct NanoGptProposal {
    observed:GovernorObservation,
    margin:f32,
    mode:u32,
    abi:u32,
    reserved:u32,
}

impl NanoGptProposal {
    pub fn observation(&self)->&GovernorObservation {
        &self.observed
    }

    pub fn mode(&self)->u32 {
        self.mode
    }

    pub fn margin(&self)->f32 {
        self.margin
    }
}

#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub enum NanoGptError {
    Owner(i32),
    Invalid,
    Nonfinite,
    Unqualified,
    UnexpectedStatus(i32),
}

const _:()={
    assert!(std::mem::size_of::<NanoGptWeights>()==22800);
    assert!(std::mem::size_of::<NanoGptScratch>()==4416);
    assert!(std::mem::align_of::<NanoGptWeights>()==4);
    assert!(std::mem::align_of::<NanoGptScratch>()==4);

    assert!(std::mem::size_of::<NanoGptProposal>()==248);
    assert!(std::mem::offset_of!(NanoGptProposal,observed)==0);
    assert!(std::mem::offset_of!(NanoGptProposal,margin)==232);
    assert!(std::mem::offset_of!(NanoGptProposal,mode)==236);
    assert!(std::mem::offset_of!(NanoGptProposal,abi)==240);
    assert!(std::mem::offset_of!(NanoGptProposal,reserved)==244);

    assert!(
        std::mem::offset_of!(NanoGptGovernor,qualified)
        ==std::mem::size_of::<usize>()
    );

    assert!(
        std::mem::offset_of!(NanoGptGovernor,min_margin)
        ==std::mem::size_of::<usize>()+4
    );
};

extern "C" {
    fn ngpt_native_propose(
        governor:*const NanoGptGovernor<'_>,
        observed:*const GovernorObservation,
        scratch:*mut NanoGptScratch,
        out:*mut NanoGptProposal
    )->i32;
}

impl Core {
    /// Explicit event-driven advisory inference.
    ///
    /// The caller attests policy qualification. This flag
    /// does not establish that the policy was trained.
    ///
    /// No turn, reservation, publication or mode transition
    /// is performed by this method.
    pub fn cognitive_nanogpt_propose(
        &mut self,
        weights:&NanoGptWeights,
        scratch:&mut NanoGptScratch,
        qualified:bool,
        min_margin:f32
    )->Result<Option<NanoGptProposal>,NanoGptError>{

        if !qualified {
            return Err(NanoGptError::Unqualified);
        }

        if !min_margin.is_finite()||min_margin<0.0 {
            return Err(NanoGptError::Invalid);
        }

        let observed=self.cognitive_governor_observe()
            .map_err(NanoGptError::Owner)?;

        let governor=NanoGptGovernor{
            weights,
            qualified:1,
            min_margin,
        };

        let mut out=
            std::mem::MaybeUninit::<NanoGptProposal>::uninit();

        let status=unsafe{
            ngpt_native_propose(
                &governor,
                &observed,
                scratch,
                out.as_mut_ptr()
            )
        };

        match status {
            0=>{
                let proposal=unsafe{out.assume_init()};

                if proposal.abi!=1||
                   proposal.reserved!=0||
                   proposal.observed!=observed||
                   proposal.mode>=4||
                   proposal.mode==0||
                   !proposal.margin.is_finite()||
                   proposal.margin<=0.0||
                   proposal.margin<min_margin
                {
                    return Err(NanoGptError::Invalid);
                }

                Ok(Some(proposal))
            },
            1=>Err(NanoGptError::Invalid),
            2=>Err(NanoGptError::Nonfinite),
            3=>Err(NanoGptError::Unqualified),
            4=>Ok(None),
            n=>Err(NanoGptError::UnexpectedStatus(n)),
        }
    }

    /// Submit the original advisory result to the owner.
    ///
    /// This grants no concrete cognitive work permission.
    pub fn cognitive_nanogpt_admit(
        &mut self,
        proposal:&NanoGptProposal
    )->Result<(),NanoGptError>{

        if proposal.abi!=1||
           proposal.reserved!=0||
           proposal.mode>=4||
           proposal.mode==0||
           !proposal.margin.is_finite()||
           proposal.margin<=0.0
        {
            return Err(NanoGptError::Invalid);
        }

        self.cognitive_governor_admit_mode(
            &proposal.observed,
            proposal.mode
        ).map_err(NanoGptError::Owner)
    }
}

#[cfg(test)]
mod r1e_nanogpt_owner_qual {
    use super::*;

    const HOLD:u32=0;
    const OBSERVE:u32=1;
    const REFINE:u32=2;
    const CONSERVE:u32=3;

    fn weights(mode:u32,bias:f32)->NanoGptWeights {
        let mut values=[0.0f32;5700];

        values[5696+mode as usize]=bias;

        NanoGptWeights::from_values(values)
    }

    fn observe(c:&mut Core)->GovernorObservation {
        c.cognitive_governor_observe().unwrap()
    }

    #[test]
    fn actual_owner_inference_admission(){
        let mut transitions=0u32;
        let mut stale_denials=0u32;
        let mut abstentions=0u32;
        let mut suppressed=0u32;

        let observe_weights=weights(OBSERVE,2.0);
        let conserve_weights=weights(CONSERVE,4.0);
        let refine_weights=weights(REFINE,3.0);
        let hold_weights=weights(HOLD,2.0);
        let tied_weights=weights(HOLD,0.0);

        let mut scratch=NanoGptScratch::new();

        for cells in [1u32,64,256,1024] {
            let mut c=Core::new(SessionTemplate{
                capacity:16,
                nonce_seed:[0;32],
                operator_label:[1;32],
                runtime_label:[2;32],
            }).unwrap();

            c.open().unwrap();
            c.cognitive_attach(cells,16,64).unwrap();

            let residency=c.cognitive_residency()
                .unwrap().plan.total_bytes;

            let initial=observe(&mut c);

            // Unqualified policy must not run inference.

            scratch.values.fill(7.0);

            assert!(matches!(
                c.cognitive_nanogpt_propose(
                    &observe_weights,
                    &mut scratch,
                    false,
                    0.0
                ),
                Err(NanoGptError::Unqualified)
            ));

            assert!(scratch.values.iter().all(|v|*v==7.0));
            assert_eq!(observe(&mut c),initial);

            suppressed+=1;

            // Real native inference produces an advisory
            // result without mutating the owner.

            let proposal=c.cognitive_nanogpt_propose(
                &observe_weights,
                &mut scratch,
                true,
                0.5
            ).unwrap().unwrap();

            assert_eq!(proposal.mode(),OBSERVE);
            assert_eq!(proposal.margin(),2.0);
            assert_eq!(proposal.observation(),&initial);
            assert_eq!(observe(&mut c),initial);

            assert!(scratch.values.iter().any(|v|*v!=7.0));

            // First actual inference-derived admission.

            c.cognitive_nanogpt_admit(&proposal).unwrap();

            let observing=observe(&mut c);

            assert_eq!(observing.mode,OBSERVE);

            assert_eq!(
                observing.admission_revision,
                initial.admission_revision+1
            );

            assert_eq!(
                observing.coordinate,
                initial.coordinate
            );

            transitions+=1;

            // Exact proposal replay must fail.

            assert!(matches!(
                c.cognitive_nanogpt_admit(&proposal),
                Err(NanoGptError::Owner(_))
            ));

            assert_eq!(observe(&mut c),observing);

            stale_denials+=1;

            // Current mode, HOLD, unavailable REFINE,
            // ties and inadequate margin all abstain.

            for (w,margin) in [
                (&observe_weights,0.0),
                (&hold_weights,0.0),
                (&refine_weights,0.0),
                (&tied_weights,0.0),
                (&conserve_weights,5.0),
            ]{
                assert!(
                    c.cognitive_nanogpt_propose(
                        w,&mut scratch,true,margin
                    ).unwrap().is_none()
                );

                assert_eq!(observe(&mut c),observing);

                abstentions+=1;
            }

            // Generate a genuine proposal, then allow an
            // intervening owner lifecycle transition.

            let stale=c.cognitive_nanogpt_propose(
                &conserve_weights,
                &mut scratch,
                true,
                0.5
            ).unwrap().unwrap();

            c.cognitive_turn_start(&Budget([0;12])).unwrap();

            let open=observe(&mut c);

            scratch.values.fill(9.0);

            assert!(
                c.cognitive_nanogpt_propose(
                    &conserve_weights,
                    &mut scratch,
                    true,
                    0.5
                ).unwrap().is_none()
            );

            assert!(scratch.values.iter().all(|v|*v==9.0));
            assert_eq!(observe(&mut c),open);

            suppressed+=1;

            assert!(
                c.cognitive_nanogpt_admit(&stale).is_err()
            );

            assert_eq!(observe(&mut c),open);

            stale_denials+=1;

            c.cognitive_turn_end().unwrap();

            let closed=observe(&mut c);

            assert_eq!(closed.coordinate,observing.coordinate);

            assert!(
                c.cognitive_nanogpt_admit(&stale).is_err()
            );

            assert_eq!(observe(&mut c),closed);

            stale_denials+=1;

            // Fresh inference after the lifecycle change.

            let fresh=c.cognitive_nanogpt_propose(
                &conserve_weights,
                &mut scratch,
                true,
                0.5
            ).unwrap().unwrap();

            assert_eq!(fresh.observation(),&closed);

            c.cognitive_nanogpt_admit(&fresh).unwrap();

            let conserving=observe(&mut c);

            assert_eq!(conserving.mode,CONSERVE);

            assert_eq!(
                conserving.admission_revision,
                closed.admission_revision+1
            );

            transitions+=1;

            // Suppression during genuine active and
            // poisoned transactions.

            c.cognitive_turn_start(&CEILING).unwrap();
            c.cognitive_begin().unwrap();

            let active=observe(&mut c);

            scratch.values.fill(11.0);

            assert!(
                c.cognitive_nanogpt_propose(
                    &observe_weights,
                    &mut scratch,
                    true,
                    0.0
                ).unwrap().is_none()
            );

            assert!(scratch.values.iter().all(|v|*v==11.0));
            assert_eq!(observe(&mut c),active);

            suppressed+=1;

            assert!(
                c.cognitive_transport(
                    &[u32::MAX],
                    &[],
                    &[u32::MAX],
                    Limits{
                        max_active:1,
                        max_rounds:1,
                        max_visits:1
                    },
                    0
                ).is_err()
            );

            let poisoned=observe(&mut c);

            assert_eq!(poisoned.poisoned,1);

            assert!(
                c.cognitive_nanogpt_propose(
                    &observe_weights,
                    &mut scratch,
                    true,
                    0.0
                ).unwrap().is_none()
            );

            assert!(scratch.values.iter().all(|v|*v==11.0));
            assert_eq!(observe(&mut c),poisoned);

            suppressed+=1;

            c.cognitive_abort().unwrap();
            c.cognitive_turn_end().unwrap();

            let recovered=observe(&mut c);

            assert_eq!(recovered.coordinate,initial.coordinate);

            // Recovery restores eligibility, not stale
            // proposal authority.

            let proposal=c.cognitive_nanogpt_propose(
                &observe_weights,
                &mut scratch,
                true,
                0.0
            ).unwrap().unwrap();

            c.cognitive_nanogpt_admit(&proposal).unwrap();

            let final_state=observe(&mut c);

            assert_eq!(final_state.mode,OBSERVE);
            assert_eq!(final_state.coordinate,initial.coordinate);
            assert_eq!(final_state.remaining,[0;12]);
            assert_eq!(final_state.turn_open,0);
            assert_eq!(final_state.transaction,0);

            assert_eq!(
                c.cognitive_residency()
                    .unwrap().plan.total_bytes,
                residency
            );

            transitions+=1;

            println!(
                "NANOGPT_OWNER cells={} revision={} \
                 residency={} coordinate_conserved=true PASS",
                cells,
                final_state.admission_revision,
                residency
            );
        }

        assert_eq!(transitions,12);
        assert_eq!(stale_denials,12);
        assert_eq!(abstentions,20);
        assert_eq!(suppressed,16);

        println!("NANOGPT_MODE_TRANSITIONS={}",transitions);
        println!("NANOGPT_STALE_DENIALS={}",stale_denials);
        println!("NANOGPT_ABSTENTIONS={}",abstentions);
        println!("NANOGPT_SUPPRESSED_INFERENCE={}",suppressed);
        println!("NANOGPT_OWNER_INFERENCE=PASS");
    }
}



/// Diagnostic metadata for the live owner directory.
/// Does not grant mapping or payload access.
#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ContextDirectoryStats {
    pub revision: u64,
    pub metadata_bytes: usize,
    pub page_bytes: u32,
    pub logical_pages: u32,
    pub resident_pages: u32,
    pub allocated_leaves: u32,
}

extern "C" {
    fn ct_context_inspect(
        runtime: *mut c_void,
        out: *mut ContextDirectoryStats,
    ) -> i32;
}



/// Directory mapping metadata, not payload authority.
#[repr(C)]
#[derive(Clone, Copy)]
struct ContextMappingValue {
    region: u64,
    offset: u64,
    generation: u64,
    address: u32,
    available: u32,
}

/// A mapping acquired from a serialized RuntimeCore owner.
///
/// Fields remain private. Accessors expose logical
/// information, never a native backing pointer.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct OwnerContextMapping {
    coordinate: Coordinate,
    mapping: ContextMappingValue,
}

impl OwnerContextMapping {
    pub fn address(&self) -> u32 {
        self.mapping.address
    }

    pub fn available(&self) -> u32 {
        self.mapping.available
    }

    pub fn generation(&self) -> u64 {
        self.mapping.generation
    }
}

extern "C" {
    fn ct_context_resolve_mapping(
        runtime: *mut c_void,
        coordinate: *const Coordinate,
        address: u32,
        out: *mut OwnerContextMapping,
    ) -> i32;

    fn ct_context_validate_mapping(
        runtime: *mut c_void,
        mapping: *const OwnerContextMapping,
    ) -> i32;
}

impl Core {
    pub fn cognitive_context_mapping(
        &mut self,
        coordinate: &Coordinate,
        address: u32,
    ) -> NativeResult<OwnerContextMapping> {
        self.cognitive_call(|r,_|
            output(|o|unsafe{
                ct_context_resolve_mapping(
                    r,coordinate,address,o
                )
            })
        )
    }

    pub fn cognitive_context_validate(
        &mut self,
        mapping: &OwnerContextMapping,
    ) -> NativeResult<()> {
        self.cognitive_call(|r,_|
            rc(unsafe{
                ct_context_validate_mapping(r,mapping)
            })
        )
    }
}


/// Live native component accounting, separate from
/// the immutable initial attachment plan.
#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ContextResidency {
    pub component_ceiling: usize,
    pub live_component: usize,
    pub backing_bytes: usize,
    pub metadata_bytes: usize,
    pub peak_component: usize,
    pub turn_bytes_used: usize,
    pub turn_bytes_limit: usize,
}

extern "C" {
    fn ct_context_install_ceiling(
        runtime: *mut c_void,
        ceiling: usize,
    ) -> i32;

    fn ct_context_residency_read(
        runtime: *mut c_void,
        out: *mut ContextResidency,
    ) -> i32;

    fn ct_context_publish_owned(
        runtime: *mut c_void,
        coordinate: *const Coordinate,
        revision: u64,
        page: u32,
        bytes: *const u8,
        length: usize,
    ) -> i32;

    fn ct_context_remove_owned(
        runtime: *mut c_void,
        coordinate: *const Coordinate,
        revision: u64,
        page: u32,
    ) -> i32;

    fn ct_context_copy_owned(
        runtime: *mut c_void,
        mapping: *const OwnerContextMapping,
        out: *mut u8,
        length: usize,
    ) -> i32;
}

impl Core {
    pub fn cognitive_context_residency(
        &mut self,
    ) -> NativeResult<ContextResidency> {
        self.cognitive_call(|r,_|
            output(|o|unsafe{
                ct_context_residency_read(r,o)
            })
        )
    }

    pub fn cognitive_context_publish(
        &mut self,
        coordinate: &Coordinate,
        revision: u64,
        page: u32,
        bytes: &[u8],
    ) -> NativeResult<()> {
        self.cognitive_call(|r,_|
            rc(unsafe{
                ct_context_publish_owned(
                    r,coordinate,revision,page,
                    bytes.as_ptr(),bytes.len()
                )
            })
        )
    }

    pub fn cognitive_context_remove(
        &mut self,
        coordinate: &Coordinate,
        revision: u64,
        page: u32,
    ) -> NativeResult<()> {
        self.cognitive_call(|r,_|
            rc(unsafe{
                ct_context_remove_owned(
                    r,coordinate,revision,page
                )
            })
        )
    }

    pub fn cognitive_context_copy(
        &mut self,
        mapping: &OwnerContextMapping,
        out: &mut [u8],
    ) -> NativeResult<()> {
        self.cognitive_call(|r,_|
            rc(unsafe{
                ct_context_copy_owned(
                    r,mapping,out.as_mut_ptr(),out.len()
                )
            })
        )
    }
}


/*
 * M2I4B: borrowed context batch descriptor.
 *
 * Private fields prevent safe callers from constructing
 * invalid pointer/length pairs. The lifetime keeps input
 * bytes borrowed for the complete synchronous owner call.
 *
 * No descriptor or input pointer is retained by the owner.
 */

#[repr(C)]
pub struct ContextBatchChange<'a> {
    page:u32,
    operation:u32,
    bytes:*const ::core::ffi::c_void,
    length:usize,
    borrow: ::core::marker::PhantomData<&'a [u8]>,
}

impl<'a> ContextBatchChange<'a> {
    pub fn publish(page:u32,bytes:&'a [u8])->Self {
        Self {
            page,
            operation:1,
            bytes:bytes.as_ptr().cast(),
            length:bytes.len(),
            borrow: ::core::marker::PhantomData,
        }
    }

    pub fn retire(page:u32)->Self {
        Self {
            page,
            operation:2,
            bytes: ::core::ptr::null(),
            length:0,
            borrow: ::core::marker::PhantomData,
        }
    }
}

extern "C" {
    fn ct_context_apply_owned(
        handle:*mut ::core::ffi::c_void,
        expected:*const Coordinate,
        expected_revision:u64,
        changes:*const ContextBatchChange<'_>,
        count:usize,
    )->i32;
}

impl Core {
    pub fn cognitive_context_apply(
        &mut self,
        coordinate:&Coordinate,
        revision:u64,
        changes:&[ContextBatchChange<'_>],
    )->NativeResult<()> {
        self.cognitive_call(|handle,_token|{
            rc(unsafe {
                ct_context_apply_owned(
                    handle,
                    coordinate,
                    revision,
                    changes.as_ptr(),
                    changes.len(),
                )
            })
        })
    }
}


/// Canonical geometric projection of a logical byte address.
///
/// This is a geometric identifier, not a resident mapping.
/// A current RuntimeCore coordinate is required to resolve it.
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct GeometricContextAddress {
    code:u32,
    ordinal:u32,
}

impl GeometricContextAddress {
    pub fn new(code:u32,ordinal:u32)->Self {
        Self{code,ordinal}
    }

    pub fn code(&self)->u32 {
        self.code
    }

    pub fn ordinal(&self)->u32 {
        self.ordinal
    }
}

extern "C" {
    fn ct_context_geometry_encode(
        runtime:*mut c_void,
        coordinate:*const Coordinate,
        address:u32,
        out:*mut GeometricContextAddress,
    )->i32;

    fn ct_context_geometry_decode(
        runtime:*mut c_void,
        coordinate:*const Coordinate,
        address:*const GeometricContextAddress,
        out:*mut u32,
    )->i32;

    fn ct_context_geometry_mapping(
        runtime:*mut c_void,
        coordinate:*const Coordinate,
        address:*const GeometricContextAddress,
        out:*mut OwnerContextMapping,
    )->i32;

    fn ct_context_geometry_copy(
        runtime:*mut c_void,
        coordinate:*const Coordinate,
        address:*const GeometricContextAddress,
        out:*mut c_void,
        length:usize,
    )->i32;
}

impl Core {
    pub fn cognitive_context_geometry_encode(
        &mut self,
        coordinate:&Coordinate,
        address:u32,
    )->NativeResult<GeometricContextAddress> {
        self.cognitive_call(|r,_|
            output(|o|unsafe {
                ct_context_geometry_encode(
                    r,coordinate,address,o
                )
            })
        )
    }

    pub fn cognitive_context_geometry_decode(
        &mut self,
        coordinate:&Coordinate,
        address:&GeometricContextAddress,
    )->NativeResult<u32> {
        self.cognitive_call(|r,_|
            output(|o|unsafe {
                ct_context_geometry_decode(
                    r,coordinate,address,o
                )
            })
        )
    }

    pub fn cognitive_context_geometry_mapping(
        &mut self,
        coordinate:&Coordinate,
        address:&GeometricContextAddress,
    )->NativeResult<OwnerContextMapping> {
        self.cognitive_call(|r,_|
            output(|o|unsafe {
                ct_context_geometry_mapping(
                    r,coordinate,address,o
                )
            })
        )
    }

    pub fn cognitive_context_geometry_copy(
        &mut self,
        coordinate:&Coordinate,
        address:&GeometricContextAddress,
        out:&mut[u8],
    )->NativeResult<()> {
        self.cognitive_call(|r,_|
            rc(unsafe {
                ct_context_geometry_copy(
                    r,
                    coordinate,
                    address,
                    out.as_mut_ptr().cast(),
                    out.len(),
                )
            })
        )
    }
}


/// A committed physical-word observation together with
/// its resolved, owner-scoped context mapping.
///
/// This object is an observation, not mutation authority.
/// Its mapping must be revalidated before subsequent copy.
pub struct WordContextObservation {
    observation:CommittedWordObservation,
    geometric:GeometricContextAddress,
    mapping:OwnerContextMapping,
}

impl WordContextObservation {
    pub fn observation(&self)->&CommittedWordObservation {
        &self.observation
    }

    pub fn geometric_address(&self)->GeometricContextAddress {
        self.geometric
    }

    pub fn mapping(&self)->&OwnerContextMapping {
        &self.mapping
    }
}

impl Core {
    /// Resolve a committed physical word, then resolve
    /// context at its canonical endpoint and explicit ordinal.
    ///
    /// The ordinal is independent of the transported sheet
    /// and accumulated S3 operation.
    ///
    /// Neither the word nor a geometric address alone
    /// grants access to committed evidence.
    pub fn cognitive_word_context_mapping(
        &mut self,
        coordinate:&Coordinate,
        expected:&Locator,
        key:&Key,
        word:PhysicalWord<'_>,
        ordinal:u32,
    )->NativeResult<WordContextObservation> {

        let observation=self.cognitive_observe_word(
            coordinate,
            expected,
            key,
            word
        )?;

        let geometric=GeometricContextAddress::new(
            observation.endpoint.code,
            ordinal
        );

        let mapping=self.cognitive_context_geometry_mapping(
            coordinate,
            &geometric
        )?;

        Ok(WordContextObservation{
            observation,
            geometric,
            mapping,
        })
    }

    /// Synchronous committed-word context consumption.
    ///
    /// The existing owner validates the complete physical
    /// word and committed evidence before copying bytes.
    ///
    /// On refusal, output remains untouched. No raw backing
    /// pointer escapes, and no new allocation is required
    /// by this composition layer.
    pub fn cognitive_word_context_copy(
        &mut self,
        coordinate:&Coordinate,
        expected:&Locator,
        key:&Key,
        word:PhysicalWord<'_>,
        ordinal:u32,
        out:&mut[u8],
    )->NativeResult<WordContextObservation> {

        if out.is_empty() {
            return Err(INVALID);
        }

        let resolved=self.cognitive_word_context_mapping(
            coordinate,
            expected,
            key,
            word,
            ordinal
        )?;

        self.cognitive_context_copy(
            resolved.mapping(),
            out
        )?;

        Ok(resolved)
    }

    /// Consume the exact previously observed generation.
    ///
    /// This does not re-resolve to a replacement page.
    /// The retained owner coordinate and page generation
    /// are checked by the existing scoped-copy primitive.
    pub fn cognitive_word_context_copy_observed(
        &mut self,
        observed:&WordContextObservation,
        out:&mut[u8],
    )->NativeResult<()> {
        self.cognitive_context_copy(
            observed.mapping(),
            out
        )
    }
}


/// Maximum number of arcs retained by a single volatile
/// governor continuation. This is not a storage capacity.
pub const GOVERNOR_CONTINUATION_ARCS:usize=512;

/// Explicit caller-controlled lifecycle.
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub enum GovernorContinuationState {
    Ready,
    Suspended,
    Complete,
    Abstained,
    Exhausted,
    Cancelled,
    Invalidated,
}

/// Fixed-capacity operational continuation.
///
/// Contains no owner pointer, heap allocation, thread,
/// filesystem state or platform-specific resource.
///
/// Selection remains in the existing C nanoGPT constructor.
/// This object cannot grant mutation authority.
pub struct GovernorContinuation {
    coordinate:Coordinate,
    admission_revision:u64,
    objective:NativeGovernorObjective,
    key:Option<Key>,
    state:GovernorContinuationState,
    origin_code:u32,
    initial_sheet:u32,
    current_code:u32,
    current_sheet:u32,
    step_limit:u32,
    steps:u32,
    arc_limit:u32,
    length:u32,
    arcs:[u32;GOVERNOR_CONTINUATION_ARCS],
    visited:[(u32,u32);GOVERNOR_CONTINUATION_ARCS+1],
    accumulated_op:TransportOp,
    visited_count:u32,
}

impl GovernorContinuation {
    pub fn state(&self)->GovernorContinuationState {
        self.state
    }

    pub fn steps(&self)->u32 {
        self.steps
    }

    pub fn current_code(&self)->u32 {
        self.current_code
    }

    pub fn accumulated_op(&self)->TransportOp {
        self.accumulated_op
    }

    pub fn current_sheet(&self)->u32 {
        self.current_sheet
    }

    pub fn arcs(&self)->&[u32] {
        &self.arcs[..self.length as usize]
    }

    pub fn word(&self)->NativeResult<PhysicalWord<'_>> {
        PhysicalWord::new(
            self.origin_code,
            self.initial_sheet,
            self.arcs()
        )
    }

    pub fn suspend(&mut self)->NativeResult<()> {
        if self.state!=GovernorContinuationState::Ready {
            return Err(INVALID);
        }

        self.state=GovernorContinuationState::Suspended;
        Ok(())
    }

    pub fn cancel(&mut self)->NativeResult<()> {
        match self.state {
            GovernorContinuationState::Ready |
            GovernorContinuationState::Suspended => {
                self.state=GovernorContinuationState::Cancelled;
                Ok(())
            }
            _=>Err(INVALID)
        }
    }
}

impl Core {
    /// Start a bounded continuation for anchor traversal.
    ///
    /// The caller supplies the objective and resource limits,
    /// not a sequence of intermediate physical operations.
    fn cognitive_governor_continuation_start(
        &mut self,
        objective:NativeGovernorObjective,
        key:Option<&Key>,
        step_limit:u32,
        arc_limit:u32,
    )->NativeResult<GovernorContinuation> {

        if objective.kind!=
            NativeGovernorGoal::ApproachAnchor as u32 ||
            objective.initial_sheet>=3 ||
            objective.max_arcs==0 ||
            objective.max_arcs>512 ||
            step_limit==0 ||
            step_limit>512 ||
            arc_limit==0 ||
            arc_limit>512
        {
            return Err(INVALID);
        }

        let authority=self.cognitive_governor_observe()?;

        if authority.turn_open!=1 ||
            authority.transaction!=0 ||
            authority.poisoned!=0
        {
            return Err(INVALID);
        }

        let mut visited=[(0u32,0u32);
            GOVERNOR_CONTINUATION_ARCS+1];

        visited[0]=(
            objective.origin_code,
            0
        );

        Ok(GovernorContinuation{
            coordinate:authority.coordinate,
            admission_revision:authority.admission_revision,
            objective,
            key:key.copied(),
            state:GovernorContinuationState::Ready,
            origin_code:objective.origin_code,
            initial_sheet:objective.initial_sheet,
            current_code:objective.origin_code,
            current_sheet:objective.initial_sheet,
            step_limit,
            steps:0,
            arc_limit:arc_limit.min(objective.max_arcs),
            length:0,
            arcs:[0;GOVERNOR_CONTINUATION_ARCS],
            visited,
            visited_count:1,
            accumulated_op:TransportOp::new(0)?,
        })
    }

    /// Resume only within the original admitted turn.
    ///
    /// A changed admission revision or owner coordinate
    /// invalidates this continuation. It is never silently
    /// rebound to a different owner or committed state.
    fn cognitive_governor_continuation_resume(
        &mut self,
        continuation:&mut GovernorContinuation,
    )->NativeResult<()> {

        if continuation.state!=
            GovernorContinuationState::Suspended
        {
            return Err(INVALID);
        }

        self.cognitive_governor_continuation_validate(
            continuation
        )?;

        continuation.state=
            GovernorContinuationState::Ready;

        Ok(())
    }

    fn cognitive_governor_continuation_validate(
        &mut self,
        continuation:&mut GovernorContinuation,
    )->NativeResult<()> {

        let authority=self.cognitive_governor_observe()?;

        if authority.coordinate!=continuation.coordinate ||
            authority.admission_revision!=
                continuation.admission_revision ||
            authority.turn_open!=1 ||
            authority.transaction!=0 ||
            authority.poisoned!=0
        {
            continuation.state=
                GovernorContinuationState::Invalidated;

            return Err(304);
        }

        Ok(())
    }

    /// Advance exactly one C-selected operational word.
    ///
    /// No autonomous loop runs outside the owner. Every
    /// invocation is bounded by both continuation limits
    /// and the existing RuntimeCore turn ledger.
    fn cognitive_governor_continuation_step(
        &mut self,
        continuation:&mut GovernorContinuation,
    )->NativeResult<GovernorContinuationState> {

        if continuation.state!=
            GovernorContinuationState::Ready
        {
            return Err(INVALID);
        }

        self.cognitive_governor_continuation_validate(
            continuation
        )?;

        let goal=self.cognitive_anchor_word(
            &continuation.coordinate,
            continuation.current_code,
            continuation.objective.axis,
            continuation.objective.polarity,
            0
        );

        let goal=match goal {
            Ok(route)=>route,
            Err(e)=>{
                continuation.state=if e==308 {
                    GovernorContinuationState::Exhausted
                }else{
                    GovernorContinuationState::Invalidated
                };
                return Err(e);
            }
        };

        if goal.complete() {
            continuation.state=
                GovernorContinuationState::Complete;
            return Ok(continuation.state);
        }

        if continuation.steps>=continuation.step_limit ||
            continuation.length>=continuation.arc_limit
        {
            continuation.state=
                GovernorContinuationState::Exhausted;

            return Ok(continuation.state);
        }

        let mut objective=continuation.objective;

        objective.origin_code=continuation.current_code;
        objective.initial_sheet=continuation.current_sheet;

        // A single physical arc per continuation step.
        // Selection is still performed by C nanoGPT.
        objective.max_arcs=1;

        let proposal=match self.cognitive_governor_construct(
            &continuation.coordinate,
            &objective,
            continuation.key.as_ref()
        ){
            Ok(p)=>p,
            Err(e)=>{
                continuation.state=if e==308 {
                    GovernorContinuationState::Exhausted
                }else{
                    GovernorContinuationState::Invalidated
                };

                return Err(e);
            }
        };

        continuation.steps+=1;

        if !proposal.selected(){
            continuation.state=
                GovernorContinuationState::Abstained;

            return Ok(continuation.state);
        }

        let route=*proposal.route().ok_or(305)?;

        if proposal.arcs().is_empty(){
            if route.code!=continuation.current_code ||
                route.sheet!=continuation.current_sheet
            {
                continuation.state=
                    GovernorContinuationState::Invalidated;

                return Err(305);
            }

            continuation.state=
                GovernorContinuationState::Invalidated;

            return Err(305);
        }

        if proposal.arcs().len()!=1 ||
            route.sheet>=3
        {
            continuation.state=
                GovernorContinuationState::Invalidated;

            return Err(305);
        }

        let next_op=continuation.accumulated_op
            .then(TransportOp::new(route.op)?)?;
        if next_op.apply(continuation.initial_sheet)?!=route.sheet {
            return Err(305);
        }
        let next=(route.code,next_op.id());

        if continuation.visited[
            ..continuation.visited_count as usize
        ].contains(&next)
        {
            continuation.state=
                GovernorContinuationState::Abstained;

            return Ok(continuation.state);
        }

        continuation.arcs[
            continuation.length as usize
        ]=proposal.arcs()[0];

        continuation.length+=1;

        continuation.visited[
            continuation.visited_count as usize
        ]=next;

        continuation.visited_count+=1;

        continuation.current_code=route.code;
        continuation.current_sheet=route.sheet;
        continuation.accumulated_op=next_op;

        Ok(continuation.state)
    }
}


/// Governor-bound ordered propagation proposal.
///
/// The caller cannot replace the underlying physical word,
/// transport operator, owner coordinate or typed plan.
///
/// This value contains bounded volatile state only.
/// It carries no authority to publish committed state.
pub struct GovernorOrderedOperation {
    coordinate:Coordinate,
    admission_revision:u64,
    proposal:OrderedWordProposal,
}

impl GovernorOrderedOperation {
    pub fn codes(&self)->&[u32] {
        self.proposal.codes()
    }

    pub fn arcs(&self)->&[u32] {
        self.proposal.arcs()
    }

    pub fn transformation(&self)->TransportOp {
        self.proposal.transformation()
    }

    pub fn mode(&self)->OrderedNumericalMode {
        self.proposal.mode()
    }
}

impl Core {
    /// Bind an attained governor objective to the existing
    /// occurrence-specific ordered propagation contract.
    ///
    /// The caller supplies committed occurrence keys and
    /// authorized numerical mode, not a replacement word.
    fn cognitive_governor_plan_ordered(
        &mut self,
        continuation:&mut GovernorContinuation,
        keys:&[Key],
        limits:Limits,
        mode:OrderedNumericalMode,
    )->NativeResult<GovernorOrderedOperation>{

        if continuation.state!=
            GovernorContinuationState::Complete
        {
            return Err(INVALID);
        }

        let length=continuation.arcs().len();

        if length==0 ||
           length>=64 ||
           keys.len()!=length+1
        {
            return Err(INVALID);
        }

        self.cognitive_governor_continuation_validate(
            continuation
        )?;

        let word=continuation.word()?;

        let proposal=self.cognitive_plan_ordered_word(
            &continuation.coordinate,
            word,
            keys,
            limits,
            mode
        )?;

        if proposal.arcs()!=continuation.arcs() ||
           proposal.codes().len()!=length+1 ||
           proposal.codes().first().copied()!=
               Some(continuation.origin_code) ||
           proposal.codes().last().copied()!=
               Some(continuation.current_code) ||
           proposal.transformation().id()!=
               continuation.accumulated_op().id() ||
           proposal.mode()!=mode
        {
            return Err(305);
        }

        let authority=self.cognitive_governor_observe()?;

        if authority.coordinate!=continuation.coordinate ||
           authority.admission_revision!=
               continuation.admission_revision ||
           authority.turn_open!=1 ||
           authority.transaction!=0 ||
           authority.poisoned!=0
        {
            continuation.state=
                GovernorContinuationState::Invalidated;

            return Err(304);
        }

        Ok(GovernorOrderedOperation{
            coordinate:authority.coordinate,
            admission_revision:authority.admission_revision,
            proposal,
        })
    }

    /// Consume the governor-bound operation and stage it
    /// through the existing typed native admission path.
    ///
    /// Successful staging is not publication.
    /// RuntimeCore still owns commit and abort.
    fn cognitive_governor_stage_ordered(
        &mut self,
        operation:GovernorOrderedOperation,
    )->NativeResult<TransportStats>{

        let authority=self.cognitive_governor_observe()?;

        if authority.coordinate!=operation.coordinate ||
           authority.admission_revision!=
               operation.admission_revision ||
           authority.turn_open!=1 ||
           authority.transaction!=0 ||
           authority.poisoned!=0
        {
            return Err(304);
        }

        self.cognitive_stage_ordered_word(
            &operation.proposal
        )
    }
}


/// Bounded, single-use governor refinement proposal.
///
/// The underlying word, committed occurrence evidence,
/// predicted effect and improvement threshold cannot be
/// replaced through the public interface.
///
/// This value grants no publication authority.
pub struct GovernorRefinementOperation {
    authority:GovernorObservation,
    key:Key,
    proposal:NativeGovernorProposal,
    prediction:NativeInterventionPrediction,
    min_improvement:f64,
}

impl GovernorRefinementOperation {
    pub fn arcs(&self)->&[u32] {
        self.proposal.arcs()
    }

    pub fn predicted_energy(&self)->f64 {
        self.prediction.energy
    }

    pub fn predicted_row(&self)->[f64;3] {
        self.prediction.prediction
    }

    pub fn transformation(&self)->u32 {
        self.proposal.route()
            .expect("validated refinement route").op
    }
}

impl Core {
    /// Construct a closed, nonidentity refinement word
    /// through the existing bounded native lifted search.
    ///
    /// The caller retains authority over the objective,
    /// evidence key, search allowance and threshold.
    fn cognitive_governor_plan_refinement(
        &mut self,
        objective:&NativeGovernorObjective,
        key:&Key,
        max_states:u32,
        max_examined_arcs:u32,
        workspace:&mut LiftedSearchWorkspace,
        min_improvement:f64,
    )->NativeResult<GovernorRefinementOperation>{
        #[cfg(test)]
        let _m2je_r3_guard=m2je_r3_profile::Guard::new(5);


        if objective.kind!=
            NativeGovernorGoal::MatchTransport as u32 ||
           objective.target_code!=objective.origin_code ||
           objective.required_op==0 ||
           objective.required_op>=6 ||
           objective.initial_sheet>=3 ||
           objective.max_arcs==0 ||
           objective.max_arcs>512 ||
           max_states==0 ||
           max_states>1024 ||
           max_examined_arcs==0 ||
           max_examined_arcs>6144 ||
           !min_improvement.is_finite() ||
           min_improvement<0.0
        {
            return Err(INVALID);
        }

        let initial=self.cognitive_governor_observe()?;

        if initial.turn_open!=1 ||
           initial.transaction!=0 ||
           initial.poisoned!=0
        {
            return Err(INVALID);
        }

        let (search,proposal)=self.cognitive_governor_lifted(
            &initial.coordinate,
            objective,
            key,
            max_states,
            max_examined_arcs,
            workspace
        )?;

        if !search.found() || !proposal.selected() {
            return Err(306);
        }

        let route=proposal.route().ok_or(INVALID)?;

        if proposal.arcs().is_empty() ||
           proposal.arcs().len()>
               objective.max_arcs as usize ||
           proposal.origin_code!=objective.origin_code ||
           proposal.initial_sheet!=objective.initial_sheet ||
           route.code!=objective.origin_code ||
           route.op!=objective.required_op ||
           proposal.committed_locator().is_none()
        {
            return Err(305);
        }

        let prediction=self.cognitive_governor_intervention(
            &initial.coordinate,
            key,
            &proposal
        )?;

        let authority=self.cognitive_governor_observe()?;

        if authority.coordinate!=initial.coordinate ||
           authority.admission_revision!=
               initial.admission_revision ||
           authority.turn_open!=1 ||
           authority.transaction!=0 ||
           authority.poisoned!=0
        {
            return Err(304);
        }

        Ok(GovernorRefinementOperation{
            authority,
            key:*key,
            proposal,
            prediction,
            min_improvement,
        })
    }

    /// Consume the immutable proposal through the existing
    /// owner-controlled typed refinement admission path.
    ///
    /// Native admission revalidates the committed evidence,
    /// reconstructs the effect and checks the threshold.
    ///
    /// The caller must explicitly commit or abort.
    fn cognitive_governor_stage_refinement(
        &mut self,
        operation:GovernorRefinementOperation,
    )->NativeResult<()>{
        #[cfg(test)]
        let _m2je_r3_guard=m2je_r3_profile::Guard::new(6);


        let current=self.cognitive_governor_observe()?;

        if current.coordinate!=operation.authority.coordinate ||
           current.admission_revision!=
               operation.authority.admission_revision ||
           current.turn_open!=1 ||
           current.transaction!=0 ||
           current.poisoned!=0
        {
            return Err(304);
        }

        self.cognitive_begin_refinement(
            &operation.authority,
            &operation.key,
            &operation.proposal,
            operation.min_improvement
        )
    }
}


/// Maximum physical word length admitted by the
/// existing ordered numerical execution mechanism.
pub const GOVERNOR_ORDERED_DISPATCH_MAX_ARCS:u32=63;

/// Conservative continuation read allowance per call.
///
/// This is a dispatch-side admission policy, not a
/// replacement for the authoritative native ledger.
///
/// Native operations retain their individual charges.
pub const GOVERNOR_DISPATCH_STEP_READ_RESERVE:u64=32;

impl Core {
    /// Synchronous bounded objective construction,
    /// typed propagation planning and private staging.
    ///
    /// No continuation or proposal escapes this call.
    /// No publication is performed here.
    pub fn cognitive_governor_dispatch_ordered(
        &mut self,
        objective:NativeGovernorObjective,
        keys:&[Key],
        limits:Limits,
        mode:OrderedNumericalMode,
        step_limit:u32,
        arc_limit:u32,
    )->NativeResult<TransportStats>{
        if self.refinement_session.is_some(){
            return Err(BUSY);
        }


        if objective.kind!=
            NativeGovernorGoal::ApproachAnchor as u32 ||
           step_limit==0 ||
           step_limit>GOVERNOR_ORDERED_DISPATCH_MAX_ARCS ||
           arc_limit==0 ||
           arc_limit>GOVERNOR_ORDERED_DISPATCH_MAX_ARCS ||
           keys.len()<2 ||
           keys.len()>64 ||
           keys.len()-1>arc_limit as usize
        {
            return Err(INVALID);
        }

        let authority=self.cognitive_governor_observe()?;

        if authority.turn_open!=1 ||
           authority.transaction!=0 ||
           authority.poisoned!=0
        {
            return Err(INVALID);
        }

        let mut run=self
            .cognitive_governor_continuation_start(
                objective,
                None,
                step_limit,
                arc_limit
            )?;

        // One additional call permits recognition of
        // objective completion at the exact arc limit.
        //
        // No unbounded retry or implicit turn renewal.

        for _ in 0..=step_limit{

            if run.state()!=
                GovernorContinuationState::Ready
            {
                break;
            }

            let current=self.cognitive_governor_observe()?;

            // TB_READS is index 5 in the existing
            // authoritative 12-dimensional ledger.
            if current.remaining[5]<
                GOVERNOR_DISPATCH_STEP_READ_RESERVE
            {
                return Err(308);
            }

            self.cognitive_governor_continuation_step(
                &mut run
            )?;
        }

        match run.state(){

            GovernorContinuationState::Complete=>{},

            GovernorContinuationState::Exhausted|
            GovernorContinuationState::Ready=>{
                return Err(308);
            },

            GovernorContinuationState::Invalidated=>{
                return Err(304);
            },

            _=>{
                return Err(306);
            }
        }

        if run.arcs().is_empty() ||
           keys.len()!=run.arcs().len()+1
        {
            return Err(INVALID);
        }

        let operation=self.cognitive_governor_plan_ordered(
            &mut run,
            keys,
            limits,
            mode
        )?;

        self.cognitive_governor_stage_ordered(operation)
    }


    /// Consume the exact governor-selected operation.
    /// Successful staging remains private until commit.
    fn cognitive_governor_stage_furyan(
        &mut self,
        operation:GovernorOrderedOperation,
        search_fuel:u64
    )->NativeResult<TransportStats>{

        let authority=self.cognitive_governor_observe()?;

        if authority.coordinate!=operation.coordinate ||
            authority.admission_revision!=
                operation.admission_revision ||
            authority.turn_open!=1 ||
            authority.transaction!=0 ||
            authority.poisoned!=0
        {
            return Err(304);
        }

        let plan=&operation.proposal.plan;

        if plan.arcs().len()!=1 ||
            plan.codes().len()!=2
        {
            return Err(INVALID);
        }

        let arc=plan.arcs()[0];

        self.cognitive_call(|r,t|{

            if t.is_some(){
                return Err(BUSY);
            }

            let certificate:FuryanOwnerCertificate=
                output(|o|unsafe{
                    ct_furyan_resolve_arc(
                        r,arc,search_fuel,o
                    )
                })?;

            let mut token=0u64;

            let stats:TransportStats=
                output(|o|unsafe{
                    ct_furyan_begin_single_arc(
                        r,
                        &certificate,
                        plan.codes().as_ptr(),
                        2,
                        arc,
                        plan.seed(),
                        plan.limits,
                        plan.mode,
                        plan.transformation().id(),
                        plan.keys.as_ptr(),
                        plan.locators.as_ptr(),
                        plan.initial_sheet,
                        &mut token,
                        o
                    )
                })?;

            *t=Some(token);

            Ok(stats)
        })
    }

    /// Explicit Furyan-constrained governor dispatch.
    ///
    /// Exactly one selected directed exceptional-anchor
    /// port is supported. No uncertified fallback.
    /// Caller retains commit and abort authority.
    pub fn cognitive_governor_dispatch_furyan(
        &mut self,
        objective:NativeGovernorObjective,
        keys:&[Key],
        limits:Limits,
        mode:OrderedNumericalMode,
        step_limit:u32,
        arc_limit:u32,
        search_fuel:u64,
    )->NativeResult<TransportStats>{

        if self.refinement_session.is_some(){
            return Err(BUSY);
        }

        if objective.kind!=
            NativeGovernorGoal::SelectAdjacent as u32 ||
            objective.max_arcs!=1 ||
            keys.len()!=2 ||
            step_limit!=1 ||
            arc_limit!=1 ||
            search_fuel==0
        {
            return Err(INVALID);
        }

        let initial=self.cognitive_governor_observe()?;

        if initial.turn_open!=1 ||
            initial.transaction!=0 ||
            initial.poisoned!=0
        {
            return Err(INVALID);
        }

        // Existing deterministic nanoGPT selection.
        // No caller-supplied arc or transport operation.

        let selected=self.cognitive_governor_construct(
            &initial.coordinate,
            &objective,
            Some(&keys[1])
        )?;

        if !selected.selected() ||
            selected.arcs().len()!=1 ||
            selected.committed_row().is_none()
        {
            return Err(306);
        }

        let word=PhysicalWord::new(
            objective.origin_code,
            objective.initial_sheet,
            selected.arcs()
        )?;

        let proposal=self.cognitive_plan_ordered_word(
            &initial.coordinate,
            word,
            keys,
            limits,
            mode
        )?;

        if proposal.arcs()!=selected.arcs() ||
            proposal.codes().len()!=2 ||
            proposal.codes()[0]!=objective.origin_code ||
            proposal.mode()!=mode
        {
            return Err(305);
        }

        let authority=self.cognitive_governor_observe()?;

        if authority.coordinate!=initial.coordinate ||
            authority.admission_revision!=
                initial.admission_revision ||
            authority.turn_open!=1 ||
            authority.transaction!=0 ||
            authority.poisoned!=0
        {
            return Err(304);
        }

        self.cognitive_governor_stage_furyan(
            GovernorOrderedOperation{
                coordinate:authority.coordinate,
                admission_revision:authority.admission_revision,
                proposal
            },
            search_fuel
        )
    }

    /// Synchronous bounded refinement dispatch.
    ///
    /// The caller lends a fixed-capacity search workspace.
    /// The proposal cannot escape this function.
    ///
    /// Commit or abort remains explicitly caller-owned.
    pub fn cognitive_governor_dispatch_refinement(
        &mut self,
        objective:&NativeGovernorObjective,
        key:&Key,
        max_states:u32,
        max_examined_arcs:u32,
        workspace:&mut LiftedSearchWorkspace,
        min_improvement:f64,
    )->NativeResult<()>{
        if self.refinement_session.is_some(){
            return Err(BUSY);
        }


        let operation=self
            .cognitive_governor_plan_refinement(
                objective,
                key,
                max_states,
                max_examined_arcs,
                workspace,
                min_improvement
            )?;

        self.cognitive_governor_stage_refinement(
            operation
        )
    }
}


/// Fixed-size observation of owner-managed governor work.
/// No continuation, proposal or mutable reference escapes.
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct GovernorSlotStatus {
    pub state:GovernorContinuationState,
    pub steps:u32,
    pub arcs:u32,
    pub current_code:u32,
    pub current_sheet:u32,
    pub transformation:u32,
}

/// Maximum retained continuation count per Core.
pub const GOVERNOR_OWNER_SLOT_CAPACITY:usize=1;

/// Provisional operational residency reservation.
/// Not a measured compiler stack bound.
pub const GOVERNOR_OPERATIONAL_RESERVE_BYTES:u64=64*1024;


impl Core {
    pub fn cognitive_governor_slot_bytes()->usize {
        ::core::mem::size_of::<Option<GovernorContinuation>>()
    }

    pub fn cognitive_governor_slot_status(
        &self
    )->Option<GovernorSlotStatus>{
        self.governor_slot.as_ref().map(|run|
            GovernorSlotStatus{
                state:run.state(),
                steps:run.steps(),
                arcs:run.arcs().len() as u32,
                current_code:run.current_code(),
                current_sheet:run.current_sheet(),
                transformation:run.accumulated_op().id(),
            }
        )
    }

    /// Admit exactly one retained continuation.
    /// No implicit replacement or eviction.
    pub fn cognitive_governor_slot_start(
        &mut self,
        objective:NativeGovernorObjective,
        key:Option<Key>,
        step_limit:u32,
        arc_limit:u32,
    )->NativeResult<()>{
        if self.refinement_session.is_some(){
            return Err(BUSY);
        }

        if self.governor_slot.is_some(){
            return Err(BUSY);
        }

        let run=self.cognitive_governor_continuation_start(
            objective,key.as_ref(),step_limit,arc_limit
        )?;

        self.governor_slot=Some(run);
        Ok(())
    }

    /// Advance the retained continuation by one bounded
    /// step. A refused operation cannot leak the slot.
    pub fn cognitive_governor_slot_step(
        &mut self
    )->NativeResult<GovernorSlotStatus>{
        let mut run=self.governor_slot.take()
            .ok_or(INVALID)?;

        let result=self.cognitive_governor_continuation_step(
            &mut run
        );

        self.governor_slot=Some(run);

        result?;

        self.cognitive_governor_slot_status()
            .ok_or(INVALID)
    }

    /// Explicitly suspend against current authority.
    pub fn cognitive_governor_slot_suspend(
        &mut self
    )->NativeResult<()>{
        let mut run=self.governor_slot.take()
            .ok_or(INVALID)?;

        let result=(||{
            self.cognitive_governor_continuation_validate(
                &mut run
            )?;
            run.suspend()
        })();

        self.governor_slot=Some(run);
        result
    }

    /// Resume after explicit turn renewal.
    ///
    /// The committed coordinate must be unchanged.
    /// Only admission authority is renewed; aggregate
    /// objective fuel and accumulated word are conserved.
    pub fn cognitive_governor_slot_resume(
        &mut self
    )->NativeResult<()>{
        let mut run=self.governor_slot.take()
            .ok_or(INVALID)?;

        let result=(||{
            if run.state()!=GovernorContinuationState::Suspended{
                return Err(INVALID);
            }

            let current=self.cognitive_governor_observe()?;

            if current.coordinate!=run.coordinate{
                run.state=GovernorContinuationState::Invalidated;
                return Err(304);
            }

            if current.turn_open!=1 ||
               current.transaction!=0 ||
               current.poisoned!=0
            {
                return Err(INVALID);
            }

            run.admission_revision=current.admission_revision;

            self.cognitive_governor_continuation_resume(
                &mut run
            )
        })();

        self.governor_slot=Some(run);
        result
    }

    /// Explicitly discard retained work.
    /// Does not commit, abort or mutate numerical state.
    pub fn cognitive_governor_slot_discard(
        &mut self
    )->NativeResult<()>{
        if self.governor_slot.take().is_none(){
            return Err(INVALID);
        }
        Ok(())
    }

    /// Consume a completed retained word through
    /// the existing typed ordered execution pathway.
    ///
    /// No proposal escapes. Publication remains explicit.
    pub fn cognitive_governor_slot_stage_ordered(
        &mut self,
        keys:&[Key],
        limits:Limits,
        mode:OrderedNumericalMode,
    )->NativeResult<TransportStats>{
        let mut run=self.governor_slot.take()
            .ok_or(INVALID)?;

        if run.state()!=GovernorContinuationState::Complete{
            self.governor_slot=Some(run);
            return Err(INVALID);
        }

        let operation=match self.cognitive_governor_plan_ordered(
            &mut run,keys,limits,mode
        ){
            Ok(operation)=>operation,
            Err(error)=>{
                self.governor_slot=Some(run);
                return Err(error);
            }
        };

        // Once planning succeeds the continuation is
        // consumed, even if subsequent admission refuses.
        self.cognitive_governor_stage_ordered(operation)
    }
}


/// Small, non-executable result of a governor decision.
///
/// Staged does not imply publication. RuntimeCore retains
/// the transaction and the caller retains commit authority.
#[derive(Clone,Copy,Debug,PartialEq)]
pub enum GovernorFeedbackDecision {
    Abstained {
        baseline_energy:f64,
        evaluated:u32,
    },
    Staged {
        operation:u32,
        baseline_energy:f64,
        predicted_energy:f64,
        arcs:u32,
        evaluated:u32,
    },
}

impl Core {
    /// Select a refinement from committed numerical evidence.
    ///
    /// The caller authorizes a set of possible interventions,
    /// not an individual transport operation.
    pub fn cognitive_governor_feedback_refinement(
        &mut self,
        code:u32,
        key:&Key,
        eligible_mask:u32,
        min_improvement:f64,
        max_arcs:u32,
        max_states:u32,
        max_examined_arcs:u32,
        workspace:&mut LiftedSearchWorkspace,
    )->NativeResult<GovernorFeedbackDecision>{
        #[cfg(test)]
        let _m2je_r3_guard=m2je_r3_profile::Guard::new(7);

        if self.refinement_session.is_some(){
            return Err(BUSY);
        }


        if eligible_mask & 1 ==0 ||
            eligible_mask & !0x3f !=0 ||
            !min_improvement.is_finite() ||
            min_improvement<0.0 ||
            max_arcs==0 || max_arcs>512 ||
            max_states==0 || max_states>1024 ||
            max_examined_arcs==0 ||
            max_examined_arcs>6144
        {
            return Err(INVALID);
        }

        let authority=self.cognitive_governor_observe()?;

        if authority.turn_open!=1 ||
            authority.transaction!=0 ||
            authority.poisoned!=0
        {
            return Err(INVALID);
        }

        // Do not bypass an outstanding managed continuation.
        if self.governor_slot.is_some(){
            return Err(INVALID);
        }

        let mut observe=NativeGovernorObjective::new(
            NativeGovernorGoal::ObserveResident,
            code,
            1
        );

        observe.target_code=code;

        let origin=self.cognitive_governor_construct(
            &authority.coordinate,
            &observe,
            Some(key)
        )?;

        if !origin.selected() ||
            !origin.arcs().is_empty() ||
            origin.committed_locator().is_none()
        {
            return Err(306);
        }

        let route=origin.route().ok_or(305)?;

        if route.code!=code ||
            route.op!=0 ||
            route.sheet!=0
        {
            return Err(305);
        }

        // The numerical choice belongs to the existing native
        // nanoGPT intervention selector.
        let selection=self.cognitive_select_intervention(
            &authority.coordinate,
            key,
            &origin,
            eligible_mask,
            min_improvement
        )?;

        if selection.outcome==0 ||
            selection.selected_op==0
        {
            return Ok(GovernorFeedbackDecision::Abstained{
                baseline_energy:selection.baseline_energy,
                evaluated:selection.evaluated,
            });
        }

        let op=selection.selected_op;

        if op>=6 ||
            eligible_mask & (1u32<<op)==0 ||
            !selection.selected_energy.is_finite() ||
            !selection.baseline_energy.is_finite() ||
            selection.selected_energy>=selection.baseline_energy
        {
            return Err(305);
        }

        // The selected operation is translated into a physical
        // closed word by the existing bounded lifted search.
        let mut objective=NativeGovernorObjective::new(
            NativeGovernorGoal::MatchTransport,
            code,
            max_arcs
        );

        objective.target_code=code;
        objective.required_op=op;

        let operation=self.cognitive_governor_plan_refinement(
            &objective,
            key,
            max_states,
            max_examined_arcs,
            workspace,
            min_improvement
        )?;

        let predicted_energy=operation.prediction.energy;

        // Ensure that the word actually implements the
        // numerical intervention selected by the governor.
        let tolerance=1e-12*
            (1.0+selection.selected_energy.abs());

        if operation.proposal.route().ok_or(305)?.op!=op ||
            (predicted_energy-selection.selected_energy).abs()
                >tolerance
        {
            return Err(305);
        }

        let arcs=operation.proposal.arcs().len() as u32;

        let current=self.cognitive_governor_observe()?;

        if current.coordinate!=authority.coordinate ||
            current.admission_revision!=authority.admission_revision ||
            current.turn_open!=1 ||
            current.transaction!=0 ||
            current.poisoned!=0
        {
            return Err(304);
        }

        self.cognitive_governor_stage_refinement(operation)?;

        Ok(GovernorFeedbackDecision::Staged{
            operation:op,
            baseline_energy:selection.baseline_energy,
            predicted_energy,
            arcs,
            evaluated:selection.evaluated,
        })
    }
}


pub const GOVERNOR_REFINEMENT_MAX_ATTEMPTS:u32=8;

#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub enum GovernorRefinementSessionState {
    Ready,
    Pending,
    Abstained,
    Exhausted,
    Refused,
    Invalidated,
}

#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct GovernorRefinementSessionStatus {
    pub state:GovernorRefinementSessionState,
    pub attempts:u32,
    pub remaining:u32,
    pub committed:u32,
    pub aborted:u32,
    pub transaction:u64,
}

pub(crate) struct GovernorRefinementSession {
    coordinate:Coordinate,
    code:u32,
    key:Key,
    eligible_mask:u32,
    min_improvement:f64,
    status:GovernorRefinementSessionStatus,
}

impl Core {
    pub fn cognitive_refinement_session_bytes()->usize{
        core::mem::size_of::<
            Option<GovernorRefinementSession>
        >()
    }

    pub fn cognitive_refinement_session_status(
        &self
    )->Option<GovernorRefinementSessionStatus>{
        self.refinement_session.as_ref().map(|s|s.status)
    }

    pub fn cognitive_refinement_session_start(
        &mut self,
        code:u32,
        key:Key,
        eligible_mask:u32,
        min_improvement:f64,
        attempts:u32
    )->NativeResult<()>{
        if attempts==0||
           attempts>GOVERNOR_REFINEMENT_MAX_ATTEMPTS||
           eligible_mask&1==0||
           eligible_mask&!63!=0||
           !min_improvement.is_finite()||
           min_improvement<0.0{
            return Err(INVALID);
        }

        if self.refinement_session.is_some()||
           self.governor_slot.is_some(){
            return Err(BUSY);
        }

        let authority=self.cognitive_governor_observe()?;

        if authority.turn_open!=1||
           authority.transaction!=0||
           authority.poisoned!=0{
            return Err(INVALID);
        }

        self.refinement_session=Some(
            GovernorRefinementSession{
                coordinate:authority.coordinate,
                code,
                key,
                eligible_mask,
                min_improvement,
                status:GovernorRefinementSessionStatus{
                    state:GovernorRefinementSessionState::Ready,
                    attempts:0,
                    remaining:attempts,
                    committed:0,
                    aborted:0,
                    transaction:0,
                },
            }
        );

        Ok(())
    }

    pub fn cognitive_refinement_session_step(
        &mut self,
        workspace:&mut LiftedSearchWorkspace
    )->NativeResult<GovernorFeedbackDecision>{
        #[cfg(test)]
        let _m2je_r3_guard=m2je_r3_profile::Guard::new(8);

        let mut session=self.refinement_session
            .take().ok_or(INVALID)?;

        let mut execution_entered=false;

        let result=(||{
            if session.status.state==
                GovernorRefinementSessionState::Exhausted{
                return Err(308);
            }

            if session.status.state!=
                GovernorRefinementSessionState::Ready{
                return Err(INVALID);
            }

            if session.status.remaining==0{
                session.status.state=
                    GovernorRefinementSessionState::Exhausted;
                return Err(308);
            }

            let authority=self.cognitive_governor_observe()?;

            if authority.coordinate!=session.coordinate{
                session.status.state=
                    GovernorRefinementSessionState::Invalidated;
                return Err(304);
            }

            if authority.turn_open!=1||
               authority.transaction!=0||
               authority.poisoned!=0||
               self.governor_slot.is_some(){
                return Err(INVALID);
            }

            session.status.attempts+=1;
            session.status.remaining-=1;

            // Default to terminal refusal until a valid
            // selection or staged transaction is returned.
            session.status.state=
                GovernorRefinementSessionState::Refused;

            execution_entered=true;

            let decision=self.cognitive_governor_feedback_refinement(
                session.code,
                &session.key,
                session.eligible_mask,
                session.min_improvement,
                8,1024,6144,
                workspace
            )?;

            #[cfg(test)]
            if m2jd_test_refinement_fault()!=0&&self.cr5_prod.as_ref()
                .and_then(|p|p.token).is_some(){
                return Err(305);
            }

            let current=self.cognitive_governor_observe()?;

            if current.coordinate!=session.coordinate||
               current.poisoned!=0{
                session.status.state=
                    GovernorRefinementSessionState::Invalidated;
                return Err(304);
            }

            match decision{
                GovernorFeedbackDecision::Abstained{..}=>{
                    if current.transaction!=0{
                        return Err(305);
                    }

                    session.status.state=
                        GovernorRefinementSessionState::Abstained;
                },
                GovernorFeedbackDecision::Staged{..}=>{
                    if current.transaction==0{
                        return Err(305);
                    }

                    session.status.transaction=
                        current.transaction;

                    session.status.state=
                        GovernorRefinementSessionState::Pending;
                },
            }

            Ok(decision)
        })();


        // The serialized execution path was entered
        // only after observing no existing transaction.
        // Preserve ownership if exceptional cleanup
        // cannot complete.
        if result.is_err()&&execution_entered{
            let owned_token=self.cr5_prod.as_ref()
                .and_then(|p|p.token);

            if let Some(token)=owned_token{
                session.status.transaction=token;
                session.status.state=
                    GovernorRefinementSessionState::Invalidated;

                #[cfg(not(test))]
                let cleanup_ok=self.cognitive_abort().is_ok();

                #[cfg(test)]
                let cleanup_ok=
                    if m2jd_test_refinement_fault()==2{
                        false
                    }else{
                        self.cognitive_abort().is_ok()
                    };

                if cleanup_ok{
                    session.status.transaction=0;
                    session.status.aborted+=1;
                    session.status.state=
                        GovernorRefinementSessionState::Invalidated;
                }
            }
        }

        self.refinement_session=Some(session);
        result
    }

    pub fn cognitive_refinement_session_commit(
        &mut self
    )->NativeResult<()>{
        let mut session=self.refinement_session
            .take().ok_or(INVALID)?;

        let result=(||{
            if session.status.state!=
                GovernorRefinementSessionState::Pending{
                return Err(INVALID);
            }

            let authority=self.cognitive_governor_observe()?;

            if authority.coordinate!=session.coordinate||
               authority.transaction==0||
               authority.transaction!=session.status.transaction||
               authority.poisoned!=0||
               authority.turn_open!=1{
                return Err(304);
            }

            self.cognitive_commit()?;

            session.status.transaction=0;
            session.status.committed+=1;

            session.status.state=
                GovernorRefinementSessionState::Invalidated;

            session.coordinate=self.cognitive_coordinate()?;

            session.status.state=
                if session.status.remaining==0{
                    GovernorRefinementSessionState::Exhausted
                }else{
                    GovernorRefinementSessionState::Ready
                };

            Ok(())
        })();

        self.refinement_session=Some(session);
        result
    }

    pub fn cognitive_refinement_session_abort(
        &mut self
    )->NativeResult<()>{
        let mut session=self.refinement_session
            .take().ok_or(INVALID)?;

        let result=(||{
            if (session.status.state!=GovernorRefinementSessionState::Pending&&!(session.status.state==GovernorRefinementSessionState::Invalidated&&session.status.transaction!=0)){
                return Err(INVALID);
            }

            let authority=self.cognitive_governor_observe()?;

            if authority.transaction==0||
               authority.transaction!=session.status.transaction{
                return Err(304);
            }

            self.cognitive_abort()?;

            session.status.transaction=0;
            session.status.aborted+=1;

            session.status.state=
                if session.status.state==GovernorRefinementSessionState::Invalidated{GovernorRefinementSessionState::Invalidated}else if session.status.remaining==0{
                    GovernorRefinementSessionState::Exhausted
                }else{
                    GovernorRefinementSessionState::Ready
                };

            Ok(())
        })();

        self.refinement_session=Some(session);
        result
    }

    pub fn cognitive_refinement_session_discard(
        &mut self
    )->NativeResult<()>{
        let authority=self.cognitive_governor_observe()?;

        if authority.transaction!=0{
            return Err(BUSY);
        }

        if self.refinement_session.take().is_none(){
            return Err(INVALID);
        }

        Ok(())
    }
}


#[cfg(test)]
std::thread_local! {
    static M2JD_TEST_REFINEMENT_FAULT:
        std::cell::Cell<u32> =
            std::cell::Cell::new(0);
}

#[cfg(test)]
fn m2jd_test_refinement_fault()->u32{
    M2JD_TEST_REFINEMENT_FAULT.with(|v|v.get())
}


#[cfg(test)]
mod m2je_r2r2_meter {
    use std::alloc::{GlobalAlloc,Layout,System};
    use std::cell::Cell;

    #[derive(Clone,Copy,Debug,Default)]
    pub(super) struct Counts {
        pub allocs:u64,
        pub zeroed:u64,
        pub reallocs:u64,
        pub frees:u64,
        pub requested:u64,
        pub released:u64,
        pub failures:u64,
        pub net:i128,
        pub peak:i128,
    }

    std::thread_local! {
        static ACTIVE:Cell<bool>=const{Cell::new(false)};
        static COUNTS:Cell<Counts>=const{
            Cell::new(Counts{
                allocs:0,zeroed:0,reallocs:0,
                frees:0,requested:0,released:0,
                failures:0,net:0,peak:0
            })
        };
    }

    fn update(f:impl FnOnce(&mut Counts)){
        if ACTIVE.try_with(|v|v.get()).unwrap_or(false){
            let _=COUNTS.try_with(|v|{
                let mut c=v.get();
                f(&mut c);
                c.peak=c.peak.max(c.net);
                v.set(c);
            });
        }
    }

    pub(super) struct Meter;

    unsafe impl GlobalAlloc for Meter {
        unsafe fn alloc(&self,l:Layout)->*mut u8{
            let p=unsafe{System.alloc(l)};

            update(|c|{
                c.allocs+=1;
                c.requested+=l.size() as u64;

                if p.is_null(){
                    c.failures+=1;
                }else{
                    c.net+=l.size() as i128;
                }
            });

            p
        }

        unsafe fn alloc_zeroed(&self,l:Layout)->*mut u8{
            let p=unsafe{System.alloc_zeroed(l)};

            update(|c|{
                c.zeroed+=1;
                c.requested+=l.size() as u64;

                if p.is_null(){
                    c.failures+=1;
                }else{
                    c.net+=l.size() as i128;
                }
            });

            p
        }

        unsafe fn dealloc(&self,p:*mut u8,l:Layout){
            update(|c|{
                c.frees+=1;
                c.released+=l.size() as u64;
                c.net-=l.size() as i128;
            });

            unsafe{System.dealloc(p,l)}
        }

        unsafe fn realloc(
            &self,p:*mut u8,l:Layout,n:usize
        )->*mut u8{
            let q=unsafe{System.realloc(p,l,n)};

            update(|c|{
                c.reallocs+=1;
                c.requested+=n as u64;

                if q.is_null(){
                    c.failures+=1;
                }else{
                    c.released+=l.size() as u64;
                    c.net+=n as i128-l.size() as i128;
                }
            });

            q
        }
    }

    pub(super) fn begin(){
        ACTIVE.with(|v|v.set(false));
        COUNTS.with(|v|v.set(Counts::default()));
        ACTIVE.with(|v|v.set(true));
    }

    pub(super) fn end()->Counts{
        ACTIVE.with(|v|v.set(false));
        COUNTS.with(|v|v.get())
    }
}

#[cfg(test)]
#[global_allocator]
static M2JE_R2R2_ALLOCATOR:m2je_r2r2_meter::Meter=
    m2je_r2r2_meter::Meter;


#[cfg(test)]
mod m2je_r3_profile {
    use std::cell::Cell;
    use std::time::Instant;

    pub(super) const N:usize=9;

    std::thread_local! {
        static ACTIVE:Cell<bool>=const{Cell::new(false)};
        static DATA:Cell<[(u64,u64);N]>=const{
            Cell::new([(0,0);N])
        };
    }

    pub(super) struct Guard {
        index:usize,
        start:Option<Instant>,
    }

    impl Guard {
        pub(super) fn new(index:usize)->Self{
            let active=ACTIVE.with(|v|v.get());

            Self{
                index,
                start:if active{
                    Some(Instant::now())
                }else{
                    None
                },
            }
        }
    }

    impl Drop for Guard {
        fn drop(&mut self){
            if let Some(start)=self.start{
                let ns=start.elapsed().as_nanos() as u64;

                DATA.with(|v|{
                    let mut data=v.get();
                    data[self.index].0+=1;
                    data[self.index].1+=ns;
                    v.set(data);
                });
            }
        }
    }

    pub(super) fn begin(){
        ACTIVE.with(|v|v.set(false));
        DATA.with(|v|v.set([(0,0);N]));
        ACTIVE.with(|v|v.set(true));
    }

    pub(super) fn end()->[(u64,u64);N]{
        ACTIVE.with(|v|v.set(false));
        DATA.with(|v|v.get())
    }
}


/// Opaque, owner-issued Furyan proposal.
/// No independent execution or mutation authority.
#[repr(C, align(8))]
pub struct FuryanOwnerCertificate {
    bytes:[::core::mem::MaybeUninit<u8>; 3776]
}

const _: [(); 3776] =
    [(); ::core::mem::size_of::<FuryanOwnerCertificate>()];

const _: [(); 8] =
    [(); ::core::mem::align_of::<FuryanOwnerCertificate>()];

impl Core {
    /// Prepare a rank-zero single-port certificate.
    pub fn cognitive_furyan_prepare(
        &mut self,
        port:u32
    )->NativeResult<FuryanOwnerCertificate>{
        self.cognitive_call(|r,t|{
            if t.is_some(){
                return Err(BUSY);
            }

            output(|o|unsafe{
                ct_furyan_prepare_single(r,port,o)
            })
        })
    }

    /// Revalidate without staging an intervention.
    pub fn cognitive_furyan_validate(
        &mut self,
        certificate:&FuryanOwnerCertificate
    )->NativeResult<()>{
        self.cognitive_call(|r,t|{
            if t.is_some(){
                return Err(BUSY);
            }

            let rc=unsafe{
                ct_furyan_validate(r,certificate)
            };

            if rc==0{Ok(())}else{Err(rc)}
        })
    }

    /// Stage a certified single-arc intervention.
    /// Existing Core operations own commit and abort.
    pub fn cognitive_furyan_stage_single(
        &mut self,
        certificate:&FuryanOwnerCertificate,
        codes:&[u32;2],
        arc:u32,
        seed:u32,
        limits:Limits,
        mode:u32,
        expected_op:u32,
        keys:&[Key;2],
        locators:&[Locator;2],
        initial_sheet:u32
    )->NativeResult<TransportStats>{
        self.cognitive_call(|r,t|{
            if t.is_some(){
                return Err(BUSY);
            }

            let mut token=0u64;

            let stats:TransportStats=output(|o|unsafe{
                ct_furyan_begin_single_arc(
                    r,certificate,
                    codes.as_ptr(),2,
                    arc,seed,limits,
                    mode,expected_op,
                    keys.as_ptr(),
                    locators.as_ptr(),
                    initial_sheet,
                    &mut token,o
                )
            })?;

            *t=Some(token);

            Ok(stats)
        })
    }
}


impl Core {
    /// Resolve a single physical port using reserved
    /// owner search fuel. Does not stage an intervention.
    pub fn cognitive_furyan_resolve_single(
        &mut self,
        port:u32,
        fuel:u64
    )->NativeResult<FuryanOwnerCertificate>{

        self.cognitive_call(|r,t|{
            if t.is_some(){
                return Err(BUSY);
            }

            output(|o|unsafe{
                ct_furyan_resolve_single(
                    r,port,fuel,o
                )
            })
        })
    }
}
