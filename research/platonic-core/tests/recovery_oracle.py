"""Independent joint assignment oracle and bounded source-cone replay."""
import collections, hashlib, itertools, math, struct, subprocess
import transition_oracle as tr
S=tr.S; Q=tr.Q; R=tr.R; IN=tr.IN; OUT=tr.OUT+16*S
need=tr.need; dense=tr.dense; program=tr.program

def expected(t,oa,ob,pa,pb,a,b,stats=None):
    base,sets=tr.expected(t,oa,ob,pa,pb,a,b,stats)
    ap,bp=dense(pa),dense(pb); n=len(t); k=len(set(bp)); ar=tr.raw_eval(t,a); br=tr.raw_eval(t,b,ar)
    rel=[{bp[x] for x in range(n) if ap[x]==i} for i in range(len(set(ap)))]; product={(bp[x],bp[y]):bp[t[x][y]] for x,y in itertools.product(range(n),repeat=2)}
    obs=[{bp[x]:h[x] for x in range(n)} for h in ob]
    def cone(prog,i):
        pending=[i]; seen=set()
        while pending:
            j=pending.pop()
            if j in seen:continue
            seen.add(j);op,x,y=prog[j]
            if op:pending.extend((x,y))
        return seen
    def evaluate(i,assignment,cache):
        if i not in cache:
            op,x,y=b[i];cache[i]=product[evaluate(x,assignment,cache),evaluate(y,assignment,cache)] if op else assignment[x]
        return cache[i]
    def reads(f):
        r=[]
        for h in obs:
            v={h[x] for x in f};r.extend((int(len(v)==1),next(iter(v)) if len(v)==1 else 0))
        return r
    out=bytearray(base);newsets=[]
    for i,(op,x,y) in enumerate(b):
        f=sets[i];status=work=0;bc=cone(b,i);leaves=sorted({b[j][1] for j in bc if not b[j][0]})
        if op and len(f)>1:
            choices=[sorted(rel[ap[ar[j]]]) for j in leaves];total=math.prod(map(len,choices))
            if total>128:status=2
            else:
                status=1;work=total;f={evaluate(i,dict(zip(leaves,vals)),{}) for vals in itertools.product(*choices)}
        need(f<=sets[i] and bp[br[i]] in f,'unsound joint')
        newsets.append(f);rd=reads(f);before=reads(sets[i]);recovery=rc=cost=0
        if not (rd[0] and rd[2]):
            src=set().union(*(cone(a,j) for j in leaves));cost=len(src)+len(bc)
            if cost>32:recovery=2
            else:recovery=1;rc=bp[br[i]];rd=reads({rc})
        for h in range(2):need(not rd[2*h] or rd[2*h+1]==ob[h][br[i]],'unsound recovered output')
        if stats is not None:
            stats['joint_enumerated']+=status==1;stats['joint_limited']+=status==2;stats['joint_assignments']+=work
            stats['joint_narrowed']+=f!=sets[i];stats['joint_singletons_recovered']+=len(f)==1 and len(sets[i])>1
            stats['joint_observations_recovered']+=sum(reads(f)[2*h] and not before[2*h] for h in range(2))
            stats['replay_success']+=recovery==1;stats['replay_limited']+=recovery==2;stats['replay_not_needed']+=recovery==0
            stats['replay_nodes_evaluated']+=cost if recovery==1 else 0
            stats['replay_observations_recovered']+=sum(rd[2*h] and not reads(f)[2*h] for h in range(2))
            stats['final_observations_known']+=rd[0]+rd[2];stats['final_observations_refused']+=2-rd[0]-rd[2]
        out.extend(struct.pack('<IBHBBB4B2x',sum(1<<j for j in f),status,work,recovery,rc,cost,*rd))
    return bytes(out),sets

