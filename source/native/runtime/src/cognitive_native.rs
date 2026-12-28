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
#[link(name="cr5_production",kind="static")]
#[link(name="m")]
extern "C" {
    fn ct_residency_payload_plan(cells:u32,records:u32,links:u32,width:u32,out:*mut usize)->i32;
    fn ct_create_borrowed(ctx:*mut c_void,cells:u32,records:u32,links:u32,width:u32,out:*mut *mut c_void)->i32;
    fn ct_destroy(r:*mut c_void);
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
        let context_bytes=std::mem::size_of::<Context>() as u64;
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
        self.live().map_err(|e|e.code())?;
        let s=self.authority.as_ref().ok_or(Rt::Closed as i32)?.cr5_borrow_session();
        let p=self.cr5_prod.as_mut().ok_or(INVALID)?;
        let handle=p.handle;let token=&mut p.token;
        p.context.with(s,||f(handle,token))
    }

    /// Read native governor state without acquiring
    /// execution authority or reserving work.
    pub fn cognitive_governor_observe(
        &mut self
    )->NativeResult<GovernorObservation>{
        self.cognitive_call(|r,_|{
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
    pub fn cognitive_coordinate(&mut self)->NativeResult<Coordinate>{self.cognitive_call(|r,_|output(|o|unsafe{ct_coordinate(r,o)}))}
    pub fn cognitive_vertex(&mut self,v:u32)->NativeResult<u32>{self.cognitive_call(|r,_|output(|o|unsafe{ct_vertex_code(r,v,o)}))}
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
    pub fn cognitive_commit(&mut self)->NativeResult<Receipt>{self.cognitive_call(|r,t|{let token=t.ok_or(TOKEN)?;let receipt=output(|o|unsafe{ct_commit(r,token,o)})?;*t=None;Ok(receipt)})}
    // Cleanup is intentionally available even after fail-stop, with no fuel or session reference required.
    pub fn cognitive_abort(&mut self)->NativeResult<()>{let p=self.cr5_prod.as_mut().ok_or(INVALID)?;let token=p.token.ok_or(TOKEN)?;rc(unsafe{ct_abort(p.handle,token)})?;p.token=None;Ok(())}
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
                    assert_eq!(
                        a,
                        19_041_590+
                        9_418*u64::from(cells)+
                        400*u64::from(records)+
                        160*u64::from(links)
                    );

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
