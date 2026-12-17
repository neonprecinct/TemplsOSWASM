"""Live-input, focus and presentation tests using disposable desktop browsers."""
import argparse,base64,hashlib,io,json,os,re,shutil,socket,subprocess,tempfile,time
from pathlib import Path
from contextlib import contextmanager
from PIL import Image

font = [
    int(x, 16)
    for x in re.findall(rb"0x[0-9A-Fa-f]{16}", Path("screen.inc").read_bytes())[:256]
]
rev = bytes(int(f"{x:08b}"[::-1], 2) for x in range(256))
chars = {font[i].to_bytes(8, "little").translate(rev): chr(i) for i in range(32, 127)}
# Blink swaps foreground and background every half second. Accept either
# polarity only when all 64 raster bits match a glyph in the original font.
for shape, char in list(chars.items()):
    chars.setdefault(bytes(b ^ 255 for b in shape), char)


def read_screen(img):
    img = img.convert("L").point([255] * 255 + [0], mode="1")
    raw = img.tobytes()
    stride = (img.width + 7) // 8
    return "\n".join(
        "".join(
            chars.get(raw[y * stride + x : (y + 8) * stride + x : stride], "?")
            for x in range(1, 79)
        ).rstrip()
        for y in range(16, img.height - 7, 8)
    )


PRELOAD=Path(__file__).with_name("inputwatch.js").read_text()
KEYS={"Control":"\ue009","Alt":"\ue00a","c":"c","ArrowLeft":"\ue012","ArrowRight":"\ue014","ArrowUp":"\ue013","ArrowDown":"\ue015","Enter":"\ue007","Escape":"\ue00c"}
@contextmanager
def chromium_tabs(url,display=None):
    # Playwright enables emulated focus on every page, even over CDP.
    # Connect to a fresh full Chromium directly for real visibility events.
    from websockets.sync.client import connect
    exe=shutil.which("chromium-browser") or shutil.which("chromium") or shutil.which("google-chrome")
    if not exe:raise RuntimeError("Lifecycle requires Chromium with tabs")
    with tempfile.TemporaryDirectory() as td:
        port=Path(td,"DevToolsActivePort")
        log=Path(td,"stderr")
        with log.open('wb') as outfile:
            mode=["--headless"] if display is None else ["--ozone-platform=x11","--window-size=1370,910"]
            process=subprocess.Popen([exe,*mode,"--no-first-run","--no-default-browser-check",
                "--remote-debugging-port=0","--user-data-dir="+td,"about:blank"],env=display,stdout=subprocess.DEVNULL,stderr=outfile)
        try:
            for _ in range(150):
                if port.exists() and len(port.read_text().splitlines())>=2:break
                if process.poll() is not None:raise RuntimeError(log.read_text()[-700:])
                time.sleep(.1)
            else:raise TimeoutError("Chromium did not start")
            num,endpoint=port.read_text().splitlines()[:2]
            with connect("ws://127.0.0.1:"+num+endpoint,proxy=None,max_size=12<<20) as ws:
                seq=0
                def call(method,session=None,**params):
                    nonlocal seq
                    seq+=1
                    obj=dict(id=seq,method=method,params=params)
                    if session:obj["sessionId"]=session
                    ws.send(json.dumps(obj))
                    while True:
                        r=json.loads(ws.recv(timeout=45))
                        if r.get("id")!=seq:continue
                        if "error" in r:raise RuntimeError(str(r))
                        return r["result"]
                target=next(x['targetId'] for x in call("Target.getTargets")["targetInfos"] if x['type']=='page')
                def attach(t):return call("Target.attachToTarget",targetId=t,flatten=True)["sessionId"]
                tab=attach(target)
                call("Page.enable",tab)
                call("Runtime.enable",tab)
                call("Emulation.setDeviceMetricsOverride",tab,width=1280,height=776,deviceScaleFactor=1,mobile=False)
                call("Page.addScriptToEvaluateOnNewDocument",tab,source=PRELOAD)
                def ev(expr):
                    result=call("Runtime.evaluate",tab,expression=expr,returnByValue=True)
                    if "exceptionDetails" in result:raise RuntimeError(str(result)[:560])
                    return result["result"].get("value")
                def nav():
                    print("navigating",call("Page.navigate",tab,url=url),flush=True)
                    for _ in range(450):
                        if ev("!!window.inputWatch && document.readyState==='complete'"):return
                        time.sleep(.03)
                    print(ev("[location.href,document.readyState,!!window.inputWatch,document.body.innerText.slice(0,350)]"))
                    raise RuntimeError("Navigation timed out")
                def snap():
                    png=call("Page.captureScreenshot",tab)["data"]
                    return Image.open(io.BytesIO(base64.b64decode(png))).convert("RGB")
                def event(k,up=False,dest=tab):
                    code=k if len(k)>1 else "Key"+k.upper() if k.isalpha() else ""
                    keycode=dict(ArrowUp=38,ArrowDown=40,Enter=13,Escape=27).get(k,0)
                    call("Input.dispatchKeyEvent",dest,type="keyUp" if up else "rawKeyDown",code=code,key=k,
                         windowsVirtualKeyCode=keycode,nativeVirtualKeyCode=keycode)
                def send(s):
                    for ch in s:
                        k="Enter" if ch=="\n" else ch
                        event(k);event(k,True)
                def suspend(order):
                    other=call("Target.createTarget",url="about:blank",newWindow=False,background=False)["targetId"]
                    call("Target.activateTarget",targetId=other)
                    spare=attach(other)
                    for k in order:event(k,True,spare)
                    print("switched",ev("[document.visibilityState,document.hasFocus(),inputWatch.events]"),flush=True)
                    def restore():
                        call("Target.activateTarget",targetId=target)
                        call("Target.closeTarget",targetId=other)
                    return restore
                try:
                    yield call("Browser.getVersion")["product"],nav,ev,send,event,lambda k:event(k,True),snap,None,None,suspend
                finally:
                    call("Browser.close")
        finally:
            try:process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()

