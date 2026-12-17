"""Verify a changed compiler source cannot replace a running compiler.
Run in disposable browser profiles via the freshbrowser.py server harness.
"""
import argparse,os,subprocess,time
from pathlib import Path
from freshbrowser import drivers

# Observe the new instance before the loader changes its table. Avoid
# comparing to the old session, whose functions already differ by identity.
drivers.PRELOAD=drivers.PRELOAD.replace("o.sessions.push(e);","""{
    o.sessions.push(e);
    o.before=Array.from({length:e.kernelProjectSize()},(_,i)=>
      e.kernelSlots.get(e.kernelProjectSlot(i)));
}""")

def check(driver,kind,out):
    version,nav,ev,send,down,up,snap,*_=driver
    print(kind,version,flush=True)
    nav()
    def wait(expr):
        end=time.monotonic()+80
        while time.monotonic()<end:
            if ev(expr):return
            time.sleep(.08)
        raise AssertionError((expr,ev("projectWatch.state()"),ev("projectWatch.errors"),drivers.read_screen(snap())[:900]))
    def expect(tag,*tokens):
        end=time.monotonic()+10
        while True:
            image=snap()
            screen=drivers.read_screen(image)
            if all(t in screen for t in tokens):break
            if time.monotonic()>end:
                image.save(out/(kind+"-"+tag+"-fail.png"))
                raise AssertionError((tokens,screen[:1200],ev("projectWatch.state()")))
            time.sleep(.1)
        image.save(out/(kind+"-"+tag+".png"))
        assert not ev("projectWatch.errors"),ev("projectWatch.errors")
        print("PASS",kind,tag,ev("projectWatch.state()"),flush=True)
    wait('!document.querySelector("output") && projectWatch.state().at(-1)?.[0]===5')
    assert ev("projectWatch.state()")==[[5,0]]
    send('nnClear;\n')
    # One byte per trial. Use the mounted compressed source and verify
    # the uncompressed size and data through a second guest file read.
    send('U8 *pathRetry,*textRetry,*readRetry;I64 lenRetry,readLen;\n')
    cases=[("Kernel/KernelA.HH",6),("Compiler/CompilerA.HH",15),
           ("Compiler/Lex.HC",44),("Compiler/AsmResolve.HC",12),
           ("Compiler/CMain.HC",910),("Compiler/BackLib.HC",8),("Compiler/OptPass789A.HC",8)]
    for path,pos in cases:
        tag=Path(path).stem
        send(f'pathRetry="T:/{path}.Z";\n')
        send('textRetry=FileRead(pathRetry,&lenRetry);\n')
        def toggle(phase):
            send(f'textRetry[{pos}]=textRetry[{pos}]^1;\n')
            send('FileWrite(pathRetry,textRetry,lenRetry);\n')
            send('readRetry=FileRead(pathRetry,&readLen);\n')
            send('Clear;\n')
            send('readLen==lenRetry&&lenRetry>50&&!MemCmp(textRetry,readRetry,lenRetry);\n')
            expect(tag+"-"+phase,"ans=0x00000001=1")
            send('Free(readRetry);\n')
        toggle("changed")
        send('Clear;\nRebuildCompiler;\n')
        expect(tag+'-reject','Project source differs from V5.03','T:/'+path,'ans=0x00000000=0')
        send('6*7;\n')
        expect(tag+'-resume','ans=0x0000002A=42')
        assert ev("projectWatch.state()")==[[5,0]]
        toggle("restored")
        send('Free(textRetry);\n')
    send('RebuildCompiler;\n')
    wait("projectWatch.state().length===2 && projectWatch.state()[1].join(',')==='5,269'")
    expect('rebuilt','Install onto hard drive')
    assert ev("""(()=>{
      const now=projectWatch.sessions[1];
      const slots=Array.from({length:now.kernelProjectSize()},(_,i)=>now.kernelProjectSlot(i));
      return slots.length===269 && new Set(slots).size===269 &&
        slots.every((s,i)=>typeof now.kernelSlots.get(s)==="function" &&
                      now.kernelSlots.get(s)!==projectWatch.before[i]);
    })()""")
    send('nnClear;\n')
    send('FileWrite("Seven.HC","I64 Seven(I64 x){return x*7;}Seven(6);");\n')
    send('Cmp("::/Home/Seven.HC");\n')
    send('CBinFile *z=Load("Seven",LDF_JUST_LOAD);Call(z->org);\n')
    send('Free(z);\n')
    expect('reference','ans=0x0000002A=42','T:/Home>')
    assert ev("projectWatch.state()")==[[5,0],[5,269]]
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("browser",nargs="+",choices=("firefox","chromium"))
    p.add_argument("--out",type=Path,default=Path("reject-evidence"))
    options=p.parse_args()
    options.out.mkdir(parents=True,exist_ok=True)
    server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
    try:
        url=server.stdout.readline().strip()
        assert url.startswith("http://127.0.0.1:"),url
        for kind in options.browser:
            with getattr(drivers,kind)(url) as driver:check(driver,kind,options.out)
    finally:
        server.terminate()
        server.wait()
