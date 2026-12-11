use elpis_runtime::{Core,SessionTemplate};
use elpis_runtime::core::cognitive_native::*;
use elpis_ecs_c_session::model::{Event,EntityKind};
fn core()->Core{let mut c=Core::new(SessionTemplate{capacity:8,nonce_seed:[11;32],operator_label:[2;32],runtime_label:[3;32]}).unwrap();c.open().unwrap();c.cognitive_attach(2,128,256).unwrap();c.structural_rotate().unwrap();c}
fn begin(c:&mut Core){c.cognitive_turn_start(&CEILING).unwrap();}
fn end(c:&mut Core){c.cognitive_turn_end().unwrap();}
fn issue(c:&mut Core,fuel:u32)->[u8;9580]{let mut q=[0u8;140];q[..4].copy_from_slice(b"PCG1");q[8..12].copy_from_slice(&16u32.to_le_bytes());q[12..16].copy_from_slice(&fuel.to_le_bytes());begin(c);let b=c.structural_goal_bound(&q).unwrap();end(c);b}
fn digest(b:&[u8;9580])->[u8;32]{b[9548..].try_into().unwrap()}
fn stage(c:&mut Core,b:&[u8;9580])->u64{begin(c);let t=c.structural_goal_stage(b,&digest(b)).unwrap();end(c);t}
fn matches(b:&[u8;9588],g:u64,r:&[u8;9580])->bool{u64::from_le_bytes(b[..8].try_into().unwrap())==g&&&b[8..]==r}
fn main(){
 let mut c=core();let mut checks=0;let mut records=Vec::<[u8;9580]>::new();let mut prev=[0u8;32];let mut last=0;
 macro_rules! ck{($x:expr)=>{{assert!($x);checks+=1;}}}
 let coord=c.cognitive_coordinate().unwrap();let resident=c.cognitive_stats().unwrap().component_payload;ck!(resident==20395096);
 for i in 0..64u64{
  let b=issue(&mut c,(i+1) as u32);let d=digest(&b);let t=stage(&mut c,&b);ck!(t>last);last=t;
  begin(&mut c);ck!(c.structural_goal_find(&d).is_err());ck!(c.structural_goal_read().is_err());end(&mut c);
  ck!(c.structural_goal_publish(t,&d,i+1,&prev).is_err());ck!(c.structural_goal_publish(t,&d,i,&prev).is_ok());prev=d;records.push(b);
  if i==1{let dup=stage(&mut c,&records[0]);let dd=digest(&records[0]);ck!(c.structural_goal_publish(dup,&dd,2,&prev).is_err());ck!(c.structural_goal_reject(dup,&dd).is_ok());}
 }
 for (i,b) in records.iter().enumerate(){let d=digest(b);let g=i as u64+1;
  begin(&mut c);ck!(matches(&c.structural_goal_read_at(g,&d).unwrap(),g,b));ck!(c.structural_goal_find(&d).is_err());end(&mut c);
  begin(&mut c);ck!(matches(&c.structural_goal_find(&d).unwrap(),g,b));end(&mut c);
 }
 let first=digest(&records[0]);let mut wrong=first;wrong[0]^=1;
 begin(&mut c);ck!(c.structural_goal_read_at(1,&wrong).is_err());ck!(c.structural_goal_read().is_err());end(&mut c);
 begin(&mut c);ck!(c.structural_goal_read_at(0,&first).is_err());end(&mut c);
 begin(&mut c);ck!(c.structural_goal_read_at(65,&first).is_err());end(&mut c);
 let b=issue(&mut c,65);let d=digest(&b);let t=stage(&mut c,&b);ck!(c.structural_goal_publish(t,&d,64,&prev).is_err());
 begin(&mut c);ck!(c.structural_goal_find(&d).is_err());end(&mut c);
 ck!(c.structural_goal_reject(t,&d).is_ok());
 begin(&mut c);ck!(matches(&c.structural_goal_read().unwrap(),64,&records[63]));end(&mut c);
 begin(&mut c);ck!(matches(&c.structural_goal_read_at(1,&first).unwrap(),1,&records[0]));end(&mut c);
 ck!(c.cognitive_coordinate().unwrap()==coord);let st=c.cognitive_stats().unwrap();ck!(st.physical==0&&st.adaptive==0&&st.records==0&&st.links==0&&st.component_payload==resident);
 // No cross-owner lookup; failed rotation inside a turn does not reset retention.
 let mut other=core();begin(&mut other);ck!(other.structural_goal_find(&first).is_err());end(&mut other);other.close();
 begin(&mut c);ck!(c.structural_rotate().is_err());ck!(matches(&c.structural_goal_read_at(1,&first).unwrap(),1,&records[0]));end(&mut c);
 let pending=stage(&mut c,&b);let op=c.authority_entity(0).unwrap().id;let label=[5;32];let scope=[4;32];let source=c.authority_next_entity_id(3,&label).unwrap();let ev=Event::entity_found(&op,1,&source,EntityKind::Source,&label,&scope,1,64,1);
 c.authority_transition(&ev).unwrap();ck!(c.structural_goal_publish(pending,&d,64,&prev).is_err());begin(&mut c);ck!(c.structural_goal_find(&first).is_err());end(&mut c);
 c.structural_rotate().unwrap();begin(&mut c);ck!(c.structural_goal_read_at(1,&first).is_err());end(&mut c);
 let fresh=issue(&mut c,1);let fd=digest(&fresh);ck!(fd!=first);let ft=stage(&mut c,&fresh);ck!(ft>pending);ck!(c.structural_goal_publish(ft,&fd,0,&[0;32]).is_ok());
 begin(&mut c);ck!(c.structural_goal_read_at(1,&first).is_err());end(&mut c);
 begin(&mut c);ck!(matches(&c.structural_goal_read_at(1,&fd).unwrap(),1,&fresh));end(&mut c);
 c.structural_retire().unwrap();begin(&mut c);ck!(c.structural_goal_find(&fd).is_err());end(&mut c);
 c.close();c.open().unwrap();c.cognitive_attach(2,128,256).unwrap();c.structural_rotate().unwrap();begin(&mut c);ck!(c.structural_goal_find(&fd).is_err());end(&mut c);
 ck!(c.cognitive_stats().unwrap().component_payload==resident);
 println!("PC_R6H2B_OWNER=PASS CHECKS={checks} RETAINED=64 LOOKUPS=128 CAPACITY_DENIAL=PASS NONHEAD_DUPLICATE=PASS COMPONENT_BYTES={resident} VOLATILE_ONLY=TRUE");
}
