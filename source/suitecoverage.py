"""Verify V5.03 Part 12 against its source, manifests and optional execution logs."""
import argparse
import csv
import hashlib
import json
import re
from itertools import accumulate
from pathlib import Path

SOURCE="T/Misc/OSTestSuite.HC"
ACTIVE="tourplay.json"
TIMED="ostestplan.json"
ISO_HASH="7c781dd70b859572deb09764735dd4bf8a2acc5f95eb685e75cc16f61f6bf7e4"
# Pin all action fields, delays, paths, report tokens and resume counts.
# Canonical JSON permits reformatting without changing the schedule.
PLAN_HASH={
    ACTIVE:"0fe1b5c2a0654d7538f10aa3f3b36630562cdb3742583a1b56e627c4fcf1e7b9",
    TIMED:"f7e47c33e46fba6da6ea5182cf2cca4443e35168512e5a1c8032944bae752e4d"}
SMP={"MPRadix","LoadTest","MPPrint","Lock","Interrupts","CPURep"}
HOME={"ScrnCapture","FPrintF","WebLog","RevFile","SortFile","ToHtmlToTXT","RegistryDemo","NumBible"}
DISK={"DskChk","DrvView","DskView"}
def need(value,reason):
    if not value:
        raise ValueError(reason)

def sha(name):
    return hashlib.sha256(Path(name).read_bytes()).hexdigest()

def inventory():
    need(sha(SOURCE)==ISO_HASH,"V5.03 OSTestSuite source differs")
    body=Path(SOURCE).read_text("latin1").split("U0 OSTestSuite()")[1]
    matches=list(re.finditer(r'^  TS\("([^"]+)"\);',body,re.M))
    labels=[m[1] for m in matches]
    need(len(labels)==len(set(labels))==171,"ISO inventory")
    guards={}
    for m in matches:
        condition=re.match(r"\s*if \((.*?)\)(?=\s)",body[m.end():])
        if condition:
            guards[m[1]]=condition[1]
    expected={**dict.fromkeys(SMP,"mp_cnt>1"),**dict.fromkeys(HOME,"DrvIsWritable('~')"),
              **dict.fromkeys(DISK,"DrvIsWritable(':')"),"LoadTest":"mp_cnt>1 && DrvIsWritable(':')",
              "Span":"!sys_heap_init_flag","Palindrome":"FileFind(BIBLE_FILENAME)"}
    need(guards==expected,"guard inventory "+repr(guards))
    return labels,guards

def schedules(labels):
    assigned={}
    for name,n in [(ACTIVE,82),(TIMED,83)]:
        rows=json.loads(Path(name).read_text())
        names=[r['label'] for r in rows]
        need(len(rows)==n and names==[s for s in labels if s in names],name+" labels or order")
        for i,row in enumerate(rows,1):
            label=row["label"]
            need(label not in assigned and label not in SMP,"overlap or guarded label "+label)
            assigned[label]=(name,i,row)
            if name==ACTIVE:
                need(row["events"] and all(len(e)==4 and all(type(v)==int for v in e)
                     and e[0] in range(8) for e in row["events"]),label+" invalid action")
        data=json.dumps(rows,sort_keys=True,separators=(",",":")).encode()
        need(hashlib.sha256(data).hexdigest()==PLAN_HASH[name],name+" changed schedule content")
    need(set(labels)-set(assigned)==SMP,"unexpected omissions")
    active=[r for name,i,r in assigned.values() if name==ACTIVE]
    timed=[r for name,i,r in assigned.values() if name==TIMED]
    offsets=list(accumulate((len(r["events"]) for r in active),initial=0))
    need(offsets[-1]==4645 and sum(r["calls"] for r in timed)==1679,"event or call totals")
    need(sum(bool(r.get("path")) for r in timed)==67,"demo/report partition")
    return assigned,active,offsets

def log(path):
    text=path.read_text(errors="replace")
    need(not re.search(r'AssertionError|RuntimeError:|^FAIL\b|^Traceback ',text,re.M),str(path)+" includes a failure")
    return text

def tour(path,full,active,offsets):
    text=log(path)
    actual=[line.strip() for line in text.splitlines() if line.startswith("TourC ")]
    expected=[f"TourC {i} {r['label']} {offsets[i]}" for i,r in enumerate(active)]
    expected.append("TourC 82 undefined 4645")
    need(actual==expected,str(path)+" task names, sequence or event offsets differ")
    marker="PASS TourC active tasks and input events 82 4645"
    need(text.count(marker)==1 and text.index(actual[-1])<text.index(marker),str(path)+" event total")
    after=text.split(marker)[1]
    if full:
        need(all(f"PASS Part {i} " in text.split(marker)[0] for i in range(1,12)),str(path)+" earlier lessons")
        need("PASS Done and prompt after twelve lessons" in after,str(path)+" menu return")
        need("PASS keyboard descriptions, account and main source paths" in after,str(path)+" incomplete regression log")
        pattern=r"PASS Part 12 completes in the same n,y session (\d+) timer wakes"
    else:
        pattern=r"PASS TourC.IN Escape, Enter, 83 supported OSTestSuite jobs, menu return and prompt (\d+) task wakes"
    match=re.search(pattern,after)
    need(match and 4645<=int(match[1])<200000,str(path)+" final completion")
    return int(match[1])

