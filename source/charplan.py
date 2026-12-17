"""Lower remaining unconditional V5.03 TSFileChar calls to tourplay actions."""
import json
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parent/"T"
CASES=set("""Elephants SunMoon Bounce Shading Shadow Transform Maze FontEd
TimeIns Hanoi CommonAncestor RainDrops Collision WaterFowl""".split())

def plans():
    raw=(ROOT/"Misc/OSTestSuite.HC").read_text("latin1")
    suite=raw.split("U0 OSTestSuite()")[1]
    shift=1<<int(re.search(r"^#define\s+SCf_SHIFT\s+(\d+)",(ROOT/"Kernel/KernelA.HH").read_text("latin1"),re.M)[1])
    default=int(re.search(r'U0 TSFileChar\(U8 \*name,I64 mS=(\d+),I64 ch=CH_SPACE,Bool wait=TRUE\)',raw)[1])
    found=set()
    for label,path,args in re.findall(r'^  TS\("(\w+)"\);\s+TSFileChar\("(::/Demo/[^"]+)"([^;]*)\);',suite,re.M):
        if label not in CASES:continue
        assert label not in found and (ROOT/(path[3:]+".HC")).is_file(),label
        found.add(label)
        _,delay,ch,wait,*extra=(args+",,,").split(",")
        assert not any(extra) and wait in ("","FALSE") and ch in ("","CH_SHIFT_ESC"),args
        tap=[3,-1,1,shift] if ch else [3,32,57,0]
        events=[[0,int(delay or default),0,0],tap,[6,0,0,0]]
        if label=="TimeIns":
            # TimeIns has no input loop. XTalkWait finishes the three
            # measurements before TSFileChar sends a space to the shell.
            assert not ch and not wait
            events=[[6,0,0,0],events[0],[7,32,0,0],[6,0,0,0]]
        yield dict(label=label,path=path,events=events)
    assert found==CASES,CASES-found

if __name__=="__main__":
    print(json.dumps(list(plans()),indent=1))
