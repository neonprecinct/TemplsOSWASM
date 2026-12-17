"""Run the two V5.03 prompt edit scripts in private, unsaved Ed buffers."""
from pathlib import Path
import ast,re

ROOT=Path(__file__).resolve().parent/"T"
EDITOR_CASES={"CtrlR1","F2Macro"}

def plans():
    src=(ROOT/"Misc/OSTestSuite.HC").read_text("latin1")
    main=src.split("U0 OSTestSuite()")[1]
    defs={k:int(v,0) for k,v in re.findall(r"^#define\s+(SC_F2|SC_TAB|SC_ESC|SCf_CTRL|SCf_SHIFT)\s+(0x[\dA-F]+|\d+)",(ROOT/"Kernel/KernelA.HH").read_text("latin1"),re.M)}
    tab=defs["SC_TAB"]
    shift=1<<defs["SCf_SHIFT"]
    for label in ("CtrlR1","F2Macro"):
        assert re.search(r'^  TS\("'+label+r'"\);\s+Do'+label+';',main,re.M)
        body=src.rsplit("U0 Do"+label+"()",1)[1].split("\n}",1)[0]
        events=[]
        def tap(scan,flags=0,ch=-1):
            events.append([3,ch,scan,flags])
        def text(value):
            events.extend([7,ord(ch),0,0] for ch in value)
        def choose(n):
            events.append([5,0,0,0])
            for _ in range(n):tap(tab)
            tap(57,0,32)
        if label=="CtrlR1":
            # Modal menus use Tab for the next field. The main menu's
            # Exit Sprite button is reached in 32 tabs from its first row.
            text(re.search(r'XTalkWait\(task,"([^"]+)"\);',body)[1])
            tap(19,1<<defs["SCf_CTRL"],114)
            assert re.findall(r'for \(i=0;i<(\d+);',body)==list("12244723")+["10"]
            points=0
            for statement in map(str.strip,body.splitlines()):
                if m:=re.match(r'for \(i=0;i<(\d+);',statement):choose(int(m[1]))
                elif m:=re.fullmatch(r'PostMsg(?:Wait)?\(task,MSG_MS_(L_DOWN|L_UP|R_DOWN_UP),(\d+),(\d+)\);',statement):
                    for code in {"L_DOWN":[5],"L_UP":[6],"R_DOWN_UP":[9,10]}[m[1]]:
                        events.append([4,int(m[2]),int(m[3]),code])
                        points+=1
                elif "SC_CURSOR_UP" in statement:choose(32)
                elif m:=re.fullmatch(r'Sleep\((\d+)\);',statement):events.append([0,int(m[1]),0,0])
            assert points==12
        else:
            # The port's F2 panel is modal. Reopen it for Stop and
            # preserve the ISO's recorded text and Shift-F2 repetition.
            ptr=ast.literal_eval(re.search(r'  U8 \*ptr=(.+);',body)[1])
            repeat=int(re.search(r'for \(i=0;i<(\d+);',body)[1])
            assert repeat==10 and "Press RECORD" in body and "Press STOP" in body
            tap(defs["SC_F2"])
            choose(2)
            text(ptr)
            tap(defs["SC_F2"])
            choose(6)
            for _ in range(repeat):tap(defs["SC_F2"],shift)
            events.append([0,int(re.search(r'Sleep\((\d+)\);',body)[1]),0,0])
        text("\n")
        tap(defs["SC_ESC"],shift)
        events.append([6,0,0,0])
        yield dict(label=label,path="::/Misc/OSTestSuite",events=events)
