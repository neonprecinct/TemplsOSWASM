"""Cooperative timed demos and reports from V5.03 Misc/OSTestSuite.HC."""
from pathlib import Path
import re
import json
import suitefiles
import suitepeers
import suiteio
import suiteinput

KEY_DRAIN_MS = getattr(suitepeers,"KEY_DRAIN_MS",{})

FILE = "Misc/OSTestSuite.HC"


# These additional V5.03 cases have synchronous source implementations.
# Keep the exact-byte gate in TSFile, including the five lessons whose
# assembly sections have been replaced by portable source at compile time.
EXTRA = {"Graphics/SpritePutExt","DolDoc/TreeDemo","Dsk/BlkDevRep","ExtChars",
         "Carry","Directives","CompileDemo","GlblVars","DolDoc/DefineStr",
         "Asm/AsmHelloWorld","Asm/MulByHand","Asm/DivByHand","Asm/BuzzFizz","Asm/PutDec",
         "ParenWarn","StkGrow"}


# These programs end with one graphics procedure. No nested prompts,
# external files, shared controls or background jobs. A draw_it callback
# runs in that peer’s own compiler frame while its browser timer is active.
PEER_FRAMES={"::/Demo/Graphics/"+name for name in (
    "SpritePlot","Extents","NetOfDots","Lines","3DPoly","RotateTank",
    "Box","SpritePlot3D")}|suitepeers.PEER_FRAMES


def file_cases():
    # Keep each original TSFileChar delay and key. WordSearch returns
    # directly to the prompt. Other selected peers use private frames.
    source = Path("T", FILE).read_text("latin1").split("U0 OSTestSuite()")[1]
    pattern=r'(?m)^  TS\("([^"]+)"\);\s+(?:(if \([^\n]*?\))\s+)?(TSFile(?:Char)?)\("(::/Demo/[^"]+)"([^;]*)\);'
    for m in re.finditer(pattern,source):
        line,label,guard,kind,path,args=m[0],*m.groups()
        extra=kind=="TSFile" and suitefiles.extra_file(label,path)
        if kind=="TSFileChar":
            if path not in PEER_FRAMES|{"::/Demo/WordSearch"}:
                continue
        elif (guard or args) and not extra:
            continue
        text = Path("T",path[3:]+".HC").read_bytes().decode("latin1")
        code = text.partition("\0")[0]
        # Other peers return synchronously. Exclude hardware and stack probes,
        # interactive or external resources, writes, retained callbacks,
        # nested compiler directives and unsupported nested class metadata.
        if not extra and path not in PEER_FRAMES and path.removeprefix("::/Demo/") not in EXTRA and ("/Asm/" in path or re.search(
            r'\b(?:Sleep|Spawn|JobQue|TaskWait|Exit|Carry|Recurse|FileWrite|RegExe|'
            r'LexExpression2Bin|Option|ClassRep|HashFind|tag_cb)\b|'
            r'#exe|__CMD_LINE__|BP="|text\.font|\bFilesFind\("/\*"',code)):
            continue
        yield line,path,text


def cases():
    source=Path("T",FILE).read_text("latin1").split("U0 OSTestSuite()")[1]
    tests=list(file_cases())
    tests.extend(suiteio.steps(source))
    tests.extend(suiteinput.cases(source))
    # Keep custom scripts interleaved with the simple includes. Only the
    # leading TS statement is identical across adapted launch methods.
    yield from sorted(tests,key=lambda row:source.index(row[0].split(";")[0]))


def reports(source):
    # Preserve the eligible one-CPU report sequence. Profiling
    # and heap logging are global, and must not replace an active session.
    # The parent owns each browser delay while the same User task remains
    # visible across successive XTalkWait calls on the original report page.
    block=source[source.index('  TS("Prof");'):source.index('  DeathWait(&task,TRUE);')]
    setup=block.splitlines()[0]
    assert 'XTalkWait(task,"DocMax;Prof;HeapLog(ON);' in setup
    yield setup
    enabled={"ProfRep","HeapLogSizeRep","PCIRep","MemBIOSRep","MemPageRep","MemRep","ZipRep",
             "HashDepthRep","Who","DrvRep","TaskRep","DskChk"}
    found=set()
    for m in re.finditer(r'(?m)^  TS\("([A-Za-z0-9]+)"\);[ \t]+(?:if \(DrvIsWritable\(.{3}\)\)\s+)?XTalkWait\(task,\s*"[^"]+;Sleep\(750\);\\n"\);',block):
        if m[1] not in enabled:
            continue
        assert m[1] not in found
        found.add(m[1])
        yield m[0].replace("Sleep(750);","")
        if m[1]=="DskChk":
            # The two views take a queued space after the dwell. For
            # ATARep the original XTalk text sends 'p' before its Sleep.
            for name in ("DrvView","DskView"):
                snippet=block[block.index('  TS("'+name+'")'):]
                snippet=snippet[:snippet.index("\n  }")+4]
                assert "if (DrvIsWritable(':'))" in snippet
                assert "PostMsgWait(task,MSG_KEY_DOWN_UP,CH_SPACE,0);" in snippet
                yield snippet
            ata=next(line for line in block.splitlines() if 'TS("ATARep")' in line)
            assert r'"ATARep;\npSleep(750);\n"' in ata
            yield ata
    assert found==enabled,enabled-found


