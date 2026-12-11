"""Independent set-based accounting and source execution oracle. Reuses pinned R7D fixtures."""
import struct
import recovery_oracle as old
import transition_oracle as tr
S=tr.S; DOUT=old.OUT; OUT=DOUT+4*8*S

def expected(t,oa,ob,pa,pb,a,b,stats=None):
    base,sets=original(t,oa,ob,pa,pb,a,b,stats)
    bp=tr.dense(pb); ar=tr.raw_eval(t,a); br=tr.raw_eval(t,b,ar)
    def cone(prog,i):
        seen=set();todo=[i]
        while todo:
            j=todo.pop()
            if j in seen:continue
            seen.add(j);op,x,y=prog[j]
            if op:todo.extend((x,y))
        return seen
    ac=[cone(a,i) for i in range(S)]; bc=[cone(b,i) for i in range(S)]
    src=[set().union(*(ac[b[j][1]] for j in c if not b[j][0])) for c in bc]
    obs=[{bp[x]:h[x] for x in range(len(t))} for h in ob]
    def read(m):
        r=[]
        for h in obs:
            v={h[j] for j in h if m&(1<<j)};r.extend((int(len(v)==1),next(iter(v)) if len(v)==1 else 0))
        return r
    out=bytearray(base)
    for arm,budget in enumerate((128,32,64,128)):
        ca=set();cb=set();fuel=budget;prefix=f'arm{arm}_';known=0
        for i in range(S):
            off=tr.OUT+16*i;m=struct.unpack_from('<I',base,off)[0];rd=read(m);status=cls=cost=0
            ma=src[i]-ca;mb=bc[i]-cb;missing=len(ma)+len(mb);full=len(src[i])+len(bc[i])
            if not(rd[0] and rd[2]):
                if (full if arm==0 else missing)>32:status=2
                elif missing>fuel:status=3
                else:
                    status=1;cost=missing;fuel-=cost;ca.update(ma);cb.update(mb);cls=bp[br[i]];rd=read(1<<cls)
            if arm==0:
                tr.need(status==base[off+7] and cls==base[off+8] and bytes(rd)==base[off+10:off+14],'cache parity')
            for h in range(2):tr.need(not rd[2*h] or rd[2*h+1]==ob[h][br[i]],'unsound cache')
            tr.need(fuel==budget-len(ca)-len(cb) and fuel>=0,'fuel conservation')
            known+=rd[0]+rd[2]
            if stats is not None:
                stats[prefix+'recovery_success']+=status==1;stats[prefix+'query_cap_denial']+=status==2;stats[prefix+'fuel_denial']+=status==3
                stats[prefix+'zero_cost_hits']+=status==1 and cost==0;stats[prefix+'cached_nodes_reused']+=full-cost if status==1 else 0
                stats[prefix+'evaluated_nodes']+=cost
            out.extend(bytes((status,cls,cost,fuel,*rd)))
        if stats is not None:
            stats[prefix+'known']+=known;stats[prefix+'refused']+=2*S-known;stats[prefix+'max_program_work']=max(stats[prefix+'max_program_work'],budget-fuel)
    return bytes(out),sets

original=old.expected

def run(exe,compiler,task,sc,qo,env=None):
    # The pinned fixture harness also checks old relabelling and malformed-frame controls.
    prev=old.expected;size=old.OUT
    try:
        old.expected=expected;old.OUT=OUT
        return old.run(exe,compiler,task,sc,qo,env)
    finally:old.expected=prev;old.OUT=size
