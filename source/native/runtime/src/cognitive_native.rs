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
                    assert!(a>0);
                    assert!(a<=RESIDENCY_MAX_BYTES);

                    #[cfg(all(
                        target_arch="x86_64",
                        target_os="macos"
                    ))]
                    assert_eq!(
                        a,
                        19_609_534+16+
                        16_253*u64::from(cells)+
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
