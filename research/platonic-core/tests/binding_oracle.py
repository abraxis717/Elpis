import hashlib,struct
SD=b'elpis.platonic.goal.source.v1';RD=b'elpis.platonic.goal.record.v1'
def source(id,sc,qo):
    t=sc.table(id,qo);n=len(t);return (struct.pack('<IB',id,n)+bytes(x for row in t for x in row)).ljust(1029,b'\0')
def vector(line,q,r,sc,qo):
    prefix='VECTOR HEADER=';assert line.startswith(prefix)
    a,b=line[len(prefix):].split(' DIGEST=');h=bytes.fromhex(a);d=bytes.fromhex(b)
    assert len(h)==148 and len(d)==32 and h[:4]==b'PGB1'
    assert any(h[4:36]) and h[116:148]==hashlib.sha256(SD+source(struct.unpack_from('<I',q,4)[0],sc,qo)).digest()
    assert d==hashlib.sha256(RD+h+q+r).digest()
    return d.hex()
def synthetic(out,exe,sc,qo,env):
    import subprocess
    lines=out.splitlines();assert len(lines)==41 and lines[-1]=='PC_R6H1_SYNTHETIC_BINDING=PASS'
    for i,line in enumerate(lines[1:40]):
        tag,id,v=line.split();assert tag=='SOURCE' and int(id)==i and bytes.fromhex(v)==hashlib.sha256(SD+source(i,sc,qo)).digest()
    q=struct.pack('<4sIII',b'PCG1',0,16,64)+bytes(124)
    p=subprocess.run([str(exe)],input=q,capture_output=True,env=env,check=True,timeout=30);assert not p.stderr and len(p.stdout)==9264 and p.stdout[:4]==bytes(4)
    return vector(lines[0],q,p.stdout[4:],sc,qo)