def unit(quote):
    Path("ostestplan.json").write_text(json.dumps(list(plan()),indent=2)+"\n")
    # Only the entry procedure is public. Do not publish the complete
    # automation library or automatically run interactive Do* routines.
    source=Path("T",FILE).read_bytes().decode("latin1")
    action=re.search(r"(?m)^OSTestSuite;",source)[0]
    fields = ("", "", "T:/"+FILE, "T:/"+FILE+".Z", source, action)
    with Path("sysunits.inc").open("a") as out:
        out.write("{" + ",".join(map(quote,fields)) + f",{len(source)},0,0,1" + "},\n")
    with Path("ostests.inc").open("w") as out:
        suiteio.refs(out,quote)
        private={paths[0] for name,paths in suiteio.sources()}
        timed={v[0] for v in suitefiles.TIMED.values()}
        for line,path,text in cases():
            if path in private:
                mode=-1
            elif suiteinput.handles(line):
                mode=3927
            elif path in timed:
                mode=2
            else:
                mode=int(path in PEER_FRAMES)
            out.write("{" + quote(path) + "," + quote(text) + f",{len(text)},{mode}" + "},\n")


def adapt(f,s):
    if f.name.startswith("Do") and f.name[2:] in suiteinput.LABELS:
        return suiteinput.adapt(f.name[2:],s)
    if f.name not in {"TS","TSFile","TSFileChar","OSTestSuite"}:
        return s
    tests=list(cases())
    source=Path("T",FILE).read_text("latin1").split("U0 OSTestSuite()")[1]
    commands=list(reports(source))
    total=len(tests)+len(commands)
    if f.name=="TS":
        return (s.replace("  Free(st);",'  "%s\\n",st;Free(st);')
                .replace("progress4_max=171",f"progress4_max={total}")
                .replace('  RegExe("TempleOS/OSTestSuite");',''))
    if f.name in {"TSFile","TSFileChar"}:
        # SpritePutExt follows a BP link into another disk file. Recheck
        # it even if SpritePut ran earlier. ExtChars writes a shared glyph,
        # so keep its old value until this step's timer returns or aborts.
        # A nested peer cannot own the caller's timer. Send the include
        # synchronously, keeping the child and its display alive while
        # the *parent* sleeps. Only close the task we created.
        # TSFileChar posts real DOWN and UP messages. A browser terminal
        # has no running Line loop while its parent holds the continuation,
        # so consume both CJobs with V5.03 ScanMsg before queuing Exit.
        # Pass the actual character back to the idle prompt via XTalkWait.
        include=re.search(r'#include .*?;',s)[0]
        launch='    XTalkWait(task,"'+include+r'\n",name);'
        if f.name=="TSFile":
            launch=suiteio.launch(suitefiles.file_launch(launch))
        keys=""
        delay=r'''        Sleep(mS);
        while(ScanKey(&key))if(key==CH_ESC||key==CH_SHIFT_ESC)failed=TRUE;'''
        if f.name=="TSFile":
            delay=r"""        if(original==3){
          I64 timer=PortSuiteFrame(task,0,0);Bool cancelled=FALSE;
          while(timer>0 && !failed){
            try {Sleep(timer);} catch {Fs->catch_except=TRUE;cancelled=TRUE;}
            while(ScanKey(&key))if(key==CH_ESC||key==CH_SHIFT_ESC)cancelled=TRUE;
            timer=PortSuiteFrame(task,timer,0);
          }
          if(timer<0 || cancelled)failed=TRUE;
        }
        if(!failed && mS>0){
""" + delay + """
        }"""
            keys="""  if(failed && original==3 && TaskValidate(task) && task->task_num==identity)
    PortSuiteFrame(task,0,CH_ESC);
"""
        if f.name=="TSFileChar":
            launch=s[s.index("  if (wait)"):s.index("  Sleep(mS);")].rstrip()
            delay=r'''        I64 left=mS,step,state=2;
        if(original==2)state=PortSuiteFrame(task,0,0);
        while(left>0 && !failed && state>0){
          if (state==2) step=left; else step=MinI64(left,33);
          Sleep(step);
          while(ScanKey(&key))if(key==CH_ESC||key==CH_SHIFT_ESC)failed=TRUE;
          left-=step;
          if(!failed && original==2 && state==1)
            state=PortSuiteFrame(task,step,0);
        }
        if(state<=0)failed=TRUE;'''
            keys=r'''  if(!failed && TaskValidate(task) && task->task_num==identity && ch) {
    I64 down,up;
'''+s[s.index("    PostMsgWait"):s.index("  DeathWait")]+r'''    if(ScanMsg(&down,NULL,~1,task)!=MSG_KEY_DOWN || down!=ch ||
       ScanMsg(&up,NULL,~1,task)!=MSG_KEY_UP || up!=down){
      "Peer input failed.\n";
      failed=TRUE;
    } else if(original==2) {
      if(PortSuiteFrame(task,0,down)!=0)failed=TRUE;
    } else XTalkWait(task,"%c",down);
    FlushMsgs(task);
  }
  if(failed && original==2 && TaskValidate(task) && task->task_num==identity) {
    if(PortSuiteFrame(task,0,CH_ESC)==2)PortSuiteFrame(task,0,CH_ESC);
  }
'''
            delay=suiteio.capture_delay(delay)
            keys=keys.replace("==2)PortSuiteFrame(task,0,CH_ESC);","==2 && PortSuiteFrame(task,0,CH_ESC)==2)PortSuiteFrame(task,0,CH_ESC);")
            # A key can arrive before a finite draw loop reaches PressAKey.
            # Queue the single original message pair at mS, and leave it
            # untouched until that loop actually reaches its key wait.
            for label,ms in KEY_DRAIN_MS.items():
                path=next(p for line,p,_ in tests if line.split('"')[1]==label)
                assert path in PEER_FRAMES and 0<ms<=3000
                gate=r'''    if(!StrCmp(name,"PATH")){
      I64 drain=DURATION,dt,ready=1;
      try {
        while(drain>0 && ready==1 && !failed) {
          dt=MinI64(drain,33);
          Sleep(dt);
          drain-=dt;
          while(ScanKey(&key))if(key==CH_ESC||key==CH_SHIFT_ESC)failed=TRUE;
          if(!failed)ready=PortSuiteFrame(task,dt,0);
        }
      } catch {
        Fs->catch_except=TRUE;
        failed=TRUE;
      }
      if(ready!=2)failed=TRUE;
    }
'''.replace("PATH",path).replace("DURATION",str(ms))
                keys=keys.replace("    if(ScanMsg(",gate+"    if(ScanMsg(")
            if KEY_DRAIN_MS:
                keys=keys.replace("    if(ScanMsg(","    if(failed || ScanMsg(")
        return (r'''{
  CTask *task=User;
  I64 identity,key,saved,original;
  Bool glyph=!StrCmp(name,"::/Demo/ExtChars");
  Bool failed=TRUE;
  if(!task){"No free terminal\n";ts_i=-1;return;}
  identity=task->task_num;
  if(glyph)saved=text.font[255];
  original=PortOriginal(name,task);
  if(!original || (!StrCmp(name,"::/Demo/Graphics/SpritePutExt") &&
      !PortOriginal("::/Demo/Graphics/SpritePut")))
    "Source changed or missing: %s\n",name;
  else {
''' + launch + r'''
''' + ('    failed=PortLine(4);' if f.name=='TSFileChar' else '') + r'''
    if(failed)"Compilation failed: %s\n",name;
    else {
      try {
''' + delay + r'''
      } catch {
        Fs->catch_except=TRUE;
        failed=TRUE;
      }
    }
  }
''' + keys + r'''  if(glyph)text.font[255]=saved;
  if(failed || !TaskValidate(task) || task->task_num!=identity)ts_i=-1;
  if(TaskValidate(task) && task->task_num==identity)
''' + '  ' + s[s.index('  DeathWait'):])
    if f.name=="OSTestSuite":
        body=s[:s.index('  TS("BlackDiamond")')]
        body=body.replace("  CTask *task;",'  CTask *task;I64 report,identity,ch,dwell,view;\n  "OSTestSuite: %d guest steps. Esc stops after a step.\\n",'+str(total)+';')
        for line,_,_ in tests:
            body+=line+"\n  if(ts_i<0)goto done;\n"
        a=s.index('  task=User;')
        b=s.index('  TS("Prof");',a)
        body+=s[a:b]+r'''  if(!task){"No free terminal\n";ts_i=-1;goto done;}
  identity=task->task_num;
  Bool profiling=FALSE,logging=FALSE;
  if (pf_prof_active || Bt(&sys_semas[SEMA_HEAPLOG_ACTIVE],0)){
    "Close the active profiler or heap log before running reports.\n";
    ts_i=-1;
    goto release;
  }
  profiling=TRUE;logging=TRUE;
'''
        body+=f"  for(report=0;report<{len(commands)};report++) {{\n    dwell=750;view=FALSE;switch(report) {{\n"
        for i,command in enumerate(commands):
            if 'TS("DrvView")' in command or 'TS("DskView")' in command:
                delay=re.search(r'Sleep\((\d+)\)',command)[1]
                command=command[:command.index('    Sleep(')]+"    dwell="+delay+";view=TRUE;}else continue;"
            if 'TS("ATARep")' in command:
                command=command.replace(r'pSleep(750);\n','')+r"""
        if(!PortLine(4)){
          PostMsgWait(task,MSG_KEY_DOWN_UP,'p',0);
          if(PortSuiteFrame(task,0,'p')!=0)ts_i=-1;
          FlushMsgs(task);
        }"""
            if 'TS("DskChk")' in command:
                command=command.replace("if (DrvIsWritable(':'))","if (!DrvIsWritable(':'))continue;")
            if 'TS("ProfRep")' in command:
                command+=" if(!pf_prof_active)profiling=FALSE;"
            if 'TS("HeapLogSizeRep")' in command:
                command+=" if(!Bt(&sys_semas[SEMA_HEAPLOG_ACTIVE],0))logging=FALSE;"
            body+=f"      case {i}: {command} break;\n"
        body+=r'''    }
    if(PortLine(4)){
      "Report compilation failed.\n";
      ts_i=-1;
    } else if(!report){
      if(!pf_prof_active || !Bt(&sys_semas[SEMA_HEAPLOG_ACTIVE],0)){
        "Profiler or heap log unavailable.\n";
        ts_i=-1;
      }
    } else {
      try {
        Sleep(dwell);
        while(ScanKey(&ch))if(ch==CH_ESC||ch==CH_SHIFT_ESC)ts_i=-1;
      } catch {
        Fs->catch_except=TRUE;
        ts_i=-1;
      }
    }
    if(!TaskValidate(task) || task->task_num!=identity){ts_i=-1;break;}
    if(view && !PortLine(4)){
      PostMsgWait(task,MSG_KEY_DOWN_UP,CH_SPACE,0);
      if(PortSuiteFrame(task,0,CH_SPACE)!=0)ts_i=-1;
      FlushMsgs(task);
    }
    if(ts_i<0)break;
  }
release:
  if(profiling && pf_prof_active)ProfRep;
  if(logging && Bt(&sys_semas[SEMA_HEAPLOG_ACTIVE],0))HeapLog(OFF);
  if(!TaskValidate(task) || task->task_num!=identity)goto done;
'''
        body+=s[s.index("  DeathWait(&task,TRUE);"):s.index("  ProgressBarsRst(")]
        return body+r'''done:
  if(ts_i<0)"Suite stopped.\n";
  else "Suite steps completed: %d\n",ts_i;
''' + s[s.index('  ProgressBarsRst("TempleOS/OSTestSuite");'):].replace('ProgressBarsRst("TempleOS/OSTestSuite")','ProgressBarsRst')
    return s

