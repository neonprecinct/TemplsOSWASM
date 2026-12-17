"""Translate live OSTestSuite graphical Do routines into tourplay events."""
from pathlib import Path
import ast
import json
import re

ROOT=Path(__file__).resolve().parent/'T'
CASES=set("""PixCollision Doodle MassSpring SpeedLine BSpline GrModels Grid Pick
 Pick3D Whap Palette Symmetry LightTable ElephantWalk Lattice Squirt
 LowPassFilter MathAudioDemo PoleZeros Digits Stadium Halogen
 CharDemo Cartesian MsgLoop KeyBitMap RandDemo ASCIIOrgan MorseCode Logic PredatorPrey AsmAndC1 AsmAndC2 MPAdd""".split())
DEFS={name:int(value,0) for name,value in re.findall(
    r'^#define\s+(SC_CURSOR_\w+|GR_WIDTH|GR_HEIGHT|PURPLE|SCf_SHIFT)\s+(0x[\dA-F]+|\d+)',
    (ROOT/'Kernel/KernelA.HH').read_text('latin1'),re.M)}
SHIFT=1<<DEFS['SCf_SHIFT']

def line(x,y,u,v):
    # Adam/InFile.HC InSetMs uses the inclusive 32.32 fixed-point Line
    # from Adam/Gr/GrMath.HC. Include its final endpoint correction.
    n=max(abs(u-x),abs(v-y))
    def step(d):
        return (1 if d>=0 else -1)*((abs(d)<<32)//max(n,1))
    dx,dy=step(u-x),step(v-y)
    for i in range(n+1):
        point=(x+(dx*i>>32),y+(dy*i>>32))
        yield point
    if point!=(u,v):
        yield u,v

def expand(body):
    code=re.sub(r'//[^\n]*','',body)
    code=re.sub(r'[ \t]+','',code)
    code=code.replace("while(i--)\n","for(i=0;i<"+str(DEFS['PURPLE']+1)+";i++)\n")
    def loop(m):
        block=m[2] or m[3]
        for i in range(int(m[1])):
            yield re.sub(r'for\(j=0;j<=i;j\+\+\)\n([^\n]+\n)',lambda j:j[1]*(i+1),block)
    code=re.sub(r'for\(i=0;i<(\d+);i\+\+\)(?:\{\n([^{}]*)\}\n|\n([^\n]+\n))',
                lambda m:''.join(loop(m)),code)
    return [s for s in code.splitlines() if s]

def lower(label,body):
    events=[]
    def emit(kind,a=0,b=0,c=0):
        events.append([kind,a,b,c])
    def key(mode,ch,sc):
        if ch=='0':
            emit(mode,-1,DEFS[sc])
        elif ch in ('CH_SHIFT_ESC','CH_ESC'):
            emit(mode,-1,1,SHIFT if ch=='CH_SHIFT_ESC' else 0)
        else:
            text=' ' if ch=='CH_SPACE' else ast.literal_eval(ch)
            if label=='GrModels' and text=='n':
                emit(7,ord(text))  # YorN uses terminal input, not GetKey.
                return
            code={' ':57,'A':30,'B':48,'C':46,'+':13,'1':2,'2':3,'3':4,'4':5,'5':6}[text]
            emit(mode,ord(text),code,SHIFT if text=='+' or text.isupper() else 0)
    w,h=DEFS['GR_WIDTH']//2,DEFS['GR_HEIGHT']//2
    def coord(raw):
        expr={'w-35':w-35,'h-35':h-35,'w+35':w+35,'h+35':h+35}
        if raw in expr:return expr[raw]
        assert re.fullmatch(r'\d+(?:-\d+)?',raw),raw
        a,_,b=raw.partition('-')
        return int(a)-int(b or 0)
    path=None
    x=y=0
    for stmt in expand(body):
        if stmt.startswith('I64') or stmt=='CTask*task=User;':continue
        if m:=re.fullmatch(r'(?:XTalkWait\(task,|CTask\*task=User\()(".*")\);',stmt):
            source=ast.literal_eval(m[1])
            if path:
                assert label in ('Cartesian','RandDemo','Logic')
                for ch in source:emit(7,ord(ch))
            else:
                launch=re.fullmatch(r'#include"([^"]+)";\n(.*)',source,re.S)
                path=launch[1]
                if label=="MPAdd":emit(5)  # Wait through the timed job batches.
                # LightTable accepts its default. AsmAndC1 and AsmAndC2
                # both submit the beep count on the second line.
                for ch in launch[2]:emit(7,13 if ch=='\n' else ord(ch))
                assert path.startswith('::/') and (ROOT/(path[3:]+'.HC')).is_file()
        elif m:=re.fullmatch(r'Sleep\((\d+)\);',stmt):
            emit(0,int(m[1]))
        elif stmt.startswith(('BirthWait(','task_num=BirthWait(')):
            emit(5)
        elif stmt in ('TaskWait(task);','TaskWait(task->popup_task);'):
            if not events or events[-1][0]!=5:emit(5)
        elif stmt=='DeathWait(&task->popup_task);':
            assert events[-1][0]==3
        elif stmt=='DeathWait(&task,TRUE);':
            emit(6)
        elif m:=re.fullmatch(r'PostMsg(?:Wait)?\(task(?:->popup_task)?,MSG_KEY_(DOWN_UP|DOWN|UP),([^,]+),([^,]+)\);',stmt):
            key({'DOWN_UP':3,'DOWN':1,'UP':2}[m[1]],m[2],m[3])
        elif m:=re.fullmatch(r'PostMsg(?:Wait)?\(task,MSG_MS_([LR])_(DOWN_UP|DOWN|UP),([^,]+),([^,]+)\);',stmt):
            x,y=coord(m[3]),coord(m[4])
            for edge in m[2].split('_'):
                emit(4,x,y,(5 if m[1]=='L' else 9)+(edge=='UP'))
        elif m:=re.fullmatch(r'MsSet\(([^,]+),([^,]+)\);',stmt):
            x,y=coord(m[1]),coord(m[2])
            emit(4,x,y,4)
        elif m:=re.fullmatch(r'MsSet\(,,,(TRUE|FALSE)\);',stmt):
            emit(4,x,y,5 if m[1]=='TRUE' else 6)
        elif m:=re.fullmatch(r'InSetMs\((\d+),([^,]+),([^,]+)\);',stmt):
            for x,y in line(x,y,coord(m[2]),coord(m[3])):
                emit(4,x,y,4)
                emit(0,int(m[1]))
        elif stmt in ('w=task->pix_width>>1+task->pix_left+task->scroll_x;',
                      'h=task->pix_height>>1+task->pix_top+task->scroll_y;'):
            assert label=='PixCollision'
        elif stmt=='DocBottom(DocPut(task));':
            assert label=='Grid' # Terminal focus returns at the prompt.
        elif m:=re.fullmatch(r'LBt([sr])\(kbd.down_bitmap,i_sc\);',stmt):
            emit(1 if m[1]=='s' else 2,-1,23)
        else:raise ValueError((label,stmt))
    assert path and events[-1][0]==6
    return dict(label=label,path=path,events=events)

def plans():
    src=(ROOT/'Misc/OSTestSuite.HC').read_bytes().decode('latin1')
    tests=src[src.index('U0 OSTestSuite()'):]
    found=set()
    for label,name in re.findall(r'^  TS\("(\w+)"\);\s*Do(\w+);',tests,re.M):
        if label not in CASES:continue
        assert label==name and label not in found
        found.add(label)
        # DoWhap also appears in the disabled introductory sample block.
        body=re.findall(r'^U0 Do'+name+r'\(\)\n\{\n(.*?)^\}',src,re.M|re.S)[-1]
        yield lower(label,body)
    assert found==CASES,CASES-found

if __name__=='__main__':
    scripts=list(plans())
    print([(p['label'],len(p['events'])) for p in scripts])
    Path('graphicsplan.json').write_text(json.dumps(scripts))
