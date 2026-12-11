"""Independent PCO1 verification, including both fresh PGB1 digests."""
import hashlib,struct
RAW=2566; RECORD=2820; OLD=2525; RES=(4096,8192,524288,131072,128)
def h(domain,data):return hashlib.sha256(domain.encode()+data).digest()
def require(ok,msg):
    if not ok:raise ValueError(msg)
def verify_one(raw,record,want,cp,sc,qo,expected=None):
    require(len(raw)==RAW and len(record)==RECORD and record[:4]==b'PCO1','shape')
    if expected is not None:require(record[2788:]==expected,'trusted commitment')
    require(h('elpis.platonic.executor.record.v1',record[:2788])==record[2788:],'record commitment')
    require(record[148:180]==h('elpis.platonic.executor.task.v1',raw),'full task commitment')
    require(record[180:200]==struct.pack('<5I',*RES),'reservation')
    require(record[116:148]==h('elpis.platonic.goal.source.v1',raw[:1029]),'source commitment')
    require(b'\0'+record[264:544]+record[544:2788]==want,'historical exact mathematical result')
    closures=0
    for i in range(2):
        q=record[264+140*i:404+140*i];r=cp.frontier(q,sc,qo);closures+=struct.unpack_from('<I',r,16)[0]
        b=b'PGB1'+record[4:148]+q+r
        require(h('elpis.platonic.goal.record.v1',b)==record[200+32*i:232+32*i],'objective commitment')
    rows=[record[544+708+i*24:544+708+(i+1)*24] for i in range(64)]
    return closures,sum(r[9] for r in rows),sum(struct.unpack_from('<I',r,20)[0] for r in rows),sum(struct.unpack_from('<H',r,13)[0] for r in rows),sum(r[11] for r in rows)
def verify(inputs,records,want,cp,sc,qo):
    require(len(inputs)==321*RAW and len(records)==321*(1+RECORD) and len(want)==321*OLD,'stream shape')
    scope=None;totals=[0]*5;legacy=[];saved=None
    for i in range(321):
        q=inputs[i*RAW:(i+1)*RAW];row=records[i*(1+RECORD):(i+1)*(1+RECORD)];w=want[i*OLD:(i+1)*OLD]
        if i>=312:
            require(row==b'\1'+b'\xa5'*RECORD and w[0]==1,'malformed output');legacy.append(w);continue
        require(row[0]==0,'native call failed');r=row[1:]
        if scope is None:scope=r[4:116];saved=(q,r,w)
        require(r[4:116]==scope,'scope drift')
        counts=verify_one(q,r,w,cp,sc,qo)
        require(all(a<=b for a,b in zip(counts,RES)),'work bound')
        for j,c in enumerate(counts):totals[j]+=c
        legacy.append(b'\0'+r[264:2788])
    require(b''.join(legacy)==want,'legacy frame mismatch')
    q,r,w=saved;neg=0
    for off in (0,4,36,116,148,180,200,264,544,2787,2788,2819):
        bad=bytearray(r);bad[off]^=1
        try:verify_one(q,bad,w,cp,sc,qo,r[2788:])
        except ValueError:neg+=1
        else:raise ValueError('tamper accepted')
    for off in (116,148,180,200,264,544,2787):
        bad=bytearray(r);bad[off]^=1;bad[2788:]=h('elpis.platonic.executor.record.v1',bad[:2788])
        try:verify_one(q,bad,w,cp,sc,qo)
        except ValueError:neg+=1
        else:raise ValueError('rehashed semantic tamper accepted')
    return hashlib.sha256(records).hexdigest(),totals,neg
