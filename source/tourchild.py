"""Part 3 opens a real F5 child, waits at its shell, and rejoins the editor."""
import argparse
import os
from pathlib import Path
import subprocess
import time
import heldinput as ui

# DolDoc underlines editor links on scan line eight.
for code in range(32,127):
    glyph=ui.font[code].to_bytes(8,"little").translate(ui.rev)
    ui.chars.setdefault(glyph[:7]+bytes([255]),chr(code))


def exercise(name,driver,folder):
    version,nav,ev,send,down,up,snap,_,_,_,pointer=driver
    move,button,*_=pointer
    def select(label):
        rows=ui.read_screen(snap()).splitlines()
        y=next(i for i in range(len(rows)-1,-1,-1) if label in rows[i])
        x=rows[y].index(label)
        move(11+x*8,19+y*8)
        button(True);button(False)
    print(name,version,flush=True)
    def wait(expr):
        limit=time.monotonic()+18
        while time.monotonic()<limit:
            if ev(expr):return
            time.sleep(.055)
        raise RuntimeError(expr)
    def press(*keys):
        for key in keys:down(key)
        for key in reversed(keys):up(key)
    def shot(label,expected=""):
        time.sleep(.095)
        picture=snap()
        picture.save(folder/f"{name}-{label}.png")
        text=ui.read_screen(picture)
        if expected:assert expected in text, text[:1550]
        return picture
    nav()
    wait("window.guest && !document.querySelector('output')")
    press("n");press("y")
    wait("guest.inputWaiting()===1")
    for chord in (["Tab"],["Tab"],[" "],["Enter"],["Enter"]):
        press(*chord)
    shot("top","#define PLOT_GRID_WIDTH")
    wait("guest.inputWaiting()===1")
    shot("explanation","There is no")
    press(" ")
    shot("source","CastleFrankenstein;")
    press("Shift","Escape")
    for i in range(3):
        if i==2:
            press(" ")
            shot("parent","#define PLOT_GRID_WIDTH")
            parent=ev("guest.inputOwner()")
        press("F5" if i==2 else "Enter")
        p=shot("game-"+str(i))
        count=dict((tuple(rgb),n) for n,rgb in p.crop((320,148,960,628)).getcolors(32))
        assert count.get((170,170,170),0)>120000 and count.get((85,85,85),0)>70000,count
        press("ArrowUp")
        moved=shot("moved-"+str(i))
        assert p.crop((320,148,960,628)).tobytes()!=moved.crop((320,148,960,628)).tobytes()
        press("ArrowDown")
        press("Shift","Escape")
    wait("guest.inputWaiting()===0")
    child=ev("guest.inputFocus()")
    assert child and parent and child!=parent,(child,parent)
    signature=lambda task:ev(f"new DataView(guest.memory.buffer).getUint32({task}+8,true)")
    assert signature(child) and signature(child)==signature(parent)
    shell=shot("child")
    assert "T:/Home>Press <CTRL-ALT-x> to kill the task." in ui.read_screen(shell.crop((416,0,1056,shell.height)))
    press("Control","Alt","x")
    wait("guest.inputWaiting()===1")
    assert ev("guest.inputOwner()")==parent and ev("guest.inputFocus()")==parent
    assert signature(child)==0
    shot("restored","#define PLOT_GRID_WIDTH")
    press("Shift","Escape")
    shot("demo-link","Explore the DemoIndex")
    select("DemoIndex")
    shot("index","TempleOS Demo Index")
    select("Games: Beginner")
    press("ArrowDown")
    press(" ")
    shot("net-source","U0 NetOfDots")
    press("F5")
    wait("guest.running()===2")
    pic=shot("net-run")
    colors={rgb:n for n,rgb in pic.crop((320,148,960,628)).getcolors(32)}
    assert colors.get((170,0,0))==2963,colors
    press(" ")
    wait("guest.inputWaiting()===1")
    shot("net-return","U0 NetOfDots")
    press("Shift","Escape")
    shot("index-return","TempleOS Demo Index")
    press("Shift","Escape")
    shot("popup-return","Explore the DemoIndex")
    press(" ")
    shot("menu","TempleOS Tours")
    print("PASS three Castle launches, child shell",child,"Ctrl-Alt-X, parent editor",parent,"NetOfDots, editor and tour return")


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("browser",choices=["chromium","firefox"])
    parser.add_argument("--out",type=Path,default=Path("tour-child-evidence"))
    arg=parser.parse_args()
    arg.out.mkdir(parents=True,exist_ok=True)
    ui.PRELOAD="""{const load=WebAssembly.instantiateStreaming;
      WebAssembly.instantiateStreaming=async (...a)=>{
        const result=await load(...a);
        window.guest=result.instance.exports;
        return result;
      };}"""
    ui.KEYS.update({"Shift":"\ue008","F5":"\ue035","Tab":"\ue004"})
    server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),
        stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
    try:
        url=server.stdout.readline().strip()
        assert url.startswith("http://127.0.0.1:"),url
        with getattr(ui,arg.browser)(url) as opened:exercise(arg.browser,opened,arg.out)
    finally:
        server.terminate()
        server.wait()
