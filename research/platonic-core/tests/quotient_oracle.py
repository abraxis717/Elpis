"""Independent exhaustive partition oracle: relation masks, not restricted growth enumeration."""
import itertools as it
import hashlib

def table(a):
    if a>=12:return tuple(tuple(((a-12)>>(2*i+j))&1 for j in range(2)) for i in range(2))
    n=2 if a%6==5 else 4;k=a%6
    p=tuple(range(n)) if a<6 else ((1,0) if n==2 else (2,0,3,1))
    f=(lambda x,y:(x+y)%n,lambda x,y:x^y,min,max,lambda x,y:x,lambda x,y:(x+y)%n)[k]
    return tuple(tuple(p[f(p.index(i),p.index(j))] for j in range(n)) for i in range(n))

def code(x,m):return sum(v*m**i for i,v in enumerate(x))
def flat(t):return bytes(v for r in t for v in r).hex()
def partitions(n):
    pairs=list(it.combinations(range(n),2));out={}
    for bits in range(1<<len(pairs)):
        rel={(i,i) for i in range(n)}
        for k,(i,j) in enumerate(pairs):
            if bits>>k&1:rel.update(((i,j),(j,i)))
        if any((i,j) in rel and (j,k) in rel and (i,k) not in rel for i,j,k in it.product(range(n),repeat=3)):continue
        reps=[min(j for j in range(n) if (i,j) in rel) for i in range(n)]
        p=tuple(sorted(set(reps)).index(i) for i in reps);out[code(p,n)]=p
    return sorted(out.items())

def quotient(t,p):
    n=len(t);k=len(set(p));rep=[p.index(i) for i in range(k)]
    q=tuple(tuple(p[t[x][y]] for y in rep) for x in rep)
    if any(p[t[x][y]]!=q[p[x]][p[y]] for x,y in it.product(range(n),repeat=2)):return None
    return q

def canonical(t):
    n=len(t)
    # p maps new labels to old labels; enumerate all bijections.
    return min(flat(tuple(tuple(p.index(t[p[i]][p[j]]) for j in range(n)) for i in range(n))) for p in it.permutations(range(n)))

def homs(t,u):
    n,m=len(t),len(u)
    return sorted((code(f,m),f) for f in it.product(range(m),repeat=n) if all(f[t[i][j]]==u[f[i]][f[j]] for i,j in it.product(range(n),repeat=2)))

def verify(text):
    lines=iter(text.splitlines());ts=[table(a) for a in range(28)];total=[0]*7;found={};classes=set();per_form=[]
    def eq(s):
        actual=next(lines,None);assert actual==s,(s,actual)
    for a,t in enumerate(ts):
        n=len(t);eq(f'FORM {a} {n} {flat(t)}');maps=[homs(t,u) for u in ts];local=0
        for c,p in partitions(n):
            total[0]+=1;q=quotient(t,p)
            if q is None:eq(f'REJECT {a} {c}');continue
            k=len(q);can=canonical(q);eq(f'QUOT {a} {c} {k} {flat(q)} {can}');found[a,p]=(k,can);classes.add((k,can));local+=1
            total[1]+=1;total[2]+=int(1<k<n);total[6]+=1
            for b,u in enumerate(ts):
                ok=[];no=0;m=len(u)
                for z,f in maps[b]:
                    if any(p[i]==p[j] and f[i]!=f[j] for i,j in it.product(range(n),repeat=2)):no+=1;continue
                    g=tuple(f[p.index(i)] for i in range(k));assert all(g[q[i][j]]==u[g[i]][g[j]] for i,j in it.product(range(k),repeat=2));ok.append((z,code(g,m)))
                digest=hashlib.sha256(bytes(x for pair in ok for x in pair)).hexdigest();eq(f'FACTOR {a} {c} {b} {len(ok)} {no} {digest}');total[3]+=len(ok);total[4]+=no;total[5]+=1
        per_form.append(local)
    eq('TOTAL '+' '.join(map(str,total)));assert next(lines,None) is None
    # Transport every partition, including refutations, between the original and relabelled source.
    equiv=0
    for a in range(6):
        n=len(ts[a]);pi=(1,0) if n==2 else (2,0,3,1)
        for _,p in partitions(n):
            raw=[p[pi.index(i)] for i in range(n)];labels=list(dict.fromkeys(raw));moved=tuple(labels.index(x) for x in raw)
            assert found.get((a,p))==found.get((a+6,moved));equiv+=1
    assert per_form[:6]==[3,5,8,8,15,2] and per_form[:6]==per_form[6:12]
    return dict(partitions=total[0],congruences=total[1],proper_nontrivial=total[2],compatible_factors=total[3],incompatible_homs=total[4],factor_rows=total[5],projection_replays=total[6],isomorphism_classes=len(classes),relabel_partition_checks=equiv,per_form=per_form)
