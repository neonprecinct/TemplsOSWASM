"""Exercise an explicit source rebuild and warm startup in a disposable profile."""
import argparse,os,subprocess,time
from pathlib import Path
import heldinput as drivers

drivers.PRELOAD=r"""
(()=>{
  const o=window.projectWatch={sessions:[],errors:[]};
  const note=r=>{
    const e=(r.instance||r).exports;
    if(e?.kernelProjectBuilt)o.sessions.push(e);
    return r;
  };
  for(const name of ["instantiateStreaming","instantiate"]){
    const prev=WebAssembly[name];
    WebAssembly[name]=async(...args)=>note(await prev(...args));
  }
  addEventListener("error",e=>o.errors.push(e.message));
  addEventListener("unhandledrejection",e=>o.errors.push(String(e.reason)));
  o.state=()=>o.sessions.map(e=>[e.kernelBootStage(),e.kernelProjectBuilt()]);
})();
"""
def check(driver,kind,out):
    version,nav,ev,send,down,up,snap,*_=driver
    print(kind,version,flush=True)
    nav()
    def wait(expr):
        end=time.monotonic()+80
        while time.monotonic()<end:
            if ev(expr):return
            time.sleep(.08)
        raise AssertionError((expr,ev("projectWatch.state()"),ev("projectWatch.errors"),drivers.read_screen(snap())[:650]))
    wait('!document.querySelector("output") && projectWatch.state().at(-1)?.[0]===5')
    send('nnClear;\n')
    for project,n in [('Kernel',603)]+([('Compiler',269)] if options.compiler else []):
        send('Rebuild'+project+';\n')
        wait(f"projectWatch.state().at(-1)?.join(',')==='5,{n}'")
        screen=drivers.read_screen(snap())
        assert 'Install onto hard drive' in screen,screen[:500]
        send('nnClear;\n1+2;\nTaskValidate(Fs);\n')
        time.sleep(.35)
        image=snap();screen=drivers.read_screen(image)
        image.save(out/(kind+"-"+project+".png"))
        assert 'ans=0x00000003=3' in screen and 'T:/Home>' in screen,screen[:650]
        assert not ev("projectWatch.errors"),ev("projectWatch.errors")
        print("PASS",kind,project,ev("projectWatch.state()"),flush=True)

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("browser",nargs="+",choices=("firefox","chromium"))
    p.add_argument("--compiler",action=argparse.BooleanOptionalAction,default=True)
    p.add_argument("--out",type=Path,default=Path("fresh-evidence"))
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
