"""Independent set semantics, exact raw-value oracle and per-arm fuel accounting."""
import itertools, math, struct, subprocess
import cache_oracle as cache
import recovery_oracle as old
import transition_oracle as tr
S=tr.S; EOUT=cache.OUT; REC=24; OUT=EOUT+3*REC*S

def expected(t,oa,ob,pa,pb,a,b,stats=None):
    base,sets=cache.expected(t,oa,ob,pa,pb,a,b,stats)
    ap,bp=tr.dense(pa),tr.dense(pb); n=len(t); ar=tr.raw_eval(t,a); br=tr.raw_eval(t,b,ar)
    rel=[{bp[x] for x in range(n) if ap[x]==i} for i in range(len(set(ap)))]; product={(bp[x],bp[y]):bp[t[x][y]] for x,y in itertools.product(range(n),repeat=2)}
    obs=[{bp[x]:h[x] for x in range(n)} for h in ob]
    def cone(prog,i):
        seen=set();todo=[i]
        while todo:
            j=todo.pop()
            if j in seen:continue
            seen.add(j);op,x,y=prog[j]
            if op:todo.extend((x,y))
        return seen
    ac=[cone(a,i) for i in range(S)]; bc=[cone(b,i) for i in range(S)]
    leaves=[sorted({b[j][1] for j in c if not b[j][0]}) for c in bc]; src=[set().union(*(ac[j] for j in ls)) for ls in leaves]
    def reads(f):
        r=[]
        for h in obs:
            vals={h[j] for j in f};r.extend((int(len(vals)==1),next(iter(vals)) if len(vals)==1 else 0))
        return r
    def eval_node(i,assignment,memo):
        if i not in memo:
            op,x,y=b[i];memo[i]=product[eval_node(x,assignment,memo),eval_node(y,assignment,memo)] if op else assignment[x]
        return memo[i]
    def bits(f):return sum(1<<j for j in f)
    out=bytearray(base)
    for arm,budget in enumerate((32,64,128)):
        ca=set();cb=set();fuel=budget;masks=[];prefix=f'fb{arm}_';known=0
        def domain(j):return {bp[ar[j]]} if j in ca else rel[ap[ar[j]]]
        def previous(j):return {bp[br[j]]} if j in cb else masks[j]
        for i,(op,x,y) in enumerate(b):
            js=work=steps=rs=cost=pairs=0
            if op:
                l,r=previous(x),previous(y);pairs=len(l)*len(r);f={product[u,v] for u in l for v in r}
            else:f=set(domain(x))
            if op and len(f)>1:
                choices=[sorted(domain(j)) for j in leaves[i]];total=math.prod(map(len,choices))
                if total>128:js=2
                else:
                    js=1;work=total;steps=total*len(bc[i]);f&={eval_node(i,dict(zip(leaves[i],v)),{}) for v in itertools.product(*choices)}
            tr.need(bp[br[i]] in f and f<=sets[i],'unsound forward mask');before=set(f);rd=reads(f)
            if not (rd[0] and rd[2]):
                ma=src[i]-ca;mb=bc[i]-cb;missing=len(ma)+len(mb)
                if missing>32:rs=2
                elif missing>fuel:rs=3
                else:
                    rs=1;cost=missing;fuel-=cost;ca.update(ma);cb.update(mb);f={bp[br[i]]};rd=reads(f)
            masks.append(f);tr.need(fuel==budget-len(ca)-len(cb) and fuel>=0,'fuel conservation')
            for h in range(2):tr.need(not rd[2*h] or rd[2*h+1]==ob[h][br[i]],'unsound feedback observation')
            known+=rd[0]+rd[2]
            if stats is not None:
                for key,val in {'joint_assignments':work,'joint_steps':steps,'pair_products':pairs,'joint_enumerated':js==1,'joint_limited':js==2,'source_nodes':cost,'replay_success':rs==1,'query_denial':rs==2,'fuel_denial':rs==3,'known_without_replay':sum(reads(before)[::2]),'narrowed_vs_r7c':before!=sets[i]}.items():stats[prefix+key]+=val
            out.extend(struct.pack('<IIBBBBBHB4BI',bits(before),bits(f),js,work,rs,cost,fuel,pairs,0,*rd,steps))
        if stats is not None:
            stats[prefix+'known']+=known;stats[prefix+'refused']+=2*S-known;stats[prefix+'max_program_work']=max(stats[prefix+'max_program_work'],budget-fuel)
    if stats is not None:
        stats['baseline_joint_steps']+=sum(struct.unpack_from('<H',base,tr.OUT+16*i+5)[0]*len(bc[i]) for i in range(S))
        stats['baseline_pair_products']+=sum(len(sets[x])*len(sets[y]) for op,x,y in b if op)
    return bytes(out),sets

def run(exe,compiler,task,sc,qo,env=None):
    prev=old.expected;size=old.OUT;subrun=subprocess.run;input_data=None;pending=None;relabels=0
    def checked(t,oa,ob,pa,pb,a,b,stats=None):
        nonlocal pending,relabels
        ans,sets=expected(t,oa,ob,pa,pb,a,b,stats)
        if stats is not None:pending=(ans,tr.dense(pb),stats)
        elif pending is not None:
            prevans,prevbp,st=pending;newbp=tr.dense(pb);mapping={prevbp[x]:newbp[len(t)-1-x] for x in range(len(t))}
            for i in range(3*S):
                off=EOUT+i*REC
                for d in (0,4):
                    m=struct.unpack_from('<I',prevans,off+d)[0];r=struct.unpack_from('<I',ans,off+d)[0]
                    tr.need(sum(1<<mapping[j] for j in mapping if m&(1<<j))==r,'feedback relabel mask')
                tr.need(prevans[off+8:off+REC]==ans[off+8:off+REC],'feedback relabel work/readout')
            pending=None;relabels+=1;st['feedback_relabels']+=1
        return ans,sets
    def capture(args,*a,**kw):
        nonlocal input_data
        if list(map(str,args))==[str(exe)]:input_data=kw['input']
        return subrun(args,*a,**kw)
    try:
        old.expected=checked;old.OUT=OUT;subprocess.run=capture
        result=old.run(exe,compiler,task,sc,qo,env)
    finally:old.expected=prev;old.OUT=size;subprocess.run=subrun
    tr.need(relabels==2507 and input_data is not None,'feedback workload')
    bench=subrun([str(exe),'--bench'],input=input_data[:2*2507*tr.IN],capture_output=True,env=env,check=True,timeout=180)
    line=bench.stdout.decode().strip();tr.need(not bench.stderr and line.startswith('BENCH_CASES=5014 REPS=4 '),'benchmark result')
    return (*result,line)
