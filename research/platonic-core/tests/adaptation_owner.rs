use elpis_runtime::{Core,SessionTemplate};
use elpis_runtime::core::cognitive_native::*;
use elpis_ecs_c_session::model::{Event,EntityKind,Lifecycle};
const COST:[u64;5]=[360,40,512,384,1024];
const AUTH:i32=306;const FUEL:i32=308;const POISON:i32=303;
fn record(source:[u8;32],scope:[u8;32],ep:u32,f:&PlatonicFixture)->Record {
    let mut relation=[0;32];relation[..4].copy_from_slice(&ep.to_le_bytes());
    let mut r=Record{key:Key{source,relation,scope},source_version:1,target:support_digest(&f.x,&f.y).unwrap(),provenance:f.provenance,id:[0;32]};
    r.id=record_id(&r).unwrap();r
}
fn bits_eq(a:&[f64],b:&[f64])->bool{a.len()==b.len()&&a.iter().zip(b).all(|(x,y)|x.to_bits()==y.to_bits())}
fn main(){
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
        for ep in 1..=8u32{
            let f=core.cognitive_platonic_fixture(code,regime,ep).unwrap();let rec=record(source,scope,ep,&f);
            core.cognitive_turn_start(&CEILING).unwrap();core.cognitive_platonic_budget(&COST).unwrap();
            if ep>1{core.cognitive_begin().unwrap();core.cognitive_associate(code,&rec).unwrap();core.cognitive_commit().unwrap();}
            let before=core.cognitive_read(code).unwrap();core.cognitive_begin().unwrap();
            core.cognitive_adapt(code,&rec.key,&rec.id,&f.x,&f.y).unwrap();
            assert_eq!(core.cognitive_read(code).unwrap(),before);assert_eq!(core.cognitive_platonic_usage().unwrap(),COST);
            core.cognitive_commit().unwrap();let after=core.cognitive_read(code).unwrap();
            assert_eq!(after.locator.cell_revision,u64::from(ep));assert!(bits_eq(&after.slow,&f.slow)&&bits_eq(&after.fast,&f.fast));
            assert_eq!(core.cognitive_read(neighbor).unwrap(),neighbor0);let answer=core.cognitive_lookup(&first.key).unwrap();
            assert_eq!((answer.records,answer.locators,answer.distinct_conflict),(2,3,0));
            core.cognitive_turn_end().unwrap();published+=1;
        }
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
        println!("F4B_BENCH REGIME={regime} PUBLISHED=8 REVISION=8 BANK_PARITY=BYTE_EXACT FRESH_GENESIS=PASS COMPONENT_BYTES={}",plan.component_bytes);
    }
    assert_eq!((published,denied,abandoned,owner_denials,close_abandoned),(32,20,4,16,4));
    println!("PC_R3F4B_SELFTEST=PASS PUBLISHED={published} ADAPT_DENIALS={denied} ABANDONED={abandoned} OWNER_DENIALS={owner_denials} CLOSE_ABANDONED={close_abandoned}");
    println!("OWNER=PINNED_RUST_RUNTIMECORE_DERIVED_NATIVE_MODULE BOUND_ADAPT=ONLY_ENTRY RESIDENCY=EXACT NO_MODEL_WIRE=TRUE PRODUCTION_INTEGRATION=NONE");
}