def plan():
    # Verification reads the actual source schedule, including the optional
    # dwell argument. A frame count of zero denotes an ordinary include.
    source=Path("T",FILE).read_text("latin1").split("U0 OSTestSuite()")[1]
    calls=dict(SpritePlot=162,SpritePlot3D=20,Extents=2,NetOfDots=2,Lines=752,
               RotateTank=47,Box=77)
    calls["3DPoly"]=47
    calls.update(suitepeers.EVIDENCE)
    for line,path,_ in cases():
        label=line.split('"')[1]
        if suiteinput.handles(line):
            yield suiteinput.plan(label,path)
            continue
        ms=line.split(path+'"')[1][:-2].split(',')
        if label=="ScrnCapture":
            yield dict(label=label,path=path,ms=0,timers=[500,500,750],calls=4,evidence=suiteio.STEPS[label])
            continue
        timers=suitefiles.TIMED.get(label,("",[]))[1]
        yield dict(label=label,path=path,ms=int((ms+[""])[1] or 750),timers=timers,
                   drain=KEY_DRAIN_MS.get(label,0),
                   calls=calls[label] if path in PEER_FRAMES else 1+len(timers) if timers else 0,
                   evidence=suitefiles.EVIDENCE.get(label,suiteio.STEPS.get(label,[])))
    for line in reports(source):
        label=line.split('"')[1]
        evidence={"DskChk":["Scanning..."],"ProfRep":["Total Time:"],"HeapLogSizeRep":["Total:"]}
        evidence["ATARep"]=["RedSea","writable"]
        delay={"Prof":0,"DskView":250}.get(label,750)
        calls=2 if label in {"DrvView","DskView","ATARep"} else 0
        yield dict(label=label,ms=delay,calls=calls,evidence=evidence.get(label,[]))


if __name__=="__main__":
    print(json.dumps(list(plan())))
