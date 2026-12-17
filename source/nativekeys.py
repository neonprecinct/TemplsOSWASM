"""Deliver shortcut chords through a private virtual X server to full desktop browsers."""
import argparse,ctypes as c,json,os,select,struct,subprocess,tempfile,time
from contextlib import contextmanager
from pathlib import Path
from heldinput import chromium_tabs,firefox,read_screen

def stop(child):
    child.terminate()
    try:child.wait(timeout=5)
    except subprocess.TimeoutExpired:
        child.kill()
        child.wait()

@contextmanager
def private_display():
    # Temporary Wayland compositor, private Xauthority and server-assigned
    # display number. This process never opens the user's X display.
    with tempfile.TemporaryDirectory() as td:
        root=Path(td)
        xauth=root/"authority"
        def field(b):return struct.pack(">H",len(b))+b
        xauth.write_bytes(b"\xff\xff"+field(b"")+field(b"")+field(b"MIT-MAGIC-COOKIE-1")+field(os.urandom(16)))
        runtime=dict(os.environ,HOME=td,XDG_RUNTIME_DIR=td,WAYLAND_DISPLAY="testdisplay",
                     XAUTHORITY=str(xauth),GDK_BACKEND="x11",XDG_SESSION_TYPE="x11")
        for key in ("DISPLAY","DBUS_SESSION_BUS_ADDRESS","MOZ_HEADLESS","WAYLAND_SOCKET"):
            runtime.pop(key,None)
        log=root/"display.log"
        with log.open("wb") as stream:
            weston=subprocess.Popen(["weston","--no-config","--backend=headless",
                    "--width=1500","--height=1080","--socket=testdisplay","--idle-time=0"],
                    env=runtime,stdout=stream,stderr=stream)
            try:
                for _ in range(100):
                    if (root/"testdisplay").is_socket():break
                    if weston.poll() is not None:raise RuntimeError(log.read_text()[-900:])
                    time.sleep(.05)
                else:raise RuntimeError(log.read_text()[-900:])
                r,w=os.pipe()
                with os.fdopen(r,"rb") as reader:
                    xserver=subprocess.Popen(["Xwayland","-displayfd",str(w),"-nolisten","tcp",
                        "-auth",str(xauth),"-geometry","1480x1024","-noreset"],
                        env=runtime,pass_fds=(w,),stdout=stream,stderr=stream)
                    os.close(w)
                    try:
                        name=reader.readline().strip() if select.select([reader],[],[],6)[0] else b""
                        if not name.isdigit() or xserver.poll() is not None:
                            raise RuntimeError(log.read_text()[-1200:])
                        runtime["DISPLAY"]=":"+name.decode()
                        yield runtime
                    finally:stop(xserver)
            finally:stop(weston)

class Keyboard:
    def __init__(self,display):
        self.x=c.CDLL("libX11.so.6")
        self.t=c.CDLL("libXtst.so.6")
        self.x.XOpenDisplay.restype=c.c_void_p
        # Xlib reads XAUTHORITY from this client process as well.
        old=os.environ.get("XAUTHORITY")
        try:
            os.environ["XAUTHORITY"]=display["XAUTHORITY"]
            self.display=c.c_void_p(self.x.XOpenDisplay(display["DISPLAY"].encode()))
        finally:
            if old is None:os.environ.pop("XAUTHORITY",None)
            else:os.environ["XAUTHORITY"]=old
        assert self.display.value
        self.x.XDefaultRootWindow.restype=c.c_ulong
        self.root=c.c_ulong(self.x.XDefaultRootWindow(self.display))
    def focus(self):
        self.t.XTestFakeMotionEvent(self.display,0,240,270,0)
        self.x.XSync(self.display,False)
        root=c.c_ulong()
        target=c.c_ulong()
        x,y,u,v,flags=(c.c_int() for _ in range(5))
        self.x.XQueryPointer(self.display,self.root,c.byref(root),c.byref(target),
            c.byref(x),c.byref(y),c.byref(u),c.byref(v),c.byref(flags))
        assert target.value,"No browser window on private display"
        self.x.XSetInputFocus(self.display,target,2,0)
        self.t.XTestFakeButtonEvent(self.display,1,True,0)
        self.t.XTestFakeButtonEvent(self.display,1,False,0)
        self.x.XSync(self.display,False)
    def press(self,*names):
        codes=[self.x.XKeysymToKeycode(self.display,self.x.XStringToKeysym(k.encode())) for k in names]
        assert all(codes)
        for key in codes:self.t.XTestFakeKeyEvent(self.display,key,True,0)
        for key in reversed(codes):self.t.XTestFakeKeyEvent(self.display,key,False,0)
        self.x.XSync(self.display,False)
        time.sleep(.08)
    def close(self):self.x.XCloseDisplay(self.display)

