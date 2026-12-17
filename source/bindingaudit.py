"""Record callable replacements separately from excluded assembly labels."""

from pathlib import Path
import re

import criticalsource
import rasterport
import textbaseport
from survey import mask


def measure(items, unit_results, native):
    probes = {row["file"]: row for row in unit_results}
    bindings = [row for row in items if row.kind == "asm binding"]
    recorded = {}
    for path, provider, test in (
        ("Adam/Gr/GrAsm.HC", rasterport, "rasterunitcheck.cjs"),
        ("Adam/Gr/GrTextBase.HC", textbaseport, "textbaseunitcheck.cjs"),
    ):
        # An adapter alone is insufficient. Require a compiled include,
        # confirmation of the actual loader path and all declared names.
        probe = probes[path]
        assert probe["bytes"] and "portable graphics routines" in probe["source_edits"]
        implementation = mask(provider.adapt(Path("T", path).read_bytes().decode("latin1")))
        declared = [row for row in bindings if row.path == path]
        assert declared
        for row in declared:
            label = row.note
            assert re.search(r"\b" + row.name + r"\s*\([^;{}]*\)\s*\{", implementation), row.name
            assert row.name in Path(test).read_text(), row.name
            row.state = "mounted HolyC replacement"
            row.note += f" | {provider.__name__}.py compiles a local HolyC body for the matching ISO include | {test}"
            recorded[path, label] = (row.name, row.state, test)
    # Only the local definitions in the actual emitted ISO adapter count.
    # Each new check includes the demo and calls the procedure again with
    # user-supplied operands inside the same HolyC compilation unit.
    import ast
    for path,test in (
        ("Demo/Asm/MulByHand.HC","demobindingcheck.cjs"),
        ("Demo/Asm/AsmAndC1.HC","demobindingcheck.cjs"),
        ("Demo/Asm/AsmAndC2.HC","demobindingcheck.cjs"),
        ("Demo/Asm/DivByHand.HC","numberdemocheck.cjs"),
        ("Demo/Lectures/Optimization.HC","demobindingcheck.cjs"),
        ("Demo/Lectures/InterruptDemo.HC","demobindingcheck.cjs"),
        ("Demo/Progress.HC","demobindingcheck.cjs"),
        ("Adam/Opt/Boot/BootRAM.HC","ramhelperscheck.cjs"),
    ):
        assert probes[path]["bytes"] and "linked or substituted source" in probes[path]["source_edits"]
        raw=Path("T",path).read_text("latin1")
        fields=[]
        for filename in ("numberdemos.inc","sysunits.inc","criticalsource.inc"):
            for line in Path(filename).read_text().splitlines():
                if '"T:/'+path+'",' in line:
                    strings=re.findall(r'"(?:[^"\\]|\\.)*"',line)
                    if strings[-4]=='"T:/'+path+'"':
                        fields.append([ast.literal_eval(s) for s in strings[-2:]])
        (original,actions),=fields
        assert original==raw, path
        source=mask(actions)
        checks=Path(test).read_text().replace(r"\n","\n")
        declared=[row for row in bindings if row.path==path]
        assert declared
        for row in declared:
            label=row.note
            assert label+"::" in raw
            assert re.search(r"\b"+row.name+r"\s*\([^;{}]*\)\s*\{",source), row.name
            assert re.search(r"\b"+row.name+r"\b",checks), row.name
            row.state="mounted HolyC replacement"
            row.note+=" | unit-local HolyC entry for "+path+" | "+test
            recorded[path,label]=(row.name,row.state,test)

    # CMisc and CompilerB declare one label twice. Both declarations
    # are callable. Neither adds a HolyC body or an executed asm label.
    misc = "Compiler/CMisc.HC"
    public = "Compiler/CompilerB.HH"
    test = "headerstreamcheck.cjs"
    last = [row for row in bindings if row.note == "_LAST_FUN"]
    assert len(last) == 2 and {row.path for row in last} == {misc, public}
    implementation = criticalsource.compiler_misc(Path("T", misc).read_text("latin1"))
    assert "_import _LAST_FUN I64 LastFun(I64 argc,I64 *argv);" in implementation
    assert "_LAST_FUN::" not in implementation
    assert "case 3778: return packedLastFun(a,b);" in Path("services.h").read_text()
    assert "assert(called.has(3778))" in Path(test).read_text()
    for row in last:
        edits = "Wasm LastFun dispatcher" if row.path == misc else "linked system header imports"
        assert probes[row.path]["bytes"] and edits in probes[row.path]["source_edits"]
        assert row.name == "LastFun"
        row.state = "Wasm dispatcher"
        row.note += f" | packedfun.h checks a Wasm argument vector and invokes the current task's compiled function | {test}"
    recorded[misc, "_LAST_FUN"] = ("LastFun", "Wasm dispatcher", test)
    # The two benchmark routines only have call-site equivalents. Neither
    # name is a new callable at the prompt.
    path = "Demo/Lectures/FixedPointAdvanced.HC"
    assert any(row["file"] == path and row["name"] == "Main" and row.get("linked")
               for row in native)
    for row in bindings:
        if row.path == path and row.name in ("AsmFixedPt", "AsmFloat"):
            label = row.note
            row.state = "benchmark call site"
            row.note += " | lessonmath.py adapts the call in Main only | lessonarithmeticcheck.cjs"
            recorded[path, label] = (row.name, row.state, "lessonarithmeticcheck.cjs")
    # Count declarations, never manufacture new HolyC function identities
    # for these implementations. KernelC repeats the public declarations.
    import arcjobs
    import hashunit
    import stramount

    header = "Kernel/KernelC.HH"
    assert probes[header]["bytes"] and "linked system header imports" in probes[header]["source_edits"]
    for path, provider, name_set, test in (
        ("Kernel/Compress.HC", lambda raw: arcjobs.mounted(raw, items),
         {"ArcEntryGet"}, "archiveunitcheck.cjs"),
        ("Kernel/StrA.HC", stramount.adapt,
         {"StrCmp", "StrCpy", "StrICmp", "StrNCmp", "StrNICmp", "StrMatch", "StrIMatch"},
         "stringunitcheck.cjs"),
        ("Kernel/KHashA.HC", hashunit.adapt,
         {"HashStr", "HashBucketFind", "HashFind", "HashSingleTableFind", "HashAdd",
          "HashAddAfter", "HashRemDel"}, "hashunitcheck.cjs"),
    ):
        assert probes[path]["bytes"] and "linked or substituted source" in probes[path]["source_edits"]
        raw = Path("T",path).read_text("latin1")
        text = mask(provider(raw))
        declarations = [r for r in bindings if r.path in (path,header) and r.name in name_set]
        assert {r.name for r in declarations} == name_set
        for row in declarations:
            label = row.note
            assert label+"::" in raw and "asm {" not in text, label
            assert re.search(r"\b"+row.name+r"\s*\([^;{}]*\)\s*\{",text), row.name
            assert row.name in Path(test).read_text(), row.name
            row.state = "mounted HolyC replacement"
            row.note += " | local definition when including "+path+" | "+test
            recorded[path,label] = (row.name,row.state,test)

    # The following also work outside an included source file. Check the
    # original import map, implementation and a direct prompt test. Record
    # each as partial. Locked operations are single-threaded in the page.
    path = "Kernel/KernelB.HH"
    assert probes[path]["bytes"] and "linked system header imports" in probes[path]["source_edits"]
    imports = Path("importmap.inc").read_text()
    test = "kernelbindingcheck.cjs"
    checked = Path(test).read_text()
    files = {
        "program.h": "AbsI64 SignI64 MaxI64 MinI64 ClampI64 MemSet MemCpy MemCmp",
        "realdefs.inc": "Sign Pow10 Arg",
        "stringlibdefs.inc": ("BFieldExtU32 BFieldOrU32 MemSetU8 MemSetU16 MemSetU32 MemSetI64 "
                              "SwapU8 SwapU16 SwapU32 SwapI64 XchgU8 XchgU16 XchgU32 XchgI64 "
                              "LXchgU8 LXchgU16 LXchgU32 LXchgI64"),
    }
    for source, names in files.items():
        implementation = Path(source).read_text()
        for name in names.split():
            row, = [r for r in bindings if r.path==path and r.name==name]
            label = row.note
            assert f'{{"{label}","{name}",' in imports, name
            assert '{"'+name+'",' in implementation, name
            assert re.search(r'\b'+name+r'\b',checked), name
            row.state = "partial C substitute"
            row.note += " | checked Wasm service or intrinsic via "+source+" | "+test
            # _MEMSET has a second signature (MemSetU8) in KernelB.
            for unit in ("Kernel/KUtils.HC","Kernel/KMathA.HC"):
                if label+"::" in Path("T",unit).read_text("latin1"):
                    old = recorded.get((unit,label))
                    recorded[unit,label] = (old[0]+" / "+name if old else name,row.state,test)
    # KUtils is an asm provider in V5.03. Its four exported entry points
    # now call Wasm handles only. Do not count them as HolyC definitions.
    unit = "Kernel/KUtils.HC"
    original = Path("T",unit).read_text("latin1")
    test = "guestcallcheck.cjs"
    checks = Path(test).read_text()
    service = Path("services.h").read_text()
    assert '#include "guestcalls.h"' in service and 'guestCallWords(' in service
    for name in ("Call","CallInd","CallExtNum","CallExtStr"):
        row, = [r for r in bindings if r.path==path and r.name==name]
        label = row.note
        source = "lexerapidefs.inc" if name=="Call" else "program.h"
        assert label+"::" in original and '{"'+name+'",' in Path(source).read_text()
        assert re.search(r'\b'+name+r'\(',checks), name
        row.state = "Wasm dispatcher"
        row.note += " | guestcalls.h resolves synchronous Wasm handles and checked argument counts | "+test
        recorded[unit,label] = (row.name,row.state,test)
    # IC_FS and IC_GS are compiler intrinsics, with no provider label.
    # Their results are pointers to the active task and logical processor.
    test = "processorcheck.cjs"
    for name,identity in (("Fs","GLOBAL_SELF"),("Gs","GLOBAL_CPU")):
        row, = [r for r in bindings if r.path==path and r.name==name]
        assert row.note=="IC_"+name.upper()
        assert identity in Path("world.h").read_text()
        assert "id == "+identity in Path("guest.h").read_text()
        assert name+"()" in Path(test).read_text()
        row.state="partial C substitute"
        row.note+=" | compiler intrinsic reads the logical task or processor during direct and resumed calls | "+test
    # KExcept contains three assembly-only entry points. Two are legal
    # only at lexical control-flow locations. The third saves logical calls.
    # Neither linkage nor these declarations imply saved CPU registers.
    path = "Kernel/KExcept.HC"
    test = "faultunitcheck.cjs"
    assert probes[path]["bytes"] and "linked or substituted source" in probes[path]["source_edits"]
    original = Path("T",path).read_text("latin1")
    declarations = [r for r in bindings if r.path==path]
    assert {r.name for r in declarations}=={"TestExcept","TakeExcept","SaveExceptRegs"}
    checks = Path(test).read_text()
    program = Path("program.h").read_text()
    for row in declarations:
        label = row.note
        assert label+"::" in original and "_extern "+label+" U0 "+row.name+"(" in original
        if row.name=="SaveExceptRegs":
            assert '{"SaveExceptRegs", 3911, 1, 1, 1}' in program
            assert "case 3911:" in service and "MHeapCtrl(p)!=taskHeap(Fs)" in service
            assert "SaveExceptRegs(rec)" in checks and "except_callers[1]==&Trace" in checks
            detail="Wasm service saves up to eight logical procedure handles in a checked task allocation"
        else:
            assert 'equal(name,"'+row.name+'")' in Path("importdecl.h").read_text()
            assert "imported->native==LEXICAL_TRANSFER" in program
            assert "branch(12,J.labelDepth-target+J.expressionBlocks)" in Path("exceptions.h").read_text()
            assert row.name+"();" in checks and "hndlr_catch=123456" in checks
            detail="Wasm branch inside a lexical "+("try" if row.name=="TestExcept" else "catch")
        row.state="partial C substitute"
        row.note+=" | "+detail+" | "+test
        recorded[path,label]=(row.name,row.state,test)
    # The declaration and the scheduler export name the same bridge.
    # Exit calls the original name. The active task unwinds before its
    # linked TaskEnd consumes the callback and relinquishes drive locks.
    test = "taskendnowcheck.cjs"
    label = "_TASK_END_NOW"
    unit = "Kernel/Sched.HC"
    assert label+"::" in Path("T",unit).read_text("latin1")
    assert '{"TaskEndNow", PORT_TASK_END, 0, 0, 1}' in program
    assert "case PORT_TASK_END:" in service and "endingTask = Fs;" in service
    assert 'isoRoutine("TaskEnd"' in Path("dispatch.h").read_text()
    assert "visitTaskEnd(END_RELEASE)" in Path("workers.h").read_text()
    checks = Path(test).read_text()
    assert "TaskEndNow;" in checks and "TaskEndNow();" in checks
    assert any(x["file"]=="Kernel/KTask.HC" and x["name"]=="TaskEnd" and x["linked"] for x in native)
    for path in (unit, "Kernel/KernelC.HH"):
        row, = [r for r in bindings if r.path==path and r.name=="TaskEndNow"]
        assert row.note==label
        row.state="partial C substitute"
        row.note+=" | unwind cooperative children to linked TaskEnd, preserving the root terminals | "+test
        recorded[unit,label]=(row.name,row.state,test)
    return recorded
