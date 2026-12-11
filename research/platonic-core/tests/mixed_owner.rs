use elpis_runtime::{Core,SessionTemplate};
use elpis_runtime::core::cognitive_native::*;
use elpis_ecs_c_session::model::{Event,EntityKind,Lifecycle};
use std::io::{self,Read,Write};
const ALLOW:[u32;5]=[4096,8192,524288,131072,128];
fn issue(c:&mut Core,fuel:u32)->[u8;9580]{let mut q=[0u8;140];q[..4].copy_from_slice(b"PCG1");q[8..12].copy_from_slice(&16u32.to_le_bytes());q[12..16].copy_from_slice(&fuel.to_le_bytes());c.cognitive_turn_start(&CEILING).unwrap();let b=c.structural_goal_bound(&q).unwrap();c.cognitive_turn_end().unwrap();b}
fn digest(b:&[u8;9580])->[u8;32]{b[9548..].try_into().unwrap()}
fn stage(c:&mut Core,b:&[u8;9580])->u64{c.cognitive_turn_start(&CEILING).unwrap();let t=c.structural_goal_stage(b,&digest(b)).unwrap();c.cognitive_turn_end().unwrap();t}
const COST:[u64;5]=[360,40,512,384,1024];
const AUTH:i32=306;const FUEL:i32=308;const POISON:i32=303;
fn record(source:[u8;32],scope:[u8;32],ep:u32,f:&PlatonicFixture)->Record {
    let mut relation=[0;32];relation[..4].copy_from_slice(&ep.to_le_bytes());
    let mut r=Record{key:Key{source,relation,scope},source_version:1,target:support_digest(&f.x,&f.y).unwrap(),provenance:f.provenance,id:[0;32]};
    r.id=record_id(&r).unwrap();r
}
fn bits_eq(a:&[f64],b:&[f64])->bool{a.len()==b.len()&&a.iter().zip(b).all(|(x,y)|x.to_bits()==y.to_bits())}
fn main(){
    let mut data=Vec::new();io::stdin().take((32*2566+1) as u64).read_to_end(&mut data).unwrap();assert_eq!(data.len(),32*2566);
    let mut stdout=io::BufWriter::new(io::stdout().lock());let(mut executions,mut active_denials,mut reads,mut rejected)=(0usize,0usize,0usize,0usize);
    let mut published=0;let mut denied=0;let mut abandoned=0;let mut owner_denials=0;let mut close_abandoned=0;
    for regime in 0..4u32{
        let mut core=Core::new(SessionTemplate{capacity:8,nonce_seed:[(regime+1) as u8;32],operator_label:[2;32],runtime_label:[3;32]}).unwrap();
        core.open().unwrap();
        let op=core.authority_entity(0).unwrap().id;let scope=[4;32];let label=[5;32];
        let source=core.authority_next_entity_id(3,&label).unwrap();
        core.authority_transition(&Event::entity_found(&op,1,&source,EntityKind::Source,&label,&scope,1,64,1)).unwrap();
        core.authority_transition(&Event::entity_lifecycle(&op,2,&source,Lifecycle::Founded,Lifecycle::Active)).unwrap();
        let plan=core.cognitive_residency_plan(2,128,256).unwrap();
        assert_eq!(core.cognitive_attach_resident(2,128,256,ResidencyTier::Warm,ResidencyDomain::Ram,plan.total_bytes-1),Err(RESIDENCY_LIMIT));owner_denials+=1;
        core.cognitive_attach_resident(2,128,256,ResidencyTier::Warm,ResidencyDomain::Ram,plan.total_bytes).unwrap();
        assert_eq!(core.cognitive_stats().unwrap().component_payload as u64,plan.component_bytes);
        assert_eq!(core.cognitive_residency().unwrap().plan,plan);
        let code=core.cognitive_vertex(0).unwrap();let neighbor=core.cognitive_vertex(1).unwrap();
        let f=core.cognitive_platonic_fixture(code,regime,1).unwrap();let first=record(source,scope,1,&f);
        let mut legacy=first;legacy.provenance=[1;32];legacy.id=record_id(&legacy).unwrap();assert_ne!(legacy.id,first.id);
        core.cognitive_turn_start(&CEILING).unwrap();core.cognitive_begin().unwrap();
        core.cognitive_enroll(code,&[0.25,0.5,0.75],&f.initial,&first).unwrap();
        core.cognitive_enroll(neighbor,&[0.75,0.5,0.25],&f.initial,&first).unwrap();
        core.cognitive_associate(code,&legacy).unwrap();core.cognitive_commit().unwrap();core.cognitive_turn_end().unwrap();
        let suspend=Event::entity_lifecycle(&op,3,&source,Lifecycle::Active,Lifecycle::Dormant);
        // Valid bound evidence must not enter the optimizer without a configured Platonic budget.
        core.cognitive_turn_start(&CEILING).unwrap();let unchanged=core.cognitive_read(code).unwrap();
        core.cognitive_begin().unwrap();assert_eq!(core.cognitive_adapt(code,&first.key,&first.id,&f.x,&f.y),Err(FUEL));
        assert_eq!(core.cognitive_commit(),Err(POISON));core.cognitive_abort().unwrap();denied+=1;
        assert_eq!(core.cognitive_read(code).unwrap(),unchanged);core.cognitive_turn_end().unwrap();
        core.cognitive_turn_start(&CEILING).unwrap();core.cognitive_platonic_budget(&COST).unwrap();
        let before=core.cognitive_read(code).unwrap();let neighbor0=core.cognitive_read(neighbor).unwrap();let coordinate=core.cognitive_coordinate().unwrap();
        assert!(core.authority_transition(&suspend).is_err());owner_denials+=1;
        assert!(core.cognitive_platonic_fixture(code,regime,1).is_err());owner_denials+=1;
        core.cognitive_begin().unwrap();assert_eq!(core.cognitive_adapt(code,&legacy.key,&legacy.id,&f.x,&f.y),Err(AUTH));
        assert_eq!(core.cognitive_commit(),Err(POISON));core.cognitive_abort().unwrap();denied+=1;
        assert_eq!(core.cognitive_platonic_usage().unwrap(),[0;5]);assert_eq!(core.cognitive_read(code).unwrap(),before);
        core.cognitive_begin().unwrap();let mut bad=f.y;bad[0]+=0.125;
        assert_eq!(core.cognitive_adapt(code,&first.key,&first.id,&f.x,&bad),Err(AUTH));core.cognitive_abort().unwrap();denied+=1;
        assert_eq!(core.cognitive_platonic_usage().unwrap(),[0;5]);
        core.cognitive_begin().unwrap();core.cognitive_adapt(code,&first.key,&first.id,&f.x,&f.y).unwrap();
        assert_eq!(core.cognitive_read(code).unwrap(),before);assert_eq!(core.cognitive_platonic_usage().unwrap(),COST);
        assert!(core.authority_transition(&suspend).is_err());owner_denials+=1;
        core.cognitive_abort().unwrap();abandoned+=1;
        assert_eq!(core.cognitive_coordinate().unwrap(),coordinate);assert_eq!(core.cognitive_read(code).unwrap(),before);
        assert_eq!(core.cognitive_platonic_usage().unwrap(),COST);
        core.cognitive_begin().unwrap();assert_eq!(core.cognitive_adapt(code,&first.key,&first.id,&f.x,&f.y),Err(FUEL));core.cognitive_abort().unwrap();denied+=1;
        core.cognitive_turn_end().unwrap();
        core.authority_transition(&suspend).unwrap();
        core.cognitive_turn_start(&CEILING).unwrap();core.cognitive_platonic_budget(&COST).unwrap();core.cognitive_begin().unwrap();
        assert_eq!(core.cognitive_adapt(code,&first.key,&first.id,&f.x,&f.y),Err(AUTH));core.cognitive_abort().unwrap();denied+=1;
        assert_eq!(core.cognitive_platonic_usage().unwrap(),[0;5]);core.cognitive_turn_end().unwrap();
        core.authority_transition(&Event::entity_lifecycle(&op,4,&source,Lifecycle::Dormant,Lifecycle::Active)).unwrap();
        core.structural_rotate().unwrap();
        let head=issue(&mut core,1);let hd=digest(&head);let ht=stage(&mut core,&head);
        core.structural_goal_publish(ht,&hd,0,&[0;32]).unwrap();
        let pending=issue(&mut core,2);let pd=digest(&pending);let pt=stage(&mut core,&pending);assert!(pt>ht);
        for ep in 1..=8u32{
            let f=core.cognitive_platonic_fixture(code,regime,ep).unwrap();let rec=record(source,scope,ep,&f);
            core.cognitive_turn_start(&CEILING).unwrap();core.cognitive_platonic_budget(&COST).unwrap();
            if ep>1{core.cognitive_begin().unwrap();core.cognitive_associate(code,&rec).unwrap();core.cognitive_commit().unwrap();}
            let before=core.cognitive_read(code).unwrap();core.cognitive_begin().unwrap();
            core.cognitive_adapt(code,&rec.key,&rec.id,&f.x,&f.y).unwrap();
            assert_eq!(core.cognitive_read(code).unwrap(),before);assert_eq!(core.cognitive_platonic_usage().unwrap(),COST);
            let q:&[u8;2566]=data[executions*2566..(executions+1)*2566].try_into().unwrap();
            let usage=core.cognitive_usage().unwrap();assert!(core.structural_execute(q,&ALLOW).is_err());assert_eq!(core.cognitive_usage().unwrap(),usage);active_denials+=1;
            core.cognitive_commit().unwrap();let after=core.cognitive_read(code).unwrap();
            let coord=core.cognitive_coordinate().unwrap();let usage=core.cognitive_usage().unwrap();
            let result=core.structural_execute(q,&ALLOW).unwrap();let mut charged=usage;charged.0[5]+=3;assert_eq!(core.cognitive_usage().unwrap(),charged);
            assert!(core.structural_goal_read().is_err());assert_eq!(core.cognitive_usage().unwrap(),charged);
            assert_eq!(core.cognitive_coordinate().unwrap(),coord);assert_eq!(core.cognitive_read(code).unwrap(),after);assert_eq!(core.cognitive_platonic_usage().unwrap(),COST);
            stdout.write_all(&result).unwrap();executions+=1;
            assert_eq!(after.locator.cell_revision,u64::from(ep));assert!(bits_eq(&after.slow,&f.slow)&&bits_eq(&after.fast,&f.fast));
            assert_eq!(core.cognitive_read(neighbor).unwrap(),neighbor0);let answer=core.cognitive_lookup(&first.key).unwrap();
            assert_eq!((answer.records,answer.locators,answer.distinct_conflict),(2,3,0));
            core.cognitive_turn_end().unwrap();published+=1;
            core.cognitive_turn_start(&CEILING).unwrap();let found=core.structural_goal_read().unwrap();assert_eq!(u64::from_le_bytes(found[..8].try_into().unwrap()),1);assert_eq!(&found[8..],&head[..]);core.cognitive_turn_end().unwrap();reads+=1;
        }
        core.structural_goal_reject(pt,&pd).unwrap();rejected+=1;
        // Close after a successful ninth speculative adaptation, before publication.
        // Drop of Persistent must abort and destroy before releasing ECS_C.
        let ninth=core.cognitive_platonic_fixture(code,regime,9).unwrap();let rec=record(source,scope,9,&ninth);
        core.cognitive_turn_start(&CEILING).unwrap();core.cognitive_platonic_budget(&COST).unwrap();
        core.cognitive_begin().unwrap();core.cognitive_associate(code,&rec).unwrap();core.cognitive_commit().unwrap();
        let old=core.cognitive_coordinate().unwrap();let before=core.cognitive_read(code).unwrap();core.cognitive_begin().unwrap();
        core.cognitive_adapt(code,&rec.key,&rec.id,&ninth.x,&ninth.y).unwrap();assert_eq!(core.cognitive_read(code).unwrap(),before);
        assert_eq!(core.cognitive_platonic_usage().unwrap(),COST);close_abandoned+=1;
        core.close();assert!(!core.is_open());assert!(core.cognitive_stats().is_err());core.open().unwrap();
        core.cognitive_attach(2,128,256).unwrap();let fresh=core.cognitive_coordinate().unwrap();assert_ne!(fresh.session,old.session);
        let stats=core.cognitive_stats().unwrap();assert_eq!((stats.physical,stats.adaptive,stats.records,stats.links,stats.open,stats.poisoned),(0,0,0,0,0,0));core.close();
        eprintln!("F4B_BENCH REGIME={regime} PUBLISHED=8 REVISION=8 BANK_PARITY=BYTE_EXACT FRESH_GENESIS=PASS COMPONENT_BYTES={}",plan.component_bytes);
    }
    assert_eq!((published,denied,abandoned,owner_denials,close_abandoned),(32,20,4,16,4));
    eprintln!("PC_R3F4B_SELFTEST=PASS PUBLISHED={published} ADAPT_DENIALS={denied} ABANDONED={abandoned} OWNER_DENIALS={owner_denials} CLOSE_ABANDONED={close_abandoned}");
    eprintln!("OWNER=PINNED_RUST_RUNTIMECORE_DERIVED_NATIVE_MODULE BOUND_ADAPT=ONLY_ENTRY RESIDENCY=EXACT NO_MODEL_WIRE=TRUE PRODUCTION_INTEGRATION=NONE");
    assert_eq!((executions,active_denials,reads,rejected),(32,32,32,4));stdout.flush().unwrap();
    eprintln!("PC_R7F2_MIXED=PASS EXECUTIONS=32 ACTIVE_TX_DENIALS=32 READ_CHARGE=3 CATALOGUE_READS=32 PENDING_REJECTIONS=4");
}
