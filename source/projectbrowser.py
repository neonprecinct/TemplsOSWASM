"""Check the mounted compiler project and its downloadable evidence in fresh profiles."""
import argparse, hashlib, json, os, subprocess, time
from pathlib import Path
import heldinput as drivers

drivers.PRELOAD=""
parser=argparse.ArgumentParser()
parser.add_argument("browsers",nargs="*",default=["chromium","firefox"])
parser.add_argument("--out",type=Path,default=Path("project-evidence"))
args=parser.parse_args()
args.out.mkdir(exist_ok=True,parents=True)
expected={"Seven":42,"Prove":720}
kernel=hashlib.sha256(Path("temple.wasm").read_bytes()).hexdigest()

def run(kind,url):
    assert kind in ("chromium","firefox")
    with getattr(drivers,kind)(url+"project.html") as driver:
        version,nav,ev,_,_,_,snap,*_=driver
        print(kind,version,kernel,flush=True)
        nav()
        deadline=time.monotonic()+600
        count=0
        while True:
            state,lines=ev("[document.querySelector('pre').dataset.state||'',document.querySelector('pre').innerText.split('\\n')]")
            if len(lines)>count:
                print(*lines[count:],sep="\n",flush=True)
                count=len(lines)
            if state or time.monotonic()>=deadline:break
            time.sleep(.4)
        snap().save(args.out/(kind+".png"))
        if state!="passed":
            print(ev("document.querySelector('pre').dataset.trace||''"),flush=True)
            assert ev("document.querySelector('#report').hidden")
        assert state=="passed",(kind,state)
        assert ev("!document.querySelector('#report').hidden")
        ev("(fetch(document.querySelector('#report').href).then(r=>r.json()).then(v=>window.projectReport=v),true)")
        for _ in range(200):
            if ev("!!window.projectReport"):break
            time.sleep(.05)
        report=ev("window.projectReport||null")
        assert report and report["complete"] and report["moduleSha256"]==kernel
        assert report["originalSlots"]==269
        assert report["counters"][:4]==[0]*4
        generations=report["generations"]
        assert report["repeatIdentical"] and len(generations)==3
        assert all("rebuild" in row for row in generations[:2])
        assert generations[1]["sha256"]==generations[2]["sha256"]
        assert generations[1]["bytes"]==generations[2]["bytes"]
        assert generations[2]["backend"]["programs"]==11
        assert generations[2]["backend"]["outcomes"]==779
        assert ev("Array.from(document.links).some(a=>a.pathname.endsWith('/compiler.html'))")
        for row in generations:
            refs={r["name"]:r["value"] for r in row["references"]}
            assert all(refs.get(k)==v for k,v in expected.items()),refs
            assert row["bytes"]>0 and row["exports"]>0
        (args.out/(kind+".json")).write_text(json.dumps(report,indent=2)+"\n")
        return report

server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),
    stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
try:
    url=server.stdout.readline().strip()
    assert url.startswith("http://127.0.0.1:")
    reports=[run(kind,url) for kind in args.browsers]
    assert all(r==reports[0] for r in reports)
    print("PASS mounted project and matching evidence across",*args.browsers)
finally:
    server.terminate()
    server.wait()