CHECKS={
    "nested":("compiled graphics peers, exact frame counts","67 peer demos including both WordSearch",
              "16 report commands share the peer","timed child outputs and cancellation",
              "Modified binary and same-size source stop autorun","Existing terminals retained"),
    "home":("Suite steps completed: 83  with unchanged Home files","Suite stopped. ScrnCapture with unchanged Home files",
            "Suite stopped. RevFile with unchanged Home files","Source changed or missing: ::/Demo/SortFileDemo/F64FileSort"),
    "missing Bible":("absent Bible preserves the Palindrome label","missing Bible skips even a changed NumBible"),
    "task abort":("Escape before first child","Shift-Esc terminates live child","expired exercise has bounded teardown",
                  "Ctrl-Alt-C in second child","changed game stops safely"),
    "editor":("editor actions, 11 copies of Boo! untouched drive and saved macro",),
    "editor abort":("editor actions, mid-recording cancellation untouched drive and saved macro",),
    "numbering":("NumBible 100117 numbered lines, 4920719 bytes",),
    "document":("DemoDoc attachment change blocked",),
    "jobs":("subsequent full suite after three interrupted jobs",),
    "input":("changed phone source blocked",)}
def checks(paths):
    hits=set()
    for path in paths:
        lines=log(path).splitlines()
        found=False
        for name,markers in CHECKS.items():
            matches=[any(line.startswith("PASS "+m) for line in lines) for m in markers]
            if any(matches):
                need(all(matches),str(path)+" incomplete "+name+" check")
                hits.add(name)
                found=True
        need(found,str(path)+" no recognized checks")
    return hits

def generated(assigned,active,offsets):
    # Require the action table and original mounted bytes even for HC with
    # embedded binary resources. C strings use three-digit octal escapes.
    def raw(s):
        return s.encode('ascii').decode('unicode_escape').encode('latin1')
    def source(name,s,n):
        body=Path("T",name[3:]+("" if name.endswith(".DD") else ".HC")).read_bytes()
        need(len(body)==int(n) and raw(s)==body,name+" source mismatch")
    lines=Path("tourplay.inc").read_text().splitlines()
    need(raw(lines[0].split('"')[1])==Path(SOURCE).read_bytes(),"mounted suite snapshot")
    actions=['{'+','.join(map(str,e))+'},' for r in active for e in r["events"]]
    need(lines[2:2+len(actions)]==actions,"generated action sequence")
    records=lines[4+len(actions):-1]
    need(len(records)==len(active),"generated action count")
    for i,(r,line) in enumerate(zip(active,records)):
        label,name,s=line.split('"')[1::2]
        n,offset,count=map(int,line.rsplit('"',1)[1][1:-2].split(','))
        need((label,name,offset,count)==(r["label"],r["path"],offsets[i],len(r["events"])),
             "generated task "+str(i))
        source(name,s,n)
    paths=[]
    private=set()
    for line in Path("ostests.inc").read_text().splitlines():
        name,s=line.split('"')[1::2]
        n=line.rsplit('"',1)[1].split(",")[1].rstrip("}")
        source(name,s,n)
        paths.append(name)
        if line.endswith(",-1},"):
            private.add(name)
    need(private=={assigned[label][2]["path"] for label in HOME},"isolated writable Home cases")
    need(paths[3:-1]==[r["path"] for name,i,r in assigned.values() if name==TIMED and r.get("path")],
         "generated nested includes")
    need(paths[:3]==["::/Demo/SortFileDemo/F64FileSort","::/Demo/ToHtmlToTXTDemo/TXTGen",
                    "::/Demo/ToHtmlToTXTDemo/ToHtml"] and paths[-1]=="::/Misc/OSInstall","auxiliary files")

