"""Observe the actual browser loader, interrupt one install and drop one write."""
import argparse,hashlib,json,os,re,subprocess,time
from pathlib import Path
import heldinput as drivers
defs=json.loads(Path("aot-results.json").read_bytes())
entries=[defs[int(i)] for i in re.findall(r'^\{(\d+),',Path("kernelfresh.inc").read_text("latin1"),re.M)]
assert len(entries)==603 and len({d['name'] for d in entries})==603
assert entries[0]["name"]=="KCfgAddDev"
drivers.PRELOAD=r"""
(()=>{
 const names=KERNEL_NAMES;
 const w=window.kernelWatch={attempts:[],errors:[],mode:""};
 let active,first;
 function note(value){
   const e=(value.instance||value).exports;
   if(!e?.kernelProjectBuilt)return value;
   if(!first){first=e;return value}
   const t=e.kernelSlots,original=Array.from({length:t.length},(_,i)=>t.get(i));
   const r={mode:w.mode,cleared:0,writes:0,failures:[]};
   active={e,t,original,r};
   w.attempts.push(r);
   return value;
 }
 for(const fn of ["instantiateStreaming","instantiate"]){
   const orig=WebAssembly[fn];
   WebAssembly[fn]=async(...args)=>note(await orig(...args));
 }
 w.initial=()=>first?.kernelBootStage();
 const check=(ok,msg)=>{if(!ok)active.r.failures.push(msg)};
 const set=WebAssembly.Table.prototype.set;
 WebAssembly.Table.prototype.set=function(index,value){
   if(this!==active?.t)return set.call(this,index,value);
   const a=active,{e,t,r,original}=a;
   if(value===null){
     if(!r.cleared){
       a.slots=Array.from({length:e.kernelProjectSize()},(_,i)=>e.kernelProjectSlot(i));
       a.old=new Set(a.slots.map(i=>original[i]));
       check(a.old.size===603&&new Set(a.slots).size===603,"slot inventory");
       check([...a.old].every(f=>typeof f==="function"),"empty initial slot");
       a.other=original.map((_,i)=>i).filter(i=>!a.slots.includes(i));
     }
     check(index===a.slots[r.cleared++]&&e.compilerCounter(2)===0,"late or unordered clear");
     return set.call(this,index,null);
   }
   const i=r.writes++;
   check(index===a.slots[i]&&value===a.obj?.exports[names[i]],"wrong export at "+i);
   if(r.mode==="interrupt"&&i===301)return set.call(this,index,{});
   if(r.mode==="drop"&&!i)return;
   return set.call(this,index,value);
 };
 WebAssembly.Module=new Proxy(WebAssembly.Module,{construct(target,args){
   const m=Reflect.construct(target,args);
   const a=active;
   if(a?.slots&&!a.obj&&args[0]?.byteOffset===a.e.kernelProjectCode()){
     const {e,r,t,slots}=a;
     check(args[0].buffer===e.memory.buffer,"different module buffer");
     check(r.cleared===603&&slots.every(i=>t.get(i)===null),"live slot while compiling");
     check(e.kernelProjectBuilt()===603&&e.compilerCounter(2)===603,"incomplete compilation");
     const imp=WebAssembly.Module.imports(m),exp=WebAssembly.Module.exports(m);
     check(imp.length===1&&imp[0].module==="h"&&imp[0].name==="svc","unexpected imports");
     check(exp.length===603&&exp.every((x,i)=>x.kind==="function"&&x.name===names[i]),"export order");
     r.bytes=args[0].byteLength;
     crypto.subtle.digest("SHA-256",args[0].slice()).then(buf=>r.sha256=Array.from(new Uint8Array(buf),b=>b.toString(16).padStart(2,"0")).join(""));
     a.mod=m;
   }
   return m;
 }});
 WebAssembly.Instance=new Proxy(WebAssembly.Instance,{construct(target,args){
   const o=Reflect.construct(target,args);
   if(active&&args[0]===active.mod){
     active.r.sameInstanceDispatcher=args[1]?.h?.svc===active.e.svc;
     check(active.r.sameInstanceDispatcher,"different service dispatcher");
     active.obj=o;
   }
   return o;
 }});
 const error=console.error;
 console.error=(...args)=>{
    if(args[0]==="Reboot failed"&&active)active.r.rejected=String(args[1]);
    else w.errors.push(args.map(String).join(" "));
    error(...args);
 };
 addEventListener("error",e=>w.errors.push(e.message));
 addEventListener("unhandledrejection",e=>w.errors.push(String(e.reason)));
 w.observe=()=>{
   const {r,e,t,slots,obj,other,original,old}=active;
   r.stage=e.kernelBootStage();
   r.installed=slots.filter((s,i)=>t.get(s)===obj.exports[names[i]]).length;
   r.nullSlots=slots.filter(s=>t.get(s)===null).length;
   r.unrelatedUnchanged=other.every(i=>original[i]===t.get(i));
   r.aliases=Array.from({length:t.length},(_,i)=>t.get(i)).filter(f=>old.has(f)).length;
   const hits=new Uint8Array(e.memory.buffer,e.aotReturnMap(),e.aotReturnCount());
   r.returns=KERNEL_IDS.map((id,i)=>hits[id]?names[i]:null).filter(Boolean);
   return r;
 };
 w.stage=()=>active?.e.kernelBootStage();
})();
""".replace("KERNEL_NAMES",json.dumps([d["name"] for d in entries])).replace("KERNEL_IDS",json.dumps([d["id"] for d in entries]))
def check(driver,kind,out):
    version,nav,ev,send,_,_,snap,*_=driver
    print(kind,version,flush=True)
    nav()
    def wait(expr):
        end=time.monotonic()+115
        while time.monotonic()<end:
            if ev(expr):return
            time.sleep(.1)
        raise AssertionError((expr,ev("kernelWatch"),drivers.read_screen(snap())[:460]))
    def expect(name,*targets):
        for _ in range(14):
            image=snap()
            screen=drivers.read_screen(image)
            if all(t in screen for t in targets):
                image.save(out/(kind+"-"+name+".png"))
                return
            time.sleep(.15)
        raise AssertionError((targets,screen[:900]))
    wait('!document.querySelector("output") && kernelWatch.initial()===5')
    send('nnClear;\nI64 handoffKeep=140;\nFileWrite("KCarry.HC","11*13;");\n')
    digests=set()
    for i,mode in enumerate(("interrupt","drop","success"),1):
        ev(f'kernelWatch.mode="{mode}"')
        send('Clear;\nRebuildKernel;\n')
        wait(f'kernelWatch.attempts.length==={i} && kernelWatch.attempts.at(-1).sha256 && (kernelWatch.stage()===5||kernelWatch.attempts.at(-1).rejected)')
        row=ev('kernelWatch.observe()')
        print(mode,{k:v for k,v in row.items() if k!='returns'},len(row["returns"]),flush=True)
        assert row['sameInstanceDispatcher'] and row['mode']==mode and row['cleared']==603 and not row['failures']
        assert row['unrelatedUnchanged'] and row['aliases']==0 and not ev('kernelWatch.errors')
        digests.add(row['sha256'])
        if mode!="success":
            assert row.get('rejected') and row['stage']==0 and not row['returns']
            assert row['installed']==(301 if mode=='interrupt' else 602)
            assert row['nullSlots']==603-row['installed']
            send(f'Clear;\nhandoffKeep+{i};\n')
            expect(mode,'T:/Home>',f'ans=0x{140+i:08X}={140+i}')
        else:
            assert row['stage']==5 and row['installed']==603 and row['nullSlots']==0
            assert {'KMain','Core0Init','SysGlblsInit','IntInit1','IntInit2','KbdInit'}<=set(row["returns"])
            send('nnClear;\n#include "KCarry.HC";\nBt(&sys_run_level,RLf_COMPILER);\n')
            expect(mode,"T:/Home>","ans=0x0000008F=143","ans=0x00000001=1")
    assert len(digests)==1
    report=ev('({attempts:kernelWatch.attempts,errors:kernelWatch.errors})')
    assert not report['errors']
    report.update(browser=kind,version=version,moduleSha256=hashlib.sha256(Path('temple.wasm').read_bytes()).hexdigest())
    (out/(kind+'.json')).write_text(json.dumps(report,indent=2)+'\n')
    return digests.pop()
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("browsers",nargs="*",default=["chromium","firefox"])
    p.add_argument("--out",type=Path,default=Path("kernel-handoff"))
    options=p.parse_args()
    options.out.mkdir(parents=True,exist_ok=True)
    server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
    try:
        url=server.stdout.readline().strip()
        assert url.startswith("http://127.0.0.1:")
        digests=set()
        for kind in options.browsers:
            assert kind in ('chromium','firefox')
            with getattr(drivers,kind)(url) as driver:digests.add(check(driver,kind,options.out))
        assert len(digests)==1
        print("PASS kernel handoff, rollback and retry",digests.pop())
    finally:
        server.terminate()
        server.wait()
