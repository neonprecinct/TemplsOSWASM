"""Lower V5.03 OSTestSuite's first 25 Do* routines to browser input events.

The launch include is supplied separately. Event tuples are sleep, key down,
key up, key tap, pointer, wait for input, wait for shell, and shell character.
Run this module to write gameplan.json and gameplan-audit.json.
"""
import argparse
import ast
from hashlib import sha256
import json
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parent
SUITE=ROOT/'T/Misc/OSTestSuite.HC'
HEADER=ROOT/'T/Kernel/KernelA.HH'
def digest(data):
    return sha256(data).hexdigest()

def definitions():
    values={k:int(v,0) for k,v in re.findall(
        r'^#define\s+(SC_CURSOR_\w+|SCf_SHIFT|SCf_CTRL|GR_WIDTH|GR_HEIGHT)\s+(0x[\dA-F]+|\d+)',
        HEADER.read_text('latin1'), re.M)}
    for mod in ('CTRL','SHIFT'):
        values['SCF_'+mod]=1<<values['SCf_'+mod]
    return values

def scripts():
    src=SUITE.read_bytes().decode('latin1')
    tests=src[src.index('U0 OSTestSuite()'):]
    calls=re.findall(r'^  TS\("(\w+)"\);\s*(if \(!sys_heap_init_flag\) )?Do(\w+);',tests,re.M)
    assert len(calls)>=25
    assert [x[0] for x in calls[:25]]==re.findall(r'^  TS\("(\w+)"\);',tests,re.M)[:25]
    for label,guard,name in calls[:25]:
        f=re.search(r'^U0 Do'+name+r'\(\)\n\{\n(.*?)^\}',src,re.M|re.S)
        assert f and label==name
        yield label,guard.strip(),f

def expand(body):
    # Every loop in the game block uses literal bounds, one level deep.
    def unroll(m):
        return m[2]*int(m[1])
    body=re.sub(r'  for \(i=0;i<(\d+);i\+\+\) \{\n([^{}]*)  \}\n',unroll,body)
    body=re.sub(r'"\s*\n\s*"','',body)
    return [x.strip() for x in body.splitlines() if x.strip()]

