"""Select TourC through the rendered menu and audit each guest task on the actual browser clock."""
import argparse,base64,hashlib,json,os,re,subprocess,time
from pathlib import Path
from PIL import ImageChops
from tourchild import ui

STATUS="[tourOS.tourRunning(),tourOS.tourCase(),tourOS.tourCursor(),tourOS.tourCompleted(),tourOS.tourEvents(),tourOS.tourFailure(),tourOS.tourWaitKind(),tourOS.inputWaiting()]"

def exercise(name,driver,out,cancel=False):
    version,nav,ev,send,down,up,snap,_,_,_,pointer=driver
    move,button,*_=pointer
    plans=json.loads(Path('tourplay.json').read_text())
    assert plans and all(p['events'] for p in plans)
    schedule=json.loads(Path("ostestplan.json").read_text())
    labels=[item["label"] for item in plans+schedule]
    assert len(labels)==len(set(labels)),"a task occurs in multiple lists"
    tail=len(schedule)
    assert tail>0
    rows=[dict(name=p["label"],path=p["path"],expected=len(p["events"]),sampledCursor=0,frames=0,changed=0,colors=0,complete=False) for p in plans]
    offsets=[0]
    for row in rows: offsets.append(offsets[-1]+row['expected'])
    report=dict(browser=name,version=version,planned=len(rows),plannedEvents=offsets[-1],tasks=rows,trace=[],passed=False)
    report['suiteSteps']=tail
    def hashes():
        files=('tourplay.json','ostestplan.json','temple.wasm','volume.dat',
               'browser.js','index.html','input.js','persistence.js','secondary.js','offline-worker.js')
        return {f:hashlib.sha256(Path(f).read_bytes()).hexdigest() for f in files}
    report['hashes']=hashes()
    def saved():
        (out/f'{name}.json').write_text(json.dumps(report,indent=1)+'\n')
    def wait(expr,seconds=35):
        end=time.monotonic()+seconds
        while time.monotonic()<end:
            if ev(expr):return
            time.sleep(.08)
        raise TimeoutError(expr)
    def screen(text,tag):
        for _ in range(24):
            shot=snap()
            lines=ui.read_screen(shot)
            if text in lines:
                shot.save(out/f'{name}-{tag}.png')
                return lines
            time.sleep(.1)
        raise AssertionError((text,lines[-1300:]))
    def terminal(stage):
        keys=["waiting","owner","focus","pending","workers","tone","playlist"]
        fields=ev("[tourOS.inputWaiting(),tourOS.inputOwner(),tourOS.inputFocus(),tourOS.inputPending(),tourOS.workerDelay(),tourOS.soundHz(),tourOS.tourRunning()]")
        state=dict(zip(keys,fields))
        report.setdefault("terminal",{})[stage]=state
        print(stage,state,flush=True)
        return state
    def click(label):
        lines=ui.read_screen(snap()).splitlines()
        y=next(i for i in range(len(lines)-1,-1,-1) if label in lines[i])
        move(11+8*lines[y].index(label),19+8*y);button(True);button(False)
    print(name,version,'tasks',len(rows),'events',offsets[-1],flush=True)
    nav()
    try:
        wait("window.tourOS && !document.querySelector('output')")
        for key in "ny":down(key);up(key)
        screen('TempleOS Tours','menu')
        initial=terminal("initialMenu")
        click('Part 12:')
        screen('automatically executes','enter')
        down("Enter");up("Enter")
        wait("tourOS.tourRunning()")
        if cancel:
            wait("tourOS.tourEvents()>2")
            snap().save(out/f'{name}-active.png')
            down("Escape");up("Escape")
            wait("!tourOS.tourRunning() && tourOS.inputWaiting()===1",12)
            lines=screen("TempleOS Tours","cancelled")
            assert 'Automatic exercise cancelled' in lines
            assert ev('tourOS.tourFailure()===9 && tourOS.soundHz()===0')
            terminal('returnedMenu')
            click('Done')
            wait('tourOS.inputWaiting()===0')
            send("1+2;\n")
            screen("ans=0x00000003=3","prompt")
            terminal("prompt")
            assert not ev("tourErrors.length")
            report.update(cancelled=True,passed=True)
            print("PASS escaped active task, menu, Done and prompt",flush=True)
            return
        start=last=time.monotonic()
        prior=(-1,-1)
        mark=0
        nextRow=0
        while True:
            state,fail,errors,finished=ev("["+STATUS+",tourAudit.error,tourErrors,!!tourAudit.final]")
            running,i,pos,done,total,error,kind,waiting=state
            elapsed=round(time.monotonic()-start,2)
            assert not fail and not errors,(fail,errors,state)
            assert not error,state
            assert done>=prior[0] and total>=prior[1],state
            if (done,total)!=prior:
                prior=(done,total)
                last=time.monotonic()
            if elapsed-mark>5:
                mark=elapsed
                report['current']=state
                report['trace']=ev("tourAudit.trace")
                if time.monotonic()-last>4:
                    label=rows[i]['name'] if i<len(rows) else 'suite'
                    timing=ev("[tourOS.wakeDelay(),tourOS.workerDelay(),tourOS.inputPending(),tourOS.inputOwner(),tourOS.inputFocus()]")
                    print("WAIT",label,elapsed,state,timing,flush=True)
                    snap().save(out/f"{name}-{i:02}-wait.png")
                saved()
            if done>nextRow:
                for j in range(nextRow,done):
                    row=rows[j]
                    case,images=ev(f"[tourAudit.cases[{j}],tourAudit.frames[{j}]]")
                    if case is None or 'end' not in case:break
                    row.update(case,complete=True)
                    for k,img in enumerate(images or []):
                        suffix="first" if k==0 else "change"
                        (out/f'{name}-{j:02}-{suffix}.png').write_bytes(base64.b64decode(img))
                    nextRow+=1
                    print("COMPLETE",j,row["name"],row["frames"],row["changed"],elapsed,flush=True)
                    saved()
            if finished and not running:break
            assert time.monotonic()-last<135,("stalled",state)
            time.sleep(.2)
        report.update(completed=done,events=total,seconds=elapsed,current=state)
        assert done==len(rows) and total==offsets[-1],state
        assert all(row['complete'] for row in rows),rows
        report['trace']=ev("tourAudit.trace")
        for _,running,i,pos,done,total,error,kind,waiting in report['trace']:
            if not running or i==len(rows):continue
            if i and total==offsets[i] and pos==rows[i-1]['expected']:continue
            assert offsets[i]+pos==total and 0<=pos<=rows[i]['expected'],(i,pos,total)
            rows[i]['sampledCursor']=max(rows[i]['sampledCursor'],pos)
        report['playlistPassed']=True
        saved()
        print('PASS playlist',state,elapsed,flush=True)
        wait('tourOS.inputWaiting()===1',260)
        lines=screen('TempleOS Tours','return')
        summary=re.findall(r'Suite steps completed: (\d+)',lines)
        assert summary and int(summary[-1])==tail,lines[-1500:]
        report["suiteCompleted"]=int(summary[-1])
        assert not re.search('Compilation failed|Suite stopped|Automatic exercise stopped|Execution budget',lines),lines[-1200:]
        terminal('returnedMenu')
        click('Done')
        wait('tourOS.inputWaiting()===0')
        send("1+2;\n")
        screen("ans=0x00000003=3","prompt")
        terminal("prompt")
        assert not ev("tourErrors.length")
        report['static']=[r['name'] for r in rows if not r['changed']]
        report['unsampled']=[r['name'] for r in rows if r['frames']<2]
        print('STATIC',report['static'],'UNSAMPLED',report['unsampled'],flush=True)
        assert not report['unsampled'],report['unsampled']
        assert any(r['changed'] for r in rows)
        restored=report['terminal']['returnedMenu']
        final=report['terminal']['prompt']
        assert initial["owner"]==restored["owner"]==restored["focus"]==final["focus"],report['terminal']
        assert not final["playlist"] and not final["tone"] and not final["waiting"],final
        report['totalSeconds']=round(time.monotonic()-start,2)
        report['passed']=True
        print('PASS returned to menu, Done, 1+2=3',flush=True)
    except Exception:
        report['trace']=ev("tourAudit.trace")
        report['failedState']=ev(STATUS)
        report['browserErrors']=ev("tourErrors")
        report['failedTask']=plans[report['failedState'][1]]['label'] if report['failedState'][1]<len(plans) else 'postflight'
        snap().save(out/f'{name}-failure.png')
        print('FAIL',ev(STATUS),flush=True)
        raise
    finally:
        if report['hashes']!=hashes():
            report.update(passed=False,filesChanged=True)
            saved()
            raise AssertionError('Build files changed during browser check')
        saved()

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("browser",choices=["chromium","firefox"])
    parser.add_argument("--out",type=Path,default=Path("suite-walk"))
    parser.add_argument("--cancel",action="store_true")
    opt=parser.parse_args()
    opt.out.mkdir(parents=True,exist_ok=True)
    ui.PRELOAD="""{const load=WebAssembly.instantiateStreaming;
      window.tourErrors=[];
      addEventListener("error",e=>tourErrors.push(e.message+" "+e.error?.stack));
      WebAssembly.instantiateStreaming=async (...args)=>{
        const result=await load(...args);
        window.tourOS=result.instance.exports;
        return result;
      };}"""
    cumulative=[0]
    until=[]
    for plan in json.loads(Path('tourplay.json').read_text()):
        actions=plan['events']
        cumulative.append(cumulative[-1]+len(actions))
        n=len(actions)
        if actions[-1][0]==6:n-=1
        if n and actions[n-1][0]==3 and actions[n-1][2] in (1,57):n-=1
        until.append(n)
    ui.PRELOAD+="window.tourCaptureUntil="+json.dumps(until)+";"
    ui.PRELOAD+="window.tourOffsets="+json.dumps(cumulative)+";"+Path('observe.js').read_text()
    ui.KEYS.update({"Shift":"\ue008","Tab":"\ue004","PageDown":"\ue00f","Home":"\ue011",
                    **{f"F{i}":chr(0xe030+i) for i in range(1,13)}})
    server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),
        stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
    try:
        url=server.stdout.readline().strip()
        assert url.startswith("http://127.0.0.1:"),url
        with getattr(ui,opt.browser)(url) as driver:exercise(opt.browser,driver,opt.out,opt.cancel)
    finally:
        server.terminate()
        server.wait()
