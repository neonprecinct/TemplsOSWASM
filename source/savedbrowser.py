"""Exercise saved Compiler.PRJ in real browser terminals on disposable drives."""
from freshbrowser import drivers
from pathlib import Path
import json, os, re, subprocess, time, argparse

def check(driver,kind,out):
    version,nav,ev,send,down,up,snap,*_=driver
    print(kind,version,flush=True)
    nav()
    end=time.monotonic()+80
    while not ev('!document.querySelector("output") && projectWatch.state().at(-1)?.[0]===5'):
        assert time.monotonic()<end
        time.sleep(.1)
    def watch(tag,expr):
        end=time.monotonic()+20
        while True:
            img=snap()
            screen=drivers.read_screen(img)
            match=re.search(expr,screen)
            if match:break
            if time.monotonic()>end:
                img.save(out/(kind+"-failure.png"))
                raise AssertionError((expr,screen[-2800:],ev("projectWatch.errors")))
            time.sleep(.1)
        if tag:
            img.save(out/(kind+"-"+tag+".png"))
            print("PASS",kind,tag,match.group(),flush=True)
        return match
    def number(command):
        send('Clear;\n'+command+'\n')
        match=watch(None,r'ans=0x([A-F0-9]+)=([0-9]+)')
        n=int(match[1],16)
        assert n==int(match[2]) and n>0
        return n
    send('nnAutoComplete(OFF);\nCd("::/Compiler");\nClear;\n')
    send('Cmp("Compiler.PRJ",NULL,"Mine.WASM");\n')
    watch('project',r'Errs:0 Warns:\d+ Code:[0-9A-F]+ Size:[0-9A-F]+')
    p=number('I64 fsBytes;U8 *savedBuf=FileRead("Mine.WASM",&fsBytes);savedBuf;')
    n=number('fsBytes;')
    assert n>100000
    def js(body):
        return ev("(()=>{const os=projectWatch.sessions.at(-1),mem=new Uint8Array(os.memory.buffer),load=b=>new WebAssembly.Instance(new WebAssembly.Module(b),{h:{svc:os.svc}}).exports;"+body+"})()")
    def digest(name):
        js("window.hexd=null;crypto.subtle.digest('SHA-256',window."+name+").then(b=>window.hexd=Array.from(new Uint8Array(b),x=>x.toString(16).padStart(2,'0')).join(''));return true;")
        for _ in range(100):
            if ev("!!window.hexd"):return ev("window.hexd")
            time.sleep(.05)
        raise RuntimeError("digest")
    names=js(f"window.obj=mem.slice({p},{p+n});window.saved=load(obj);return Object.keys(saved);")
    for name in ['PrsVarLst','PrsStmt','PrsType','PrsArrayDims','PrsSwitch','PrsFun','Cmp','CmpBuf']:
        assert name in names
    proof=dict(bytes=n,exports=len(names),sha256=digest("obj"),references=[])
    print("PASS",kind,"saved module",proof,flush=True)
    assert js("return Number(saved.f(0n,0n,0n,0n,0n,0n,0n));")==0
    send('Free(savedBuf);\nI64 *errBuf;U8 *refSrc;\n')
    for name,src,expected in [
            ("Simple","6*7;",42),
            ("Seven","I64 Seven(I64 x){return x*7;}Seven(6);",42),
            ("Prove","I64 Prove(I64 n){if(n<2)return 1;return n*Prove(n-1);}Prove(6);",720)]:
        # Load accepts only bytes of recent, task-local Cmp outputs.
        # Compare those bytes against the independent saved CmpBuf.
        send(f'FileWrite("{name}.HC","{src}");\n')
        # Call the saved module's own Cmp entry on the file. It writes
        # and registers the object using the checked guest loader path.
        filename=number(f'refSrc=StrNew("{name}.HC");refSrc;')
        send('Clear;\n')
        assert js(f"return Number(saved.Cmp({filename}n,0n,0n,0n,0n,0n,0n));")==0
        send('Free(refSrc);\n')
        watch(name+"-cmp",r"Errs:0 Warns:0 Code:")
        bp=number(f'savedBuf=FileRead("{name}.WASM",&fsBytes);savedBuf;')
        bn=number('fsBytes;')
        js(f"window.expectedBytes=mem.slice({bp},{bp+bn});return true;")
        send('Free(savedBuf);\n')
        t=number(f'refSrc=StrNew("{src}");refSrc;')
        e=number('errBuf=CAlloc(16);errBuf;')
        reply=js(f"""
          const out=saved.CmpBuf({t}n,0n,{e}n,{e+8}n,0n,0n,0n);
          const q=a=>Number(new DataView(mem.buffer).getBigUint64(Number(a),true));
          if(!out)throw Error("CmpBuf failed "+q({e}));
          const p=q(out+16n),n=q(out+40n);
          window.ref=mem.slice(p,p+n);
          return [Number(out),p,n,q({e}),q({e+8}),Number(load(ref).f(0n,0n,0n,0n,0n,0n,0n))];
        """)
        obj,ptr,size,errors,warnings,actual=reply
        assert errors==warnings==0 and actual==expected,reply
        record=dict(name=name,bytes=size,sha256=digest("ref"),value=actual)
        print("PASS",kind,"saved CmpBuf",record,flush=True)
        proof["references"].append(record)
        assert js("return ref.length===expectedBytes.length && ref.every((v,i)=>v===expectedBytes[i]);"),(name,record,digest("expectedBytes"))
        written=number(f'FileWrite("{name}.WASM",{ptr}(U8 *),{size});')
        assert written>0
        assert record["sha256"]=={
            "Simple":"58c25c82a1a95110ac8b5bd143c55a85f56431dc6cab3221def6a76e749e4ea3",
            "Seven":"1d252dda63f1f4dc0d8eb564dc64cb9679ae587569082f7a2797097665984f47",
            "Prove":"4a85c805aca950b8f8dff63abdd21913c93ea28573fa52f110464a7466364404"
        }[name]
        send('Clear;\n')
        send(f'CBinFile *runRef=Load("{name}",LDF_JUST_LOAD);Call(runRef->org);\n')
        watch(name,'ans=0x%08X=%d'%(expected,expected))
        send(f'Free(runRef);Free(refSrc);Free(errBuf);Free({ptr});Free({obj});\n')
    assert not ev('projectWatch.errors'),ev('projectWatch.errors')
    (out/(kind+".json")).write_text(json.dumps(proof,indent=2)+"\n")
    return proof

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("browser",nargs="+",choices=("firefox","chromium"))
    p.add_argument("--out",type=Path,default=Path("direct-evidence"))
    options=p.parse_args()
    options.out.mkdir(parents=True,exist_ok=True)
    server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
    try:
        url=server.stdout.readline().strip()
        assert url.startswith("http://127.0.0.1:"),url
        reports=[]
        for kind in options.browser:
            with getattr(drivers,kind)(url) as driver:reports.append(check(driver,kind,options.out))
        assert all(r==reports[0] for r in reports)
    finally:
        server.terminate()
        server.wait()
