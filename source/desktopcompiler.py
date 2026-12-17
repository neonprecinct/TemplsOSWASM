"""Check the desktop loader and warm project selection using only guest commands.
savedbrowser.py exercises the separate saved Cmp/CmpBuf exports. This probe
instead runs the file's top-level entry via the terminal's Load and Call.
"""
from freshbrowser import drivers
import argparse, os, re, subprocess, time
from pathlib import Path

# Observe browser.js instantiation passively. Avoid calling any guest exports
# from the test except the existing read-only boot counters in freshbrowser.
drivers.PRELOAD+="""
window.compilers=[];
WebAssembly.Instance=new Proxy(WebAssembly.Instance,{
  construct(target,args){
    const instance=Reflect.construct(target,args);
    const {Cmp,CmpBuf,PrsFun,Lex,f}=instance.exports;
    if([Cmp,CmpBuf,PrsFun,Lex,f].every(fn=>typeof fn==='function'))
      window.compilers.push(Object.keys(instance.exports).length);
    return instance;
  }
});
"""

def check(driver,kind,out,combined):
    version,nav,ev,send,down,up,snap,*_=driver
    print(kind,version,flush=True)
    nav()
    def wait(expr):
        end=time.monotonic()+120
        while time.monotonic()<end:
            if ev(expr):return
            time.sleep(.25)
        raise AssertionError((expr,ev("projectWatch.state()"),ev("projectWatch.errors")))
    def see(tag,pattern):
        end=time.monotonic()+30
        while True:
            image=snap()
            text=drivers.read_screen(image)
            match=re.search(pattern,text)
            if match:break
            if time.monotonic()>end:
                image.save(out/(kind+"-failed.png"))
                raise AssertionError((tag,text[-1600:],ev("projectWatch.errors")))
            time.sleep(.2)
        assert not ev("projectWatch.errors"),ev("projectWatch.errors")
        image.save(out/(kind+"-"+tag+".png"))
        print("PASS",kind,tag,match.group(),flush=True)
        return match
    wait('!document.querySelector("output") && projectWatch.state().at(-1)?.[0]===5')
    send('nnClear;\n')
    for project,n in ([("Kernel",603)] if combined else [])+[("Compiler",269)]:
        send("Rebuild"+project+";\n")
        wait(f"projectWatch.state().at(-1).join(',')==='5,{n}'")
        see(project,"Install onto hard drive")
        send('nnClear;\n')
    print("Warm handoffs",ev("projectWatch.state()"),flush=True)
    send('AutoComplete(OFF);\nCd("::/Compiler");\nClear;\n')
    send('Cmp("Compiler.PRJ",NULL,"Desk.WASM");\n')
    size=int(see("build",r'Errs:0 Warns:\d+ Code:[A-F0-9]+ Size:([A-F0-9]+)')[1],16)
    assert size>100000
    send('Clear;\nCBinFile *desk=Load("Desk",LDF_JUST_LOAD);desk->file_size;\n')
    see("load",f'ans=0x{size:08X}={size}')
    before=ev("compilers.length")
    send('Clear;\nCall(desk->org);\n')
    see("entry","ans=0x00000000=0")
    assert ev("compilers.length")==before+1,ev("compilers")
    print("PASS",kind,"loaded compiler exports",ev("compilers.at(-1)"),flush=True)
    send('Free(desk);\nFileWrite("Proof.HC","I64 Proof(I64 n){return n*7;}Proof(6);");\n')
    send('Clear;\nCmp("Proof.HC");\n')
    see("reference",r'Errs:0 Warns:0 Code:')
    send('CBinFile *proof=Load("Proof",LDF_JUST_LOAD);Call(proof->org);\n')
    see("result","ans=0x0000002A=42")
    send('Free(proof);\nTaskValidate(Fs);\n')
    see("prompt","ans=0x00000001=1")

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("browser",nargs="+",choices=("firefox","chromium"))
    p.add_argument("--combined",action="store_true",help="Rebuild the kernel before the compiler")
    p.add_argument("--out",type=Path,default=Path("desktop-evidence"))
    options=p.parse_args()
    options.out.mkdir(parents=True,exist_ok=True)
    server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
    try:
        url=server.stdout.readline().strip()
        assert url.startswith("http://127.0.0.1:"),url
        for kind in options.browser:
            with getattr(drivers,kind)(url) as driver:check(driver,kind,options.out,options.combined)
    finally:
        server.terminate()
        server.wait()