def lower(label,body):
    const=definitions()
    events=[]
    def emit(kind,a=0,b=0,c=0):
        events.append([kind,a,b,c])
    def scan(expr):
        if expr=="Char2ScanCode('1')":return 2
        return sum(const[x] if x!='0' else 0 for x in re.split(r'[+|]',expr))
    # Physical keys for explicit text messages. Enter is normalized by keyEvent.
    scans={' ':57,'\n':28,'z':44,'h':35,'g':34,'j':36,'x':45,'s':31,'t':20}
    def key(kind,ch,sc):
        n=scan(sc)
        if ch=='CH_SHIFT_ESC':
            emit(kind,-1,1,const['SCF_SHIFT'])
        elif ch=='0':
            emit(kind,-1,n&255,n&~255)
        else:
            text=' ' if ch=='CH_SPACE' else ast.literal_eval(ch)
            emit(kind,ord(text),scans[text.lower()],const['SCF_SHIFT'] if text.isupper() else 0)
    x=y=0
    path=None
    left=False
    actions=0
    for stmt in expand(body):
        if stmt.startswith('I64 ') or stmt=='CTask *task=User;':continue
        # Count executable statements after loop expansion, including the
        # X-Caliber conditional test but excluding its closing brace.
        if stmt!='}':actions+=1
        if m:=re.fullmatch(r'(?:CTask \*task=User\(|XTalk(?:Wait)?\(task,)(".*")\);',stmt):
            source=ast.literal_eval(m[1])
            launch=re.fullmatch(r'#include "([^"]+)";(.*)\n',source)
            assert launch and not path,stmt
            path,extra=launch.groups()
            assert (ROOT/'T'/(path[3:]+'.HC')).is_file(),path
            if extra:
                emit(6)
                for ch in extra+'\r':emit(7,ord(ch))
        elif m:=re.fullmatch(r'(Sleep|Refresh)\((\d+)\);',stmt):
            emit(0,int(m[2])*(20 if m[1]=='Refresh' else 1))
        elif m:=re.fullmatch(r'(?:task_num=)?BirthWait\(&task->popup_task(?:,task_num)?\);',stmt):
            emit(5)
        elif stmt=='TaskWait(task->popup_task);':
            assert events[-1][0]==5 # Both wait for the same modal input here.
        elif stmt=='DeathWait(&task->popup_task);':
            # A key event resumes the modal synchronously in the browser.
            assert events[-1][0] in (1,3)
        elif stmt=='DeathWait(&task,TRUE);':
            emit(6)
        elif stmt=='if(TaskValidate(task->popup_task)) {':
            # The default fresh X-Caliber launch opens its tutorial.
            assert label=='XCaliber'
            emit(5)
        elif stmt=='}' and label=='XCaliber':continue
        elif m:=re.fullmatch(r'PostMsgWait\(task(?:->popup_task)?,MSG_KEY_(DOWN_UP|UP|DOWN),([^,]+),([^,]+?)(?:,0)?\);',stmt):
            key({'DOWN':1,'UP':2,'DOWN_UP':3}[m[1]],m[2],m[3])
        elif m:=re.fullmatch(r'L?Bt([sr])\(kbd.down_bitmap,(.+)\);',stmt):
            key(1 if m[1]=='s' else 2,'0',m[2])
        elif m:=re.fullmatch(r'MsSet\(([^,]*),([^,]*)(?:,,(TRUE|FALSE))?\);',stmt):
            coord={'GR_WIDTH-200':const['GR_WIDTH']-200,'GR_WIDTH/2':const['GR_WIDTH']//2,'GR_HEIGHT/2':const['GR_HEIGHT']//2}
            x=int(coord.get(m[1],m[1] or x))
            y=int(coord.get(m[2],m[2] or y))
            emit(4,x,y,4)
            if m[3] and (m[3]=='TRUE')!=left:
                left=not left
                emit(4,x,y,5 if left else 6)
        elif m:=re.fullmatch(r'InSetMs\((\d+),(\d+),(\d+)\);',stmt):
            ms,u,v=map(int,m.groups())
            assert u-x==v-y>0 # V5.03 BattleLines traces a 45-degree line.
            for step in range(u-x+1):
                emit(4,x+step,y+step,4)
                emit(0,ms)
            x,y=u,v
        elif m:=re.fullmatch(r'PostMsgWait\(task,MSG_MS_(R_DOWN_UP|L_DOWN|L_UP),(.+)\);',stmt):
            if m[2]=='RandI16%400+200,RandI16%300+150':
                # Fixed legal sample from both random ranges for reproducibility.
                x,y=400,300
            elif m[2] not in ('0,0','ms.pos.x,ms.pos.y'):
                raise ValueError(stmt)
            for msg in {'R_DOWN_UP':[9,10],'L_DOWN':[5],'L_UP':[6]}[m[1]]:
                emit(4,x,y,msg)
        else:
            raise ValueError((label,stmt))
    assert path and events[-1][0]==6
    return dict(label=label,path=path,events=events),actions

def plans():
    for label,guard,f in scripts():
        yield lower(label,f[1])[0]

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true',help='compare with both saved JSON files')
    check=parser.parse_args().check
    trace=[]
    audit=dict(source='T/Misc/OSTestSuite.HC',sha256=digest(SUITE.read_bytes()),
               lines=len(SUITE.read_bytes().splitlines()),header_sha256=digest(HEADER.read_bytes()),
               notes=['FlatTops fixed in-range random point 400,300',
                      'XCaliber fresh-session popup present',
                      'Span enabled with sys_heap_init_flag clear',
                      'Refresh uses one 20 ms pilot frame per count',
                      'BirthWait and TaskWait share a modal input wait',
                      'JukeBox command follows its Load include at the prompt'],
               cases=[])
    for label,guard,f in scripts():
        plan,count=lower(label,f[1])
        trace.append(plan)
        payload=json.dumps(plan,separators=(',',':')).encode()
        audit['cases'].append(dict(label=label,guard=guard,actions=count,events=len(plan['events']),
            line=f.string.count('\n',0,f.start())+1,lines=len(f[0].splitlines()),
            source_sha256=digest(f[0].encode('latin1')),trace_sha256=digest(payload),
            entry_sha256=digest((ROOT/'T'/(plan['path'][3:]+'.HC')).read_bytes())))
    data=json.dumps(trace,separators=(',',':')).encode()
    audit.update(labels=len(trace),source_lines=sum(case['lines'] for case in audit['cases']),
        actions=sum(case['actions'] for case in audit['cases']),
        events=sum(case['events'] for case in audit['cases']),trace_sha256=digest(data))
    for name,content in [('gameplan.json',data),
                         ('gameplan-audit.json',(json.dumps(audit,indent=2)+'\n').encode())]:
        if check:
            if Path(name).read_bytes()!=content:raise SystemExit('Mismatch in '+name)
        else:
            Path(name).write_bytes(content)
    print(len(trace),audit['actions'],audit['events'],audit['trace_sha256'])