@contextmanager
def chromium(url):
    from playwright.sync_api import sync_playwright
    with sync_playwright() as w:
        b=w.chromium.launch()
        p=b.new_page(viewport={"width":1280,"height":776})
        p.add_init_script(PRELOAD)
        def nav():
            p.goto(url,wait_until="domcontentloaded")
        def snap():
            return Image.open(io.BytesIO(p.screenshot())).convert("RGB")
        def send(s):
            for item in s.splitlines():
                p.keyboard.type(item)
                p.keyboard.press("Enter")
        def blur(order):
            p.evaluate("""()=>{const f=document.createElement('iframe');f.id='blurtest';f.style.cssText='position:absolute;left:0;top:0;width:4px;height:4px';
                document.body.append(f);f.contentWindow.focus()}""")
            for key in order:p.keyboard.up(key)
            return lambda:p.evaluate('document.querySelector("#blurtest").remove()')
        def burst():
            for key in ("ArrowLeft","ArrowRight","ArrowLeft","ArrowRight"):
                p.keyboard.press(key)
                time.sleep(.037)
        def button(pressed,right=False):
            which="right" if right else "left"
            if pressed:p.mouse.down(button=which)
            else:p.mouse.up(button=which)
        pointer=(p.mouse.move,button,lambda direction:p.mouse.wheel(0,direction*120),
                 lambda width,height:p.set_viewport_size({"width":width,"height":height}))
        yield b.version,nav,p.evaluate,send,p.keyboard.down,p.keyboard.up,snap,blur,burst,None,pointer
        b.close()