def browser(path,active,offsets):
    d=json.loads(path.read_text())
    name=d["browser"]
    need(name in {"chromium","firefox"} and d["version"],"browser identity")
    need(d["passed"] is True and not d.get("browserErrors") and "failedState" not in d,str(path)+" incomplete run")
    assets=(ACTIVE,TIMED,"temple.wasm","volume.dat","browser.js","index.html","input.js",
            "persistence.js","secondary.js","offline-worker.js")
    need(set(d["hashes"])==set(assets),str(path)+" incomplete stage135 hash inventory")
    for f in assets:
        need(d["hashes"][f]==sha(f),str(path)+" stale "+f)
    need((d["planned"],d["plannedEvents"],d["suiteSteps"])==(82,4645,83),"browser plan")
    need(len(d["tasks"])==82,"browser task count")
    for r,t in zip(active,d["tasks"]):
        need((t["name"],t["path"],t["expected"])==(r["label"],r["path"],len(r["events"])),
             "browser task "+r["label"])
    terminal=d["terminal"]
    first,menu,prompt=(terminal[k] for k in ("initialMenu","returnedMenu","prompt"))
    need(first["owner"] and first["owner"]==menu["owner"]==menu["focus"]==prompt["focus"],
         "browser terminal focus")
    need(first["waiting"]==menu["waiting"]==1 and not prompt["waiting"] and not prompt["playlist"]
         and not prompt["tone"],"browser prompt state")
    if d.get("cancelled"):
        need(not d["trace"] and not any(t["complete"] for t in d["tasks"]),"cancellation record")
        return name+" cancellation",[]
    need(d["playlistPassed"] is True and (d["completed"],d["events"],d["suiteCompleted"])==(82,4645,83),
         "browser totals")
    observed=[0]*82
    previous=(0,0,0)
    for ms,running,i,pos,done,total,error,kind,waiting in d["trace"]:
        need(0<=i<=82 and done==i and not error and
             all(a<=b for a,b in zip(previous,(ms,i,total))),"browser trace ordering")
        previous=ms,i,total
        if i==82:
            need(total==4645,"terminal event count")
            continue
        need(running==1 and waiting==3,"browser task state")
        # A switch can report the departing task's final cursor until the
        # next child opens. Its cumulative count already names the boundary.
        if i and total==offsets[i] and pos==len(active[i-1]["events"]):
            continue
        need(0<=pos<=len(active[i]["events"]) and total==offsets[i]+pos,"browser cursor "+str(i))
        observed[i]=max(observed[i],pos)
    need(previous[1:]==(82,4645),"browser trace truncated")
    for i,t in enumerate(d["tasks"]):
        need(t["complete"] and t["index"]==i and t["frames"]>=2 and t["end"]>=t["start"]
             and t["changed"]>=0 and t["sampledCursor"]==observed[i],"browser samples "+t["name"])
    static=[t["name"] for t in d["tasks"] if not t["changed"]]
    need(d["static"]==static and not d["unsampled"] and len(static)<82,"browser frame summary")
    return name,d["tasks"]

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output",default="suite-coverage.csv")
    p.add_argument("--tour",type=Path,help="tourcheck.cjs stdout")
    p.add_argument("--last",type=Path,help="tourlastcheck.cjs stdout")
    p.add_argument("--checks",type=Path,action="append",default=[],help="Node suite or cancellation log, repeatable")
    p.add_argument("--browser",type=Path,action="append",default=[],help="same-build suitewatch JSON, repeatable")
    p.add_argument("--strict",action="store_true",help="require both tours and core checks")
    args=p.parse_args()
    labels,guards=inventory()
    assigned,active,offsets=schedules(labels)
    generated(assigned,active,offsets)
    proof={}
    for path,full in [(args.tour,True),(args.last,False)]:
        if path:
            proof["full" if full else "last"]=tour(path,full,active,offsets)
    hits=checks(args.checks)
    if args.strict:
        missing={"nested","home","missing Bible","task abort","editor","editor abort"}-hits
        need(len(proof)==2 and not missing,"strict requires --tour and --last plus checks "+repr(sorted(missing)))
    engines={}
    for path in args.browser:
        name,tasks=browser(path,active,offsets)
        need(name not in engines,"duplicate browser evidence "+name)
        engines[name]=tasks
    with Path(args.output).open("w",newline="") as out:
        table=csv.writer(out)
        table.writerow(["ordinal","label","schedule","phase_index","source","events","start_offset",
                        "ms","expected_calls","expected_text","guard"]+
                       [name+" frames" for name,tasks in engines.items() if tasks])
        for n,label in enumerate(labels,1):
            name,i,r=assigned.get(label,("multi-CPU guard","",{}))
            table.writerow([n,label,name,i,r.get("path",""),len(r.get("events",[])) or "",
                            offsets[i-1] if name==ACTIVE else "",r.get("ms",""),r.get("calls",""),
                            " | ".join(r.get("evidence",[])),guards.get(label,"")]+
                           [tasks[i-1]["frames"] if name==ACTIVE else "" for tasks in engines.values() if tasks])
    print("PASS V5.03 source and schedules, 171 labels, 82 active tasks, 4645 actions, 83 nested steps, six multi-CPU guards")
    print("Node tour wakes",proof,"checks",sorted(hits))
    print("Browser records",list(engines))
    if not (proof or hits or engines):
        print("Static audit only. No execution evidence supplied.")

if __name__=="__main__":
    try:
        main()
    except (ValueError,KeyError,TypeError,IndexError,OSError) as ex:
        raise SystemExit("FAIL "+str(ex)) from ex