def run(exe,compiler,task,sc,qo,env=None):
    groups=collections.defaultdict(list)
    for i,j,t,o in task.cases(sc,qo):groups[i].append((j,t,o))
    # Explicit correlation and annihilation controls, outside the fixed catalogue.
    groups[42]=[(0,((0,1),(1,0)),((0,0),(0,0))),(1,((0,1),(1,0)),((0,1),(0,0)))]
    groups[43]=[(0,((0,0,0),(0,1,1),(0,1,2)),((0,1,1),(0,0,0))),(1,((0,0,0),(0,1,1),(0,1,2)),((0,1,2),(0,0,0)))]
    qs=[];meta=[]
    for i,rows in groups.items():
        for j,t,o in rows:
            for rev in (0,1):
                tt,oo=task.rename(t,o) if rev else (t,o);qs.append(task.encode(tt,oo));meta.append((i,j,rev,tt,oo))
    p=subprocess.run([str(compiler)],input=b''.join(qs),capture_output=True,env=env,check=True,timeout=120)
    need(not p.stderr and len(p.stdout)==len(qs)*(R+1),'parent frame count')
    proofs={}
    for idx,(i,j,rev,t,o) in enumerate(meta):
        f=p.stdout[idx*(R+1):(idx+1)*(R+1)];need(f[0]==0,'task proof');part,_=task.inspect(t,o,f[1:],sc);proofs[i,j,rev]=(t,o,part,f[1:])
    req=[];answers=[];stats=collections.Counter();summary=[]
    for i,rows in groups.items():
        for (j,t,oa),(k,_,ob) in itertools.product(rows,repeat=2):
            n=len(t);a,b=program(n,i,j,k)
            if i==42 and j==0 and k==1:
                b[2]=(1,0,0) # XOR x*x, one exact correlated result, conservative product has two.
            if i==43 and j==0 and k==1:
                # min(0, {1,2}) resolves to zero without recovering the ambiguous operand.
                b[3]=(1,0,1)
            base=None
            for rev in (0,1):
                tt,oo,pa,fa=proofs[i,j,rev];_,ot,pb,fb=proofs[i,k,rev];aa=[(op,n-1-x if not op else x,y) for op,x,y in a] if rev else a
                r=task.encode(tt,oo)+fa+task.encode(tt,ot)+fb+bytes(v for s in aa+b for v in s)
                ans,sets=expected(tt,oo,ot,pa,pb,aa,b,None if rev else stats)
                need(len(r)==IN and len(ans)==OUT,'layout');req.append(r);answers.append(b'\0'+ans)
                if rev:
                    # Class coordinates may permute, so compare semantic values and transport candidate sets.
                    orig_bp=dense(proofs[i,k,0][2]);new_bp=dense(pb);mapping={orig_bp[x]:new_bp[n-1-x] for x in range(n)}
                    need(ans[2]==base[0][2],'relabel global status')
                    for h,(f,g) in enumerate(zip(base[1],sets)):
                        need({mapping[x] for x in f}==g,'relabel candidate sets')
                        off=196+8*h;need(ans[off+4:off+8]==base[0][off+4:off+8],'relabel readout')
                    for h in range(S):
                        off=tr.OUT+16*h; u=struct.unpack_from('<I',base[0],off)[0];v=struct.unpack_from('<I',ans,off)[0]
                        need(sum(1<<mapping[x] for x in range(len(mapping)) if u&(1<<x))==v,'joint relabel')
                        need(ans[off+4:off+8]==base[0][off+4:off+8] and ans[off+9:off+16]==base[0][off+9:off+16],'recovery relabel')
                        if ans[off+7]==1:need(mapping[base[0][off+8]]==ans[off+8],'replay class relabel')
                    stats['relabel_transitions']+=1
                else:
                    base=(ans,sets);summary.append(f'{i} {j} {k} {n} {ans[0]} {ans[1]} {ans[2]} {hashlib.sha256(ans).hexdigest()}')
                    if i==42 and j==0 and k==1:
                        need(sets[2]=={0,1} and all(t[x][x]==0 for x in range(n)),'correlation control');stats['correlation_overapprox_controls']+=1;need(struct.unpack_from('<I',ans,tr.OUT+16*2)[0]==1 and ans[tr.OUT+16*2+4]==1,'joint XOR control');stats['joint_xor_controls']+=1
                    if i==43 and j==0 and k==1:
                        need(sets[1]=={1,2} and sets[3]=={0},'annihilation control');stats['annihilation_controls']+=1
    # Same imported node (even via distinct import instructions) must correlate;
    # distinct source nodes with identical abstract classes must NOT correlate.
    t,oa,pa,fa=proofs[42,0,0];_,ob,pb,fb=proofs[42,1,0]
    a,b=program(2,42,0,1);b[:6]=[(0,0,0),(0,0,0),(1,0,1),(0,1,0),(1,0,3),(1,2,2)]
    z,_=expected(t,oa,ob,pa,pb,a,b)
    need(struct.unpack_from('<I',z,tr.OUT+16*2)[0]==1,'repeated import alias')
    need(struct.unpack_from('<I',z,tr.OUT+16*4)[0]==3,'distinct nodes must not alias')
    need(z[tr.OUT+16*4+7]==1 and z[tr.OUT+16*4+8]==1,'source replay distinct nodes')
    req.append(task.encode(t,oa)+fa+task.encode(t,ob)+fb+bytes(v for s in a+b for v in s));answers.append(b'\0'+z)
    stats['alias_identity_controls']=3
    seed=req[0];o=2*(Q+R);bad=[]
    for off,val in ((0,0),(Q+2,255),(Q+1026,255),(Q+R,0),(Q+R+1,255),(Q+R+Q+2,255),(o,2),(o+1,255),(o+2,1),(o,1),(o+192,2),(o+193,255),(o+194,1),(o+192,1)):
        m=bytearray(seed);m[off]=val;need(m!=seed,'mutation no-op');bad.append(bytes(m))
    # Mismatched valid source/proof pair, not merely corrupted bytes.
    other=proofs[42,0,0];bad.append(seed[:Q+R]+task.encode(other[0],other[1])+other[3]+seed[o:]);need(bad[-1]!=seed,'source control')
    req.extend(bad);answers.extend([b'\1'+b'\xa5'*OUT]*len(bad));stats['negative_requests']=len(bad)
    p=subprocess.run([str(exe)],input=b''.join(req),capture_output=True,env=env,check=True,timeout=180)
    need(not p.stderr and len(p.stdout)==len(answers)*(OUT+1),'transition frame count')
    for i,a in enumerate(answers):need(p.stdout[i*(OUT+1):(i+1)*(OUT+1)]==a,f'transition mismatch {i}')
    return dict(stats),'\n'.join(summary)+'\n',hashlib.sha256(p.stdout).hexdigest()
