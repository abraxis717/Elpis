"""Compare binary engine to every already-qualified R6G frontier row."""
import struct,itertools,subprocess,hashlib
Q=140;R=9260
ST={'COMPLETE':1,'IMPOSSIBLE':2,'CAPACITY':3,'FUEL':4}
def request(i,n,cap,fuel,e,d):
    q=bytearray(struct.pack('<4sIII',b'PCG1',i,cap,min(fuel,2048))+bytes(124))
    for k,p in enumerate(itertools.combinations(range(n),2)):
        for off,ps in ((16,e),(78,d)):
            if p in ps:q[off+k//8]|=1<<(k%8)
    return bytes(q)
def cases(matrix,goal,sc,qo):
    rows=iter(matrix.splitlines())
    for i,k,cap,fuel,e,d in goal.cases(sc,qo):
        n=len(sc.table(i,qo));assert next(rows)==f'CASE {i} {k}';assert next(rows).startswith('ROOT ')
        nodes=[];r=next(rows).split()
        while r[0]=='NODE':
            j,pa,x,y=map(int,r[1:5]);assert j==len(nodes)
            nodes.append(bytes.fromhex(r[5]).ljust(32,b'\0')+struct.pack('<HBB',pa,x,y));r=next(rows).split()
        assert r[0]=='RESULT';status=ST[r[1]];count,used,expanded,pre,post,dup,best,ties,*_=map(int,r[2:]);assert used<=min(fuel,2048)
        expected=struct.pack('<11I',status,i,n,count,used,best,ties,expanded,pre,post,dup)+b''.join(nodes);assert len(expected)<=R
        yield request(i,n,cap,fuel,e,d),expected.ljust(R,b'\0'),(i,k)
    assert next(rows,None) is None

def verify(exe,matrix,goal,sc,qo,env=None):
    cases_=list(cases(matrix,goal,sc,qo));bad=[]
    q=cases_[0][0]
    for off,val in ((0,0),(4,39),(9,0),(13,0),(17,255),(79,255)):
        b=bytearray(q);b[off]=val;bad.append(bytes(b))
    b=bytearray(q);struct.pack_into('<I',b,12,2049);bad.append(bytes(b))
    b=bytearray(q);struct.pack_into('<I',b,8,257);bad.append(bytes(b))
    proc=subprocess.run([str(exe)],input=b''.join(x[0] for x in cases_)+b''.join(bad),capture_output=True,env=env,timeout=180,check=True)
    assert not proc.stderr,proc.stderr[-500:];assert len(proc.stdout)==(len(cases_)+len(bad))*(4+R)
    for j,(_,expected,key) in enumerate(cases_):
        off=j*(4+R);assert proc.stdout[off:off+4]==bytes(4) and proc.stdout[off+4:off+4+R]==expected,key
    for j in range(len(bad)):
        off=(j+len(cases_))*(4+R);assert proc.stdout[off:off+4]==b'\1\0\0\0' and proc.stdout[off+4:off+4+R]==b'\xa5'*R,j
    return len(cases_),len(bad),hashlib.sha256(proc.stdout).hexdigest()
