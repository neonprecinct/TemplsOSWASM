"""Start a private HTTP endpoint and compare independent browser cycles."""
import json,os,subprocess,time
from pathlib import Path
import heldinput as drivers
drivers.PRELOAD=""
out=Path("cycle-evidence")
out.mkdir(exist_ok=True)
def run(kind,url):
    with getattr(drivers,kind)(url) as driver:
        version,nav,ev,_,_,_,snap,*_=driver
        print(kind,version,flush=True)
        nav()
        end=time.monotonic()+900
        while time.monotonic()<end and not ev("document.querySelector('pre').dataset.state || ''"):
            time.sleep(.25)
        print(ev("document.querySelector('pre').innerText"),flush=True)
        snap().save(out/(kind+".png"))
        assert ev("document.querySelector('pre').dataset.state")=="passed"
        ev("(fetch(document.querySelector('#report').href).then(r=>r.json()).then(v=>window.resultReport=v),true)")
        while time.monotonic()<end and not ev("!!window.resultReport"):
            time.sleep(.1)
        report=ev("window.resultReport")
        assert report["complete"] and report["counts"]["activated"]==269
        (out/(kind+".json")).write_text(json.dumps(report,indent=2)+"\n")
        return report
server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),
    stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
try:
    url=server.stdout.readline().strip()
    assert url.startswith("http://127.0.0.1:")
    a,b=[run(kind,url+"compiler.html") for kind in ("chromium","firefox")]
    assert a==b
    print("PASS identical procedure evidence across both browser engines")
finally:
    server.terminate()
    server.wait()
