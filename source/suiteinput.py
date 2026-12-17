"""Source-backed keyboard scripts from Misc/OSTestSuite.HC."""
import re
from pathlib import Path
DELAYED={"DemoDoc":[750],"FileRead":[750,750],"LastClass":[500,500,500],"MiniCompiler":[750]}
LABELS=set(DELAYED)|{"Define","Exceptions","Prompt","PhoneNumWords","SuggestedSpelling"}
EVIDENCE={
    "DemoDoc":["This is a demo doc."],
    "FileRead":["Welcome.DD","TX:414","CR:135"],
    "LastClass":["Student","School"],
    "MiniCompiler":["1+2*(3+4)","WebAssembly (68 bytes)","Answer:15"],
    "PhoneNumWords":["Phone Num:702-254-4223","7022544Ace","70Cali4223","7022Lig223"],
    "Define":["Spanish(y or n)? YES","Salida (Si or No)?S"],
    "Prompt":["Int=97","Float=1.90000000e1","Name:Terry Davis","Date="],
    "Exceptions":["Caught in D2","Demo hndlr","Point3"],
    "SuggestedSpelling":["Word:effecient","Efficient","Efficiently","Facient","Officiant"]
}
def handles(line):
    return line.split('"')[1] in LABELS
def plan(label,path):
    timers=DELAYED.get(label,[])
    return dict(label=label,path=path,ms=0 if timers else 750,timers=timers,calls=0,evidence=EVIDENCE[label])
def cases(source):
    for label,path,text in entries():
        line=re.search(r'(?m)^  TS\("'+label+r'"\);[ \t]+Do'+label+r';',source)[0]
        yield line,path,text

def entries():
    src=Path('T/Misc/OSTestSuite.HC').read_text('latin1')
    for label in re.findall(r'^  TS\("([^"]+)"\);',src.split("U0 OSTestSuite()")[1],re.M):
        if label not in LABELS: continue
        body=src.split('U0 Do'+label+'()')[1].split('\n}')[0]
        if label=="DemoDoc":
            name="::/Demo/DolDoc/DemoDoc.DD"
            assert name in body
            yield label,name,Path("T",name[3:]).read_bytes().decode("latin1")
            continue
        name=re.search(r'#include \\"([^"]+?)\\"',body)[1]
        yield label,name,(Path("T")/(name[3:]+".HC")).read_bytes().decode("latin1")
def adapt(label,s):
    name=next(n for l,n,t in entries() if l==label)
    assert '  CTask *task=User;' in s
    if label=="DemoDoc":
        return timed(label,s,name,s[s.index("  XTalkWait"):s.index("  PostMsgWait")])
    commands=s[s.index('  XTalkWait'):s.index('  Sleep(')]
    assert all(line.startswith('  XTalkWait(') for line in commands.splitlines())
    if label in DELAYED:return timed(label,s,name,commands)
    assert '  Sleep(750);' in s
    ending=s[s.index('  Sleep(750);')+len('  Sleep(750);'):s.index('  DeathWait')]
    if label=="Prompt":
        ending+=r"""
  I64 down,up;
  if(ScanMsg(&down,NULL,~1,task)!=MSG_KEY_DOWN || down!=CH_SPACE ||
     ScanMsg(&up,NULL,~1,task)!=MSG_KEY_UP || up!=down)ts_i=-1;
  else XTalkWait(task,"%c",down);
  FlushMsgs(task);
"""
    return r'''{
  CTask *task=User;
  I64 serial,key;
  if(!task){ts_i=-1;return;}
  serial=task->task_num;
  if(!PortOriginal("'''+name+r'''",task)){
    "Source changed or missing: '''+name+r'''\n";
    ts_i=-1;
  } else {
'''+commands+r'''    if(!PortSuiteInput(task)){
      "Input failed: '''+name+r'''\n";
      ts_i=-1;
    } else {
      try {
        Sleep(750);
        while(ScanKey(&key))if(key==CH_ESC||key==CH_SHIFT_ESC)ts_i=-1;
      } catch {Fs->catch_except=TRUE;ts_i=-1;}
'''+ending+r'''
    }
  }
  if(TaskValidate(task)&&task->task_num==serial)DeathWait(&task,TRUE);
  else ts_i=-1;
}'''

def timed(label,s,name,commands):
    steps=s[s.index("  PostMsgWait" if label=="DemoDoc" else "  Sleep("):s.index("  DeathWait")].splitlines()
    assert [int(re.search(r'\d+',l)[0]) for l in steps if 'Sleep' in l]==DELAYED[label]
    code=""
    for line in steps:
        code+=line+"\n"
        if "XTalkWait(" in line:continue
        if "Sleep(" in line:
            code+="  while(ScanKey(&key))if(key==CH_ESC||key==CH_SHIFT_ESC)goto abort;\n"
        else:
            expected=re.fullmatch(r'  PostMsgWait\(task,MSG_KEY_DOWN_UP,(CH_SPACE|CH_SHIFT_ESC|CH_CTRLG|CH_ESC),0\);',line)[1]
            code+=r'''  if(ScanMsg(&down,NULL,~1,task)!=MSG_KEY_DOWN || down!='''+expected+r''' ||
     ScanMsg(&up,NULL,~1,task)!=MSG_KEY_UP || down!=up)goto abort;
  XTalkWait(task,"%c",down);
'''
    return r'''{
  CTask *task=User;
  I64 serial,key,down,up;
  if(!task){ts_i=-1;return;}
  serial=task->task_num;
  if(!PortOriginal("'''+name+r'''",task)){
    "Source changed or missing: '''+name+r'''\n";
    ts_i=-1;
  }else{
'''+commands+r'''    try {
'''+code+r'''    }catch {Fs->catch_except=TRUE;ts_i=-1;}
    goto finish;
abort:
    ts_i=-1;
finish:
    if(!PortSuiteInput(task)){
      "Input failed: '''+name+r'''\n";
      ts_i=-1;
    }
  }
  if(TaskValidate(task)&&task->task_num==serial)DeathWait(&task,TRUE);
  else ts_i=-1;
}'''
