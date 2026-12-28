from itertools import permutations, product
import sys
P=list(permutations(range(3)))
def then(a,b):
    return tuple(b[x] for x in a)
def inv(a):
    return tuple(a.index(x) for x in range(3))
for a,b,c in product(P,repeat=3):
    assert then(a,then(b,c))==then(then(a,b),c)
    assert then(a,inv(a))==P[0]==then(inv(a),a)
lines=open(sys.argv[1]).read().splitlines()
assert lines.pop()=='VERIFY=PASS'
h=len(lines)//2
assert lines[:h]==lines[h:]
actual=[s for s in lines[:h] if s.startswith(('WORD','TABLE'))]
expected=[]
for i,a in enumerate(P):
    for j,b in enumerate(P):
        expected.append('TABLE %d %d %d %d %d %d %d'%(i,j,P.index(then(a,b)),P.index(inv(a)),*a))
for n in range(9):
    for w in range(1<<n):
        p=P[0]
        for j in range(n):
            p=then(p,P[1 if w>>j&1 else 2])
        for s in range(3):
            expected.append('WORD %d %d %d %d %d'%(n,w,s,p[s],P.index(p)))
assert expected==actual
print('ORACLE=PASS triples=216 words=511 cases=1533 rebuilds=2')
