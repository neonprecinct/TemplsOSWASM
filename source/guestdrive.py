"""Bind the writable and archive RedSea drives to TempleOS drive and cluster APIs."""


def generate_guest_drives():
    import json

    drv, bd, cl, sa, sb = [
        "Kernel/BlkDev/" + s
        for s in ("DskDrv", "DskBlkDev", "DskClus", "DskStrA", "DskStrB")
    ]
    sources = {}
    defs, calls, defaults, out = [], [], [], []
    # Namespace the constants to avoid leaking definitions into later includes.
    hh = Path("T/Kernel/KernelA.HH").read_text("latin1")
    for name, value in re.findall(
        r"^#define\s+(BDT_\w+|FStf_DISABLE|BD_SIGNATURE_VAL|DRV_SIGNATURE_VAL|BDF_(?:READ_ONLY(?:_OVERRIDE)?|INITIALIZED|EXT_SIZE))\s+(\S+)",
        hh,
        re.M,
    ):
        if value.startswith("'"):
            value = hex(int.from_bytes(value[1:-1].encode(), "little"))
        out.append(f"#define GD_{name} {value}")
    colors = dict(
        re.findall(
            r"^#define\s+(BLACK|BLUE|RED|WHITE|LTCYAN|LTRED|LTBLUE|LTGREEN)\s+(\d+)",
            hh,
            re.M,
        )
    )
    for row in re.findall(r"^U8 (?:blkdev_text_attr|drv_text_attr).*;", src(drv), re.M):
        row = re.sub(r"\b[A-Z_]+\b", lambda m: colors.get(m[0], m[0]), row)
        out.append(
            "static const "
            + row.replace("BDT_TYPES_NUM", "GD_BDT_TYPES_NUM").replace(
                "_text_attr", "_text_attr_guest"
            )
        )

    def expose(name, lo, hi, call, default_one=False):
        ident = 1200 + len(defs)
        # Old ClusBlkRead and ClusRead service IDs are retired. Their
        # HolyC bodies now run directly in the system image.
        if ident >= 1217:
            ident += 2
        defs.append('{"%s",%d,%d,%d,0},' % (name, ident, lo, hi))
        calls.append(f"case {ident}:return {call};")
        if default_one:
            defaults.append(
                f"if (built[j].id=={ident} && n<{hi}) {{while(n<{hi-1}){{integer(0);n++;}}integer(1);n++;}}"
            )

    def body(file, name):
        sources.setdefault(file, []).append(name)
        s = fn(file, name)
        signature, content = s.split("\n", 1)
        return (
            "static "
            + re.sub(r"=(TRUE|FALSE|NULL|0|1)(?=[,)])", "", signature)
            + "\n"
            + content
        )

    def emit(s):
        s = s.replace("CDrv *", "I64 ").replace("CBlkDev *", "I64 ")
        s = re.sub(r"\b(BDT_\w+|BDF_\w+|(?:BD|DRV)_SIGNATURE_VAL)\b", r"GD_\1", s)
        s = re.sub(r"'(\w)'<=drv_let<='(\w)'", r"'\1'<=drv_let && drv_let<='\2'", s)
        s = s.replace("Throw exception.", "Return zero for invalid records.")
        s = s.replace("Fs->cur_dv", "gdCurDv()").replace("return NULL;", "return 0;")
        s = (
            s.replace("dv->dv_signature", "GD_DRIVE(dv,dv_signature,4)")
            .replace("dv->drv_let", "GD_DRIVE(dv,drv_let,1)")
            .replace("dv->bd", "GD_DRIVE(dv,bd,8)")
            .replace("bd->flags", "GD_DEVICE(bd,flags,4)")
            .replace("bd->bd_signature", "GD_DEVICE(bd,bd_signature,4)")
            .replace("bd->type", "GD_DEVICE(bd,type,4)")
        )
        s = re.sub(r"throw\('[^']+'\);", "return 0;", s)
        s = re.sub(r"if \(except\)\s+return 0;\s+else\s+return 0;", "return 0;", s)
        s = s.replace("_text_attr", "_text_attr_guest").replace(
            "BLACK<<4|WHITE", "(0<<4)|15"
        )
        s = s.replace(
            'StrFirstRem(buf,"/",buf2);', 'StrFirstRem((char*)buf,"/",(char*)buf2);'
        ).replace("StrCpy(st+2", "StrCpy((char*)st+2")
        out.append(s)

    for file, name, lo, hi, call, default_one in [
        (drv, "DrvChk", 1, 2, "gdDrvChk(a,b)", True),
        (drv, "Drv2Let", 0, 1, "gdDrv2Let(a)", False),
        (drv, "Let2Let", 0, 1, "gdLet2Let(a)", False),
        (drv, "Let2BlkDevType", 1, 1, "gdLet2BlkDevType(a)", False),
        (drv, "Let2Drv", 0, 2, "gdLet2Drv(a,b)", True),
        (bd, "BlkDevChk", 1, 2, "gdBlkDevChk(a,b)", True),
        (bd, "Let2BlkDev", 0, 2, "gdLet2BlkDev(a,b)", True),
        (drv, "DrvIsWritable", 0, 2, "gdDrvIsWritable(a,b)", False),
        (drv, "DrvTextAttrGet", 0, 1, "gdDrvTextAttrGet(a)", False),
    ]:
        s = body(file, name)
        s = s.replace("!dv ||", "!gdPublished(dv) ||").replace("!bd ||", "(bd!=GD_BD && (!archiveBD || bd!=archiveBD) && (!ramBD || bd!=ramBD) && (!fatDrive.size || bd!=GD_FB)) ||")
        s = s.replace("DrvChk(dv);", "if (!DrvChk(dv,0)) return 0;")
        s = s.replace("blkdev.boot_drv_let", "GD_GET(boot_drv_let,1)").replace(
            "*blkdev.home_dir", "*world.drive_home"
        )
        s = s.replace(
            "blkdev.let_to_drv[drv_let-'A']",
            "getWorld(GD_SYS(let_to_drv)+8*(drv_let-'A'),8)",
        )
        s = s.replace(
            "BDT_NULL<bd->type<BDT_TYPES_NUM",
            "BDT_NULL<bd->type && bd->type<BDT_TYPES_NUM",
        )
        if name == "Let2BlkDevType":
            s = s.replace("  drv_let=Let2Let(drv_let);","  drv_let=Let2Let(drv_let);if(drv_let=='F' && fatDrive.size)return BDT_RAM;")
        if name == "Let2Drv":
            s = s.replace("  return DrvChk(dv,except);",
                          "  if(drv_let && (!DrvChk(dv,0) || Drv2Let(dv)!=drv_let))return 0;\n  return DrvChk(dv,except);")
        if name == "Let2BlkDev":
            s = s.replace("return BlkDevChk(dv->bd,except);",
                          "return dv->bd == (dv==GD_F?GD_FB:dv==GD_M?archiveBD:dv==GD_A?ramBD:GD_BD) ? BlkDevChk(dv->bd,except) : 0;")
        if name == "DrvIsWritable":
            s = s.replace("|| bd->flags", "|| (bd!=GD_BD && (bd!=GD_FB || !fatDrive.size) && (bd!=ramBD || !driveOnline(&ramDrive))) || bd->flags")
        emit(s)
        expose(name, lo, hi, call, default_one)
    # Drv clears the current directory even when re-selecting the same drive.
    # Use the resolved drive letter so '/' does not keep the previous one.
    s = body(drv, "Drv").replace(
        "Let2Drv(drv_let);", "Let2Drv(drv_let,0);if(!driveOnline(gdPublished(dv)))return FALSE;"
    )
    s = s.replace(
        "bd=BlkDevChk(dv->bd);", "bd=BlkDevChk(dv->bd,0);if(!bd)return FALSE;"
    )
    s = (
        s[: s.index("  if (dv!=")]
        + '  if(!Cd(dv==GD_F?"F:/":dv==GD_M?"M:/":dv==GD_A?"A:/":"T:/"))return FALSE;\n  publishGuestDirectory();\n'
        + s[s.index("  switch (dv->fs_type)") :]
    )
    emit(
        s.replace("dv->fs_type", "drive.fs_type")
        .replace("    case FSt_FAT32:\n", "")
        .replace('      PrintErr("File System Not Supported\\n");\n', "")
    )
    expose("Drv", 1, 1, "gdDrv(a)")
    s = (
        body(sa, "DirCur")
        .replace("!task->cur_dir", "!task->dir[0] || !task->dir[1]")
        .replace("task->cur_dir", "task->dir+2")
    )
    s = s.replace(
        "*st=Drv2Let(task->cur_dv);", "if(!st)return 0;\n  *st=Drv2Let(gdCurrentDrive(task));"
    )
    emit(s)
    expose("DirCur", 0, 2, "gdTask(a)&&gdTask(b)?(U32)gdDirCur(gdTask(a),gdTask(b)):0")
    out.append(
        """// Accept ISO cur_dir paths and the port's drive-qualified working directories.
static U8 *gdDirNameAt(I64 dv,I64 arg) {
  if(!driveOnline(gdPublished(dv)) || !arg || arg==-1)return NULL;
  char *p=literal(arg);
  if (memoryFault || StrLen(p)>510)return NULL;
  if (*p && p[1]==':') {
    if(gdLet2Drv(*p,0)!=dv)return NULL;
    p+=2;
  }
  return (U8*)p;
}
static U8 *gdDirName(I64 arg){return gdDirNameAt(GD_DV,arg);}
"""
    )
    for name in ("Name2DirClus", "Name2ParentDirClus"):
        s = (
            body(sb, name)
            .replace("Bool cont=TRUE", "if(!dirname)return 0;\n  Bool cont=TRUE")
            .replace("DrvChk(dv);", "if(!buf||!buf2){Free(buf);Free(buf2);return 0;}")
        )
        s = s.replace("StrNew(dirname)", "StrNew(dirname,0)").replace(
            "cont=TRUE,unlock", "cont=TRUE"
        )
        s = s.replace("  try {\n    unlock=DrvLock(dv);", "").replace(
            "dv->root_clus", "gdPublished(dv)->root_clus"
        )
        s = (
            s[: s.index("switch (dv->fs_type)")]
            + s[s.index("cont=RedSeaFileFind") : s.index("break;")].replace(
                "RedSeaFileFind(dv", "findRecord(gdPublished(dv)"
            )
            + s[s.index("cur_dir_clus=de.clus;") :]
        )
        s = s.replace("cur_dir_clus=de.clus;", "if(cont)cur_dir_clus=de.clus;")
        s = re.sub(r"      PrintErr.*\n", "", s)
        emit(s[: s.index("    if (unlock)")] + s[s.index("  Free(buf);") :])
        expose(name, 2, 2, f"gdDrvChk(a,0)?gd{name}(a,gdDirNameAt(a,b)):0")
    expose("PortDataRead", 5, 5, "gdTransfer(a,b,c,d,FALSE,e)")
    expose("Clus2Blk", 2, 2, "gdDrvChk(a,0)?Clus2Blk(gdPublished(a),b):-1")
    expose("RedSeaValidate", 1, 1, "RedSeaValidate(gdLet2Let(a))")
    s = body(cl, "ClusNumNext")
    emit(
        s[: s.index("\n", s.index("{"))]
        + "\n  if(!DrvChk(dv,0)||!driveOnline(gdPublished(dv)))return 0;\n  if(cnt<=0)return c;\n"
        + "  if(dv==GD_F)return fatAdvance(c,cnt);\n"
        + s.split("case FSt_REDSEA:")[1].split("break;")[0].replace("c+=cnt;", "c=(U64)c+cnt;")
        + "  return c;\n}"
    )
    expose("ClusNumNext", 2, 3, "gdClusNumNext(a,b,c)", True)
    expose("PortDataWrite", 5, 5, "gdTransfer(a,b,c,d,TRUE,e)")
    expose("PortWritableRange", 3, 3, "gdWritableRange(a,b,c,FALSE) && gdCacheSafe(a,0,b,c,TRUE)")
    expose("PortFatCommit", 3, 3, "gdFatCommit(a,b,c)")
    expose("PortCanFree", 3, 3, "gdWritableRange(a,b,c,TRUE)")
    expose("PortFreeListStale", 1, 1, "gdFreeListStale(a)")
    expose("PortPaddedWrite", 4, 4, "gdPaddedWrite(a,b,c,d)")
    expose("PortMakeDirectory", 4, 4, "gdMakeDirectory(a,b,c,d)")
    expose("PortCanAllocate", 3, 3, "gdCanAllocate(a,b,c)")
    expose("PortStoreRecord", 4, 4, "gdStoreRecord(a,b,c,d)")
    expose("PortFileCache", 3, 3, "canSetCluster(a,b,c)")
    expose("PortISOStage", 4, 4, "(U32)stageDataImage(a,b,c,d)")
    expose("RedSeaISORead", 2, 3, "(U32)readDataImage(a,b,c)")
    expose("RedSeaISOFilesFind", 1, 3, "(U32)isoFilesFind(a,b,c)")
    expose("PortISOPin", 2, 2, "pinDataImage(a,b)")
    expose("PortISOBound", 1, 1, "archiveBD && archiveBD==a")
    expose("PortISODrop", 1, 1, "dropDataImage(a)")
    expose("PortDistroImage", 3, 5, "(U32)distroImage(a,b,c,d,e)")
    expose("PortDistroValidate", 1, 1, "distroValidate(a)")
    expose("PortRAMBind", 1, 1, "ramBind(a)")
    expose("PortRAMReady", 1, 1, "ramReady(a)")
    expose("PortRAMFormat", 4, 4, "ramFormat(a,b,c,d)")
    expose("PortRAMBound", 1, 1, "ramBD && a==ramBD")
    expose("PortRAMDrop", 1, 1, "ramDrop(a)")
    expose("PortRAMCopyPlan", 0, 3, "ramCopyPlan(a,b,c)")
    expose("PortRAMCopyCheck", 0, 2, "ramCopyCheck(a,b)")
    expose("PortISOReadCount", 2, 2, "isoReadCount(a,b)")
    expose("PortISOReadChunk", 4, 4, "isoReadChunk(a,b,c,d)")
    expose("PortISOWriteCheck", 2, 2, "isoWriteCheck(a,b)")
    expose("PortISOWriteChunk", 5, 5, "isoWriteChunk(a,b,c,d,e)")
    expose("PortISOInput", 0, 0, "incomingBlocks>0")
    expose("PortDistroFile", 1, 1, "distroFile(a)")
    defs.append('{"PortRAMCopyFiles",3892,2,3,0},')
    calls.append('case 3892:return ramCopyFiles(a,b,c);')
    defs.append('{"PortMediaHeader",3891,3,3,0},')
    calls.append('case 3891:return gdKeepHeader(a,b,c);')
    defs.append('{"PortInstallTree",3861,1,1,0},')
    calls.append('case 3861:return ramInstallTree(a);')
    defs.append('{"PortPsmMerge",3875,6,6,0},')
    calls.append('case 3875:return (U32)psmMerge(a,b,c,d,e,f);')
    defs.append('{"PortDriveEnable",3874,2,2,0},')
    calls.append('case 3874:return gdDriveEnable(a,b);')
    defs.append('{"PortISOEntry",3802,3,3,0},')
    calls.append('case 3802:return isoEntryMatches(a,b,c);')
    defs.append('{"PortISOSelect",3800,4,4,0},')
    calls.append('case 3800:return isoSelect(a,b,c,d);')
    defs.append('{"PortISOResponse",3799,4,4,0},')
    calls.append('case 3799:return isoResponse(a,b,c,d);')
    defs.append('{"PortISOPosition",3801,3,3,0},')
    calls.append('case 3801:return isoPosition(a,b,c);')
    defs.append('{"PortISORange",3871,4,4,0},')
    calls.append('case 3871:return isoRangeOK(a,b,c,d);')
    defs.append('{"PortReportDrive",3869,1,1,0},')
    calls.append('case 3869:return gdReportDrive(a);')
    defs.append('{"PortFATImage",3863,4,4,0},')
    calls.append('case 3863:return (U32)fatImage(a,b,c,d);')
    defs.extend(['{"FAT32Mount",3897,1,1,0},','{"FAT32Export",3898,0,0,0},','{"FAT32Unmount",3899,0,0,0},'])
    calls.extend(['case 3897:return fmMount(a);','case 3898:return (U32)fmExport();','case 3899:return fmUnmount();'])
    joined = "\n".join(out)
    for names in sources.values():
        for name in names:
            joined = re.sub(r"\b" + name + r"(?=\()", "gd" + name, joined)
    save("guestdrive", joined + "\n")
    for tail, lines in [("defs", defs), ("calls", calls), ("defaults", defaults)]:
        save("guestdrive" + tail, "\n".join(lines) + "\n")
    Path("guestdrive-ports.json").write_text(
        json.dumps({k: " ".join(v) for k, v in sources.items()}, indent=2) + "\n"
    )


generate_guest_drives()
