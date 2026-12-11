"""Independent congruence oracle: partitions, subgroups, subspaces and interval cuts.
Certificate replay uses explicit equivalence classes, not the C union-find.
"""
import itertools as it
from collections import Counter

def require(ok,msg):
    if not ok: raise ValueError(msg)

def table(i,parent):
    if i<28:return parent.table(i)
    n,kind={28:(8,'cyc'),29:(16,'cyc'),30:(32,'cyc'),31:(8,'xor'),32:(16,'xor'),33:(8,'meet'),34:(16,'meet'),35:(8,'left'),36:(6,'left'),37:(32,'cyc'),38:(6,'other')}[i]
    f={'cyc':lambda a,b:(a+b)%n,'xor':lambda a,b:a^b,'meet':min,'left':lambda a,b:a,'other':lambda a,b:(a*a+3*b+a*b+1)%n}[kind]
    return tuple(tuple(f(a,b) for b in range(n)) for a in range(n))

def normalize(p):
    return tuple(p.index(x) for x in p)

def partitions(n):
    def rec(p):
        if len(p)==n:yield normalize(p);return
        for x in range(max(p,default=-1)+2):yield from rec(p+(x,))
    yield from rec(())

def quotient(t,p):
    n=len(t);reps=sorted(set(p));lab={x:i for i,x in enumerate(reps)}
    q=tuple(tuple(lab[p[t[a][b]]] for b in reps) for a in reps)
    return q if all(lab[p[t[a][b]]]==q[lab[p[a]]][lab[p[b]]] for a,b in it.product(range(n),repeat=2)) else None

def closure(t,p,seeds):
    """Fixed-point on explicit partition labels, rescans whole binary table."""
    n=len(t);p=list(p)
    def merge(a,b):
        x,y=sorted((p[a],p[b]))
        if x==y:return False
        for k in range(n):
            if p[k]==y:p[k]=x
        return True
    for a,b in seeds:merge(a,b)
    while True:
        changed=False
        for a,b in it.product(range(n),repeat=2):changed|=merge(t[a][b],t[p[a]][p[b]])
        if not changed:return tuple(p)

def expected(t,i):
    n=len(t)
    if n<=6:return {p for p in partitions(n) if quotient(t,p) is not None}
    if i in (28,29,30,37):return {tuple(x%d for x in range(n)) for d in range(1,n+1) if n%d==0}
    if i in (31,32):
        ans=set()
        for bits in range(1,1<<n,2):
            h=[x for x in range(n) if bits>>x&1]
            if all(bits>>(a^b)&1 for a,b in it.product(h,repeat=2)):
                ans.add(tuple(min(x^y for y in h) for x in range(n)))
        return ans
    if i==33:return {tuple(max([0]+[k for k in range(1,x+1) if mask>>(k-1)&1]) for x in range(n)) for mask in range(1<<(n-1))}
    return None

def replay(t,p,seeds,steps):
    n=len(t);parts=[{x} for x in range(n)]
    require(len(steps)<n,'certificate size')
    for i,(u,v,r,k,x) in enumerate(steps):
        require(0<=u<n and 0<=v<n,'edge coordinate')
        if r==0:require(0<=k<len(seeds) and x==0 and (u,v)==seeds[k],'seed derivation')
        else:
            require(r in (1,2) and 0<=k<i and 0<=x<n,'translation reference')
            a,b=steps[k][:2];require((u,v)==((t[a][x],t[b][x]) if r==1 else (t[x][a],t[x][b])),'translation derivation')
        a=next(g for g in parts if u in g);b=next(g for g in parts if v in g)
        require(a is not b,'redundant merge');a.update(b);parts.remove(b)
    got=tuple(min(next(g for g in parts if x in g)) for x in range(n))
    require(got==p and quotient(t,p) is not None and all(p[a]==p[b] for a,b in seeds),'certificate conclusion')