def exercise(name,url,out):
    with private_display() as display:
        keys=Keyboard(display)
        try:
            with {"chromium":chromium_tabs,"firefox":firefox}[name](url,display) as driver:
                version,nav,ev,send,_,_,snap,*_=driver
                nav()
                for _ in range(120):
                    if ev('!document.querySelector("output")'):break
                    time.sleep(.08)
                keys.focus()
                send('nnClear;\n#include "::/Demo/PullDownMenu";\n')
                time.sleep(.25)
                first=ev("inputWatch.start('Menu')")[1]
                print(name,version,first,flush=True)
                assert first[1]==2
                checks=[]
                def sequence(label,chords,expected):
                    for chord in chords.split():keys.press(*chord.split("+"))
                    time.sleep(.15)
                    pic=snap()
                    pic.save(out/(name+"-"+label+".png"))
                    text=read_screen(pic)
                    log=ev("inputWatch.events")
                    focused=ev("document.hasFocus()")
                    print(name,label,expected in text,focused,log[-3:],flush=True)
                    checks.append((label,expected in text,focused))
                    (out/(name+"-native.json")).write_text(json.dumps(dict(version=version,checks=checks,events=log)))
                sequence("open","Shift_L+o","Cmd:2 ARG1:4F ")
                sequence("save","Shift_L+s","Cmd:2 ARG1:53 ")
                sequence("beep","space","Cmd:2 ARG1:20 ")
                sequence("option1","F10 Right Right Down Down Return","Option # 1")
                sequence("option2","F10 Right Right Down Down Down Return","Option # 2")
                sequence("cut","Shift_L+Delete","Cut")
                sequence("paste","Shift_L+Insert","Paste")
                sequence("about","Shift_L+F1","About PullDown Demo")
                sequence("help","F1","Test the menu.")
                sequence("exit","Shift_L+Escape","Cmd:2 ARG1:1C ")
                events=ev("inputWatch.events")
                assert all(item[4] for item in events)
                assert {e[2] for e in events if e[1]=="keydown"} >= {
                    "KeyO","KeyS","F10","F1","Delete","Insert","Escape","ShiftLeft","Space"}
                assert ev("inputWatch.info()[1]")==0
                send("Fs->cur_menu==NULL;\n")
                assert "ans=0x00000001=1" in read_screen(snap())
                send('6*7;\n')
                assert "ans=0x0000002A=42" in read_screen(snap())
                assert all(passed and focus for _,passed,focus in checks)
                print("PASS",name,"native menu keys")
        finally:keys.close()

def main():
    p=argparse.ArgumentParser()
    p.add_argument("browser",choices=["chromium","firefox"])
    p.add_argument("--out",type=Path,default=Path("native-results"))
    args=p.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),
            stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
    try:
        url=server.stdout.readline().strip()
        assert url.startswith("http://127.0.0.1:")
        exercise(args.browser,url,args.out)
    finally:stop(server)
if __name__=="__main__":main()
