"""Independent source evaluator and conservative cross-quotient set oracle."""
import collections, hashlib, itertools, random, struct, subprocess
S=64; Q=1089; R=2114; IN=2*(Q+R)+6*S; OUT=4+128+S+8*S

def need(ok,msg):
    if not ok: raise ValueError(msg)

def dense(p):
    r=sorted(set(p));return [r.index(x) for x in p]

def program(n,i,j,k):
    rng=random.Random(741000+i*100+j*10+k)
    a=[(0,x,0) for x in range(n)]+[(1,rng.randrange(x),rng.randrange(x)) for x in range(n,S)]
    # Import all first-stage carrier anchors and some computed states, then combine.
    b=[(0,x,0) for x in range(n)]+[(0,63-x,0) for x in range(8)]
    # Force same-operand products and branching, including correlated operand reuse.
    b.extend([(1,0,0),(1,1,1)] if n>=2 else [(1,0,0)])
    while len(b)<S:
        x=len(b);b.append((1,rng.randrange(x),rng.randrange(x)))
    return a,b

def raw_eval(t,a,b=None):
    raw=[]
    for op,x,y in a:raw.append((x if b is None else b[x]) if not op else t[raw[x]][raw[y]])
    return raw

def expected(t,oa,ob,pa,pb,a,b,stats=None):
    n=len(t);ap,bp=dense(pa),dense(pb);ka,kb=len(set(ap)),len(set(bp));ar=raw_eval(t,a);br=raw_eval(t,b,ar)
    rel=[{bp[x] for x in range(n) if ap[x]==c} for c in range(ka)]
    bad=[i for i,f in enumerate(rel) if len(f)>1];glob=not bad
    mask=lambda f:sum(1<<x for x in f)
    z=bytearray([ka,kb,int(glob),bad[0] if bad else 255]);z.extend(struct.pack('<32I',*([mask(f) for f in rel]+[0]*(32-ka))));z.extend(ap[x] for x in ar)
    # Derive a target product lookup from every source pair, checking consistency.
    product={}
    for x,y in itertools.product(range(n),repeat=2):
        key=(bp[x],bp[y]);v=bp[t[x][y]];need(key not in product or product[key]==v,'target operation inconsistent');product[key]=v
    readings=[{ob[h][x] for x in range(n) if bp[x]==c} for h in range(2) for c in range(kb)]
    need(all(len(v)==1 for v in readings),'observation not factored')
    sets=[]
    if stats is not None:
        stats['transitions']+=1;stats['global_compatible']+=glob;stats['global_incompatible']+=not glob
        stats['equivalent_partitions']+=all((ap[x]==ap[y])==(bp[x]==bp[y]) for x,y in itertools.combinations(range(n),2))
        stats['strict_coarsening']+=glob and ka>kb
        stats['strict_refinement']+=not glob and all(len({ap[x] for x in range(n) if bp[x]==c})==1 for c in range(kb))
        stats['incomparable']+=not glob and not all(len({ap[x] for x in range(n) if bp[x]==c})==1 for c in range(kb))
        stats['relation_fibers']+=ka;stats['ambiguous_fibers']+=len(bad)
        stats['global_homomorphism_checks']+=ka*ka if glob else 0
    for idx,(op,x,y) in enumerate(b):
        f=rel[ap[ar[x]]] if not op else {product[u,v] for u,v in itertools.product(sets[x],sets[y])};sets.append(f)
        need(bp[br[idx]] in f,'unsound candidate set');z.extend(struct.pack('<I',mask(f)))
        if stats is not None:
            stats['stage2_nodes']+=1;stats['singleton_nodes']+=len(f)==1;stats['ambiguous_nodes']+=len(f)>1
            if not op:
                stats['imports']+=1;stats['ambiguous_imports']+=len(f)>1;stats['local_imports_despite_global_refusal']+=not glob and len(f)==1
            else:
                stats['products']+=1;stats['ambiguity_eliminating_products']+=len(f)==1 and (len(sets[x])>1 or len(sets[y])>1)
                stats['reused_ambiguous_operands']+=x==y and len(sets[x])>1
        for h in range(2):
            v=set().union(*(readings[h*kb+c] for c in f));known=len(v)==1;val=next(iter(v)) if known else 0
            need(not known or val==ob[h][br[idx]],'unsound readout');z.extend((int(known),val))
            if stats is not None:
                stats['observation_known']+=known;stats['observation_refused']+=not known;stats['known_with_ambiguous_class']+=known and len(f)>1
    return bytes(z),sets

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
                    stats['relabel_transitions']+=1
                else:
                    base=(ans,sets);summary.append(f'{i} {j} {k} {n} {ans[0]} {ans[1]} {ans[2]} {hashlib.sha256(ans).hexdigest()}')
                    if i==42 and j==0 and k==1:
                        need(sets[2]=={0,1} and all(t[x][x]==0 for x in range(n)),'correlation control');stats['correlation_overapprox_controls']+=1
                    if i==43 and j==0 and k==1:
                        need(sets[1]=={1,2} and sets[3]=={0},'annihilation control');stats['annihilation_controls']+=1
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
