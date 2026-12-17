"""One live-CD session, linked viewers, all twelve Tour.IN parts and exit."""
import argparse
import os
import re
from pathlib import Path
import subprocess
import time
from tourchild import ui

# Comma and period share the first seven rows of the ISO glyph. A DolDoc
# file link paints an underline over the eighth. Match editorfont.cjs.
dot=ui.font[46].to_bytes(8,"little").translate(ui.rev)
ui.chars[dot[:7]+bytes([255])]="."


def walk(name,driver,out):
    version,nav,ev,send,down,up,snap,_,_,_,pointer=driver
    move,button,*_=pointer
    print(name,version,flush=True)
    def wait(expr,seconds=25):
        end=time.monotonic()+seconds
        while time.monotonic()<end:
            if ev(expr):return
            time.sleep(.1)
        raise RuntimeError(expr)
    def texts(label,tag=None):
        deadline=time.monotonic()+3
        while True:
            img=snap()
            rows=ui.read_screen(img)
            if label in rows:break
            if time.monotonic()>deadline:raise AssertionError((label,rows[-2900:]))
            time.sleep(.1)
        if tag:
            img.save(out/f"{name}-{tag}.png")
            print("PASS",tag,label,flush=True)
        return rows.splitlines()
    def key(*keys):
        for k in keys:down(k)
        for k in reversed(keys):up(k)
    def seq(*chords):
        for chord in chords:key(*chord.split("+"))
    def select(label):
        rows=texts(label)
        y=next(i for i in range(len(rows)-1,-1,-1) if label in rows[i])
        x=rows[y].index(label)
        move(11+x*8,19+y*8)
        button(True);button(False)
    def hook(label,opened,tag):
        select(label)
        texts(opened,tag)
        seq("Shift+Escape")
    def menu(number):
        texts("TempleOS Tours")
        select(f"Part {number:2}:")
    def game():
        time.sleep(.08)
        pic=snap()
        colors={rgb:n for n,rgb in pic.crop((320,148,960,628)).getcolors(32)}
        assert colors.get((170,170,170),0)>120000 and colors.get((85,85,85),0)>70000,colors
        seq("ArrowUp")
        time.sleep(.11)
        region=(320,148,960,628)
        assert pic.crop(region).tobytes()!=snap().crop(region).tobytes(),"Castle stationary"
        seq("ArrowDown","Shift+Escape")
    nav()
    wait("window.tourOS && !document.querySelector('output')")
    seq("n","y")
    try:
        menu(1)
        hook("Demo Index","TempleOS Demo Index","1-index")
        key("F1")
        texts("Grab-Scroll Window","1-help")
        seq("PageDown","Home","Shift+Escape")
        texts("Press and hold the <CTRL> key.")
        for i,(chord,label) in enumerate([
            ("Control","Personal Menu"),("Control+Shift","Code Tools"),
            ("Alt","WinTileVert"),("Alt+Shift","DirLinksIns"),
            ("Control+Alt","Extended ASCII"),("Control+Alt+Shift","Zoom Out")]):
            keys=chord.split("+")
            for k in keys:down(k)
            time.sleep(1.23)
            texts(label,"1-key-"+str(i))
            for k in reversed(keys):up(k)
            time.sleep(.16)
        menu(2)
        send("Dir;\n")
        seq("Control+m"," ",*(["ArrowDown"]*9))
        texts('Cd("::/Demo/Asm");Dir;',"2-macro")
        texts("Right-action")
        key(" ")
        texts("The cursor is now on top","2-activate")
        key(" ")
        texts("Right-clicking","2-action")
        def directory_hit(label,right=False):
            rows=texts(label)
            y=max(i for i,row in enumerate(rows) if row.rstrip().endswith(label))
            x=rows[y].index(label)+len(label)-1
            move(11+x*8,19+y*8)
            button(True,right);button(False,right)
        directory_hit("PutDec.HC")
        texts("PUT_DEC_U64","2-source")
        seq("Shift+Escape")
        directory_hit("0000 .")
        texts("Directory visits: 1","2-dot")
        directory_hit("0000 ..")
        texts("Directory visits: 2","2-parent")
        directory_hit(" Asm")
        texts("Directory visits: 3","2-asm")
        key(" ")
        texts("Press <CTRL-t>")
        directory_hit("PutDec.HC",True)
        texts("Plain Text Edit","2-options")
        seq("Shift+Escape","Tab","Tab","Tab","Tab","Enter")
        texts("T:/Demo/Asm/AsmAndC1.HC","2-enter")
        seq("Shift+Escape","F9")
        texts('PutDec.HC',"2-plain")
        key("F9")
        menu(3)
        seq("Enter","Enter")
        texts("#define PLOT_GRID_WIDTH","3-top")
        texts("There is no","3-explain")
        seq(" ","Shift+Escape")
        key("Enter");game()
        key("Enter");game()
        key(" ");texts("#define PLOT_GRID_WIDTH")
        key("F5");game()
        wait("tourOS.inputWaiting()===0")
        seq("Control+Alt+x")
        texts("#define PLOT_GRID_WIDTH","3-return")
        seq("Shift+Escape")
        select("DemoIndex")
        texts("TempleOS Demo Index","3-index")
        select("Games: Beginner")
        seq("ArrowDown"," ")
        texts("U0 NetOfDots","3-net-source")
        key("F5")
        wait("tourOS.running()===2")
        time.sleep(.12)
        picture=snap()
        picture.save(out/f"{name}-3-net.png")
        colors={rgb:n for n,rgb in picture.crop((320,148,960,628)).getcolors(32)}
        assert colors.get((170,0,0))==2963,colors
        key(" ")
        texts("U0 NetOfDots","3-net-return")
        seq("Shift+Escape")
        texts("TempleOS Demo Index","3-index-return")
        seq("Shift+Escape")
        texts("Explore the DemoIndex","3-popup-return")
        key(" ")
        menu(4)
        parent=ev("tourOS.inputOwner()")
        seq("Control+m","Control+l")
        texts("Text Widgets Menu","4-wizard")
        seq(*(["ArrowDown"]*6)," "," ")
        texts("Click Here","4-local")
        for second in (False,True):
            if second:
                seq(" ","ArrowDown","ArrowDown"," ")
                texts("[X] PopUp","4-popup")
            seq("Escape","Control+Shift+Enter"," ")
            owner=ev("tourOS.inputOwner()")
            assert parent and owner and (owner!=parent)==second,(owner,parent,second)
            assert ev("tourOS.inputFocus()")==owner
            game()
            wait(f"tourOS.inputOwner()==={parent} && tourOS.inputFocus()==={parent}")
            if second:
                assert not ev(f"new DataView(tourOS.memory.buffer).getUint32({owner}+8,true)")
                print("PASS 4-popup child closed and personal menu restored",flush=True)
        texts("to save")
        key(" ")
        menu(5)
        seq(" ","F4")
        texts("Pick file","5-picker")
        seq("ArrowDown","Escape","Escape")
        texts("T:/Misc/Tour/Tour.IN","5-link")
        seq("ArrowLeft"," ")
        texts("CTask *tour_put,*tour_task;","5-follow")
        seq("Shift+Escape")
        texts("T:/Misc/Tour/Tour.IN","5-return")
        seq("Shift+F4")
        texts("Pick directory","5-directory")
        key("Escape")
        texts("T:/Misc/Tour|","5-picked")
        seq("Shift+Escape"," ")
        menu(6)
        key(" ")
        texts("Press <CTRL-SHIFT-F1>","6-prefix")
        shot=snap()
        # Light gray is the AutoComplete pane background. Check the
        # actual bottom scan line of the ranked match for a red link.
        ac=ui.read_screen(shot.convert("L").point([255 if v==170 else 0 for v in range(256)])).splitlines()
        y=next(i for i,row in enumerate(ac) if "F01 BootHDIns" in row)
        x=8+8*ac[y].index("BootHDIns")
        assert "F02 BootHD" in ac[y+1]
        assert all(shot.getpixel((x+i,23+8*y))[:3]==(170,0,0) for i in range(72))
        seq("Control+Shift+F1")
        texts("public U0 BootHDIns","6-complete")
        seq("Shift+Escape","Control+F1")
        assert "BootHDIns" in texts("Tip: You can restart","6-filled")
        seq(" "," ")
        texts("U8 *U(U8 *rip","6-man")
        seq("Shift+Escape")
        menu(7)
        hook("F() is a handy","public I64 F(","7-F")
        hook("Find()","public I64 Find(","7-find")
        key(" ")
        counts=[]
        for i in range(3):
            key("Enter")
            rows=texts("Notice the number of matches.","7-search-"+str(i))
            counts.append(int(re.findall(r"(\d+) matches\.","\n".join(rows))[-1]))
            key(" ")
            if i<2:key(" ")
        assert counts[0]>counts[1]>counts[2]>0,counts
        print("PASS 7-counts",counts,flush=True)
        hook("R() for","public I64 R(","7-R")
        seq(" ","Enter")
        texts("return Find(needle_str","7-wrapper")
        seq("Shift+Escape"," ")
        menu(8)
        key("Enter")
        texts("T:/Kernel/SerialDev/Mouse.HC","8-recursive")
        key("Enter")
        subset="\n".join(texts("The recurse +r flag","8-flat")).split('FF("/Kernel/*","-r");')[-1]
        assert "T:/Kernel/KernelB.HH" in subset and "/SerialDev/" not in subset,subset
        key("Enter")
        texts("StrPrint.HC","8-both")
        key("Enter")
        texts("StrScan.HC","8-mask")
        key(" ")
        menu(9)
        texts("The King James Bible","9-before")
        seq("Control+f",*(["ArrowDown"]*8),"2","Escape")
        texts("Esc clear filter","9-filter")
        texts("many shall see it, and fear, and shall trust in the LORD.")
        seq("PageDown","Home","Escape")
        texts("You can combine filters","9-cleared")
        texts("The King James Bible","9-restored")
        key(" ")
        menu(10)
        key("Enter")
        texts("Debugging/Unassemble","10-help")
        seq("Shift+Escape")
        hook("Uf() to","public U0 Uf(","10-Uf")
        key("Enter")
        texts("> 0000E call","10-linked")
        seq(*(["ArrowUp"]*8))
        texts("> Wasm CAlloc","10-top")
        key(" ")
        texts("CAlloc(I64 size","10-source")
        seq("Shift+Escape")
        hook("U()","U8 *U(U8 *rip","10-U")
        key("Enter")
        texts("0000E call","10-numeric")
        key(" ")
        texts("OPCODE |MOV","10-document")
        key("F3")
        texts("OPCODE C|MOVO","10-next")
        seq("Shift+F3")
        texts("OPCODE |MOV","10-prev")
        seq("Shift+Escape")
        menu(11)
        key("Enter")
        rows=texts("JukeBox Psalmody","11-menu")
        assert any("Directory of T:/Misc/Tour" in row for row in rows)
        y=16+8*(next(i for i,row in enumerate(rows) if "Unfun Games" in row)+5)
        shot=snap()
        x=min((i for i in range(109,140) if shot.getpixel((i,y))[:3]!=(255,255,255)),key=lambda i:abs(i-124))
        move(x,y)
        button(True);button(False)
        game()
        texts("TempleOS Tours","11-return")
        menu(12)
        texts("automatically executes","12-enter")
        key("Enter")
        # Active demos use their own guest clock before the nested
        # exercise/report suite begins. Require both forms of progress.
        import json
        plans=json.loads(Path("tourplay.json").read_text())
        assert plans and all(case["events"] for case in plans)
        total=sum(len(case["events"]) for case in plans)
        wait("tourOS.tourRunning()")
        deadline=time.monotonic()+135
        prior=(-1,-1)
        while True:
            active,done,events,error=ev("[tourOS.tourRunning(),tourOS.tourCompleted(),tourOS.tourEvents(),tourOS.tourFailure()]")
            assert not error and not ev("tourErrors.length"),(done,events,error)
            assert done>=prior[0] and events>=prior[1]
            if prior!=(done,events):
                deadline=time.monotonic()+135
                prior=(done,events)
            if not active:break
            assert time.monotonic()<deadline,("stalled",done,events)
            time.sleep(.16)
        assert done==len(plans) and events==total,(done,events)
        print("PASS 12-active",done,"tasks",events,"events",flush=True)
        steps=len(json.loads(Path("ostestplan.json").read_text()))
        wait("tourOS.inputWaiting()===1",260)
        texts(f"Suite steps completed: {steps}","12-complete")
        select("Done")
        wait("tourOS.inputWaiting()===0")
        send("1+2;\n")
        texts("ans=0x00000003=3","done")
        assert not ev("tourErrors.length")
    except Exception:
        snap().save(out/f"{name}-failure.png")
        raise


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("browser",choices=["chromium","firefox"])
    parser.add_argument("--out",type=Path,default=Path("tour-walk"))
    opt=parser.parse_args()
    opt.out.mkdir(parents=True,exist_ok=True)
    ui.PRELOAD="""{const load=WebAssembly.instantiateStreaming;
      window.tourErrors=[];
      addEventListener("error",e=>tourErrors.push(e.message));
      WebAssembly.instantiateStreaming=async (...args)=>{
        const result=await load(...args);
        window.tourOS=result.instance.exports;
        return result;
      };}"""
    ui.KEYS.update({"Shift":"\ue008","Tab":"\ue004","PageDown":"\ue00f","Home":"\ue011",
                    **{f"F{i}":chr(0xe030+i) for i in range(1,13)}})
    server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),
        stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
    try:
        url=server.stdout.readline().strip()
        assert url.startswith("http://127.0.0.1:"),url
        with getattr(ui,opt.browser)(url) as driver:walk(opt.browser,driver,opt.out)
    finally:
        server.terminate()
        server.wait()
