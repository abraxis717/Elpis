#!/usr/bin/env python3
"""Independent build from an extracted source tree; no historical path is needed."""
import collections, hashlib, json, os, pathlib, shutil, subprocess, sys
sys.dont_write_bytecode=True
HERE=pathlib.Path(__file__).resolve().parent
ENV={k:v for k,v in os.environ.items() if not k.startswith('GIT_') and k not in ('LD_PRELOAD','LD_LIBRARY_PATH','LD_AUDIT','RUSTFLAGS','CARGO_ENCODED_RUSTFLAGS','CPATH','C_INCLUDE_PATH','CPLUS_INCLUDE_PATH','LIBRARY_PATH','PYTHONPATH','PYTHONHOME','RUST_PATH')}
ENV.update(GIT_OPTIONAL_LOCKS='0',LC_ALL='C',UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1',ASAN_OPTIONS='halt_on_error=1:abort_on_error=1')
def sha(p):
    with pathlib.Path(p).open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def need(ok,msg):
    if not ok:raise RuntimeError(msg)
def cmd(args,cwd=HERE,inp=None,timeout=240):
    args=[str(a) for a in args]
    p=subprocess.run(args,cwd=cwd,env=ENV,input=inp,capture_output=True,timeout=timeout)
    if p.returncode:raise RuntimeError('command failed: '+repr(args)+'\n'+(p.stderr+p.stdout).decode(errors='replace')[-3500:])
    return p.stdout,p.stderr
def symbols(p):
    out,_=cmd(['nm','-g','--defined-only',p]);return sorted(l.split()[-1] for l in out.decode().splitlines() if len(l.split())==3 and l.split()[-2] in ('T','D','B','R','S','G','I','A'))
def main(out,emit=print):
    out=pathlib.Path(out).resolve();out.mkdir(parents=True,exist_ok=False)
    for tool in ('cc','clang','ar','nm','objcopy','rustc'):need(shutil.which(tool), 'missing tool '+tool)
    need(cmd(['rustc','--version'])[0].decode().strip()=='rustc 1.95.0 (59807616e 2026-04-14)','unqualified Rust compiler')
    plan=json.loads((HERE/'build_plan.json').read_text());exports=json.loads((HERE/'reference_symbols.json').read_text())
    for line in (HERE/'SHA256SUMS').read_text().splitlines():
        digest,name=line.split('  ',1);p=HERE/name;need(p.is_file() and not p.is_symlink() and sha(p)==digest,'source integrity '+name)
    sys.path.insert(0,str(HERE/'tests'))
    import task_oracle as task, scalable_oracle as sc, quotient_oracle as qo, checkpoint as cp, oracle as goal, orchestration_oracle as orch, executor_oracle as ex, mixed
    inputs,expected,stats,summary=orch.build(task,sc,qo,cp,goal)
    need(hashlib.sha256(expected).hexdigest()=='4454d0ff7a6abde85151cd98a05757f3ee164adb7812eab39aafb2531076da64','mathematical oracle mismatch')
    need(hashlib.sha256(summary.encode()).hexdigest()=='fd397d084c8ef745cdffa524aaf9b73fdcdaa254aa7ee7f387ea257622183d7a','matrix mismatch')
    mixedinput=b''.join(inputs[i*2566:(i+1)*2566] for i in mixed.indices())
    lib=out/'libelpis_ecs_c_session.rlib'
    cmd(['rustc','--edition=2021','--crate-name','elpis_ecs_c_session','--crate-type','rlib','--cfg','feature="embedded-ffi"','-C','opt-level=2','-C','panic=abort','baseline/source/native/ECS_C/session/src/lib.rs','-o',lib]);emit('ECS_C_SOURCE_BUILD=PASS')
    for mode,compiler,opts in [('OPT','cc',['-O2']),('SAN','clang',['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer'])]:
        d=out/mode.lower();d.mkdir();objects=[]
        for unit in plan:
            obj=d/unit['member'];objects.append(obj)
            cmd([compiler,*unit['flags'],*opts,'-c',unit['source'],'-o',obj]);emit(mode+'_BUILT='+unit['member'])
            if unit['localize']:cmd(['objcopy',*['--localize-symbol='+s for s in unit['localize']],obj])
        archive=d/'libcr5_production.a';cmd(['ar','rcs',archive,*objects]);actual=symbols(archive)
        need(len(actual)==len(set(actual)) and actual==exports[mode],'archive symbol parity '+mode)
        need(set(cmd(['ar','t',archive])[0].decode().splitlines())=={u['member'] for u in plan},'archive membership')
        emit(mode+'_SYMBOL_PARITY=PASS');emit(mode+'_ARCHIVE_SHA256='+sha(archive))
        rt=d/'libelpis_runtime.rlib';common=['--edition=2021','-C','opt-level=2','-C','panic=abort','--extern',f'elpis_ecs_c_session={lib}','-L',f'dependency={out}','-L',f'native={d}']
        cmd(['rustc',*common,'--crate-name','elpis_runtime','--crate-type','rlib','--cfg','feature="cognitive-native"','runtime/lib.rs','-o',rt])
        link=['-C',f'linker={compiler}']
        if mode=='SAN':link+=['-C','default-linker-libraries=yes','-C','link-arg=-fsanitize=address,undefined']
        def build(name,src):
            exe=d/name;cmd(['rustc',*common,*link,'--crate-name',name,'--extern',f'elpis_runtime={rt}','-L',f'dependency={d}',src,'-o',exe]);return exe
        reg=build('pc_r6h2b','tests/catalogue_test.rs');stdout,stderr=cmd([reg]);need(not stderr and stdout.decode().strip()=='PC_R6H2B_OWNER=PASS CHECKS=540 RETAINED=64 LOOKUPS=128 CAPACITY_DENIAL=PASS NONHEAD_DUPLICATE=PASS COMPONENT_BYTES=20395096 VOLATILE_ONLY=TRUE','catalogue regression');emit(mode+'_CATALOGUE=PASS_540')
        exe=build('pc_executor_owner','tests/executor_owner.rs');stdout,stderr=cmd([exe],inp=inputs)
        need(stderr.decode().strip()=='PC_R7F1_OWNER=PASS PAIRS=312 MALFORMED=9 WORKLOAD_TURNS=321 KNOWN=39936 CHECKS=1302 COMPONENT_BYTES=20395096 NO_PUBLICATION=TRUE','executor owner regression')
        digest,counts,neg=ex.verify(inputs,stdout,expected,cp,sc,qo)
        need(digest=='7e9c7e08f622e1bf0d460a6c0bd182377a0554c97283fb8d484e3603fce984c0' and counts==[3328,175,1075,15750,5736] and neg==19,'executor parity');emit(mode+'_EXECUTOR_FRAME_SHA256='+digest)
        exe=build('pc_mixed_owner','tests/mixed_owner.rs');stdout,stderr=cmd([exe],inp=mixedinput)
        rows=stderr.decode().strip().splitlines();want=[f'F4B_BENCH REGIME={i} PUBLISHED=8 REVISION=8 BANK_PARITY=BYTE_EXACT FRESH_GENESIS=PASS COMPONENT_BYTES=20395096' for i in range(4)]
        want+=['PC_R3F4B_SELFTEST=PASS PUBLISHED=32 ADAPT_DENIALS=20 ABANDONED=4 OWNER_DENIALS=16 CLOSE_ABANDONED=4','OWNER=PINNED_RUST_RUNTIMECORE_DERIVED_NATIVE_MODULE BOUND_ADAPT=ONLY_ENTRY RESIDENCY=EXACT NO_MODEL_WIRE=TRUE PRODUCTION_INTEGRATION=NONE','PC_R7F2_MIXED=PASS EXECUTIONS=32 ACTIVE_TX_DENIALS=32 READ_CHARGE=3 CATALOGUE_READS=32 PENDING_REJECTIONS=4']
        need(rows==want,'mixed regression');digest,counts=mixed.verify_mixed(inputs,expected,stdout,ex,cp,sc,qo)
        need(digest=='60bdd676e3e55149fb8c80d02c9c8f186f64c4117006e9b37b2ccb7442a4c54d' and counts==[208,48,317,1660,592],'mixed parity');emit(mode+'_MIXED_FRAME_SHA256='+digest)
    emit('SOURCE_BUILD_AND_OWNER_PARITY=PASS')
if __name__=='__main__':
    if len(sys.argv)!=2:raise SystemExit('usage: python3 -B qualify.py NEW_BUILD_DIRECTORY')
    main(sys.argv[1])
