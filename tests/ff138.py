from pathlib import Path
import base64,hashlib,io,json,os,re,socket,struct,subprocess,sys,tempfile,time
from PIL import Image
from contextlib import contextmanager
from websockets.sync.client import connect
root=Path(".")
os.chdir(root)
font = [int(x,16) for x in re.findall(rb"0x[0-9A-Fa-f]{16}",Path("screen.inc").read_bytes())[:256]]
reverse = bytes(int(f"{x:08b}"[::-1], 2) for x in range(256))
chars = {font[i].to_bytes(8,"little").translate(reverse):chr(i) for i in range(32,127)}
for bits, char in list(chars.items()):
    chars.setdefault(bytes(x ^ 255 for x in bits),char)
    chars.setdefault(bits[:7]+b"\xff",char)

def read_screen(img):
    img = img.convert("L").point([255]*255+[0],mode="1")
    raw = img.tobytes()
    stride=(img.width+7)//8
    return "\n".join("".join(chars.get(raw[y*stride+x:(y+8)*stride+x:stride],"?") for x in range(1,img.width//8-1)).rstrip()
                     for y in range(16,img.height-7,8))

def until(test, seconds=25):
    end=time.monotonic()+seconds
    while not (value:=test()):
        if time.monotonic()>end:
            raise TimeoutError(test)
        time.sleep(.06)
    return value

@contextmanager
def firefox(url,downloads=None):
    with tempfile.TemporaryDirectory() as td:
        root=Path(td)
        (root/"user.js").write_text('user_pref("browser.shell.checkDefaultBrowser",false);\nuser_pref("app.update.auto",false);\n')
        if downloads is not None:
            prefs={"browser.download.folderList":2,
                   "browser.download.dir":str(Path(downloads).resolve()),
                   "browser.download.useDownloadDir":True,
                   "browser.download.alwaysOpenPanel":False,
                   "browser.helperApps.neverAsk.saveToDisk":"application/octet-stream"}
            with (root/"user.js").open("a") as settings:
                for key,value in prefs.items():
                    settings.write(f"user_pref({json.dumps(key)},{json.dumps(value)});\n")
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
        # Desktop warnings can fill an undrained pipe and block the browser.
        # Capture diagnostics in the disposable test profile instead.
        log = root / "firefox.log"
        ff = subprocess.Popen(
            [
                "firefox",
                "--headless",
                "--no-remote",
                "--profile",
                td,
                "--remote-debugging-port",
                str(port),
                "about:blank",
            ],
            env=dict(
                os.environ,
                HOME=td,
                MOZ_HEADLESS="1",
                MOZ_HEADLESS_WIDTH="1280",
                MOZ_HEADLESS_HEIGHT="776",
            ),
            stdout=subprocess.DEVNULL,
            stderr=log.open("wb"),
        )
        try:
            for i in range(150):
                if ff.poll() is not None:
                    raise RuntimeError(log.read_text(errors="replace")[-480:])
                try:
                    ws = connect(
                        f"ws://127.0.0.1:{port}/session",
                        open_timeout=2,
                        proxy=None,
                        max_size=5 << 20,
                    )
                    break
                except OSError:
                    time.sleep(0.1)
            else:
                raise TimeoutError("Firefox did not start")
            seq = 0

            def call(method, **params):
                nonlocal seq
                seq += 1
                ws.send(json.dumps(dict(id=seq, method=method, params=params)))
                while True:
                    obj = json.loads(ws.recv(timeout=60))
                    if obj.get("id") != seq:
                        continue
                    if "error" in obj:
                        raise RuntimeError(str(obj)[:260])
                    return obj["result"]

            browser = call("session.new", capabilities={})["capabilities"]
            print("Firefox", browser["browserVersion"], flush=True)
            ctx = call("browsingContext.getTree")["contexts"][0]["context"]

            def send(line):
                actions = [
                    {"type": event, "value": "\ue007" if c == "\n" else c}
                    for c in line
                    for event in ["keyDown", "keyUp"]
                ]
                call(
                    "input.performActions",
                    context=ctx,
                    actions=[{"type": "key", "id": "kbd", "actions": actions}],
                )

            def capture(name=""):
                data = base64.b64decode(
                    call("browsingContext.captureScreenshot", context=ctx)["data"]
                )
                if name:
                    (Path(os.getenv("SCREENSHOTS","."))/(name+".png")).write_bytes(data)
                return Image.open(io.BytesIO(data)).convert("RGB")

            call(
                "browsingContext.setViewport",
                context=ctx,
                viewport=dict(width=1280, height=776),
                devicePixelRatio=1,
            )
            call("browsingContext.navigate",context=ctx,url=url,wait="complete")
            def evaluate(expr):
                value = call(
                    "script.evaluate",
                    expression=expr,
                    target={"context": ctx},
                    awaitPromise=True,
                )
                assert value["type"] == "success", str(value)[:200]
                return value["result"].get("value")


            def chord(*keys):
                codes={"Control":"\ue009","n":"n","Tab":"\ue004","Escape":"\ue00c","Shift":"\ue008","F2":"\ue032","Alt":"\ue00a","Backspace":"\ue003"}
                down=[{"type":"keyDown","value":codes[k]} for k in keys]
                up=[{"type":"keyUp","value":codes[k]} for k in reversed(keys)]
                call("input.performActions",context=ctx,actions=[{"type":"key","id":"kbd","actions":down+up}])
            from types import SimpleNamespace
            session=SimpleNamespace(send=send,evaluate=evaluate,capture=capture,chord=chord)
            if downloads is not None:
                def set_file(selector,path):
                    nodes=call("browsingContext.locateNodes",context=ctx,
                               locator={"type":"css","value":selector})["nodes"]
                    assert len(nodes)==1
                    call("input.setFiles",context=ctx,element={"sharedId":nodes[0]["sharedId"]},
                         files=[str(path.resolve())])
                session.set_file=set_file
            yield session
            call("session.end")
            ws.close()
        finally:
            for p in [ff]:
                if p.poll() is None:
                    p.terminate()
                    try:
                        p.wait(timeout=7)
                    except subprocess.TimeoutExpired:
                        p.kill()
                        p.wait()

with tempfile.TemporaryDirectory() as folder,firefox(os.getenv("URL","http://127.0.0.1:8101/"),folder) as f:
 ev=f.evaluate
 def press(sel):ev(f'document.querySelector({json.dumps(sel)}).click()')
 def btn(name):ev("Array.from(document.querySelectorAll('button')).find(el=>el.textContent.trim()==="+json.dumps(name)+").click()")
 def ready():
  until(lambda:ev("document.title!=='TempleOS · Launch'||!document.getElementById('message').hidden"))
  assert ev('document.title')!='TempleOS · Launch',ev('document.body.innerText')
  time.sleep(.3)
 def leave():
  press("#home")
  btn("Dispose session");btn("Discard changes")
  until(lambda:ev("document.querySelector('#session').hidden"))
 def raw():
  return ev('document.querySelector("iframe").contentDocument.querySelector("canvas").toDataURL()')
 def check(n,*s):
  im=Image.open(io.BytesIO(base64.b64decode(raw().split(',')[1]))).convert("RGB")
  out=read_screen(im)
  assert all(t in out for t in s),(n,out[:1000])
  print("PASS",n,im.size,*s)
 def cmd(s):f.send(s+"\n")
 def wait_text(selector,expected):
  until(lambda:ev(f"document.querySelector({json.dumps(selector)}).innerText.includes({json.dumps(expected)})"))
 def remember():
  ev("window.testGuest=document.querySelector('iframe')")
 def same_guest():
  return ev("window.testGuest.isConnected && document.querySelector('iframe')===window.testGuest")
 def restarted():
  until(lambda:ev("!window.testGuest.isConnected && document.querySelectorAll('iframe').length===1 && !document.querySelector('#controls').open"))
  ready()
 def ended(title):
  wait_text("#message","Synced to "+title)
  assert ev("document.querySelector('#session').hidden && !document.querySelector('iframe')")
 def local_download(action):
  destination=Path(folder)/item.name
  assert not destination.exists()
  btn(action)
  wait_text("#heading","Verify local disk")
  wait_text("#content",item.name)
  until(lambda:destination.is_file() and destination.stat().st_size>80 and not list(Path(folder).glob("*.part")))
  assert same_guest()
  return destination
 until(lambda:ev("!document.querySelector('#launch').disabled"))
 f.capture("firefox-launcher")
 press("#launch");ready()
 check("live CD","Take Tour","T:/Home>")
 cmd('FileWrite("Check.HC","7*8;",4);')
 cmd('#include "Check";')
 check("file created","=56")
 press("#disks");btn("Save in browser")
 until(lambda:ev("document.querySelector('#info').innerText.includes('Saved in this browser')"))
 print("PASS saved browser disk")
 btn("Download disk (.tvol)")
 item=until(lambda:next((p for p in Path(folder).glob("*.tvol") if p.stat().st_size>80),None))
 print("PASS download",item.stat().st_size)
 # Keep the original input out of Downloads so an exact name is observable.
 (Path(folder)/"original").mkdir()
 item=item.rename(Path(folder)/"original"/item.name)
 original=hashlib.sha256(item.read_bytes()).digest()
 press("#close");leave()
 press("input[value=browser]");press("#launch");ready()
 check("browser disk","Take Tour","NO","T:/Home>")
 cmd('#include "Check";')
 check("browser file","=56")
 press("#screen");btn("Fit window · Adaptive resolution");time.sleep(.5)
 check("resized","=56")
 cmd('FileWrite("Now.HC","11*8;",5);')
 remember();press("#home")
 assert ev("document.querySelector('#syncTarget').value==='browser'")
 btn("Sync now");wait_text("#info","Synced to Browser disk")
 assert same_guest()
 press("#close")
 leave();press("#launch");ready()
 cmd('#include "Now";');check("browser Sync now survived disposal","=88")
 cmd('FileWrite("Next.HC","11*9;",5);')
 remember();press("#home");btn("Sync to new session");restarted()
 cmd('#include "Next";');check("browser Sync to new session","=99")
 cmd('FileWrite("End.HC","12*9;",5);')
 press("#home");btn("Sync & end session");ended("Browser disk")
 press("#launch");ready()
 cmd('#include "End";');check("browser Sync & end session","=108")
 leave()
 press("input[value=file]");f.set_file("#oneFile",item)
 until(lambda:ev("document.getElementById('files').options.length===1"))
 press("#launch");ready();cmd('#include "Check";');check("local file","=56")
 cmd('FileWrite("Local.HC","13*9;",5);')
 remember();press("#home")
 assert ev("document.querySelector('#syncTarget').value==='local' && !document.querySelector('#autoSync')")
 disk=local_download("Sync & end session")
 assert hashlib.sha256(disk.read_bytes()).digest()!=original
 # One byte differs. The name and length alone must not authorize teardown.
 wrong=Path(folder)/"wrong"/item.name
 wrong.parent.mkdir()
 altered=bytearray(disk.read_bytes());altered[-1]^=1
 wrong.write_bytes(altered)
 f.set_file("#verifyFile",wrong)
 wait_text("#info","doesn’t match")
 assert same_guest()
 f.capture("firefox-disk-mismatch")
 btn("Back to session");press("#close")
 cmd('#include "Local";');check("mismatch and cancellation preserved guest","=117")
 disk.rename(wrong.parent/"canceled.tvol")
 press("#home");disk=local_download("Sync now")
 f.set_file("#verifyFile",disk);wait_text("#info","Synced to "+item.name)
 assert same_guest()
 print("PASS Firefox verified download with original filename",item.name)
 f.capture("firefox-disk-verified")
 press("#close")
 cmd('FileWrite("Local2.HC","14*9;",5);')
 disk.rename(wrong.parent/"first.tvol")
 press("#home");disk=local_download("Sync to new session")
 f.set_file("#verifyFile",disk);restarted()
 cmd('#include "Local2";');check("local verified restart","=126")
 disk.rename(wrong.parent/"second.tvol")
 cmd('FileWrite("Local3.HC","15*9;",5);')
 remember();press("#home");disk=local_download("Sync & end session")
 f.set_file("#verifyFile",disk);ended(item.name)
 assert hashlib.sha256(item.read_bytes()).digest()==original
 print("PASS original disk unchanged, final download",disk.stat().st_size,hashlib.sha256(disk.read_bytes()).hexdigest())
 press("#launch");ready()
 cmd('#include "Local3";');check("local verified end and relaunch","=135")
 leave()
 press("#install");btn("Download installed disk")
 until(lambda:ev("document.querySelector('#heading').textContent==='Disk installed'"),50)
 big=until(lambda:next((p for p in Path(folder).glob("*.tvol") if p.stat().st_size>30<<20),None))
 print("PASS installed disk",big.stat().st_size)
 btn("Boot installed disk");ready();cmd("22*3;");check("fresh install","=66")
 print("PASS Firefox launcher")
