"""Exercise the unpacked window extension in a disposable Chromium Linux desktop.

Run from the unpacked build with the launcher already served. Requires Python
Playwright, Pillow, Weston, Xwayland, XTest, xprop, Metacity and full Chromium.
Set URL, CHROME_BINARY, ADDON and SCREENSHOTS as needed. Never uses a logged-in
desktop. The private Xwayland peer PID is verified before native input.
"""
from contextlib import ExitStack
from pathlib import Path
from PIL import Image
from playwright.sync_api import sync_playwright
import base64, ctypes as C, hashlib, io, json, os, re, select, shutil, socket
import struct, subprocess, sys, tempfile, time

if not __debug__: raise SystemExit("Enable assertions")
url = os.getenv("URL", "http://127.0.0.1:8101/")
addon = Path(os.environ.get("ADDON", "../TempleOS-Fullscreen-140")).resolve()
out = Path(os.getenv("SCREENSHOTS", "chromium-window")).resolve()
out.mkdir(parents=True, exist_ok=True)
maximized = "--maximized" in sys.argv
exe = os.getenv("CHROME_BINARY") or shutil.which("chromium-browser") or shutil.which("chromium")
sys.path.insert(0, "tests")
import heldinput as ui


def log(*args):
    print(*args, flush=True)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def inputs():
    return dict(launcher=digest(Path('launch.js')), kernel=digest(Path('temple.wasm')),
                addon={p.name:digest(p) for p in sorted(addon.iterdir())
                       if p.suffix in (".js",".json")})


