"""Read the V5.03 DolDoc and worker cases that need a live terminal."""
from pathlib import Path
import re,json
ROOT=Path(__file__).resolve().parent/"T"
CASES=set("CharAnimation Data CallBack Form ClickCallBack MenuBttn MenuSprite".split())

def plans():
    src=(ROOT/"Misc/OSTestSuite.HC").read_text("latin1")
    suite=src.split("U0 OSTestSuite()")[1]
    header=(ROOT/"Kernel/KernelA.HH").read_text("latin1")
    defs={k:int(v,0) for k,v in re.findall(r"^#define\s+(SC_CURSOR_\w+|SCf_CTRL|SCf_SHIFT|SC_ESC|CH_SPACE)\s+(0x[\dA-F]+|\d+)",header,re.M)}
    default=int(re.search(r"U0 TSFile\(U8 \*name,I64 mS=(\d+)\)",src)[1])
    done=set()
    for label,command in re.findall(r'^  TS\("(\w+)"\);\s*([^;]+);',suite,re.M):
        if label not in CASES: continue
        assert label not in done
        done.add(label)
        events=[]
        path=None
        if m:=re.fullmatch(r'TSFile\("([^"]+)"\)',command):
            path=m[1]
            events=[[0,default,0,0],[6,0,0,0]]
        else:
            assert command=="Do"+label
            body=src.rsplit("U0 "+command+"()",1)[1].split("\n}",1)[0].split("{",1)[1]
            body=re.sub(r'for \(i=0;i<(\d+);i\+\+\) \{\n([^{}]+)\}',lambda m:m[2]*int(m[1]),body)
            for line in map(str.strip,body.splitlines()):
                if not line or line in ("CTask *task=User;","I64 i;"):continue
                if '#include' in line:
                    assert path is None
                    path=re.search(r'#include \\"([^"]+)\\";',line)[1]
                elif m:=re.fullmatch(r'Sleep\((\d+)\);',line):
                    events.append([0,int(m[1]),0,0])
                elif m:=re.fullmatch(r'XTalk\(task,"(\w+)"\);',line):
                    events.extend([7,ord(ch),0,0] for ch in m[1])
                elif line=="BirthWait(&task->popup_task);":
                    events.append([5,0,0,0])
                elif line=="TaskWait(task->popup_task);":assert events[-1][0]==5
                elif line=="DeathWait(&task->popup_task);":assert events[-1][0]==3
                elif line=="DeathWait(&task,TRUE);":events.append([6,0,0,0])
                elif m:=re.fullmatch(r'PostMsg(?:Wait)?\((?:task(?:->popup_task)?|sys_focus_task),MSG_KEY_DOWN_UP,(\w+),([\w|]+)(?:,0)?\);',line):
                    ch,sc=m.groups()
                    if ch=="CH_SPACE":events.append([3,defs["CH_SPACE"],57,0])
                    elif ch in ("CH_ESC","CH_SHIFT_ESC"):events.append([3,-1,defs["SC_ESC"],1<<defs["SCf_SHIFT"] if ch=="CH_SHIFT_ESC" else 0])
                    else:
                        assert ch=="0"
                        events.append([3,-1,defs[sc.split("|")[-1]],1<<defs["SCf_CTRL"] if sc.startswith("SCF_CTRL|") else 0])
                else:raise ValueError(line)
        assert path and (ROOT/(path[3:]+".HC")).is_file() and events[-1][0]==6
        yield dict(label=label,path=path,events=events)
    assert done==CASES
if __name__=="__main__": print(json.dumps(list(plans()),indent=1))
