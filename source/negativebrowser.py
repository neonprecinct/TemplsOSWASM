"""Run the independent compiler controls in isolated Web Workers on both engines."""
import json
import os
from pathlib import Path
import subprocess
import time
import heldinput as drivers

drivers.PRELOAD=""
out=Path("negative-evidence")
out.mkdir(exist_ok=True)
expected={"PrsFun","CmpBuf","OptPass789A","AOTStoreCodeU8","Lex","LexGetChar"}
start="""(()=>{
  document.title="Compiler controls";
  const log=document.createElement("pre");
  document.body.replaceChildren(log);
  log.style.cssText="white-space:pre-wrap;overflow-wrap:anywhere;margin:2rem";
  log.innerText="Compiler negative controls\\n";
  const worker=new Worker("negativeworker.js",{type:"module"});
  function fail(msg){log.innerText+=msg;window.failure=msg;worker.terminate()}
  worker.onerror=e=>fail(e.message||"Worker failed");
  worker.onmessage=({data})=>{
    if(data.log)log.innerText+=data.log+"\\n";
    if(data.error)fail(data.error);
    if(data.report){
      window.proof=data.report;
      log.innerText+=JSON.stringify(data.report,null,2);
      worker.terminate();
    }
  };
  return true;
})()"""
def run(kind,url):
    with getattr(drivers,kind)(url+"negativeworker.js") as driver:
        version,nav,ev,_,_,_,snap,*_=driver
        print(kind,version,flush=True)
        nav()
        started=ev(start)
        assert started
        end=time.monotonic()+600
        lines=0
        while True:
            progress=ev("document.body.innerText").splitlines()
            if len(progress)>lines:
                print("\n".join(progress[lines:]),flush=True)
                lines=len(progress)
            if ev("!!(window.proof||window.failure)") or time.monotonic()>=end:break
            time.sleep(.5)
        snap().save(out/(kind+".png"))
        assert not ev("window.failure||null")
        result=ev("window.proof||null")
        assert result and result["complete"]
        controls=result["controls"]
        assert len(controls)==len(expected) and {x["name"] for x in controls}==expected
        assert all(x["generated"]==269 and x["trap"] for x in controls)
        assert len({x["slot"] for x in controls})==len(controls)
        (out/(kind+".json")).write_text(json.dumps(result,indent=2)+"\n")
        return [(x["name"],x["slot"],x["operation"]) for x in controls]

server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),
    stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
try:
    url=server.stdout.readline().strip()
    assert url.startswith("http://127.0.0.1:")
    results=[run(kind,url) for kind in ("chromium","firefox")]
    assert results[0]==results[1]
    print("PASS both engines stopped at the same six compiler procedures")
finally:
    server.terminate()
    server.wait()