def exercise(browser, desktop, verify, key):
    page = browser.pages[0]
    page.set_default_timeout(14000)
    errors = []
    page.on("pageerror", lambda e:errors.append(str(e)))
    page.on("console", lambda m:log(m.type,m.text[:180]) if m.type=="error" else None)
    page.add_init_script("""window.windowChecks=[];
       for (const event of ['temple-window-changed','temple-window-error','fullscreenchange','fullscreenerror'])
           document.addEventListener(event, e=>windowChecks.push([event,e.detail]),true);
       document.addEventListener('click',e=>{
          const btn=e.target.closest('button');
          if(btn)windowChecks.push([btn.id,e.isTrusted]);
       },true);
       window.escapes=[];
       for(const type of ['keydown','keyup'])addEventListener(type,e=>{
          if(e.code==='Escape')escapes.push([type,e.repeat,e.isTrusted]);
       },true);""")
    ev = page.evaluate
    wait = page.wait_for_function
    page.goto(url)
    try:
        wait("document.documentElement.dataset.templeWindow==='ready'")
        log("PASS unpacked extension ready", [w.url for w in browser.service_workers])
        page.click("#launch")
        wait("document.title==='TempleOS · Live CD'")
        page.locator("#tools #expand").wait_for()
        time.sleep(.4)
        verify()
        def prop(*args):
            return subprocess.check_output(["xprop",*args],env=desktop,text=True)
        candidates = []
        for win in re.findall(r'0x[0-9a-f]+',prop('-root','_NET_CLIENT_LIST')):
            desc = prop('-id',win,'WM_CLASS','_NET_WM_NAME')
            if 'TempleOS' in desc and 'chrom' in desc.lower():
                candidates.append(win)
                log("Window",desc.strip())
        assert len(candidates)==1,candidates
        win = candidates[0]

        def state(name):
            verify()
            a = ev("""[innerWidth,innerHeight,outerWidth,outerHeight,screen.width,screen.height,
                       !!document.fullscreenElement,matchMedia('(display-mode: fullscreen)').matches,
                       document.querySelector('#tools').hidden]""")
            flags = prop('-id',win,'_NET_WM_STATE')
            native = "_NET_WM_STATE_FULLSCREEN" in flags
            if not native and maximized and name!="held":
                assert all('_NET_WM_STATE_MAXIMIZED_'+axis in flags for axis in ('VERT','HORZ')),flags
                log("Resting window is maximized",flags.strip())
            page.screenshot(path=out/(name+".png"))
            log(name,"inner, outer, screen, DOM, media, toolbar hidden",a,"X11 fullscreen",native)
            assert not a[6] and a[7]==native,a
            assert not errors,errors
            return a

        def read():
            data = ev("document.querySelector('iframe').contentDocument.querySelector('canvas').toDataURL()")
            img = Image.open(io.BytesIO(base64.b64decode(data.split(',')[1])))
            return ui.read_screen(img)

        def command(text):
            page.keyboard.type(text)
            page.keyboard.press('Enter')
            time.sleep(.25)

        def enter(tag):
            page.click('#expand')
            wait("matchMedia('(display-mode: fullscreen)').matches && outerWidth===screen.width && outerHeight===screen.height && document.querySelector('#tools').hidden")
            time.sleep(.7)
            full=state(tag)
            assert full[7:] == [True,True] and full[1]>before[1]
            return full

        def leave(tag):
            if ev("document.querySelector('#tools').hidden"):
                page.click('#reveal')
            page.click('#expand')
            wait("!matchMedia('(display-mode: fullscreen)').matches && !document.querySelector('#tools').hidden")
            time.sleep(.65)
            normal=state(tag)
            assert normal==before,(normal,before)
            log('PASS trusted toolbar click restored original window geometry')

        def hold(seconds):
            command('Clear;')
            command('GetKey;')
            assert 'GetKey;' in read() and 'ans=' not in read(),read()[:240]
            ev("document.querySelector('iframe').contentWindow.escapes.length=0")
            assert ev("document.activeElement===document.querySelector('iframe') && document.hasFocus()")
            key(win,seconds)
            time.sleep(.6)
            events=ev("document.querySelector('iframe').contentWindow.escapes")
            physical = [e for e in events if e[2]]
            forwarded = [e[0] for e in events if not e[2]]
            log("Physical Escape",seconds,"s",len(physical),"events",sum(e[1] for e in physical),"repeats, guest forwarding",forwarded)
            assert physical and physical[0][0]=="keydown"
            assert forwarded==(["keydown","keyup"] if seconds<1 else [])
            return read()

        before=state("before")
        assert not any(before[6:]) and (maximized or before[2:4]!=before[4:6])
        full=enter("entered")
        result=hold(.09)
        assert state("tap")==full and '=27' in result,result[:250]
        command("6*7;")
        assert "=42" in read()
        log("PASS Escape tap delivered 27, 6*7 returned 42, native window stayed fullscreen")
        leave("restored")
        full=enter("again")
        result=hold(1.75)
        held=state("held")
        assert not held[-1] and 'GetKey;' in result and 'ans=' not in result,result[:250]
        page.keyboard.press('q')
        time.sleep(.4)
        assert '=113' in read(),read()[:250]
        log('PASS hold returned toolbar, GetKey remained pending until q=113')
        if held[7]:
            leave("exit")
        else:
            # The browser can exit on a long hold independently of the
            # extension and choose normal or maximized window geometry.
            log("Browser handled long-Escape exit. Geometry matched initial",held==before)
        events=ev("windowChecks")
        assert not any(event in ('fullscreenerror','fullscreenchange','temple-window-error') for event,_ in events),events
        assert sum(event=='expand' and value is True for event,value in events)>=3,events
        assert ["reveal",True] in events
        assert not errors,errors
        log("PASS physical Escape and trusted toolbar clicks with no DOM fullscreen")
    except Exception:
        page.screenshot(path=out/"failure.png")
        raise
    finally:
        log("Launcher events",ev("windowChecks"),"errors",errors)