@contextmanager
def firefox(url,display=None):
    from websockets.sync.client import connect
    with tempfile.TemporaryDirectory() as td:
        root=Path(td)
        (root/"user.js").write_text('user_pref("browser.shell.checkDefaultBrowser",false);\nuser_pref("browser.startup.page",0);\n')
        with socket.socket() as sock:
            sock.bind(("127.0.0.1",0))
            port=sock.getsockname()[1]
        log=root/"log"
        mode=["--headless"] if display is None else []
        environment=(dict(os.environ,HOME=td,MOZ_HEADLESS="1",MOZ_HEADLESS_WIDTH="1280",MOZ_HEADLESS_HEIGHT="776")
                     if display is None else dict(display,HOME=td,MOZ_ENABLE_WAYLAND="0"))
        ff=subprocess.Popen(["firefox",*mode,"--no-remote","--profile",td,"--remote-debugging-port",str(port),"about:blank"],
            env=environment,
            stdout=subprocess.DEVNULL,stderr=log.open("wb"))
        try:
            for _ in range(150):
                if ff.poll() is not None:
                    raise RuntimeError(log.read_text(errors="replace")[-480:])
                try:
                    ws=connect(f"ws://127.0.0.1:{port}/session",open_timeout=2,proxy=None,max_size=12<<20)
                    break
                except OSError:time.sleep(.1)
            else:raise TimeoutError("Firefox did not start")
            seq=0
            def call(method,**params):
                nonlocal seq
                seq+=1
                ws.send(json.dumps(dict(id=seq,method=method,params=params)))
                while True:
                    obj=json.loads(ws.recv(timeout=100))
                    if obj.get("id")!=seq:continue
                    if "error" in obj:raise RuntimeError(str(obj)[:560])
                    return obj["result"]
            version=call("session.new",capabilities={})["capabilities"]["browserVersion"]
            ctx=call("browsingContext.getTree")["contexts"][0]["context"]
            call("browsingContext.setViewport",context=ctx,viewport=dict(width=1280,height=776),devicePixelRatio=1)
            call("script.addPreloadScript",functionDeclaration="()=>{"+PRELOAD+"}")
            def nav():call("browsingContext.navigate",context=ctx,url=url,wait="complete")
            def ev(expr):
                r=call("script.evaluate",expression="JSON.stringify(("+expr+"))",target={"context":ctx},awaitPromise=True)
                if r["type"]!="success":raise RuntimeError(str(r)[:1000])
                v=r["result"].get("value")
                return json.loads(v) if v else None
            def actions(items):call("input.performActions",context=ctx,actions=[{"type":"key","id":"kbd","actions":items}])
            def press(key,up):
                actions([{"type":"keyUp" if up else "keyDown","value":KEYS.get(key,key)}])
            def send(s):
                actions([{"type":event,"value":"\ue007" if ch=="\n" else ch} for ch in s for event in ("keyDown","keyUp")])
            def snap():
                return Image.open(io.BytesIO(base64.b64decode(call("browsingContext.captureScreenshot",context=ctx)["data"]))).convert("RGB")
            def blur(order):
                other=call("browsingContext.create",type="tab",background=False)["context"]
                call("browsingContext.activate",context=other)
                call("input.performActions",context=other,actions=[{"type":"key","id":"kbd","actions":[{"type":"keyUp","value":KEYS[k]} for k in order]}])
                def restore():
                    call("browsingContext.activate",context=ctx)
                    call("browsingContext.close",context=other)
                return restore
            def burst():
                items=[]
                for key in ("ArrowLeft","ArrowRight","ArrowLeft","ArrowRight"):
                    items.extend([{"type":"keyDown","value":KEYS.get(key,key)},
                                  {"type":"keyUp","value":KEYS.get(key,key)},
                                  {"type":"pause","duration":37}])
                actions(items)
            cursor=[0,0]
            def mouse(action):
                call("input.performActions",context=ctx,actions=[{"type":"pointer","id":"mouse","parameters":{"pointerType":"mouse"},"actions":[action]}])
            def move(x,y):
                cursor[:]=[x,y]
                mouse(dict(type="pointerMove",x=x,y=y,duration=20))
            def button(pressed,right=False):
                mouse(dict(type="pointerDown" if pressed else "pointerUp",button=2 if right else 0))
            def wheel(direction):
                scroll=dict(type="scroll",x=cursor[0],y=cursor[1],deltaX=0,deltaY=direction*120,duration=0)
                call("input.performActions",context=ctx,actions=[{"type":"wheel","id":"wheel","actions":[scroll]}])
            def resize(width,height):
                call("browsingContext.setViewport",context=ctx,viewport=dict(width=width,height=height),devicePixelRatio=1)
            yield version,nav,ev,send,lambda k:press(k,0),lambda k:press(k,1),snap,blur,burst,blur,(move,button,wheel,resize)
            call("session.end")
            ws.close()
        finally:
            ff.terminate()
            try:ff.wait(timeout=6)
            except subprocess.TimeoutExpired:
                ff.kill()
                ff.wait()

