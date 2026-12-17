"""Check both compiler links, report downloads and a saved drive in private profiles."""
from pathlib import Path
import argparse, hashlib, json, os, subprocess, tempfile, time
import heldinput as drivers

drivers.PRELOAD=""
drivers.KEYS.update({"Shift":"\ue008","F2":"\ue032"})
p=argparse.ArgumentParser()
p.add_argument("browsers",nargs="*",default=["chromium","firefox"])
p.add_argument("--out",type=Path,default=Path("interim-evidence"))
args=p.parse_args()
args.out.mkdir(exist_ok=True,parents=True)
kernel=hashlib.sha256(Path("temple.wasm").read_bytes()).hexdigest()

def check(kind,url,root):
    with getattr(drivers,kind)(url+"project.html") as driver:
        version,nav,ev,send,down,up,snap,*_,pointer=driver
        print(kind,version,kernel,flush=True)
        def wait(expr,seconds=90):
            end=time.monotonic()+seconds
            while time.monotonic()<end:
                try:
                    if ev(expr):return
                except Exception as e:
                    if "execution context" not in str(e).lower() and "navigation" not in str(e).lower():raise
                time.sleep(.25)
            snap().save(args.out/(kind+"-failure.png"))
            raise AssertionError(expr)
        def click(selector):
            x,y=ev("""(()=>{const a=document.querySelector(%s);a.scrollIntoView({block:"center"});
              const r=a.getBoundingClientRect();return [Math.round(r.x+r.width/2),Math.round(r.y+r.height/2)]})()"""%json.dumps(selector))
            move,button,*_=pointer
            move(x,y);button(True);button(False)
        def menu():
            down("Shift");down("F2");up("F2");up("Shift")
            wait('document.querySelector("#drive").open')
        def desktop():
            click('a[href="./"]')
            wait('location.pathname==="/" && document.querySelector("canvas") && !document.querySelector("output")')
            send("nnClear;\n")
        def saved():
            ev("""(()=>{window.snapshot=null;const db=indexedDB.open("TempleOS-V503",1);
              db.onsuccess=()=>{const q=db.result.transaction("drives").objectStore("drives").get("T");
                q.onsuccess=async()=>{db.result.close();const {time,bytes}=q.result;
                  snapshot=[time,bytes.length,Array.from(new Uint8Array(await crypto.subtle.digest("SHA-256",bytes)))]}};return true})()""")
            wait("!!window.snapshot")
            return ev("snapshot")
        nav()
        wait("document.querySelector('#report')?.hidden && window.isSecureContext && !!crypto.subtle")
        desktop()
        send('FileWrite("Keep.HC","712*3;");\n')
        menu()
        wait('document.querySelector("[role=status]").innerText.includes("No browser copy")')
        click('[value=save]')
        wait('document.querySelector("[role=status]").innerText.includes("Saved")')
        previous=saved()
        assert previous[1]>80
        print("PASS",kind,"desktop save",previous[:2],flush=True)
        nav()
        for page in ["project","compiler"]:
            wait(f'location.pathname==="/{page}.html" && document.querySelector("pre")?.dataset.state',600)
            assert ev('document.querySelector("pre").dataset.state')=="passed",ev('document.querySelector("pre").innerText')
            assert saved()==previous
            name=page+"-cycle.json"
            assert ev('document.querySelector("#report").download')==name
            if kind=="chromium":
                # heldinput exposes page.evaluate as the Chromium evaluator.
                with ev.__self__.expect_download() as dl:click("#report")
                target=root/name
                dl.value.save_as(target)
                assert dl.value.suggested_filename==name
            else:
                click("#report")
                for _ in range(150):
                    target=next(root.rglob(name),None)
                    if target and target.stat().st_size:break
                    time.sleep(.1)
                assert target,("Firefox download missing",name)
            report=json.loads(target.read_bytes())
            assert report["complete"] and report["moduleSha256"]==kernel
            if page=="project":
                assert report["repeatIdentical"] and report["generations"][2]["backend"]["outcomes"]==779
            else:assert report["sealed"]["identical"]==269
            print("PASS",kind,name,target.stat().st_size,hashlib.sha256(target.read_bytes()).hexdigest(),flush=True)
            if page=="project":click('a[href="compiler.html"]')
        click('a[href="project.html"]')
        wait('location.pathname==="/project.html" && !!document.querySelector("pre")')
        desktop()
        send('FileFind("Keep.HC");\n')
        assert "ans=0x00000000=0" in drivers.read_screen(snap())
        menu()
        wait('document.querySelector("[role=status]").innerText.includes("Saved")')
        assert saved()==previous
        ev('(window.confirm=()=>true,true)')
        click('[value=restore]')
        wait('!document.querySelector("#drive").open')
        send('nnClear;\n#include "Keep.HC";\n')
        screen=drivers.read_screen(snap())
        assert "ans=0x00000858=2136" in screen,screen[:380]
        snap().save(args.out/(kind+"-restored.png"))
        assert saved()==previous
        print("PASS",kind,"both navigation directions, fresh desktop and restored marker 2136, unchanged save",flush=True)

server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),
    stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
try:
    url=server.stdout.readline().strip()
    assert url.startswith("http://127.0.0.1:")
    for kind in args.browsers:
        assert kind in ("chromium","firefox")
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            old=tempfile.tempdir
            tempfile.tempdir=tmp
            try:check(kind,url,root)
            finally:tempfile.tempdir=old
finally:
    server.terminate()
    server.wait()
