"""Retarget the V5.03 kernel project prelude to the linked Wasm kernel.

Read data labels, the HolyC #exe blocks and named HolyC references. Firmware
tables, opcode directives and processor-mode setup have no page equivalent.
No instruction bytes are accepted or emitted.
"""
import re
from pathlib import Path


PROJECT="Kernel/Kernel.PRJ"
START16="Kernel/KStart16.HC"
START32="Kernel/KStart32.HC"
START64="Kernel/KStart64.HC"
PATHS=(PROJECT,START16,START32,START64)


def project(raw):
    # Keep every directive, in order. Boot projects are also compiled
    # without evaluating nested code, so root local paths on this drive.
    # Neither inline the children nor bind any include to a specific disc.
    names=re.findall(r'(?m)^\s*#include "([^"]+)"',raw)
    assert names[:5]==["KCfg","KernelA.HH","KStart16","KStart32","KStart64"]
    assert names[-1]=="KMain" and raw.rstrip().endswith("#exe {KCfgDel(kernel_cfg);};")
    return re.sub(r'(?m)^([ \t]*#include ")(?!/)',r'\1/Kernel/',raw)


def declarations(raw):
    return dict(re.findall(r"(?m)^(\w+)::[ \t]+DU(?:8|16|32|64)[ \t]+(\w+);",raw))


def rewritten(raw, fragments):
    # Keep per-file source lines, even for a diagnostic in a later #exe.
    out=[""]*raw.count("\n")
    for key,text in fragments.items():
        start=raw.count("\n",0,raw.index(key))
        for pos,line in enumerate(text.splitlines(),start):
            assert not out[pos]
            out[pos]=line
    return "\n".join(out)+"\n"


def data_import(label):
    # A source macro with this spelling would corrupt the next
    # _extern declaration in KernelB. Import the genuine typed slot.
    header=Path("T/Kernel/KernelB.HH").read_text("latin1")
    row=re.search(r"_extern\s+"+label+r"\s+(\w+\s+\**)(\w+)(\[\w+\])?;",header)
    assert row,label
    return "_import "+label+" "+row[1]+label+(row[3] or "")+";"


def start16(raw):
    assert raw.count("asm {")==1
    fields=declarations(raw)
    assert fields["SYS_BOOT_SRC"]=="BOOT_SRC_NULL" and fields["SYS_RUN_LEVEL"]=="0"
    # The original clock expression still executes as HolyC, but its
    # result describes the new compilation rather than the boot sector.
    stamp=next(x for x in raw.splitlines() if x.startswith("#exe {StreamPrint("))
    stamp=stamp.split("//")[0].replace("SYS_COMPILE_TIME:: DU64 ","CDate SYS_COMPILE_TIME=")
    assert "CDate SYS_COMPILE_TIME=0x%X;" in stamp and ",Now);" in stamp
    # A physical text-mode boot is unavailable, even if the project
    # explicitly requested one. Do not claim to have changed modes.
    mode=raw[raw.index("#exe {\n"):raw.index("};",raw.index("#exe {\n"))+2]
    condition=re.search(r"if \(!([^\n]+)\)",mode)[1]
    assert condition=="kernel_cfg->opts[CFG_TEXT_MODE]"
    return rewritten(raw,{
        "SYS_BOOT_SRC::":data_import("SYS_BOOT_SRC"),
        "SYS_RUN_LEVEL::":data_import("SYS_RUN_LEVEL"),
        "#exe {StreamPrint(":stamp,
        "#exe {\n":"#ifdef kernel_cfg\n#exe {if("+condition+")throw('TextMode');};\n#endif",
    })


def start32(raw):
    # Preserve the ISO expressions, field ordering and actual StreamPrint.
    # Use the normal noninteractive KCfgNew when the unit is included on
    # its own. An enclosing project already owns the packed CKCfg.
    cfg=raw[raw.index("#exe {"):raw.index("};")+2]
    cfg,n=re.subn(r'"(SYS_\w+)::\s+DU8\s+%d;"',r'"U8 \1=%d;"',cfg)
    assert n==7 and cfg.count("kernel_cfg->")==7
    # Place the standalone fallback and the print in the same block.
    # Combining adjacent string literals keeps following line numbers.
    fields=declarations(raw)
    cfg=cfg.replace('"\n"','',4)
    cfg=cfg.replace("#exe {",'#exe {\n#ifndef kernel_cfg\n#include "/Kernel/KCfg"\nCKCfg *kernel_cfg=KCfgNew;\n#endif')
    fragments={
        "#exe {":cfg,
        "SYS_HEAP_DBG_FLAG::":"U8 SYS_HEAP_DBG_FLAG="+fields["SYS_HEAP_DBG_FLAG"]+";",
    }
    # Use the live cooperative kernel's packed objects, including all
    # four CProgress records. A second private array would lose updates.
    bars=re.findall(r"(?m)^(SYS_PROGRESS\w*)::",raw)
    assert len(bars)==21
    for label in (*bars,"SYS_CTRL_ALT_FLAGS","SYS_FOCUS_TASK","SYS_CPU_STRUCTS",
                  "SYS_MP_CNT","SYS_SEMAS","SYS_CODE_BP","SYS_DATA_BP","SYS_CACHE_LINE_WIDTH"):
        fragments[label+"::"]=data_import(label)
    for label in ("SYS_MP_CNT_INITIAL","SYS_MP_CNT_LOCK"):
        fragments[label+"::"]="U64 "+label+"="+fields[label]+";"
    return rewritten(raw,fragments)


def register(ports,items,emit_file):
    ports[PROJECT]=project
    ports[START16]=start16
    ports[START32]=start32
    def start64(raw):
        # The linked Core0Init owns CPUStructInit. A fresh instance
        # already supplies Adam, task heaps and Wasm call stacks. Keep
        # the original typed HolyC targets without reinitializing a
        # running task on #include. Use Reboot for the browser handoff.
        calls=re.findall(r"(?m)^\s*CALL\s+&(\w+)",raw)
        entry=re.findall(r"(?m)^\s*JMP\s+I32 &(\w+)",raw)
        assert calls==["CPUStructInit","TaskInit"] and entry==["KMain"]
        exports={}
        for name in calls+entry+["Reboot"]:
            proc,=[f for f in items if f.name==name and f.path.startswith("Kernel/")]
            exports[name]="extern "+proc.head+";"
        # The initial browser boot and the mounted project both target
        # the transfer selected by the ISO source, not a private address.
        emit_file("kstart",['#define KSTART_ENTRY "'+entry[0]+'"'])
        return rewritten(raw,{
            "&"+calls[0]:exports[calls[0]],
            "&"+calls[1]:exports[calls[1]],
            "&"+entry[0]:exports[entry[0]],
            "SYS_RAM_REBOOT::":exports["Reboot"]+"\nU0 SYS_RAM_REBOOT(){Reboot;}",
        })
    ports[START64]=start64
