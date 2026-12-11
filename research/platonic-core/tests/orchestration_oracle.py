"""Independent task, frontier and feedback oracle. No model or learned labels."""
import collections, hashlib, itertools, struct, subprocess
import transition_oracle as tr
import feedback_oracle as fb
RAW=4+2*tr.Q+6*tr.S; GOALS=280; RESULT=tr.OUT+fb.REC*tr.S; ROW=1+GOALS+RESULT
PAIRS=((0,1),(1,0),(2,5),(5,2),(3,4),(4,3),(6,7),(7,6))
def require(ok,msg):
    if not ok: raise ValueError(msg)
def build(task,sc,qo,cp,goal):
    groups=collections.defaultdict(dict)
    for i,j,t,o in task.cases(sc,qo):
        if i<39:groups[i][j]=(t,o)
    req=[];want=[];stats=collections.Counter();details=[]
    for i,group in sorted(groups.items()):
        for j,k in PAIRS:
            t,oa=group[j];_,ob=group[k];n=len(t);pa,da=task.reference(t,oa);pb,db=task.reference(t,ob)
            gs=[]
            for p,d in ((pa,da),(pb,db)):
                g=goal.request(i,n,1,2048,{xy for xy,v in d.items() if v==255},{xy for xy,v in d.items() if v==0})
                f=cp.frontier(g,sc,qo);h=struct.unpack_from('<11I',f)
                require(h[:4]==(1,i,n,1) and h[5:7]==(len(set(p)),1) and f[44:44+n]==bytes(p),'owner frontier')
                gs.append(g);stats['owner_closures_per_issue_pass']+=h[4]
            a,b=tr.program(n,i,j,k)
            req.append(struct.pack('<I',i)+task.encode(t,oa)+task.encode(t,ob)+bytes(x for ins in a+b for x in ins))
            f,_=fb.expected(t,oa,ob,pa,pb,a,b)
            out=f[:tr.OUT]+f[fb.EOUT+2*fb.REC*tr.S:]
            require(len(out)==RESULT,'feedback shape')
            rr=tr.raw_eval(t,b,tr.raw_eval(t,a));known=0;nodes=0;assign=0
            for s,x in enumerate(rr):
                r=out[tr.OUT+s*fb.REC:tr.OUT+(s+1)*fb.REC]
                require(r[16]==r[18]==1 and r[17]==ob[0][x] and r[19]==ob[1][x],'independent source observation')
                known+=r[16]+r[18];nodes+=r[11];assign+=r[9]
            stats['pairs']+=1;stats['observations']+=known;stats['source_nodes']+=nodes;stats['joint_assignments']+=assign
            stats['compatible']+=out[2]==1;stats['incompatible']+=out[2]==0;stats['max_source_nodes']=max(stats['max_source_nodes'],nodes)
            want.append(b'\0'+b''.join(gs)+out)
            details.append(f'{i} {j} {k} {len(set(pa))} {len(set(pb))} {known} {nodes} {assign} {hashlib.sha256(out).hexdigest()}')
    require(len(req)==312,'case count')
    # Malformed raw requests, rejected before owner use: invalid source, altered table,
    # valid but wrong second source, invalid observation padding, forward/cyclic DAG refs.
    raw=req[0];bad=[]
    for off,value in ((0,39),(4,0),(5,255),(4+tr.Q+1,255),(4+1025+4,1),(4+2*tr.Q,2),(4+2*tr.Q+1,255),(4+2*tr.Q+3*tr.S+1,255)):
        q=bytearray(raw);q[off]=value;require(bytes(q)!=raw,'ineffective negative');bad.append(bytes(q))
    # Different but valid source table at same source id: mutate one operation entry.
    q=bytearray(raw);q[5]=(q[5]+1)%q[4];bad.append(bytes(q))
    stats['malformed']=len(bad);stats['record_field_controls']=13*len(req)
    return b''.join(req+bad),b''.join(want+[b'\1'+b'\xa5'*(GOALS+RESULT)]*len(bad)),dict(stats),'\n'.join(details)+'\n'
def fixture(exe,inputs,expected,env=None):
    p=subprocess.run([str(exe)],input=inputs,capture_output=True,env=env,timeout=180,check=True)
    require(not p.stderr and p.stdout==expected,'fixture mismatch')
    return hashlib.sha256(p.stdout).hexdigest()