def main():
    original=inputs()
    log("Bound inputs",json.dumps(original))
    assert (addon/'manifest.json').is_file()
    with tempfile.TemporaryDirectory() as temp, ExitStack() as stack:
        root=Path(temp)
        env={k:os.environ[k] for k in ('PATH','LANG','PYTHONPATH','PLAYWRIGHT_BROWSERS_PATH') if k in os.environ}
        env.update(XDG_RUNTIME_DIR=temp,HOME=temp,WAYLAND_DISPLAY='private140',
                   GDK_BACKEND='x11',DBUS_SESSION_BUS_ADDRESS='unix:path='+temp+'/none',NO_AT_BRIDGE='1')
        def proc(name,*args,pass_fds=()):
            logfile=stack.enter_context((out/(name+'.log')).open("w"))
            p=subprocess.Popen([name,*args],env=env,stderr=logfile,stdout=logfile,pass_fds=pass_fds)
            def stop():
                if p.poll() is None:
                    p.terminate()
                    try:p.wait(timeout=4)
                    except subprocess.TimeoutExpired:p.kill();p.wait()
            stack.callback(stop)
            return p
        weston=proc("weston","--backend=headless","--socket=private140","--no-config",
                    "--width=1600","--height=1000","--idle-time=0")
        for _ in range(100):
            if (root/"private140").is_socket():break
            time.sleep(.05)
        assert weston.poll() is None and (root/"private140").is_socket()
        auth=root/'Xauth'
        def field(b):return struct.pack('!H',len(b))+b
        auth.write_bytes(b'\xff\xff'+field(b'')+field(b'')+field(b'MIT-MAGIC-COOKIE-1')+field(os.urandom(16)))
        env["XAUTHORITY"]=str(auth)
        r,fd=os.pipe()
        x=proc("Xwayland","-displayfd",str(fd),"-geometry","1440x900","-auth",str(auth),
               "-nolisten","tcp","-noreset",pass_fds=(fd,))
        os.close(fd)
        assert select.select([r],[],[],8)[0]
        env["DISPLAY"]=":"+str(int(os.fdopen(r,"rb").readline()))
        assert env["DISPLAY"]!=os.getenv("DISPLAY")
        os.environ.clear();os.environ.update(env)
        lib=C.CDLL('libX11.so.6')
        xt=C.CDLL('libXtst.so.6')
        lib.XOpenDisplay.restype=C.c_void_p
        d=C.c_void_p(lib.XOpenDisplay(env["DISPLAY"].encode()))
        assert d
        def verify():
            assert weston.poll() is None and x.poll() is None
            with socket.fromfd(lib.XConnectionNumber(d),socket.AF_UNIX,socket.SOCK_STREAM) as sock:
                assert struct.unpack('3i',sock.getsockopt(socket.SOL_SOCKET,socket.SO_PEERCRED,12))[0]==x.pid
        verify()
        wm=proc("metacity","--sm-disable")
        time.sleep(.7)
        assert wm.poll() is None
        log("Verified private Weston and peer PID Xwayland, metacity",weston.pid,x.pid,wm.pid)

        def key(win,duration):
            verify()
            assert wm.poll() is None
            lib.XSetInputFocus(d,int(win,16),2,0)
            lib.XSync(d,0)
            code=lib.XKeysymToKeycode(d,0xff1b)
            assert code>0
            for value in (1,0):
                verify()
                assert xt.XTestFakeKeyEvent(d,code,value,0)
                lib.XSync(d,0)
                time.sleep(duration if value else .06)

        pw=stack.enter_context(sync_playwright())
        browser=pw.chromium.launch_persistent_context(root/'profile',executable_path=exe,
            headless=False,no_viewport=True,env=env,ignore_default_args=['--disable-extensions'],
            args=['--ozone-platform=x11',*(['--start-maximized'] if maximized else ['--window-size=1120,710','--window-position=0,0']),
                  '--disable-gpu','--no-first-run','--disable-extensions-except='+str(addon),
                  '--load-extension='+str(addon)])
        stack.callback(browser.close)
        log("Chromium",browser.browser.version)
        if "--probe" in sys.argv:
            if not browser.service_workers:browser.wait_for_event("serviceworker",timeout=7000)
            log("Extension workers",[w.url for w in browser.service_workers])
            assert any(w.url.endswith("/window.js") for w in browser.service_workers)
            return
        exercise(browser,env,verify,key)
        assert inputs()==original,'Inputs changed while testing'

if __name__=='__main__':main()
