    #[repr(C)]
    struct Word {
        abi:u32, profile:u32, code:u32, sheet:u32, length:u32, arcs:*const u32
    }
    #[repr(C)]
    #[derive(Debug,PartialEq,Clone,Copy)]
    struct View { code:u32, vertex:u32, sheet:u32, op:u32, row:[f64;3], locator:Locator }
    extern "C" {
        fn ngpt_address_read(r:*mut c_void,c:*const Coordinate,l:*const Locator,
                             k:*const Key,w:*const Word,out:*mut View)->i32;
    }
    fn observe(core:&mut Core,c:&Coordinate,l:&Locator,k:&Key,p:u32,a:&[u32])->NativeResult<View>{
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
                        let w=Word{abi:1,profile:3,code:1,sheet:0,length:1,arcs:word.as_ptr()};
                        core.cognitive_call(|r,_|output(|o|unsafe{ngpt_address_read(r,&c,&l,&key,&w,o)})).unwrap()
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
