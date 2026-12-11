//! Genuine RuntimeCore owner; only raw task and work allowance are supplied.
use elpis_runtime::{Core,SessionTemplate};
use elpis_runtime::core::cognitive_native::*;
use elpis_ecs_c_session::model::{Event,EntityKind};
use std::io::{self,Read,Write};
const RAW:usize=2566;const RECORD:usize=2820;
const ALLOW:[u32;5]=[4096,8192,524288,131072,128];
const B:[u64;4]=[16,4,256,16];
fn core()->Core{let mut c=Core::new(SessionTemplate{capacity:8,nonce_seed:[11;32],operator_label:[2;32],runtime_label:[3;32]}).unwrap();c.open().unwrap();c.cognitive_attach(2,128,256).unwrap();c.structural_rotate().unwrap();c}
fn begin(c:&mut Core){c.cognitive_turn_start(&CEILING).unwrap();}
fn end(c:&mut Core){c.cognitive_turn_end().unwrap();}
fn main(){
 let mut data=Vec::new();io::stdin().take((321*RAW+1) as u64).read_to_end(&mut data).unwrap();assert_eq!(data.len(),321*RAW);
 let mut c=core();let coordinate=c.cognitive_coordinate().unwrap();let resident=c.cognitive_stats().unwrap().component_payload;assert_eq!(resident,20395096);
 let q:&[u8;RAW]=data[..RAW].try_into().unwrap();let mut checks=0;
 macro_rules! ck{($x:expr)=>{{assert!($x);checks+=1;}}}
 ck!(c.structural_execute(q,&ALLOW).is_err());
 let mut low=CEILING;low.0[5]=2;c.cognitive_turn_start(&low).unwrap();ck!(c.structural_execute(q,&ALLOW).is_err());let mut simple=[0u8;140];simple[..4].copy_from_slice(b"PCG1");simple[8..12].copy_from_slice(&1u32.to_le_bytes());simple[12..16].copy_from_slice(&1u32.to_le_bytes());ck!(c.structural_goal_bound(&simple).is_ok());end(&mut c);
 for i in 0..5{let mut a=ALLOW;a[i]-=1;begin(&mut c);ck!(c.structural_execute(q,&a).is_err());ck!(c.structural_execute(q,&ALLOW).is_ok());end(&mut c);}
 begin(&mut c);c.cognitive_begin().unwrap();ck!(c.structural_execute(q,&ALLOW).is_err());c.cognitive_abort().unwrap();ck!(c.structural_execute(q,&ALLOW).is_ok());end(&mut c);
 begin(&mut c);c.structural_start(&B).unwrap();ck!(c.structural_execute(q,&ALLOW).is_err());c.structural_stop().unwrap();ck!(c.structural_execute(q,&ALLOW).is_err());end(&mut c);
 let mut saved=None;let mut stdout=io::BufWriter::new(io::stdout().lock());let(mut accepted,mut rejected,mut known)=(0,0,0);
 for (i,raw) in data.chunks_exact(RAW).enumerate(){
  let raw:&[u8;RAW]=raw.try_into().unwrap();begin(&mut c);let result=c.structural_execute(raw,&ALLOW);
  if i<312{let r=result.unwrap();ck!(&r[..4]==b"PCO1");for row in r[544+708..2788].chunks_exact(24){assert_eq!(row[16],1);assert_eq!(row[18],1);known+=2;}
   let g:&[u8;140]=r[264..404].try_into().unwrap();ck!(c.structural_goal_bound(g).is_err());
   if saved.is_none(){saved=Some(r);}stdout.write_all(&[0]).unwrap();stdout.write_all(&r).unwrap();accepted+=1;
  }else{ck!(result.is_err());stdout.write_all(&[1]).unwrap();stdout.write_all(&[0xa5;RECORD]).unwrap();rejected+=1;}
  ck!(c.structural_execute(q,&ALLOW).is_err());ck!(c.structural_start(&B).is_err());end(&mut c);
 }
 assert_eq!((accepted,rejected,known),(312,9,39936));
 let old=saved.unwrap();let goal:&[u8;140]=old[264..404].try_into().unwrap();begin(&mut c);let a=c.structural_goal_bound(goal).unwrap();end(&mut c);ck!(&a[9548..]==&old[200..232]);
 let goal:&[u8;140]=old[404..544].try_into().unwrap();begin(&mut c);let b=c.structural_goal_bound(goal).unwrap();end(&mut c);ck!(&b[9548..]==&old[232..264]);
 begin(&mut c);ck!(c.structural_goal_read().is_err());end(&mut c);
 ck!(c.cognitive_coordinate().unwrap()==coordinate);let st=c.cognitive_stats().unwrap();ck!(st.physical==0&&st.adaptive==0&&st.records==0&&st.links==0&&st.component_payload==resident);
 let mut other=core();begin(&mut other);let foreign=other.structural_execute(q,&ALLOW).unwrap();end(&mut other);ck!(&foreign[4..36]!=&old[4..36]&&&foreign[544..2788]==&old[544..2788]);other.close();
 c.structural_rotate().unwrap();begin(&mut c);let rotated=c.structural_execute(q,&ALLOW).unwrap();end(&mut c);ck!(&rotated[4..36]!=&old[4..36]&&&rotated[544..2788]==&old[544..2788]);
 let op=c.authority_entity(0).unwrap().id;let label=[5;32];let scope=[4;32];let source=c.authority_next_entity_id(3,&label).unwrap();let event=Event::entity_found(&op,1,&source,EntityKind::Source,&label,&scope,1,64,1);c.authority_transition(&event).unwrap();
 begin(&mut c);ck!(c.structural_execute(q,&ALLOW).is_err());end(&mut c);c.structural_rotate().unwrap();begin(&mut c);let fresh=c.structural_execute(q,&ALLOW).unwrap();end(&mut c);ck!(&fresh[36..116]!=&old[36..116]&&&fresh[544..2788]==&old[544..2788]);
 c.structural_retire().unwrap();begin(&mut c);ck!(c.structural_execute(q,&ALLOW).is_err());end(&mut c);c.close();
 stdout.flush().unwrap();eprintln!("PC_R7F1_OWNER=PASS PAIRS={accepted} MALFORMED={rejected} WORKLOAD_TURNS=321 KNOWN={known} CHECKS={checks} COMPONENT_BYTES={resident} NO_PUBLICATION=TRUE");
}
