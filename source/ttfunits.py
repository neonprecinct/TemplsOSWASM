"""Source dependencies and pure dimensions of the V5.03 ToTheFront project."""
from pathlib import Path
import re

import appglobals
from layouts import load_catalog

BASE="Apps/ToTheFront/"
LIB=BASE+"TTFLib.HC"
GLOBALS=BASE+"TTFGlbls.HC"


def globals_source(raw):
    # Both compilers need exactly the values produced by this unedited,
    # immediately invoked DefinePrint-only procedure. The existing AOT
    # expression reader rejects impure commands and unknown formats.
    core=load_catalog()
    core.collect()
    defs={key:int(value) for key,value in re.findall(r"(?m)^#define\s+(\w+)[ \t]+(\d+)\b",raw)}
    unit=appglobals.Unit(core.records,core.constants,({},defs),{})
    values=appglobals.generated_defines(raw,unit)
    assert list(values)==["MAP_HEIGHT","DCOS","DSIN","HEX_RADIUS"]
    for name,literal in values.items():
        unit._define(name,appglobals._NUMBER.findall(literal),False)
    unit.ordered_constants=True
    _,_,ty,decls=next(appglobals.declarations(raw,{"I64"}))
    for decl,name in zip(decls,("map_cols","map_rows")):
        obj=unit.parse(ty,decl)
        assert obj.name==name and obj.initial and not obj.dims and not obj.stars
        unit.constants[name]=int.from_bytes(obj.initial,"little",signed=True)
    # Retain all stores to the task's hash and the map variables. Only
    # their uses as array bounds require values before module execution.
    extent="".join("["+str(unit.constants[n])+"]" for n in ("map_rows","map_cols"))
    assert raw.count("[map_rows][map_cols]")==5
    source=raw.replace("[map_rows][map_cols]",extent)
    # Join complete statements to preserve the line numbers of later
    # declarations. The dynamic include path is untouched for guest edits.
    source=source.replace("U0 InitDefines()\n{","U0 InitDefines(){")
    source=source.replace(";\n  DefinePrint", "; DefinePrint")
    macros="".join("\n#define "+k+" "+v for k,v in values.items())
    source=source.replace("} InitDefines;","} InitDefines;"+macros)
    assert source.count("\n")==raw.count("\n")
    return source


def dependencies(rows,quote):
    # TTFGlbls declares HexMoveOne. TTFFire calls it and TTFMove implements
    # it. Keep the original include cycle for a detached leaf. Both player
    # files normally arrive later via PlayerPick and ExeFile, in a scope
    # with all eight units. Never invoke Run or a player as a prerequisite.
    loader=BASE+"Load.HC"
    raw=Path("T",loader).read_text("latin1")
    names=re.findall(r'(?m)^#include "(\w+)"$',raw)
    assert len(names)==8 and names[0]=="TTFGlbls" and names[-1]=="ToTheFront"
    end=names.index("TTFMove")+1
    parts=['#include "T:/'+BASE+name+'"\n' for name in names]
    for i,name in enumerate(names+["AIs/Human","AIs/SimpleAI"]):
        path="T:/"+BASE+name+".HC"
        original=Path("T",BASE+name+".HC").read_bytes().decode("latin1")
        fields=[quote(path),quote(path+".Z"),quote(original),str(len(original)),quote("T:/"+loader)]
        for selected in (parts[:i],parts[i+1:end]):
            fields.append(quote("".join(selected)) if selected else "NULL")
        rows.append("{"+",".join(fields)+"},")