def verify(text,parent):
    lines=iter(text.splitlines());stats=Counter();large={};tot=[0]*4
    for i in range(39):
        t=table(i,parent);n=len(t);cap=128 if i in (34,35) else 256;fuel=1 if i==37 else 20000
        require(next(lines).split()==['FORM',str(i),str(n),str(cap),str(fuel),bytes(x for row in t for x in row).hex()],'form')
        nodes=[];line=next(lines).split()
        while line[0]=='NODE':
            _,ix,pa,a,b,p,k,q=line;ix,pa,a,b,k=map(int,(ix,pa,a,b,k));p=tuple(bytes.fromhex(p));q=bytes.fromhex(q)
            require(ix==len(nodes) and len(p)==n and all(0<=v<=j and p[v]==v for j,v in enumerate(p)) and p not in nodes,'node identity')
            if ix==0:require(pa==a==b==0 and p==tuple(range(n)),'root')
            else:require(pa<ix and 0<=a<b<n and nodes[pa][a]!=nodes[pa][b] and closure(t,nodes[pa],[(a,b)])==p,'node derivation')
            qt=quotient(t,p);require(qt is not None and len(qt)==k and bytes(x for row in qt for x in row)==q,'quotient')
            nodes.append(p);line=next(lines).split()
        tag,status,count,used,expanded=line;count,used,expanded=map(int,(count,used,expanded));require(tag=='ENUM' and count==len(nodes) and count<=cap and used<=fuel,'limits')
        want=expected(t,i)
        if status=='COMPLETE':
            require(want is not None and set(nodes)==want and expanded==count,'complete congruence set')
            require(used==sum(p[a]!=p[b] for p in nodes for a,b in it.combinations(range(n),2)),'complete work count')
        else:
            # Independently reconstruct the exact bounded BFS prefix, including the first denied attempt.
            q=[tuple(range(n))];uc=ex=0;why='COMPLETE'
            for p in q:
                stop=False
                for a,b in it.combinations(range(n),2):
                    if p[a]==p[b]:continue
                    if uc==fuel:why='FUEL';stop=True;break
                    v=closure(t,p,[(a,b)]);uc+=1
                    if v in q:continue
                    if len(q)==cap:why='CAPACITY';stop=True;break
                    q.append(v)
                if stop:break
                ex+=1
            require(q==nodes and (why,uc,ex)==(status,used,expanded),'bounded prefix')
            require(want is None or set(nodes)<want,'proper incomplete subset')
        require(status==('CAPACITY' if i in (34,35) else 'FUEL' if i==37 else 'COMPLETE'),'expected termination')
        for j in range(4):
            line=next(lines).split();seeds=[[],[(0,1)],[(0,n//2)],[(0,1),(0,n//2)]][j]
            require(line[:3]==['PROBE',str(j),str(len(seeds))],'probe id');p=tuple(bytes.fromhex(line[3]));steps=[tuple(map(int,x.split(','))) for x in line[5:]]
            require(int(line[4])==len(steps) and closure(t,tuple(range(n)),seeds)==p,'least closure')
            replay(t,p,seeds,steps);stats['exported_certificates']+=1
            if steps:
                bad=steps[:];bad[0]=(*bad[0][:2],3,*bad[0][3:])
                for invalid in (bad,steps[:-1]):
                    try:replay(t,p,seeds,invalid)
                    except ValueError:stats['oracle_corrupt_rejections']+=1
                    else:raise ValueError('bad certificate accepted')
        line=next(lines).split();require(line[0]=='WORK','work');work=list(map(int,line[1:]));require(len(work)==4 and work[0]==used+4 and work[2]==2*n*work[1] and work[3]==2*(used+3),'work accounting')
        tot=[x+y for x,y in zip(tot,work)];stats[status.lower()+'_forms']+=1;stats['nodes']+=count;stats['node_lineages']+=count-1
        if i<28:stats['historical_nodes']+=count
        else:large[str(i)]={'n':n,'status':status,'nodes':count,'closure_calls':used}
    require(next(lines).split()==['TOTAL',*map(str,tot)] and next(lines,None) is None,'total or trailing rows')
    require(stats['historical_nodes']==114,'R6A congruence regression')
    return dict(stats,closure_calls=tot[0],successful_merges=tot[1],translation_attempts=tot[2],native_corrupt_rejections=tot[3],large=large)
