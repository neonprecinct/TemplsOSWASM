"""Mount portable portions of the scheduler, tasks and symbol lookup."""

import re
from survey import mask

UNITS = ("Sched","KTask","MultiProc","FunSeg","KDbg","KMain","KeyDev")
PATHS = {"Kernel/"+unit+".HC" for unit in UNITS}

def mounted(unit, raw, items, source_body):
    # Keep the source coordinates of surviving functions. Preserve the
    # ISO switches around the stack-growth routine and debugger defines.
    out=[""]*(raw.count("\n")+1)
    for i,line in enumerate(raw.split("\n")):
        if line.startswith(("#exe {Option(", "#define ", "#assert ")):
            out[i]=line
    spans=[]
    for f in items:
        if f.path!=unit or f.kind!="HolyC":
            continue
        assert f.head in raw and f.body in raw
        body=source_body(f)
        signature=f.head.removeprefix("interrupt ").removeprefix("argpop ")
        signature=signature.removeprefix("public ")
        if f.name in {"CoreAPSethTask","CoreAPSethInit"}:
            signature=signature.replace("U0 ","I64 ",1)
        if f.name=="CallStkGrow":
            signature=signature.replace("/*argpop*/I64 (*fp_addr)(...)","U0 *fp_addr")
        # The linked routines own task continuations, code and source
        # metadata and debugger state. Permanent keyboard callbacks must
        # also outlive the transient module that installed them.
        publish=f.name in {"TaskQueIns","TaskQueRem","MPInt"}
        if f.name in {"KeyDevInit","CtrlAltV","KeyDescSet"} or (
                not publish and re.search(r"\bPort(?!Boot\b)\w+\b",mask(body))):
            code="extern "+signature+";"
        else:
            code=signature+"\n"+body
        spans.append((f.line-1,code))
    for j,(first,code) in enumerate(spans):
        limit=spans[j+1][0] if j+1<len(spans) else len(out)
        limit=next((i for i in range(first,limit) if out[i]),limit)
        lines=code.split("\n")
        # Some checked Wasm bodies need more guard clauses. Join adjacent
        # complete statements without swallowing a trailing line comment.
        while len(lines)>limit-first:
            i=next(i for i,v in enumerate(lines[:-1]) if "//" not in v and v.rstrip().endswith((";", "{", "}")))
            lines[i:i+2]=[lines[i]+" "+lines[i+1].lstrip()]
        out[first:first+len(lines)]=lines
    return "\n".join(out)+"\n"
