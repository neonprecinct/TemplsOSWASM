from survey import *

# Direct source ports. A name here means a whole function or a path of its
# original body was lowered. Does not imply full feature parity.
adaptations = {
    "Kernel/Mem/BlkPool": "BlkPoolAdd BlkPoolInit BlkPoolsInit",
    "Adam/AMem":"IsInHeapCtrl HeapCtrlWalk",
    "Adam/Opt/Utils/HeapLog":"HeapLogMAlloc HeapLogFree HeapLog HeapLogAddrRep HeapLogSizeRep",
    "Kernel/Mem/MemPag": "MemPagAlloc MemPagFree MemPagTaskAlloc MemPagTaskFree",
    "Kernel/Mem/HeapCtrl": "HeapCtrlInit HeapCtrlDel",
    "Kernel/Mem/MAllocFree": "AMAlloc CAlloc ACAlloc MAllocIdent AMAllocIdent MAllocAligned CAllocAligned StrNew AStrNew",
    "Kernel/BlkDev/DskFile": "FileWrite",
    # Only the data extent assignments in DVDReadExtent, used by isoPayload
    # for bounds and payload locations. No loader or boot sector writer.
    "Adam/Opt/Boot/DskISORedSea": "RedSeaISO9660Stage1",
    "Kernel/BlkDev/DskDirA": "DirEntryDel DirTreeDel DirEntryCompareName DirFilesSort",
    "Kernel/BlkDev/DskFind": "FilesFind2 FilesFind",
    "Kernel/KDataTypes": "LinkedLstCnt",
    "Kernel/QSort": "QSortI64",
    "Kernel/BlkDev/DskStrA": "FilesFindMatch FileExtDot FileExtRem IsDotZ IsDotC FileNameAbs DirNameAbs ExtDft",
    "Kernel/BlkDev/DskCFile": "FSize FOpen FClose FBlkRead FBlkWrite",
    "Kernel/BlkDev/DskBlk": "BlkRead BlkWrite BlkWriteZero",
    "Kernel/BlkDev/DskClus": "Clus2Blk",
    "Kernel/BlkDev/DskDirContext": "DirContextNew",
    "Adam/DolDoc/DocInit": "DocInit",
    "Adam/DolDoc/DocPlain": "PrsDocFlagSingle PrsDocFlags PrsDollarCmd",
    "Adam/DolDoc/DocNew": "DocEntryNewBase DocInsEntry",
    "Adam/DolDoc/DocPutS": "DocPutS",
    "Adam/DolDoc/DocRecalc": "DocTmpAttr DocRecalc",
    "Adam/DolDoc/DocLink": "DocEntryLink EdLinkCvt",
    "Adam/DolDoc/DocFind": "DocFind DocAnchorFind",
    "Kernel/Display": "WinDerivedValsUpdate WinInside",
    "Kernel/KMain": "KMain SysGlblsInit",
    "Kernel/KMisc": "EndianU16 EndianU32 EndianI64 BCnt",
    "Kernel/KDate": "YearStartDate Struct2Date DayOfWeek Date2Struct FirstDayOfMon LastDayOfMon FirstDayOfYear LastDayOfYear Bcd2Bin",
    "Kernel/KTask": "TaskInit User UserCmdLine ExeCmdLine TaskEnd",
    "Kernel/Sched": "TaskQueIns TaskQueRem",
    "Kernel/StrB": "YorN",
    "Kernel/BlkDev/DskDrv": "DrvTextAttrGet",
    "Kernel/BlkDev/DskDirB": "Cd Dir IsDir",
    "Kernel/BlkDev/DskCopy": "CopySingle",
    "Adam/ABlkDev/ADskA": "Copy Move",
    "Kernel/BlkDev/FileSysRedSea": "RedSeaValidate RedSeaFilesFind RedSeaFreeLstBuild RedSeaInit RedSeaFileFind RedSeaFileRead RedSeaAllocClus RedSeaFileWrite RedSeaCd RedSeaMkDir",
    "Compiler/LexLib": "LexBackupLastChar",
    "Compiler/OptPass012": "OptPass012",
    "Compiler/Lex": "Lex LexIncludeStr LexFilePush LexFilePop CmpCtrlNew CmpCtrlDel LexGetChar LexSkipEol LexInStr",
    "Compiler/CInit": "CmpFillTables",
    "Compiler/PrsStmt": "PrsStmt",
    "Kernel/StrA": "PutHex StrPrintHex StrOcc StrFirstOcc StrFirstRem StrLastOcc StrLastRem WildMatch",
    "Kernel/KMathB": "Pow10I64 FloorU64 CeilU64 RoundI64 FloorI64 CeilI64 RandI16 RandU16 RandI32 RandU32 RandI64 RandU64 Rand Seed",
    "Kernel/EdLite": "EdLite EdLiteUpdate",
    "Adam/ASnd": "Note2Ona Ona2Note Ona2Octave",
    "Adam/AMath": "DistSqrI64",
    "Compiler/CMain": "LexStmt2Bin",
    "Compiler/OptLib": "OptLead1 OptClassFwd CmpRawType OptFixupBinaryOp1",
    "Compiler/PrsLib": "ICAdd COCInit PrsPush PrsPop PrsPush2 PrsPop2",
    "Compiler/PrsExp": "PrsAddOp PrsExpression2 PrsUnaryTerm PrsExpression",
    "Compiler/CMisc": "CmdLinePmt",
    "Adam/Gr/GrScrn": "GrUpdateTextBG GrUpdateTextFG GrUpdateTaskWin GrUpdateTasks GrZoomInScrn",
    "Adam/Gr/GrMath": "Line Circle ClipLine",
    "Adam/Gr/GrPrimatives": "GrLine GrClamp DCClipLine GrPlot GrPeek GrFloodFill GrFloodFillRay GrCircle",
    "Adam/Gr/GrTextBase": "TextRect TextBorder",
    "Adam/Gr/GrSpritePlot": "Sprite3",
    "Adam/Gr/SpriteNew": "SpriteElemSize",
    "Adam/Gr/GrBitMap": "GrRect",
    "Adam/Gr/SpriteCode": "Sprite2Code SpriteElem2Code",
    "Adam/Gr/GrInitB": "WinZBufFill WinZBufUpdate",
    "Adam/Win": "WinRefocus WinOnTopWindows WinFocus WinHorz WinVert WinTileVert WinTileHorz WinMax WinToTop",
    "Adam/DolDoc/DocTerm": "DocTermNew",
    "Adam/AutoComplete/ACInit": "ACHashAdd ACSingleFileAdd",
    "Adam/AutoComplete/ACTask": "ACPriorWordInStr ACSkipCrap ACFillInAdd ACPutChoices",
    "HomeSys": "UserStartUp SrvStartUp StartUpTasks",
}


