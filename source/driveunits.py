"""Mount the verified V5.03 block device units with their guest volume adapters."""

import re


# These operations either check the identity of the linked caller before
# changing a volume or require a private host transaction. Keep the actual
# checked Wasm routines as externs. Direct HolyC calls gain no privileges.
LINKED = {
    "DrvEnable", "BootDVDProbe", "Del", "RedSeaFilesDel", "ATAGetDevId",
    "ATAGetRes", "ATAReadBlks", "ATAWriteBlks", "ATAPIReadBlks2",
    "ATAPIWriteBlks", "ATAPISync", "ATAPIClose", "DVDImageWrite",
}

# Directory state belongs to the task and open file tokens pin their
# volumes. The normal declarations must resolve to the checked browser
# services, including on reads or writes through the complete loader.
SERVICES = {
    "Drv", "Cd", "DirNameAbs", "DirCur",
    "FOpen", "FClose", "FSize", "FBlkRead", "FBlkWrite",
}

# Match the ABI of the sector/format adapters in sysimage.parameters.
RESULTS = {
    "ATABlkSel": "I64", "ATAPIReadBlks": "Bool", "ATAReadBlks": "Bool",
    "ATAWriteBlks": "Bool", "ATAPIWriteBlks": "Bool", "ATAPIClose": "Bool",
    "FAT32Fmt": "U8 *", "DrvTypeSet": "CMasterBoot *",
}


def register(ports, items, source_body):
    def mounted(path, raw):
        if path.endswith("/DskAddDev.HC"):
            # The browser boot path already owns the live drive tables.
            # A new include must not reset them or expose configuration code.
            start = raw.index("U0 BlkDevsInitAll()")
            raw = raw[:start] + "\n" * raw[start:].count("\n")
        for f in items:
            if f.path != path or f.kind != "HolyC" or f.name == "BlkDevsInitAll":
                continue
            head = f.head
            if f.name in RESULTS:
                head = RESULTS[f.name] + " " + head[head.index(f.name):]
            if f.name in LINKED or f.name in SERVICES:
                original = f.head + "\n" + f.body
                assert raw.count(original) == 1
                declaration = ("import " if f.name in SERVICES else "extern ") + head + ";"
                raw = raw.replace(original, declaration + "\n" * (1 + f.body.count("\n")))
                continue
            if f.name == "FileWrite":
                head = head.replace("I64 size,", "I64 size=-1,")
            if head != f.head:
                assert raw.count(f.head) == 1
                raw = raw.replace(f.head, head)
            body = source_body(f)
            if f.name == "FileWrite":
                # Same implicit string length as the prompt's FileWrite.
                body = body.replace("  I64 c=0;", """  if(!filename || (!fbuf && size))return 0;
  if(size<0)size=StrLen(fbuf);
  I64 c=0;""")
            if f.name in ("Name2DirClus", "Name2ParentDirClus"):
                # Strip a matching drive letter before the ISO component
                # loop. A directory on another drive cannot be a match.
                body = body.replace("  Bool cont=TRUE,unlock;", """  if(!dirname || !DrvChk(dv,FALSE))return 0;
  if(*dirname && dirname[1]==':'){
    if(Let2Drv(*dirname,FALSE)!=dv)return 0;
    dirname+=2;
  }
  Bool cont=TRUE,unlock;""")
            if f.name == "BlkDevAdd":
                # PortBoot(8) is a one-use exception for T: during startup.
                # At the prompt only a bound ISO or idle A: slot is eligible.
                assert body.count("&&bd!=PortBoot(8)") == 1
                body = body.replace("&&bd!=PortBoot(8)", "")
            if body == f.body:
                continue
            assert raw.count(f.body) == 1
            # Join complete statements only. Keep following definitions at
            # their original source line numbers, including diagnostic paths.
            extra = body.count("\n") - f.body.count("\n")
            if extra > 0:
                body = re.sub(r"(?<=[;{}])\n[ \t]*", " ", body, count=extra)
            padding = f.body.count("\n") - body.count("\n")
            assert padding >= 0, (path, f.name, padding)
            raw = raw.replace(f.body, body + "\n" * padding)
        if path.endswith("/DskATA.HC"):
            assert not re.search(r"\b(?:(?:Rep)?(?:In|Out)U\d+|PortNop|asm)\b", raw)
        assert "PortBoot(" not in raw and "#exe" not in raw
        return raw

    def make(raw):
        # The two #exe Cd calls still execute. Resolve the stock relative
        # includes at their source directory even when compiling without
        # running these commands. Do not inline or reorder any child file.
        lines = raw.splitlines(keepends=True)
        assert lines[0].strip() == "#exe {Cd(__DIR__);};"
        assert lines[-1].strip() == '#exe {Cd("..");};'
        for i, line in enumerate(lines[1:-1], 1):
            assert re.fullmatch(r'#include "\w+"\n', line)
            lines[i] = line.replace('#include "', '#include "/Kernel/BlkDev/')
        return "".join(lines)

    ports["Kernel/BlkDev/MakeBlkDev.HC"] = make
    # A mounted block operation must go through the same checked sector
    # transfers as linked kernel requests. In particular RAM_dsk is never
    # a pointer into browser memory. Keep FAT updates, allocation checks
    # and the directory commit boundary when compiling the RedSea unit.
    for unit in ("DskBlkDev", "DskAddDev", "DskATAId", "DskDrv",
                 "DskBlk", "DskClus", "FileSysRedSea", "DskATA", "DskCDDVD",
                 "DskFmt", "FileSysFAT", "DskDirA", "DskDirB", "DskCopy",
                 "DskStrA", "DskStrB", "DskFile", "DskCFile"):
        path = "Kernel/BlkDev/" + unit + ".HC"
        ports[path] = lambda raw, path=path: mounted(path, raw)
