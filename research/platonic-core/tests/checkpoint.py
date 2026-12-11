"""PCX1 offline historical catalogue codec; never installs old owner state."""
import hashlib,itertools,struct
from binding_oracle import SD,RD,source
MAGIC=b'PCX1'; ROW=9588; HEADER=28; MAX=64
PIN=bytes.fromhex('182064efd19c00eb79e3698d0c16583d532bb11a')
DOMAIN=b'elpis.platonic.checkpoint.v1'
def need(ok,msg):
    if not ok: raise ValueError(msg)
def digest(data):return hashlib.sha256(DOMAIN+data).digest()
def encode(rows):
    need(0<len(rows)<=MAX,'count');need(all(len(r)==ROW for r in rows),'row length')
    return MAGIC+struct.pack('<I',len(rows))+PIN+b''.join(rows)
def frontier(q,sc,qo):
    need(len(q)==140 and q[:4]==b'PCG1','request magic')
    i,cap,fuel=struct.unpack_from('<III',q,4);need(i<39 and 1<=cap<=256 and 1<=fuel<=2048,'request bounds')
    t=sc.table(i,qo);n=len(t);pairs=list(itertools.combinations(range(n),2))
    e=[];d=[]
    for k in range(496):
        a=(q[16+k//8]>>(k%8))&1;b=(q[78+k//8]>>(k%8))&1
        if k>=len(pairs):need(not(a or b),'request padding');continue
        if a:e.append(pairs[k])
        if b:d.append(pairs[k])
    root=sc.closure(t,tuple(range(n)),e)
    def conflict(p):return any(p[x]==p[y] for x,y in d)
    nodes=[];used=1;expanded=pre=post=dup=0;status=1
    if conflict(root):status=2
    else:
        nodes=[(root,0,0,0)];seen={root};stop=False
        for ix,(p,_,_,_) in enumerate(nodes):
            for x,y in itertools.combinations(sorted(set(p)),2):
                if any({p[a],p[b]}=={x,y} for a,b in d):pre+=1;continue
                if used==fuel:status=4;stop=True;break
                z=sc.closure(t,p,[(x,y)]);used+=1
                if conflict(z):post+=1;continue
                if z in seen:dup+=1;continue
                if len(nodes)==cap:status=3;stop=True;break
                nodes.append((z,ix,x,y));seen.add(z)
            if stop:break
            expanded+=1
    best=min((len(set(p)) for p,*_ in nodes),default=0)
    ties=sum(len(set(p))==best for p,*_ in nodes)
    return (struct.pack('<11I',status,i,n,len(nodes),used,best,ties,expanded,pre,post,dup)+b''.join(bytes(p).ljust(32,b'\0')+struct.pack('<HBB',pa,x,y) for p,pa,x,y in nodes)).ljust(9260,b'\0')
def verify(data,expected,sc,qo,replay=frontier):
    need(len(expected)==32 and digest(data)==expected,'trusted commitment')
    need(HEADER<=len(data)<=HEADER+MAX*ROW and data[:4]==MAGIC and data[8:28]==PIN,'header')
    count=struct.unpack_from('<I',data,4)[0];need(1<=count<=MAX and len(data)==HEADER+count*ROW,'count/length')
    rows=[data[HEADER+j*ROW:HEADER+(j+1)*ROW] for j in range(count)];seen=set();scope=rows[0][12:124]
    need(any(scope[:32]),'empty scope')
    for j,row in enumerate(rows,1):
        b=row[8:];q=b[148:288];i=struct.unpack_from('<I',q,4)[0]
        need(struct.unpack_from('<Q',row)[0]==j,'generation');need(b[:4]==b'PGB1' and b[4:116]==scope,'record scope')
        need(i<39 and b[116:148]==hashlib.sha256(SD+source(i,sc,qo)).digest(),'source commitment')
        d=b[9548:];need(d==hashlib.sha256(RD+b[:9548]).digest(),'record commitment');need(d not in seen,'duplicate');seen.add(d)
    for row in rows:
        b=row[8:];need(replay(b[148:288],sc,qo)==b[288:9548],'mathematical replay')
    return rows

def negative_controls(data,anchor,sc,qo):
    def rejected(b,d):
        try:verify(b,d,sc,qo)
        except ValueError:return
        raise AssertionError('forgery accepted')
    def flip(off,rehash=True,record=False):
        b=bytearray(data);b[off]^=1
        if record:
            j=(off-HEADER)//ROW;s=HEADER+j*ROW+8;b[s+9548:s+9580]=hashlib.sha256(RD+b[s:s+9548]).digest()
        b=bytes(b);rejected(b,digest(b) if rehash else anchor)
    rejected(data,bytes(32));rejected(data[:-1],digest(data[:-1]));rejected(data+b'\0',digest(data+b'\0'))
    flip(0);flip(4);flip(8);flip(HEADER);flip(HEADER+8+4,record=True);flip(HEADER+8+116,record=True);flip(HEADER+8+288,record=True);flip(HEADER+8+9548);flip(HEADER+8+288,False)
    # Duplicate a historical record and reorder records without relabelling generation.
    # Reordering mathematically valid records is NOT intrinsically refutable with a new trusted hash.
    b=bytearray(data);a=HEADER+ROW;b[a+8:a+ROW]=b[HEADER+8:HEADER+ROW];rejected(bytes(b),digest(b))
    b=data[:HEADER]+data[HEADER+ROW:HEADER+2*ROW]+data[HEADER:HEADER+ROW]+data[HEADER+2*ROW:];rejected(b,digest(b))
    return 14