def run(browser,driver,options):
    version,nav,ev,send,down,up,snap,blur,burst,suspend,*extra=driver
    if extra:move,button,wheel,resize=extra[0]
    print(browser,version,flush=True)
    def check(expr,timeout=15):
        end=time.monotonic()+timeout
        while time.monotonic()<end:
            if ev(expr):return
            time.sleep(.04)
        raise AssertionError((expr,ev("inputWatch.errors")))
    def info():return ev("inputWatch.info()")
    def tap(k):down(k);up(k)
    def scope(name,game):
        nav()
        check('!document.querySelector("output")')
        send('nnClear;\n#include "::/Demo/Games/'+game+'";\n')
        if game=="Talons":
            check('''(()=>{const d=document.querySelector("canvas").getContext("2d");
               const at=(x,y)=>d.getImageData(x,y,1,1).data.join();
               return at(475,280)==="85,255,255,255"&&at(482,466)==="85,255,85,255"&&at(640,388)==="0,0,0,255";})()''',120)
        time.sleep(.22)
        state=ev("inputWatch.start('"+name+"')")
        print(name,state[1],flush=True)
        return state[1]
    def data():
        return ev("({sounds:inputWatch.sounds,events:inputWatch.events,frames:inputWatch.frames,calls:inputWatch.calls,errors:inputWatch.errors})")
    def save(case,row):
        row.update(browser=browser,version=version,case=case)
        row["module"]=hashlib.sha256(Path("temple.wasm").read_bytes()).hexdigest()
        row["adapter"]=hashlib.sha256(Path("browser.js").read_bytes()).hexdigest()
        (options.out/(browser+"-"+case+".json")).write_text(json.dumps(row)+"\n")
        assert not row.get("errors"),row.get("errors")
    def finish():
        ev("inputWatch.stop()")
        tap("Escape")
        check("inputWatch.info()[1]===0")
        time.sleep(.08)
        send('6*7;\n')
        time.sleep(.1)
        text=read_screen(snap())
        assert "ans=0x0000002A=42" in text,text[-1200:]
    if "blur" in options.tests:
        for reverse in (False,True):
            start=scope("Halogen","Halogen")
            down("ArrowUp");time.sleep(.06);down("ArrowRight");time.sleep(.16)
            before=info()
            order=["ArrowRight","ArrowUp"] if reverse else ["ArrowUp","ArrowRight"]
            restore=blur(order)
            time.sleep(.14)
            blurred=info()
            restore()
            time.sleep(.08)
            stabilized=info()
            time.sleep(.18)
            returned=info()
            down("ArrowLeft");time.sleep(.13);up("ArrowLeft")
            time.sleep(.1)
            restart=info()
            result=dict(start=start,before=before,blurred=blurred,stabilized=stabilized,returned=returned,restart=restart,**data())
            save("blur"+str(int(reverse)),result)
            print('blur',before,blurred,returned,restart,flush=True)
            finish()
            assert before[4]==0x55 and not blurred[4] and not returned[4] and not restart[4]
            assert any(e[1] in ("blur","hidden") and e[4] and not e[3] for e in result['events'])
            assert start[2]==start[3]==returned[2]==returned[3]==restart[2]==restart[3]
            assert stabilized[-1][:2]==returned[-1][:2] and restart[-1][0]<returned[-1][0]

    if "Readers" in options.tests:
        nav()
        check('!document.querySelector("output")')
        send("nnClear;\nI64 lhs=GetKey,rhs=GetKey;1000*lhs+rhs;\n")
        first=ev("inputWatch.start('Readers')")[1]
        assert first[1]==1 and first[2]==first[3]
        def cycle():
            down("Control");down("Alt");tap("n");up("Alt");up("Control")
            time.sleep(.06)
        cycle()
        send("I64 one=GetKey,two=GetKey;1000*one+two;\n")
        check("inputWatch.peer()")
        second=info()
        assert second[1]==1 and first[2]==second[2] and second[2]!=second[3]
        marks=[]
        for key,owner in [("x",second[3]),("a",first[3]),("y",second[3]),("b",first[3])]:
            assert info()[3]==owner
            tap(key)
            marks.append([key,info(),ev("inputWatch.peer()")])
            if key!="b":cycle()
        assert marks[0][2] and not marks[2][2]
        assert marks[2][1][1]==1 and marks[3][1][1]==0
        shot=snap()
        shot.save(options.out/(browser+"-Readers.png"))
        left=read_screen(shot)
        right=read_screen(shot.crop((640,0,1280,776)))
        print(browser,"alternating",first,second,marks,flush=True)
        save("Readers",dict(first=first,second=second,marks=marks,**data()))
        assert "=97098" in left and "=120121" in right,(left[-760:],right[-760:])
        ev("inputWatch.stop()")
        send("6*7;\n")
        assert "ans=0x0000002A=42" in read_screen(snap())
        print("PASS",browser,"Readers",flush=True)

    if "Lifecycle" in options.tests:
        start=scope("Halogen","Halogen")
        down("ArrowUp")
        time.sleep(.14)
        moving=info()
        assert moving[4]==17 and moving[-1][1]>0
        restore=suspend(["ArrowUp"])
        time.sleep(1.7)
        restore()
        time.sleep(.13)
        after=info()
        time.sleep(.45)
        stable=info()
        down("ArrowDown")
        time.sleep(.15)
        up("ArrowDown")
        time.sleep(.11)
        reply=info()
        row=dict(start=start,moving=moving,after=after,stable=stable,reply=reply,**data())
        save("Lifecycle",row)
        finish()
        print('tab',moving,after,stable,reply,flush=True)
        assert start[2]==stable[2]==stable[3]==reply[3]
        assert not after[4] and not stable[4] and not reply[4]
        assert after[-1][1]==stable[-1][1] and reply[-1][1]<stable[-1][1]
        hide=next(e[0] for e in row["events"] if e[1]=="hidden" and e[4])
        show=next(e[0] for e in row["events"] if e[1]=="visible" and e[4] and e[0]>hide)
        assert show-hide>1500 and not any(hide<t<show for t,*_ in row["sounds"])
        # Resume only the current voice. Stable speed should maintain the
        # corresponding pitch with no queued notes from the hidden period.
        assert len([x for x in row["sounds"] if show<=x[0]<stable[0]])<=2
        # Host alarm callbacks may poll early. Check actual guest motion
        # instead. Halogen advances speed*deltaSeconds road segments.
        wake=[x for x in row['calls'] if x[1]=='wakeTask']
        assert not any(hide<t<show for t,*_ in wake)
        prior=next(x for x in reversed(wake) if x[0]<=hide)
        expected=stable[7][1]*(stable[0]-show+hide-prior[0])/1000
        moved=stable[7][2]-prior[6][2]
        assert moved>0 and abs(moved-expected)<=2,(moved,expected)
        print("PASS",browser,"Lifecycle",show-hide,len(wake),flush=True)

    def install(name):
        nav()
        check('!document.querySelector("output")')
        src=" ".join(Path(name.lower()+".HC").read_text().split())
        send("nnClear;\n")
        for i in range(0,len(src),230):
            arg=json.dumps(src[i:i+230])
            send(('U8 *src=StrNew('+arg+'),*old;' if not i else 'old=src;src=MStrPrint("%s%s",old,'+arg+');Free(old);')+'\n')
        send('FileWrite("'+name+'.HC",src);Free(src);\n')

    if "PointerDrag" in options.tests:
        install("PointerDrag")
        send('#include "PointerDrag";\n')
        time.sleep(.15)
        initial=ev("inputWatch.start('PointerDrag')")[1]
        samples=[]
        def sample(width,height,x,y):
            move(x,y)
            time.sleep(.12)
            screenshot=snap()
            left=min(max(8,x-200),width-648)
            top=min(max(16,y+4),height-488)
            state=info()
            visible=screenshot.getpixel((left+33,top+49))
            print(browser,x,y,"client",left,top,"wheel",state[-1],"marker",visible,flush=True)
            screenshot.save(options.out/(browser+f"-pointer-{len(samples)}.png"))
            samples.append([width,height,x,y,left,top,state])
            assert visible==(170,0,0)
            # The guest mouse arrow may cover a corner. Check both sides
            # of all four client boundaries away from its hot spot.
            for a,b,dx,dy in [(left,top+80,-1,0),(left+639,top+80,1,0),
                              (left+80,top,0,-1),(left+80,top+479,0,1)]:
                assert screenshot.getpixel((a,b))==(0,170,0)
                assert screenshot.getpixel((a+dx,b+dy))!=(0,170,0)
        move(520,144);button(True)
        sample(1280,776,1,1)
        wheel(1)
        resize(997,731)
        check("document.querySelector('canvas').width===997")
        sample(997,731,995,1)
        sample(997,731,995,729)
        wheel(-1)
        sample(997,731,1,729)
        resize(1280,776)
        check("document.querySelector('canvas').width===1280")
        sample(1280,776,420,440)
        button(False)
        move(700,520)
        time.sleep(.12)
        assert snap().getpixel((253,337))==(170,0,0)
        trace=ev('inputWatch.pointer')
        save("PointerDrag",dict(initial=initial,samples=samples,pointer=trace,**data()))
        assert samples[1][-1][-1][0]==initial[-1][0]+1
        assert samples[3][-1][-1]==initial[-1]
        assert any(x[1]=="gotpointercapture" and x[4] for x in trace)
        assert any(x[1]=="lostpointercapture" and x[4] for x in trace)
        for _,_,x,y,*_ in samples:
            assert any(t[1]=="pointermove" and t[2]==x and t[3]==y and t[4] and t[5] for t in trace)
        finish()
        print("PASS",browser,"PointerDrag",flush=True)

    if "BreakTest" in options.tests:
        install("BreakTest")
        for i in range(11):
            send('Clear;\n#include "BreakTest";\n')
            time.sleep(.12)
            active=ev("inputWatch.start('BreakTest')")[1]
            assert active[1] and active[6] and active[7][1]==1,read_screen(snap())[-1400:]
            tap("Enter")
            time.sleep(.15)
            modal=info()
            shot=snap()
            if not i:shot.save(options.out/(browser+"-BreakTest-open.png"))
            # Read the centered popup using the ISO font table.
            assert "INNER WINDOW" in read_screen(shot.crop((320,148,960,628)))
            assert modal[7][0]>active[7][0] and modal[7][1]==1 and modal[6]>0
            down("Control");down("Alt");tap("c");up("Alt");up("Control")
            time.sleep(.15)
            closed=info()
            result=dict(active=active,modal=modal,closed=closed,**data())
            save(f"BreakTest-{i}",result)
            ev("inputWatch.stop()")
            assert not closed[1] and not closed[4] and not closed[6],closed
            send("6*7;\n")
            time.sleep(.1)
            shot=snap()
            if not i:shot.save(options.out/(browser+"-BreakTest-close.png"))
            text=read_screen(shot)
            assert 'BREAK CLEAN' in text and 'ans=0x0000002A=42' in text,text[-1200:]
            print(browser,'break',i,active,modal,closed,flush=True)
        print("PASS",browser,"BreakTest",flush=True)

    if "Pressure" in options.tests:
        install("Pressure")
        send('#include "Pressure";\n')
        time.sleep(.3)
        ready=ev("inputWatch.start('Pressure')")[1]
        print("Pressure",ready,flush=True)
        assert ready[1] and len(ready[-1])==8,read_screen(snap())[-1700:]
        time.sleep(5.1)
        seconds=[info()]
        shown=[]
        start=time.monotonic()
        deadline=start+30.1
        while time.monotonic()<deadline:
            burst()
            if time.monotonic()-start>=len(seconds):
                point=info()
                seconds.append(point)
                index=len(seconds)-1
                if index%5==1:
                    pic=snap()
                    # Browser-composited readback, independent of putImageData.
                    # The red block counts received keydowns and stays put
                    # during the screenshot. The green timer keeps moving.
                    x=336+point[-1][6]*37%540
                    assert pic.getpixel((x,410))==(170,0,0)
                    assert pic.getpixel((x-1,410))!=(170,0,0)
                    pic.save(options.out/(browser+f"-Pressure-{index}.png"))
                    shown.append([info()[0],hashlib.sha256(pic.crop((320,248,960,628)).tobytes()).hexdigest()])
                print(index,point,flush=True)
        if len(seconds)==30:seconds.append(info())
        time.sleep(.3)
        result=dict(ready=ready,seconds=seconds,shown=shown,**data())
        save("Pressure",result)
        finish()
        result.update(final=info(),workers=ev('inputWatch.workerDelay()'))
        save("Pressure",result)
        verify_pressure(result)
        print("PASS",browser,"Pressure",flush=True)

    for game in ("Halogen","Varoom","Talons"):
        if game not in options.tests and "holds" not in options.tests:continue
        group=[]
        for key in ("ArrowLeft","ArrowRight","ArrowUp","ArrowDown"):
            start=scope(game,game)
            if key=="ArrowDown":
                if game=="Halogen":
                    down("ArrowUp");time.sleep(.42);up("ArrowUp");time.sleep(.12)
                if game=="Varoom":
                    for i in range(20):tap("ArrowUp")
                    time.sleep(.12)
            case=game+"-"+key
            shown=[]
            def photograph(suffix):
                pic=snap()
                clip=pic.crop((320,248,960,628))
                shown.append([info()[0],hashlib.sha256(clip.tobytes()).hexdigest()])
                if suffix!="start":pic.save(options.out/(browser+"-"+case+"-"+suffix+".png"))
            photograph("start")
            initial=info()
            begin=time.monotonic()
            down(key)
            checkpoints=[(.26,"early"),(1.50,"middle"),(2.61,"late")]
            presses=0
            while time.monotonic()-begin<3.01 or checkpoints or presses<10:
                elapsed=time.monotonic()-begin
                if checkpoints and elapsed>=checkpoints[0][0]:
                    photograph(checkpoints.pop(0)[1])
                if elapsed>.32:down(key);presses+=1
                time.sleep(.034)
            held=info()
            up(key)
            released=info()
            time.sleep(.2)
            after=info()
            time.sleep(.28)
            settled=info()
            result=dict(initial=initial,held=held,released=released,after=after,settled=settled,shown=shown,**data())
            save(case,result)
            print(case,'pre',initial[-1],'held',held[-1],'q',held[5],'after',after[-1],settled[-1],len(shown),'screens',flush=True)
            finish()
            group.append(result)
        for key,row in zip(("ArrowLeft","ArrowRight","ArrowUp","ArrowDown"),group):
            verify_hold(game,key,row)
        print("PASS",browser,game,"trusted arrows, held frames and post-release state",flush=True)

