"""Independent context distinguishability oracle using reverse graph BFS, not partition refinement."""
import collections, itertools, hashlib, subprocess, struct
N=32; Q=1089; R=2114; DP=34; ACT=530; QT=1026; OBS=2050

def require(ok,msg):
    if not ok: raise ValueError(msg)

def cases(sc,qo):
    for i in range(39):
        t=sc.table(i,qo);n=len(t);z=(0,)*n;par=tuple(x%2 for x in range(n));row=tuple(t[x][n//2] for x in range(n));col=tuple(t[n//2][x] for x in range(n))
        tasks=[(z,z),(tuple(range(n)),z),(par,z),(tuple(int(x==0) for x in range(n)),z),(tuple(x//2 for x in range(n)),z),(row,z),(par,row),(row,col)]
        for j,o in enumerate(tasks):yield i,j,t,o
    # Standalone controls outside the owner's fixed catalogue: long unary contexts.
    for i,n,right in ((39,8,False),(40,32,False),(41,32,True)):
        t=tuple(tuple(max(0,(b if right else a)-1) for b in range(n)) for a in range(n))
        yield i,0,t,(tuple(int(x==0) for x in range(n)),(0,)*n)

def encode(t,o):
    n=len(t);return bytes([n])+bytes(v for row in t for v in row).ljust(1024,b'\0')+b''.join(bytes(x).ljust(32,b'\0') for x in o)

def translate(t,a,k):
    n=len(t);return t[a][k] if k<n else t[k-n][a]

def reference(t,o):
    n=len(t);pairs=list(itertools.combinations(range(n),2));rev={p:[] for p in pairs};d={p:255 for p in pairs};q=collections.deque()
    for a,b in pairs:
        if any(h[a]!=h[b] for h in o):d[a,b]=0;q.append((a,b))
        for k in range(2*n):
            x,y=sorted((translate(t,a,k),translate(t,b,k)))
            if x!=y:rev[x,y].append((a,b))
    while q:
        p=q.popleft()
        for x in rev[p]:
            if d[x]==255:d[x]=d[p]+1;q.append(x)
    p=tuple(min([a]+[b for b in range(a) if d[b,a]==255]) for a in range(n))
    return p,d

def inspect(t,o,r,sc):
    n=len(t);p,d=reference(t,o);k=len(set(p));reps=sorted(set(p));dense={a:i for i,a in enumerate(reps)}
    require(len(r)==R and r[0]==k and r[1]==max([0]+[v for v in d.values() if v!=255]),'count or depth')
    require(r[2:34]==bytes(p).ljust(32,b'\0'),'partition')
    require(r[DP:ACT]==bytes(d.values()).ljust(496,b'\xff'),'minimum context distances')
    for j,((a,b),dist) in enumerate(d.items()):
        c=r[ACT+j]
        if dist in (0,255):require(c==255,'non-witness action')
        else:
            require(c<2*n,'action range');x,y=sorted((translate(t,a,c),translate(t,b,c)))
            require(x!=y and d[x,y]==dist-1,'witness descent')
    pair_index={p:j for j,p in enumerate(d)}
    for pair,dist in d.items():
        if not 0<dist<255:continue
        x,y=pair
        for _ in range(dist):
            c=r[ACT+pair_index[tuple(sorted((x,y)))]];x,y=translate(t,x,c),translate(t,y,c)
        require(any(h[x]!=h[y] for h in o),'context witness replay')
    require(r[ACT+len(d):QT]==b'\xff'*(496-len(d)),'action padding')
    qt=sc.quotient(t,p);require(qt is not None,'not a congruence')
    require(r[QT:OBS]==bytes(v for row in qt for v in row).ljust(1024,b'\0'),'quotient operation')
    require(r[OBS:]==b''.join(bytes(h[a] for a in reps).ljust(32,b'\0') for h in o),'factored observations')
    for a,b in itertools.product(range(n),repeat=2):require(dense[p[t[a][b]]]==qt[dense[p[a]]][dense[p[b]]],'homomorphism')
    # independent exhaustive congruences for small carriers, rather than only graph oracle
    if n<=6:
        eligible=[v for v in sc.partitions(n) if sc.quotient(t,v) is not None and all(v[a]!=v[b] or all(h[a]==h[b] for h in o) for a,b in d)]
        require(p in eligible and all(all(v[a]!=v[b] or p[a]==p[b] for a,b in d) for v in eligible),'greatest congruence')
    return p,d

def rename(t,o):
    n=len(t);f=tuple(reversed(range(n)));return tuple(tuple(f[t[f[a]][f[b]]] for b in range(n)) for a in range(n)),tuple(tuple(h[f[a]] for a in range(n)) for h in o)

def run(exe,sc,qo,cp,goal,env=None):
    cs=list(cases(sc,qo));qs=[encode(t,o) for _,_,t,o in cs];rel=[rename(t,o) for _,_,t,o in cs]
    bad=[]
    for off,val in ((0,0),(0,33),(1,32),(17,255),(1029,1),(1061,1)):
        b=bytearray(qs[0]);b[off]=val;bad.append(bytes(b))
    proc=subprocess.run([str(exe)],input=b''.join(qs+[encode(*x) for x in rel]+bad),capture_output=True,env=env,timeout=120,check=True)
    require(not proc.stderr and len(proc.stdout)==(2*len(cs)+len(bad))*(R+1),'native output')
    rr=[proc.stdout[i:i+R+1] for i in range(0,len(proc.stdout),R+1)]
    stats=collections.Counter();owner=[];summary=[];ps={}
    for j,(i,k,t,o) in enumerate(cs):
        r=rr[j];require(r[0]==0,'native rc');p,d=inspect(t,o,r[1:],sc);n=len(t);m=len(set(p));raw=len(set(zip(*o)))
        a,b=rel[j];r2=rr[j+len(cs)];require(r2[0]==0,'relabel rc');p2,d2=inspect(a,b,r2[1:],sc)
        require(all(d[x,y]==d2[n-1-y,n-1-x] for x,y in d),'relabel distances')
        stats['cases']+=1;stats['relabels']+=1;stats['source_elements']+=n;stats['quotient_elements']+=m;stats['raw_classes']+=raw;stats['proper']+=int(m<n);stats['nontrivial_proper']+=int(1<m<n);stats['raw_unsound']+=int(raw<m);stats['latent_distinctions']+=sum(0<v<255 for v in d.values());stats['equivalent_pairs']+=sum(v==255 for v in d.values());stats['direct_distinctions']+=sum(v==0 for v in d.values());stats['max_context_depth']=max(stats['max_context_depth'],r[2]);stats['exhaustive_cases']+=int(n<=6);stats['source_table_entries']+=n*n;stats['quotient_table_entries']+=m*m
        ps[i,k]=p
        # Task 6 is the intersection of task 2 and task 5.
        if k==6:
            require(all((p[x]==p[y])==(ps[i,2][x]==ps[i,2][y] and ps[i,5][x]==ps[i,5][y]) for x,y in d),'combined observation intersection');stats['intersection_checks']+=1
        # Stage derived equalities and ORIGINAL observation inequalities; not all derived inequalities.
        used=0
        if i<39:
            e={pair for pair,v in d.items() if v==255};dist={pair for pair,v in d.items() if v==0}
            q=goal.request(i,n,1,2048,e,dist);expected=cp.frontier(q,sc,qo)
            status,_,_,count,used,best,ties,*_=struct.unpack_from('<11I',expected)
            require((status,count,best,ties)==(1,1,m,1) and expected[44:44+n]==bytes(p),'owner replay contract');owner.append(q+expected);stats['owner_closures']+=used;stats['owner_cases']+=1
        else:
            require(m==n and raw==2 and r[2]==n-2,'deep distinguishing context');stats['deep_fixtures']+=1
        # Run source and quotient through the same deterministic mixed context words.
        reps=sorted(set(p));lab={a:j for j,a in enumerate(reps)};proj=[lab[a] for a in p];qt=sc.quotient(t,p)
        for a in range(n):
            x=a;y=proj[a]
            for step in range(32):
                b=(7*step+3*a+5*k)%n
                if step%2:x=t[b][x];y=qt[proj[b]][y]
                else:x=t[x][b];y=qt[y][proj[b]]
                require(proj[x]==y and all(h[x]==h[reps[y]] for h in o),'context execution mismatch');stats['context_steps']+=1
        summary.append(f'{i} {k} {n} {raw} {m} {r[2]} {used} {bytes(p).hex()}')
    for r in rr[2*len(cs):]:require(r==b'\1'+b'\xa5'*R,'invalid request changed output');stats['negative_requests']+=1
    # Forged but in-range certificate, quotient, partition and observation controls.
    candidates=[(j,k) for j,(_,_,t,o) in enumerate(cs) for k,v in enumerate(reference(t,o)[1].values()) if 0<v<255]
    require(candidates,'no latent witness fixture');j,k=candidates[0]
    for off in (2,DP+k,ACT+k,QT,OBS):
        b=bytearray(rr[j][1:]);b[off]^=128
        try:inspect(cs[j][2],cs[j][3],bytes(b),sc)
        except ValueError:stats['negative_certificates']+=1
        else:raise ValueError('accepted corrupted certificate')
    return stats, '\n'.join(summary)+'\n', b''.join(owner), hashlib.sha256(proc.stdout).hexdigest()
