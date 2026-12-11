"""Derive a mixed owner harness from the pinned adaptation regression. No native changes."""
import hashlib
RAW=2566; RECORD=2820; OLD=2525
def indices():return tuple(i*9 for i in range(32))
def once(s,a,b):
    if s.count(a)!=1:raise ValueError('unexpected adaptation harness anchor '+repr(a))
    return s.replace(a,b,1)
def derive(s):
    s=once(s,'const COST:', '''use std::io::{self,Read,Write};
const ALLOW:[u32;5]=[4096,8192,524288,131072,128];
fn issue(c:&mut Core,fuel:u32)->[u8;9580]{let mut q=[0u8;140];q[..4].copy_from_slice(b"PCG1");q[8..12].copy_from_slice(&16u32.to_le_bytes());q[12..16].copy_from_slice(&fuel.to_le_bytes());c.cognitive_turn_start(&CEILING).unwrap();let b=c.structural_goal_bound(&q).unwrap();c.cognitive_turn_end().unwrap();b}
fn digest(b:&[u8;9580])->[u8;32]{b[9548..].try_into().unwrap()}
fn stage(c:&mut Core,b:&[u8;9580])->u64{c.cognitive_turn_start(&CEILING).unwrap();let t=c.structural_goal_stage(b,&digest(b)).unwrap();c.cognitive_turn_end().unwrap();t}
const COST:''')
    s=once(s,'fn main(){','''fn main(){
    let mut data=Vec::new();io::stdin().take((32*2566+1) as u64).read_to_end(&mut data).unwrap();assert_eq!(data.len(),32*2566);
    let mut stdout=io::BufWriter::new(io::stdout().lock());let(mut executions,mut active_denials,mut reads,mut rejected)=(0usize,0usize,0usize,0usize);''')
    s=once(s,'        for ep in 1..=8u32{','''        core.structural_rotate().unwrap();
        let head=issue(&mut core,1);let hd=digest(&head);let ht=stage(&mut core,&head);
        core.structural_goal_publish(ht,&hd,0,&[0;32]).unwrap();
        let pending=issue(&mut core,2);let pd=digest(&pending);let pt=stage(&mut core,&pending);assert!(pt>ht);
        for ep in 1..=8u32{''')
    a='''            core.cognitive_adapt(code,&rec.key,&rec.id,&f.x,&f.y).unwrap();
            assert_eq!(core.cognitive_read(code).unwrap(),before);assert_eq!(core.cognitive_platonic_usage().unwrap(),COST);
            core.cognitive_commit().unwrap();let after=core.cognitive_read(code).unwrap();'''
    b='''            core.cognitive_adapt(code,&rec.key,&rec.id,&f.x,&f.y).unwrap();
            assert_eq!(core.cognitive_read(code).unwrap(),before);assert_eq!(core.cognitive_platonic_usage().unwrap(),COST);
            let q:&[u8;2566]=data[executions*2566..(executions+1)*2566].try_into().unwrap();
            let usage=core.cognitive_usage().unwrap();assert!(core.structural_execute(q,&ALLOW).is_err());assert_eq!(core.cognitive_usage().unwrap(),usage);active_denials+=1;
            core.cognitive_commit().unwrap();let after=core.cognitive_read(code).unwrap();
            let coord=core.cognitive_coordinate().unwrap();let usage=core.cognitive_usage().unwrap();
            let result=core.structural_execute(q,&ALLOW).unwrap();let mut charged=usage;charged.0[5]+=3;assert_eq!(core.cognitive_usage().unwrap(),charged);
            assert!(core.structural_goal_read().is_err());assert_eq!(core.cognitive_usage().unwrap(),charged);
            assert_eq!(core.cognitive_coordinate().unwrap(),coord);assert_eq!(core.cognitive_read(code).unwrap(),after);assert_eq!(core.cognitive_platonic_usage().unwrap(),COST);
            stdout.write_all(&result).unwrap();executions+=1;'''
    s=once(s,a,b)
    s=once(s,'            core.cognitive_turn_end().unwrap();published+=1;','''            core.cognitive_turn_end().unwrap();published+=1;
            core.cognitive_turn_start(&CEILING).unwrap();let found=core.structural_goal_read().unwrap();assert_eq!(u64::from_le_bytes(found[..8].try_into().unwrap()),1);assert_eq!(&found[8..],&head[..]);core.cognitive_turn_end().unwrap();reads+=1;''')
    s=once(s,'        // Close after a successful ninth speculative adaptation, before publication.','''        core.structural_goal_reject(pt,&pd).unwrap();rejected+=1;
        // Close after a successful ninth speculative adaptation, before publication.''')
    s=s.replace('println!(', 'eprintln!(')
    s=once(s,'    eprintln!("OWNER=PINNED_RUST_RUNTIMECORE_DERIVED_NATIVE_MODULE BOUND_ADAPT=ONLY_ENTRY RESIDENCY=EXACT NO_MODEL_WIRE=TRUE PRODUCTION_INTEGRATION=NONE");','''    eprintln!("OWNER=PINNED_RUST_RUNTIMECORE_DERIVED_NATIVE_MODULE BOUND_ADAPT=ONLY_ENTRY RESIDENCY=EXACT NO_MODEL_WIRE=TRUE PRODUCTION_INTEGRATION=NONE");
    assert_eq!((executions,active_denials,reads,rejected),(32,32,32,4));stdout.flush().unwrap();
    eprintln!("PC_R7F2_MIXED=PASS EXECUTIONS=32 ACTIVE_TX_DENIALS=32 READ_CHARGE=3 CATALOGUE_READS=32 PENDING_REJECTIONS=4");''')
    return s

def verify_mixed(inputs,want,frames,ex,cp,sc,qo):
    if len(frames)!=32*RECORD:raise ValueError('mixed frame length')
    totals=[0]*5; scopes=[]
    for j,i in enumerate(indices()):
        r=frames[j*RECORD:(j+1)*RECORD];raw=inputs[i*RAW:(i+1)*RAW];w=want[i*OLD:(i+1)*OLD]
        counts=ex.verify_one(raw,r,w,cp,sc,qo)
        if any(a>b for a,b in zip(counts,ex.RES)):raise ValueError('mixed work limit')
        for k,v in enumerate(counts):totals[k]+=v
        # Evidence commits may change cognitive coordinates, but not the ECS_C authority scope.
        scope=r[4:116]
        if j%8==0:
            if scope in scopes:raise ValueError('reused authority scope across owner lifetimes')
            scopes.append(scope)
        elif scope!=scopes[-1]:raise ValueError('unexpected scope drift during adaptation')
    return hashlib.sha256(frames).hexdigest(),totals