def spread(values):
    a=sorted(values)
    return dict(count=len(a),median=round(a[len(a)//2],2),p95=round(a[len(a)*95//100],2),maximum=round(a[-1],2))

def verify_pressure(row):
    seconds=row['seconds']
    assert len(seconds)>=31 and seconds[-1][0]-seconds[0][0]>=29990
    assert row["workers"]<0 and row["final"][1]==row["final"][4]==row["final"][6]==0
    assert len(set(x[1] for x in row['shown']))>=5
    for a,b in zip(seconds,seconds[1:]):
        assert b[2]==b[3]==a[2] and b[5]==0
        assert all(x>y for x,y in zip(b[7],a[7])),(a,b)
        notes=[s for s in row['sounds'] if a[0]<=s[0]<b[0]]
        assert len(set(s[1] for s in notes))>1 and notes[-1][2]>notes[0][2]
    print("K07b","30 intervals",seconds[-1],flush=True)
    # Independent 40 and 125ms workers use absolute SleepUntil deadlines.
    # Check phase, not merely whether each adjacent gap looks reasonable.
    for meter,period in ((4,40),(7,125)):
        times={}
        for c in row["calls"]:
            if c[1]=="wakeWorkers":times.setdefault(c[6][meter],c[0])
        origin=min(t-n*period for n,t in times.items())
        late=[t-n*period-origin for n,t in times.items()]
        print("timer",period,"phase spread ms",spread(late),flush=True)
        assert max(late)<=2*period
    frames=[f for f in row['frames'] if f[5]]
    for f in frames:
        assert divmod(f[2],1280)==(336+(f[3][4]*5)%540,336+(f[3][6]*37)%540),f
    for label,begin,end in [('quiet',row['ready'][0],seconds[0][0]),('interactive',seconds[0][0],seconds[-1][0])]:
        # Retain the last upload per browser animation frame and count
        # visible changes, excluding unchanged redraws of a sleeping timer.
        presented={}
        for f in frames:
            if begin<=f[4]<end:presented[round(f[4])]=f
        changes=[]
        for f in presented.values():
            if not changes or changes[-1][2]!=f[2]:changes.append(f)
        gaps=[b[4]-a[4] for a,b in zip(changes,changes[1:])]
        print(label,"frame gaps ms",spread(gaps),"over 3 timer ticks",sum(x>120 for x in gaps),flush=True)
        assert max(gaps)<120
    # Each physical keydown increments exactly one HolyC meter. Correlate
    # guest entry, paint request, upload and subsequent RAF by this value.
    events=[e for e in row['events'] if e[1]=='keydown']
    assert all(e[4] for e in events)
    timing=[]
    for i,e in enumerate(events,1):
        guest=next(c for c in row['calls'] if c[1]=='keyEvent' and c[6][6]==i)
        paint=next(c for c in row['calls'] if c[1]=='paint' and c[6][6]==i)
        frame=next(f for f in frames if f[3][6]==i)
        timing.append((guest[0]-e[0],paint[2]-e[0],frame[0]-e[0],frame[4]-e[0],frame[5]-e[0]))
    for label,values in zip(("guest","paint","canvas","RAF1","RAF2"),zip(*timing)):
        print("keydown to",label,"ms",spread(values),flush=True)
    assert seconds[-1][-1][6]>=300 and len(events)==row['calls'][-1][6][6]

def verify_hold(game,key,row):
    a,h,r,z,d=[row[k] for k in ('initial','held','released','after','settled')]
    keys=[x for x in row["events"] if x[2]==key and x[0]>=a[0]-1]
    assert keys[0][1]=='keydown' and keys[-1][1]=='keyup' and all(k[4] for k in keys)
    assert h[0]-a[0]>=3000 and len(keys)>10,(key,len(keys),h[0]-a[0])
    bit={"ArrowUp":1,"ArrowLeft":2,"ArrowRight":4,"ArrowDown":8}[key]
    assert h[4]==bit*17 and not any(x[4] for x in (r,z,d)),(a,h,r,z,d)
    assert a[2]==h[2]==h[3]==d[2]==d[3] and 0<=h[5]<=3 and z[5]==d[5]==0,(a,h,r,z,d)
    assert len(row['shown'])==4 and all(t<=h[0] for t,_ in row['shown'])
    assert len(set(x[1] for x in row['shown']))>=2
    uploads=[f for f in row['frames'] if a[0]<f[0]<h[0] and 0<f[5]<h[0]]
    assert len(set(x[2] for x in uploads))>2
    axis=int(key in ("ArrowUp","ArrowDown"))
    sign=1 if key in ("ArrowRight","ArrowUp") else -1
    if game=="Talons" and axis:sign*=-1
    if game!="Talons" and key=="ArrowDown":assert a[-1][1]>0
    samples=[f[3][axis] for f in uploads if f[3]]
    assert any((s-a[-1][axis])*sign>0 for s in samples[:20]),(game,key,samples[:20])
    if game=="Halogen":
        # The road can crash during steering, and the brake stops at zero.
        # Both are explicit parts of the program. Movement must precede them.
        assert z[-1][axis]==d[-1][axis] and abs(h[-1][axis]-d[-1][axis])<=3
    if game=="Varoom":
        # A car coasts after release. Its steering rate remains constant
        # and speed can fall on grass even without another key.
        last=next(c[6] for c in reversed(row['calls']) if c[0]<keys[-1][0] and c[1]=='keyEvent')
        assert last[0]==r[-1][0]==z[-1][0]==d[-1][0] and d[-1][1]<=last[1]
    # Compare delivered scans with the DOM event times. The original Talons
    # simulation can correct pitch after release at the water surface.
    assert not any(c[1]=='keyEvent' and c[0]>r[0]+1 for c in row["calls"])

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("browsers",nargs="*",default=["chromium","firefox"])
    parser.add_argument("--tests",nargs="+",default=["blur"])
    parser.add_argument("--out",type=Path,default=Path("input-evidence"))
    opt=parser.parse_args()
    opt.out.mkdir(exist_ok=True,parents=True)
    server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
    try:
        url=server.stdout.readline().strip()
        assert url.startswith("http://127.0.0.1:"),url
        for name in opt.browsers:
            tests=opt.tests
            if name=="chromium" and "Lifecycle" in tests:
                opt.tests=["Lifecycle"]
                with chromium_tabs(url) as opened:run(name,opened,opt)
                opt.tests=[k for k in tests if k!="Lifecycle"]
            if opt.tests:
                with {"chromium":chromium,"firefox":firefox}[name](url) as opened:run(name,opened,opt)
            opt.tests=tests
    finally:
        server.terminate()
        server.wait()
if __name__=="__main__":main()