def mapped(items):
    names = {(k + ".HC", n) for k, names in adaptations.items() for n in names.split()}
    for filename in sorted(Path(".").glob("*-ports.json")):
        for k, values in json.loads(filename.read_text()).items():
            names.update((k + ".HC", n) for n in values.split())
    names.add(("Adam/WinMgr.HC", "WinMgrTask"))
    for f in items:
        if (f.path, f.name) in names:
            f.state = "source adaptation"
            names.remove((f.path, f.name))
    assert not names, names


import subprocess, json, os, tempfile


def audit():
    items = list(scan())
    mapped(items)
    sources = [f for f in items if f.kind == "HolyC"]
    cases = [f.head + "\n" + f.body for f in sources]
    with open("volume.csv", newline="") as manifest:
        files = list(csv.DictReader(manifest))
    assert set("T" + x["path"] for x in files) == set(
        p.as_posix() for p in Path("T").rglob("*") if p.is_file()
    )
    for item in files:
        raw = Path("T" + item["path"]).read_bytes()
        assert (
            len(raw) == int(item["size"])
            and hashlib.sha256(raw).hexdigest() == item["sha256"]
        )
    with tempfile.TemporaryDirectory() as d:
        p = d + "/probe.wasm"
        subprocess.run(
            [
                os.getenv("ZIG", "zig"),
                "cc",
                "-target",
                "wasm32-freestanding",
                "-O2",
                "-DCHECK_SOURCES",
                "-fno-strict-aliasing",
                "-Wno-parentheses",
                "-nostdlib",
                "-Wl,--no-entry",
                "-Wl,--export-dynamic",
                "-Wl,-z,stack-size=1048576",
                "port.c",
                "-o",
                p,
            ],
            check=True,
        )
        out = subprocess.check_output(
            ["node", "check.cjs", p],
            input=json.dumps(dict(cases=cases, files=files)).encode(),
            timeout=90,
        )
    print(len(files), "files read back through Wasm RedSea, all hashes match T/")
    results = json.loads(out)
    assert len(results) == len(sources)
    native = json.loads(Path("aot-results.json").read_text())
    assert len(native) == len(sources)
    import jitcoverage
    entries=jitcoverage.collect(native)
    jitcoverage.collect(native,adapted=True)
    for f, n, case, built in zip(sources, results, cases, native):
        assert (f.path, f.name, f.line) == (built["file"], built["name"], built["line"])
        if n > 0:
            f.note = f"standalone wasm validates ({n} bytes), not executed by survey"
            if f.state == "pending":
                f.state = "standalone validate"
        else:
            offset = -1 - n
            f.note = (
                "wasm validation failed"
                if n == 0
                else "standalone stopped before "
                + case[offset : offset + 48].replace("\n", " ").strip()
            )
            if f.state == "pending":
                f.state = "needs lowering"
        if "index" in built:
            f.note += f" | AOT function {built['index']} ({built['bytes']} bytes)"
            if not built["linked"]:
                f.note += " | missing dependencies: " + ", ".join(built["unresolved"])
            if f.state != "source adaptation":
                f.state = "AOT linked" if built["linked"] else "AOT unresolved"
        else:
            f.note += " | AOT stopped: " + built.get("error", "unavailable")
        if f.path == "Once.HC":
            f.state = "JIT startup"
        if f.path in (
            "Demo/CompileDemo.HC",
            "Demo/Graphics/SpriteRaw.HC",
            "Demo/Graphics/SpriteText.HC",
            "Demo/Graphics/Lines.HC",
            "Demo/Graphics/NetOfDots.HC",
            "Demo/Graphics/MouseDemo.HC",
            "Demo/RadixSort.HC",
            "Demo/NullCase.HC",
            "Demo/MemDemo.HC",
            "Demo/Print.HC",
            "Demo/Dsk/UnusedSpaceRep.HC",
            "Demo/Dsk/SerializeTree.HC",
            "Demo/Exceptions.HC",
            "Demo/MsgLoop.HC",
            "Demo/KeyBitMap.HC",
            "Demo/Define.HC",
            "Demo/Prompt.HC",
            "Demo/DolDoc/FileRead.HC",
            "Demo/DateTime.HC",
            "Demo/SubSwitch.HC",
            "Demo/SubIntAccess.HC",
            "Demo/SortFileDemo/F64FileGen.HC",
            "Demo/SortFileDemo/F64FileSort.HC",
        ):
            f.note += " | tested with file context in the browser or Node suite"
            f.state = "JIT demo"
        if f.path in {
            f"Demo/Graphics/{n}.HC"
            for n in (
                "SpritePut",
                "SpritePutExt",
                "SpritePlot",
                "Blot",
                "Extents",
                "EdSprite",
                "LowPassFilter",
                "Palette",
                "3DPoly",
                "Box",
                "SpritePlot3D",
                "RotateTank",
                "ScrnCapture",
                "Cartesian",
                "Collision",
                "WinZBuf",
                "Symmetry",
            )
        }:
            f.note += " | file tested by graphicscheck.cjs"
            f.state = "JIT demo"
        if f.path == "Demo/Graphics/MathAudioDemo.HC":
            f.state = "JIT demo"
            f.note += " | file tested by callbackcheck.cjs"
        if built["id"] in entries:
            evidence=entries[built["id"]]
            f.note += " | mounted ISO JIT entry observed in " + ", ".join(evidence["tests"])
            if f.state not in ("source adaptation","JIT startup","AOT linked"):
                f.state="JIT demo"
        if f.name in ["PrsPush2", "PrsPop2", "SrvStartUp", "StrFirstOcc", "Rand"]:
            f.note += " | generated, possibly removed as unused"
    map_checks = {}
    for sys in ["Compiler", "Kernel"]:
        ma = (
            Path("T/" + sys + "/" + sys + ".MAP")
            .read_bytes()
            .split(b"\0")[0]
            .decode("latin1")
        )
        entries = re.findall(r'\$LK,"(.*?)",A="FL:::/([^",]+),(\d+)",BI=', ma)
        missing = [
            (n, f, l)
            for n, f, l in entries
            if not any(x.name == n and x.path == f.removesuffix(".Z") for x in items)
        ]
        map_checks[sys] = dict(links=len(entries), missing=missing)
        print(sys, "map BI links", len(entries), "unmatched", missing[:6])
    for f in items:
        if f.kind == "asm binding" and f.name in {
            "Carry",
            "Yield",
            "D3Add",
            "D3AddEqu",
            "D3Copy",
            "D3Cross",
            "D3Dist",
            "D3DistSqr",
            "D3Div",
            "D3DivEqu",
            "D3Dot",
            "D3Equ",
            "D3Mul",
            "D3MulEqu",
            "D3Norm",
            "D3NormSqr",
            "D3Sub",
            "D3SubEqu",
            "D3Unit",
            "D3Zero",
            "ArcEntryGet",
            "QueInit",
            "QueIns",
            "QueInsRev",
            "QueRem",
            "Bt",
            "Bts",
            "Btr",
            "Btc",
            "BEqu",
            "LBts",
            "LBtr",
            "LBtc",
            "LBEqu",
            "Sqrt",
            "Sin",
            "Cos",
            "ATan",
            "Tan",
            "Exp",
            "Ln",
            "Log2",
            "Log10",
            "Abs",
            "Sqr",
            "ToI64",
            "ToF64",
            "Pow",
            "Trunc",
            "Floor",
            "Ceil",
            "Round",
            "MAlloc",
            "ModU64",
            "SqrI64",
            "SqrU64",
            "MinU64",
            "MaxU64",
            "ClampU64",
            "ToBool",
            "ToUpper",
            "Free",
            "MSize",
            "MSize2",
            "MHeapCtrl",
            "Bsf",
            "Bsr",
            "GetTSC",
            "StrLen",
            "StrCmp",
            "MemCmp",
            "MemSet",
            "MemCpy",
            "StrCpy",
            "GrPlot0",
            "GrPeek0",
            "GrRopEquU8NoClipping",
            "GrUpdateLine64",
            "GrUpdateLine64FlushCache",
            "TextChar",
            "MemSetU32",
        }:
            f.state = "partial C substitute"
    for d in native:
        if d.get("linked"):
            assert all(native[k].get("linked") for k in d["dependencies"])
            # Original architecture-independent byte sinks are used
            # for the Wasm header and module output. Permit only those
            # precise functions. Keep architecture-specific code out.
            if d["file"] == "Compiler/BackA.HC":
                assert d["name"] in {"ICMul","ICDiv","ICMod","ICShift","ICAddSubEctImm",
                    "ICAddEct","ICSub","ICMulEqu","ICDivEqu","ICShiftEqu","ICAddSubEctEqu"}
                continue
            if d["file"] == "Compiler/BackB.HC":
                assert d["name"] in {"ICCmp","ICPreIncDec","ICPostIncDec",
                                     "ICDerefPostIncDec","ICAssignPostIncDec",
                                     "ICNot","ICToBool","ICAndAnd","ICOrOr","ICXorXor","ICBitOps",
                                     "ICUnaries","ICToUpper","ICToI64","ICToF64",
                                     "ICCmpAndBranch","ICTestAndBranch","ICFlagBranch"}
                continue
            if d["file"] == "Compiler/BackC.HC":
                assert d["name"] in {"ICMinMax","ICSqr","ICModU64","ICSwap",
                                     "ICAndEqu","ICOrEqu","ICXorEqu",
                                     "ICQueInit","ICQueIns","ICQueInsRev","ICQueRem",
                                     "ICAssign","ICAndBranch","ICBrBitOps","ICSwitch","ICLocalVarInit"}
                continue
            if d["file"] == "Compiler/BackFA.HC":
                assert d["name"] in ("ICFOp","ICFCmp","ICFCvt","ICFUnaryMinus",
                                     "CmpNoteFloatOp","CmpSetFloatOpPushPop",
                                     "ICCopyTemplate","ICFCvt2","ICFMod","ICFPow","ICFModEqu")
                continue
            if d["file"] == "Compiler/BackFB.HC":
                assert d["name"] in {"ICFAdd","ICFSub","ICFMul","ICFDiv","ICFPreIncDec","ICFPostIncDec",
                                     "ICFCmpAndBranch","ICFOpEqu","ICFTemplateFun"}
                continue
            if d["file"] == "Compiler/BackLib.HC":
                assert d["name"] in {"ICRex","ICOpSizeRex","ICU8","ICU16","ICU24","ICU32","ICU64","ICZero","ICTest",
                                     "ICPush","ICPop","ICPushRegs","ICPopRegs","ICMov","ICDeref",
                                     "ICModr1","ICModr2","ICLea","ICAddRSP","ICBuiltInFloatConst","ICSlashOp"}
                continue
            if d["file"] == "Compiler/UAsm.HC":
                # U and Un format the browser emitter's own output via PortWasmLine.
                assert d["name"] in {"U", "Un", "Ui", "InstEntryFind", "InstEntriesCompare", "UAsmHashLoad"}
                if d["name"] != "UAsmHashLoad":
                    assert not d["dependencies"]
                continue
            if d["file"] == "Compiler/AsmInit.HC":
                assert d["name"] in ("AsmHashLoad","AsmPrsInsFlags")
                continue
            if d["file"] == "Compiler/AsmResolve.HC":
                assert d["name"] in {"AsmUnresolvedAdd","AsmResolve","AOTLocalsResolve","AOTGlblsResolve"}
                assert all(native[k]["name"] in {"AsmResolve","AOTStoreCodeU8At","LexExcept","PrintErr","throw"}
                           for k in d["dependencies"])
                continue
            if d["file"] == "Compiler/Asm.HC":
                assert d["name"] in {"PrsAsmInst","PrsAsmImm","PrsAsmArg","AsmMakeArgMask","AsmStoreNum","PrsAsmDefine","PrsBinFile","PrsAsmBlk"}
                continue
            if d["file"] == "Compiler/AsmLib.HC":
                assert d["name"] in {"AOTStoreCodeU8","AOTStoreCodeU32","AOTStoreCodeU64","AOTStoreCodeU8At","AsmLineLst","AsmLexExpression"}
                continue
            assert not d["file"].startswith(
                ("Compiler/Back", "Compiler/Asm", "Compiler/UAsm", "Compiler/Templates")
            )
    subprocess.run(
        ["node", "unitcheck.cjs"],
        input=json.dumps(sorted(units)).encode(),
        check=True,
        timeout=120,
    )
    file_probes = json.loads(Path("unit-results.json").read_text())
    assert len(file_probes) == len(units)
    assert not [
        p for p in file_probes if p.get("error", "").startswith("Compiler trap:")
    ]
    import bindingaudit
    replacements = bindingaudit.measure(items, file_probes, native)
    report(items)
    with open("assembly.csv", "w", newline="") as out:
        writer = csv.writer(out)
        writer.writerow(["source", "line", "label", "policy", "binding", "replacement_scope", "test"])
        for path in units:
            s = mask(
                (Path("T") / path).read_bytes().split(b"\0", 1)[0].decode("latin1")
            )
            for m in re.finditer(r"(?m)^[ \t]*([A-Za-z_][a-zA-Z0-9_]*)::", s):
                writer.writerow(
                    (
                        path,
                        s.count("\n", 0, m.start()) + 1,
                        m[1],
                        "excluded from target",
                        *replacements.get((path, m[1]), ("", "", "")),
                    )
                )

    # A human-readable diff against the first published build. Keep the
    # frozen status baseline small by omitting the two default states.
    prior = json.loads(Path("previous-status.json").read_text())
    intermediate = json.loads(Path("prompt-stage.json").read_text())
    previous = json.loads(Path("linked-stage.json").read_text())
    archive = json.loads(Path("archive-stage.json").read_text())
    session = json.loads(Path("session-stage.json").read_text())
    desktop = json.loads(Path("desktop-stage.json").read_text())
    input_snapshot = json.loads(Path("input-stage.json").read_text())
    timers_snapshot = json.loads(Path("timers-stage.json").read_text())
    terminal_snapshot = json.loads(Path("terminal-stage.json").read_text())
    forms_snapshot = json.loads(Path("forms-stage.json").read_text())
    queue_snapshot = json.loads(Path("queue-stage.json").read_text())
    controls_snapshot = json.loads(Path("controls-stage.json").read_text())
    console_snapshot = json.loads(Path("console-stage.json").read_text())
    workers_snapshot = json.loads(Path("workers-stage.json").read_text())
    parser_snapshot = json.loads(Path("parser-stage.json").read_text())
    keys_snapshot = json.loads(Path("keys-stage.json").read_text())
    jitfiles_snapshot = json.loads(Path("jitfiles-stage.json").read_text())
    objects_snapshot = json.loads(Path("objects-stage.json").read_text())
    heapviews_snapshot = json.loads(Path("heapviews-stage.json").read_text())
    hooks_snapshot = json.loads(Path("hooks-stage.json").read_text())
    completion_snapshot = json.loads(Path("completion-stage.json").read_text())
    portable_snapshot = json.loads(Path("portable-stage.json").read_text())
    chords_snapshot = json.loads(Path("chords-stage.json").read_text())
    pulldowns_snapshot = json.loads(Path("pulldowns-stage.json").read_text())
    menus_snapshot = json.loads(Path("menus-stage.json").read_text())
    statics_snapshot = json.loads(Path("statics-stage.json").read_text())
    device_snapshot = json.loads(Path("device-stage.json").read_text())
    debug_snapshot = json.loads(Path("debug-stage.json").read_text())
    streams_snapshot = json.loads(Path("streams-stage.json").read_text())
    profile_snapshot = json.loads(Path("profile-stage.json").read_text())
    scope_snapshot = json.loads(Path("scope-stage.json").read_text())
    comm_snapshot = json.loads(Path("comm-stage.json").read_text())
    debugcalls_snapshot = json.loads(Path("debugcalls-stage.json").read_text())
    lectures_snapshot = json.loads(Path("lectures-stage.json").read_text())
    mounts_snapshot = json.loads(Path("mounts-stage.json").read_text())
    distro_snapshot = json.loads(Path("distro-stage.json").read_text())
    selects_snapshot = json.loads(Path("selects-stage.json").read_text())
    pools_snapshot = json.loads(Path("pools-stage.json").read_text())
    ramdisk_snapshot = json.loads(Path("ramdisk-stage.json").read_text())
    ramcopy_snapshot = json.loads(Path("ramcopy-stage.json").read_text())
    restored_snapshot = json.loads(Path("restored-stage.json").read_text())
    arcstage_snapshot = json.loads(Path("arcstage-stage.json").read_text())
    clockpage_snapshot = json.loads(Path("clockpage-stage.json").read_text())
    livefield_snapshot = json.loads(Path("livefield-stage.json").read_text())
    spriteframes_snapshot = json.loads(Path("spriteframes-stage.json").read_text())
    terrainmap_snapshot = json.loads(Path("terrainmap-stage.json").read_text())
    records_snapshot = json.loads(Path("records-stage.json").read_text())
    songs_snapshot = json.loads(Path("songs-stage.json").read_text())
    unwind_snapshot = json.loads(Path("unwind-stage.json").read_text())
    modules_snapshot = json.loads(Path("modules-stage.json").read_text())
    symbols_snapshot = json.loads(Path("symbols-stage.json").read_text())
    vectors_snapshot = json.loads(Path("vectors-stage.json").read_text())
    taskview_snapshot = json.loads(Path("taskview-stage.json").read_text())
    optimizer_snapshot = json.loads(Path("optimizer-stage.json").read_text())
    literals_snapshot = json.loads(Path("literals-stage.json").read_text())
    exports_snapshot = json.loads(Path("exports-stage.json").read_text())
    imports_snapshot = json.loads(Path("imports-stage.json").read_text())
    tour_snapshot = json.loads(Path("tour-stage.json").read_text())
    datarefs_snapshot = json.loads(Path("datarefs-stage.json").read_text())
    searches_snapshot = json.loads(Path("searches-stage.json").read_text())
    arithmetic_snapshot = json.loads(Path("arithmetic-stage.json").read_text())
    events_snapshot = json.loads(Path("events-stage.json").read_text())
    signals_snapshot = json.loads(Path("signals-stage.json").read_text())
    callbacks_snapshot = json.loads(Path("callbacks-stage.json").read_text())
    numberdemo_snapshot = json.loads(Path("numberdemo-stage.json").read_text())
    pcidata_snapshot = json.loads(Path("pcidata-stage.json").read_text())
    wasmops_snapshot = json.loads(Path("wasmops-stage.json").read_text())
    startup_snapshot = json.loads(Path("startup-stage.json").read_text())
    debugmap_snapshot = json.loads(Path("debugmap-stage.json").read_text())
    keyquery_snapshot = json.loads(Path("keyquery-stage.json").read_text())
    corezero_snapshot = json.loads(Path("corezero-stage.json").read_text())
    preregen_snapshot = json.loads(Path("preregen-stage.json").read_text())
    recalc_snapshot = json.loads(Path("recalc-stage.json").read_text())
    heldkeys_snapshot = json.loads(Path("heldkeys-stage.json").read_text())
    rawpass_snapshot = json.loads(Path("rawpass-stage.json").read_text())
    criticals_snapshot = json.loads(Path("criticals-stage.json").read_text())
    isoseek_snapshot = json.loads(Path("isoseek-stage.json").read_text())
    docfile_snapshot = json.loads(Path("docfile-stage.json").read_text())
    discprobe_snapshot = json.loads(Path("discprobe-stage.json").read_text())
    bindings_snapshot = json.loads(Path("bindings-stage.json").read_text())
    pcirecords_snapshot = json.loads(Path("pcirecords-stage.json").read_text())
    procindex_snapshot = json.loads(Path("procindex-stage.json").read_text())
    frontend_snapshot = json.loads(Path("frontend-stage.json").read_text())
    systemheaders_snapshot = json.loads(Path("systemheaders-stage.json").read_text())
    literaltypes_snapshot = json.loads(Path("literaltypes-stage.json").read_text())
    retirement_snapshot = json.loads(Path("retirement-stage.json").read_text())
    sourcebuffers_snapshot = json.loads(Path("sourcebuffers-stage.json").read_text())
    docstartup_snapshot = json.loads(Path("docstartup-stage.json").read_text())
    timedmouse_snapshot = json.loads(Path("timedmouse-stage.json").read_text())
    gueststartup_snapshot = json.loads(Path("gueststartup-stage.json").read_text())
    managerboot_snapshot = json.loads(Path("managerboot-stage.json").read_text())
    adamentry_snapshot = json.loads(Path("adamentry-stage.json").read_text())
    mediarequests_snapshot = json.loads(Path("mediarequests-stage.json").read_text())
    runtimeboard_snapshot = json.loads(Path("runtimeboard-stage.json").read_text())
    dataoperands_snapshot = json.loads(Path("dataoperands-stage.json").read_text())
    sethentry_snapshot = json.loads(Path("sethentry-stage.json").read_text())
    projectunits_snapshot = json.loads(Path("projectunits-stage.json").read_text())
    editorinsert_snapshot = json.loads(Path("editorinsert-stage.json").read_text())
    pcicapture_snapshot = json.loads(Path("pcicapture-stage.json").read_text())
    returnmap_snapshot = json.loads(Path("returnmap-stage.json").read_text())
    mountedboot_snapshot = json.loads(Path("mountedboot-stage.json").read_text())
    kernelunits_snapshot = json.loads(Path("kernelunits-stage.json").read_text())
    guestcalls_snapshot = json.loads(Path("guestcalls-stage.json").read_text())
    forwardunits_snapshot = json.loads(Path("forwardunits-stage.json").read_text())
    bootservices_snapshot = json.loads(Path("bootservices-stage.json").read_text())
    fullproject_snapshot = json.loads(Path("fullproject-stage.json").read_text())
    queuetasks_snapshot = json.loads(Path("queuetasks-stage.json").read_text())
    sourceunits_snapshot = json.loads(Path("sourceunits-stage.json").read_text())
    extentcalls_snapshot = json.loads(Path("extentcalls-stage.json").read_text())
    suitesteps_snapshot = json.loads(Path("suitesteps-stage.json").read_text())
    devicereports_snapshot = json.loads(Path("devicereports-stage.json").read_text())
    cmpstream_snapshot = json.loads(Path("cmpstream-stage.json").read_text())
    wasmgrammar_snapshot = json.loads(Path("wasmgrammar-stage.json").read_text())
    coreops_snapshot = json.loads(Path("coreops-stage.json").read_text())
    sprintdraw_snapshot = json.loads(Path("sprintdraw-stage.json").read_text())
    targetabi_snapshot = json.loads(Path("targetabi-stage.json").read_text())
    pointerreturns_snapshot = json.loads(Path("pointerreturns-stage.json").read_text())
    lexicalcontrols_snapshot = json.loads(Path("lexicalcontrols-stage.json").read_text())
    lexerinput_snapshot = json.loads(Path("lexerinput-stage.json").read_text())
    lexertokens_snapshot = json.loads(Path("lexertokens-stage.json").read_text())
    compiledhash_snapshot = json.loads(Path("compiledhash-stage.json").read_text())
    livedocs_snapshot = json.loads(Path("livedocs-stage.json").read_text())
    guestmedia_snapshot = json.loads(Path("guestmedia-stage.json").read_text())
    guestcompiler_snapshot = json.loads(Path("guestcompiler-stage.json").read_text())
    with open("changes.csv", "w", newline="") as out:
        wr = csv.writer(out)
        wr.writerow(
            [
                "file",
                "line",
                "name",
                "kind",
                "first_build",
                "prompt_build",
                "linked_build",
                "archive_build",
                "session_build",
                "desktop_build",
                "input_build",
                "timers_build",
                "terminal_build",
                "forms_build",
                "queue_build",
                "controls_build",
                "console_build",
                "workers_build",
                "parser_build",
                "keys_build",
                "jitfiles_build",
                "objects_build",
                "heapviews_build",
                "hooks_build",
                "completion_build",
                "portable_build",
                "chords_build",
                "pulldowns_build",
                "menus_build",
                "statics_build",
                "device_build",
                "debug_build",
                "streams_build",
                "profile_build",
                "scope_build",
                "comm_build",
                "debugcalls_build",
                "lectures_build",
                "mounts_build",
                "distro_build",
                "selects_build",
                "pools_build",
                "ramdisk_build",
                "ramcopy_build",
                "restored_build",
                "arcstage_build",
                "clockpage_build",
                "livefield_build",
                "spriteframes_build",
                "terrainmap_build",
                "records_build",
                "songs_build",
                "unwind_build",
                "modules_build",
                "symbols_build",
                "vectors_build",
                "taskview_build",
                "optimizer_build",
                "literals_build",
                "exports_build",
                "imports_build",
                "tour_build",
                "datarefs_build",
                "searches_build",
                "arithmetic_build",
                "events_build",
                "signals_build",
                "callbacks_build",
                "numberdemo_build",
                "pcidata_build",
                "wasmops_build",
                "startup_build",
                "debugmap_build",
                "keyquery_build",
                "corezero_build",
                "preregen_build",
                "recalc_build",
                "heldkeys_build",
                "rawpass_build",
                "criticals_build",
                "isoseek_build",
                "docfile_build",
                "discprobe_build",
                "bindings_build",
                "pcirecords_build",
                "procindex_build",
                "frontend_build",
                "systemheaders_build",
                "literaltypes_build",
                "retirement_build",
                "sourcebuffers_build",
                "docstartup_build",
                "timedmouse_build",
                "gueststartup_build",
                "managerboot_build",
                "adamentry_build",
                "mediarequests_build",
                "runtimeboard_build",
                "dataoperands_build",
                "sethentry_build",
                "projectunits_build",
                "editorinsert_build",
                "pcicapture_build",
                "returnmap_build",
                "mountedboot_build",
                "kernelunits_build",
                "guestcalls_build",
                "forwardunits_build",
                "bootservices_build",
                "fullproject_build",
                "queuetasks_build",
                "sourceunits_build",
                "extentcalls_build",
                "suitesteps_build",
                "devicereports_build",
                "cmpstream_build",
                "wasmgrammar_build",
                "coreops_build",
                "sprintdraw_build",
                "targetabi_build",
                "pointerreturns_build",
                "lexicalcontrols_build",
                "lexerinput_build",
                "lexertokens_build",
                "compiledhash_build",
                "livedocs_build",
                "guestmedia_build",
                "guestcompiler_build",
                "this_build",
            ]
        )
        for f in items:
            key = f"{f.path}:{f.line}:{f.name}"
            then = prior.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            before = intermediate.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            linked_stage = previous.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            archive_stage = archive.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            session_stage = session.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            desktop_stage = desktop.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            input_stage = input_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            timers_stage = timers_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            terminal_stage = terminal_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            forms_stage = forms_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            queue_stage = queue_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            controls_stage = controls_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            console_stage = console_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            workers_stage = workers_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            parser_stage = parser_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            keys_stage = keys_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            jitfiles_stage = jitfiles_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            objects_stage = objects_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            heapviews_stage = heapviews_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            hooks_stage = hooks_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            completion_stage = completion_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            portable_stage = portable_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            chords_stage = chords_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            pulldowns_stage = pulldowns_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            menus_stage = menus_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            statics_stage = statics_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            device_stage = device_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            debug_stage = debug_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            streams_stage = streams_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            profile_stage = profile_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            scope_stage = scope_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            comm_stage = comm_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            debugcalls_stage = debugcalls_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            lectures_stage = lectures_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            mounts_stage = mounts_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            distro_stage = distro_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            selects_stage = selects_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            pools_stage = pools_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            ramdisk_stage = ramdisk_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            ramcopy_stage = ramcopy_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            restored_stage = restored_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            arcstage_stage = arcstage_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            clockpage_stage = clockpage_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            livefield_stage = livefield_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            spriteframes_stage = spriteframes_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            terrainmap_stage = terrainmap_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            records_stage = records_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            songs_stage = songs_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            unwind_stage = unwind_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            modules_stage = modules_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            symbols_stage = symbols_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            vectors_stage = vectors_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            taskview_stage = taskview_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            optimizer_stage = optimizer_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            literals_stage = literals_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            exports_stage = exports_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            imports_stage = imports_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            tour_stage = tour_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            datarefs_stage = datarefs_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            searches_stage = searches_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            arithmetic_stage = arithmetic_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            events_stage = events_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            signals_stage = signals_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            callbacks_stage = callbacks_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            numberdemo_stage = numberdemo_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            pcidata_stage = pcidata_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            wasmops_stage = wasmops_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            startup_stage = startup_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            debugmap_stage = debugmap_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            keyquery_stage = keyquery_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            corezero_stage = corezero_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            preregen_stage = preregen_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            recalc_stage = recalc_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            heldkeys_stage = heldkeys_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            rawpass_stage = rawpass_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            criticals_stage = criticals_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            isoseek_stage = isoseek_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            docfile_stage = docfile_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            discprobe_stage = discprobe_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            bindings_stage = bindings_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            pcirecords_stage = pcirecords_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            procindex_stage = procindex_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            frontend_stage = frontend_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            systemheaders_stage = systemheaders_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            literaltypes_stage = literaltypes_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            retirement_stage = retirement_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            sourcebuffers_stage = sourcebuffers_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            docstartup_stage = docstartup_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            timedmouse_stage = timedmouse_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            gueststartup_stage = gueststartup_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            managerboot_stage = managerboot_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            adamentry_stage = adamentry_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            mediarequests_stage = mediarequests_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            runtimeboard_stage = runtimeboard_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            dataoperands_stage = dataoperands_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            sethentry_stage = sethentry_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            projectunits_stage = projectunits_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            editorinsert_stage = editorinsert_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            pcicapture_stage = pcicapture_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            returnmap_stage = returnmap_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            mountedboot_stage = mountedboot_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            kernelunits_stage = kernelunits_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            guestcalls_stage = guestcalls_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            forwardunits_stage = forwardunits_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            bootservices_stage = bootservices_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            fullproject_stage = fullproject_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            queuetasks_stage = queuetasks_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            sourceunits_stage = sourceunits_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            extentcalls_stage = extentcalls_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            suitesteps_stage = suitesteps_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            devicereports_stage = devicereports_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            cmpstream_stage = cmpstream_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            wasmgrammar_stage = wasmgrammar_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            coreops_stage = coreops_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            sprintdraw_stage = sprintdraw_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            targetabi_stage = targetabi_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            pointerreturns_stage = pointerreturns_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            lexicalcontrols_stage = lexicalcontrols_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            lexerinput_stage = lexerinput_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            lexertokens_stage = lexertokens_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            compiledhash_stage = compiledhash_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            livedocs_stage = livedocs_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            guestmedia_stage = guestmedia_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            guestcompiler_stage = guestcompiler_snapshot.get(
                key, "needs lowering" if f.kind == "HolyC" else "requires port"
            )
            if (
                len(
                    {
                        then,
                        before,
                        linked_stage,
                        archive_stage,
                        session_stage,
                        desktop_stage,
                        input_stage,
                        timers_stage,
                        terminal_stage,
                        forms_stage,
                        queue_stage,
                        controls_stage,
                        console_stage,
                        workers_stage,
                        parser_stage,
                        keys_stage,
                        jitfiles_stage,
                        objects_stage,
                        heapviews_stage,
                        hooks_stage,
                        completion_stage,
                        portable_stage,
                        chords_stage,
                        pulldowns_stage,
                        menus_stage,
                        statics_stage,
                        device_stage,
                        debug_stage,
                        streams_stage,
                        profile_stage,
                        scope_stage,
                        comm_stage,
                        debugcalls_stage,
                        lectures_stage,
                        mounts_stage,
                        distro_stage,
                        selects_stage,
                        pools_stage,
                        ramdisk_stage,
                        ramcopy_stage,
                        restored_stage,
                        arcstage_stage,
                        clockpage_stage,
                        livefield_stage,
                        spriteframes_stage,
                        terrainmap_stage,
                        records_stage,
                        songs_stage,
                        unwind_stage,
                        modules_stage,
                        symbols_stage,
                        vectors_stage,
                        taskview_stage,
                        optimizer_stage,
                        literals_stage,
                        exports_stage,
                        imports_stage,
                        tour_stage,
                        datarefs_stage,
                        searches_stage,
                        arithmetic_stage,
                        events_stage,
                        signals_stage,
                        callbacks_stage,
                        numberdemo_stage,
                        pcidata_stage,
                        wasmops_stage,
                        startup_stage,
                        debugmap_stage,
                        keyquery_stage,
                        corezero_stage,
                        preregen_stage,
                        recalc_stage,
                        heldkeys_stage,
                        rawpass_stage,
                        criticals_stage,
                        isoseek_stage,
                        docfile_stage,
                        discprobe_stage,
                        bindings_stage,
                        pcirecords_stage,
                        procindex_stage,
                        frontend_stage,
                        systemheaders_stage,
                        literaltypes_stage,
                        retirement_stage,
                        sourcebuffers_stage,
                        docstartup_stage,
                        timedmouse_stage,
                        gueststartup_stage,
                        managerboot_stage,
                        adamentry_stage,
                        mediarequests_stage,
                        runtimeboard_stage,
                        dataoperands_stage,
                        sethentry_stage,
                        projectunits_stage,
                        editorinsert_stage,
                        pcicapture_stage,
                        returnmap_stage,
                        mountedboot_stage,
                        kernelunits_stage,
                        guestcalls_stage,
                        forwardunits_stage,
                        bootservices_stage,
                        fullproject_stage,
                        queuetasks_stage,
                        sourceunits_stage,
                        extentcalls_stage,
                        suitesteps_stage,
                        devicereports_stage,
                        cmpstream_stage,
                        wasmgrammar_stage,
                        coreops_stage,
                        sprintdraw_stage,
                        targetabi_stage,
                        pointerreturns_stage,
                        lexicalcontrols_stage,
                        lexerinput_stage,
                        lexertokens_stage,
                        compiledhash_stage,
                        livedocs_stage,
                        guestmedia_stage,
                        guestcompiler_stage,
                        f.state,
                    }
                )
                > 1
            ):
                wr.writerow(
                    [
                        f.path,
                        f.line,
                        f.name,
                        f.kind,
                        then,
                        before,
                        linked_stage,
                        archive_stage,
                        session_stage,
                        desktop_stage,
                        input_stage,
                        timers_stage,
                        terminal_stage,
                        forms_stage,
                        queue_stage,
                        controls_stage,
                        console_stage,
                        workers_stage,
                        parser_stage,
                        keys_stage,
                        jitfiles_stage,
                        objects_stage,
                        heapviews_stage,
                        hooks_stage,
                        completion_stage,
                        portable_stage,
                        chords_stage,
                        pulldowns_stage,
                        menus_stage,
                        statics_stage,
                        device_stage,
                        debug_stage,
                        streams_stage,
                        profile_stage,
                        scope_stage,
                        comm_stage,
                        debugcalls_stage,
                        lectures_stage,
                        mounts_stage,
                        distro_stage,
                        selects_stage,
                        pools_stage,
                        ramdisk_stage,
                        ramcopy_stage,
                        restored_stage,
                        arcstage_stage,
                        clockpage_stage,
                        livefield_stage,
                        spriteframes_stage,
                        terrainmap_stage,
                        records_stage,
                        songs_stage,
                        unwind_stage,
                        modules_stage,
                        symbols_stage,
                        vectors_stage,
                        taskview_stage,
                        optimizer_stage,
                        literals_stage,
                        exports_stage,
                        imports_stage,
                        tour_stage,
                        datarefs_stage,
                        searches_stage,
                        arithmetic_stage,
                        events_stage,
                        signals_stage,
                        callbacks_stage,
                        numberdemo_stage,
                        pcidata_stage,
                        wasmops_stage,
                        startup_stage,
                        debugmap_stage,
                        keyquery_stage,
                        corezero_stage,
                        preregen_stage,
                        recalc_stage,
                        heldkeys_stage,
                        rawpass_stage,
                        criticals_stage,
                        isoseek_stage,
                        docfile_stage,
                        discprobe_stage,
                        bindings_stage,
                        pcirecords_stage,
                        procindex_stage,
                        frontend_stage,
                        systemheaders_stage,
                        literaltypes_stage,
                        retirement_stage,
                        sourcebuffers_stage,
                        docstartup_stage,
                        timedmouse_stage,
                        gueststartup_stage,
                        managerboot_stage,
                        adamentry_stage,
                        mediarequests_stage,
                        runtimeboard_stage,
                        dataoperands_stage,
                        sethentry_stage,
                        projectunits_stage,
                        editorinsert_stage,
                        pcicapture_stage,
                        returnmap_stage,
                        mountedboot_stage,
                        kernelunits_stage,
                        guestcalls_stage,
                        forwardunits_stage,
                        bootservices_stage,
                        fullproject_stage,
                        queuetasks_stage,
                        sourceunits_stage,
                        extentcalls_stage,
                        suitesteps_stage,
                        devicereports_stage,
                        cmpstream_stage,
                        wasmgrammar_stage,
                        coreops_stage,
                        sprintdraw_stage,
                        targetabi_stage,
                        pointerreturns_stage,
                        lexicalcontrols_stage,
                        lexerinput_stage,
                        lexertokens_stage,
                        compiledhash_stage,
                        livedocs_stage,
                        guestmedia_stage,
                        guestcompiler_stage,
                        f.state,
                    ]
                )
    groups = {}
    for f in sources:
        area = f.path.split("/")[0]
        if area not in ("Kernel", "Adam", "Compiler", "Demo"):
            area = "Other"
        entry = groups.setdefault(area, dict(total=0, with_source_work=0))
        entry["total"] += 1
        if f.state in ("source adaptation", "JIT demo", "JIT startup", "AOT linked"):
            entry["with_source_work"] += 1
    counts = collections.Counter(f.state for f in items)
    adapted = (
        counts["source adaptation"]
        + counts["JIT startup"]
        + counts["JIT demo"]
        + counts["AOT linked"]
    )
    Path("audit-results.json").write_text(
        json.dumps(
            dict(
                source_units=len(units),
                full_unit_includes_validated=sum(p["bytes"] > 0 for p in file_probes),
                includes_without_loader_changes=sum(p["bytes"] > 0 and not p["source_edits"] for p in file_probes),
                includes_with_loader_changes=sum(p["bytes"] > 0 and bool(p["source_edits"]) for p in file_probes),
                by_area=groups,
                holyc_bodies=len(sources),
                assembly_bindings=len(items) - len(sources),
                states=counts,
                linked_AOT_including_overlap=sum(bool(x.get("linked")) for x in native),
                unresolved_AOT_including_overlap=sum(
                    x.get("linked") is False for x in native
                ),
                core_linked_AOT_including_overlap=sum(
                    bool(x["core"] and x.get("linked")) for x in native
                ),
                standalone_validated_including_overlap=sum(n > 0 for n in results),
                volume_files_checked=len(files),
                verified_map_links=map_checks,
                functions_with_at_least_partial_source_work=adapted,
                percentage_of_detected_holyc_bodies=round(
                    100 * adapted / len(sources), 2
                ),
                warning="Counts include partial adaptations and AOT functions with resolved calls. Linking does not verify behavior. This does not measure completion or semantic parity.",
            ),
            indent=2,
        )
        + "\n"
    )


if __name__ == "__main__":
    audit()
