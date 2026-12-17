"""Cancel a running Part 12 child from a real browser and return to the host."""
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
    version,nav,ev,send,down,up,snap,*_=driver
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
    host=ev("guest.inputOwner()")
    def select(label):
        move,button,*_=driver[-1]
        rows=ui.read_screen(snap()).splitlines()
        y=next(i for i,line in enumerate(rows) if label in line)
        x=rows[y].index(label)
        move(11+x*8,19+y*8)
        button(True);button(False)
    for chord in (("Shift","Escape"),("Escape",),("Control","Alt","c")):
        select("Part 12:")
        shot("suite-prompt","automatically executes")
        press("Enter")
        wait("guest.tourRunning()===1 && guest.tourCursor()>0 && guest.inputOwner()!==0")
        child=ev("guest.inputOwner()")
        assert child!=host
        press(*chord)
        wait("!guest.tourRunning() && guest.inputWaiting()===1")
        assert ev("guest.tourFailure()")==9
        assert ev("guest.inputOwner()")==host
        assert ev("guest.inputFocus()")==host
        assert ev("guest.workerDelay()")==-1
        assert ev("guest.soundHz()")==0
        assert ev(f"new DataView(guest.memory.buffer).getUint32({child}+8,true)")==0
        shot("suite-cancel-"+"-".join(chord),"TempleOS Tours")
        print("PASS",name,chord,child,host,flush=True)
    select("Done")
    wait("guest.inputWaiting()===0")
    send("6*7;\n")
    shot("suite-return","42")
if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("browser",choices=["chromium","firefox"])
    parser.add_argument("--out",type=Path,default=Path("tour-cancel-evidence"))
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
