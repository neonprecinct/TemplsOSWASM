"""Adapt V5.03 critical sections and verified hardware-specific units.

These files consist only of source. On a single cooperative processor a
synchronous block cannot be interrupted by another task. A contended
test-and-set must explicitly yield before trying again. This translation
happens at build time. The disk files remain the original V5.03 text.
"""
from pathlib import Path
import re

# Audited files only. Do not change assembler blocks, I/O or user programs.
UNITS=(
    "Adam/Ctrls/CtrlsA.HC",
    "Adam/WinMgr.HC", "Adam/Win.HC", "Adam/AMem.HC", "Adam/TaskRep.HC", "Adam/ASnd.HC",
    "Adam/DolDoc/DocNew.HC", "Adam/DolDoc/DocRecalc.HC", "Adam/Opt/Utils/MemRep.HC",
    "Kernel/KDataTypes.HC", "Kernel/KHashB.HC",
)


def adapt(f):
    body=f.body
    enter=r"(?m)^[ \t]*PUSHFD[ \t]*\n[ \t]*CLI[ \t]*(?://[^\n]*)?$"
    leave=r"(?m)^[ \t]*POPFD[ \t]*$"
    a=re.search(enter,body)
    b=list(re.finditer(leave,body))
    expected=2 if f.path=="Adam/Ctrls/CtrlsA.HC" and f.name=="DrawCtrls" else 1
    assert a and len(re.findall(enter,body))==expected and b,(f.path,f.name)
    if expected==2:
        assert len(b)==2 and b[0].end()<list(re.finditer(enter,body))[1].start()
    critical=body[a.end():b[-1].start()]
    assert not re.search(r"\b(Yield|Sleep|SleepUntil|GetChar|GetKey|Refresh|STI|asm)\b",critical),(f.path,f.name)
    if f.name=="HeapRep":
        # Never sleep with one of the two heaps locked. On contention,
        # release the first lock and retry the pair after a scheduler turn.
        first=body.index("  while (LBts")
        end=body.index("\n\n",first)
        body=body[:first]+"""  while (TRUE) {
    while (LBts(&task->code_heap->locked_flags,HClf_LOCKED)) Yield;
    if (task->data_heap==task->code_heap || !LBts(&task->data_heap->locked_flags,HClf_LOCKED))break;
    LBtr(&task->code_heap->locked_flags,HClf_LOCKED);Yield;
  }"""+body[end:]
    elif f.path=="Adam/ASnd.HC":
        # The original acquired the shared beat only with secondary CPUs.
        # A page has one cooperative processor, so do not release an
        # unrelated owner's semaphore in the single-processor branch.
        body=body.replace("  LBtr(&sys_semas[SEMA_TMBEAT],0);",
                          "  if(mp_cnt>1)LBtr(&sys_semas[SEMA_TMBEAT],0);")
    body=re.sub(enter,"\n",body)
    body=re.sub(leave,"",body)
    body=re.sub(r"(while \(LBts\([^\n]+\)\)\n[ \t]*)PAUSE\b",r"\1Yield;",body)
    assert not re.search(r"\b(CLI|POPFD|PUSHFD|PAUSE)\b",body),(f.path,f.name)
    assert body.count("\n")==f.body.count("\n"),f.name
    return body


def compiler_misc(raw):
    """The packed Wasm function dispatcher owns LastFun's argument vector."""
    start = raw.index("asm {")
    end = raw.index("_extern _LAST_FUN")
    assert raw.count("asm {") == 1 and "_LAST_FUN::" in raw[start:end]
    assert raw[end:].startswith("_extern _LAST_FUN I64 LastFun(I64 argc,I64 *argv);")
    return (raw[:start] + "\n" * raw[start:end].count("\n") +
            raw[end:].replace("_extern _LAST_FUN", "_import _LAST_FUN", 1))


def emit(items,quote,emit_file):
    import textbaseport
    import rasterport
    import paletteport
    import packedcontext
    import hashunit
    import graphicsinit
    import packedscreen
    import packedsprite
    ports={"Adam/Gr/GrSpritePlot.HC":packedsprite.adapt,
           "Adam/Gr/GrScrn.HC":packedscreen.adapt,
           "Adam/Gr/GrInitB.HC":graphicsinit.adapt,
           "Adam/Gr/GrDC.HC":packedcontext.adapt,
           "Adam/Gr/GrPalette.HC":paletteport.adapt,
           "Adam/Gr/GrTextBase.HC":textbaseport.adapt,
           "Adam/Gr/GrAsm.HC":rasterport.adapt}
    ports["Compiler/CMisc.HC"] = compiler_misc
    import appglobals
    ports[appglobals.BOARD] = appglobals.board_release
    import ttfunits
    ports[ttfunits.GLOBALS]=ttfunits.globals_source
    import stramount
    ports["Kernel/StrA.HC"] = stramount.adapt
    # Keep mounted procedures on the same clock, editor and fix-file
    # paths as their linked V5.03 definitions. Leave unrelated functions
    # and every subsequent source line number untouched.
    from sysimage import source_body
    import taskunits
    for path in sorted(taskunits.PATHS):
        ports[path]=lambda raw,path=path:taskunits.mounted(path,raw,items,source_body)
    import miscunits
    ports["Kernel/KMisc.HC"]=lambda raw:miscunits.mounted(raw,items,source_body)
    import compilerunits
    for path in sorted(compilerunits.PATHS):
        ports[path]=compilerunits.unit(path,items,source_body)
    import mathunits
    ports["Kernel/KMathA.HC"] = mathunits.adapt
    ports["Kernel/KUtils.HC"] = mathunits.adapt
    import faultunits
    faultunits.register(ports, items, source_body)
    import memunits
    memunits.register(ports, items, source_body)
    def linked_unit(path):
        def rewrite(raw):
            for f in items:
                if f.path!=path or f.kind!="HolyC":
                    continue
                body=source_body(f)
                if body==f.body:
                    continue
                padding=f.body.count("\n")-body.count("\n")
                # Wasm descriptors and input checks add declarations.
                # Join complete statements without extending comments.
                if padding<0:
                    assert path in ("Kernel/KLoad.HC","Compiler/CHash.HC","Kernel/SerialDev/Message.HC","Kernel/Job.HC","Demo/Graphics/Speedline.HC") or path.startswith(("Apps/", "Kernel/SerialDev/"))
                    lines=[]
                    for line in body.split("\n"):
                        if (padding<0 and lines and lines[-1].endswith((";","{")) and
                                "//" not in lines[-1]):
                            lines[-1]+=" "+line.lstrip()
                            padding+=1
                        else:
                            lines.append(line)
                    body="\n".join(lines)
                assert padding>=0 and raw.count(f.body)==1
                raw=raw.replace(f.body,body+"\n"*padding)
            return raw
        return rewrite
    ports[ttfunits.LIB]=linked_unit(ttfunits.LIB)
    ports["Demo/Graphics/Speedline.HC"]=linked_unit("Demo/Graphics/Speedline.HC")
    for path in ("Kernel/KDate.HC","Kernel/EdLite.HC","Kernel/KLoad.HC","Compiler/CHash.HC"):
        ports[path]=linked_unit(path)
    import accountunits
    accountunits.register(ports, items, source_body)
    # Reuse the linked raw-cell and repaint boundaries for the mounted
    # display. WinInside remains intact and all ISO line numbers survive.
    ports["Kernel/Display.HC"]=linked_unit("Kernel/Display.HC")
    # Only the reviewed V5.03 source passes criticalSource's full byte
    # comparison. Discard the BIOS trampoline and its machine-only imports,
    # leaving the seven HolyC functions with the same file data adapters
    # as the linked versions and the same definition line numbers.
    import pcidata
    pci_path="Kernel/PCIBIOS.HC"
    def mounted_pci(raw):
        begin=raw.index("U8 PCIReadU8(")
        assert raw[:begin].count("asm {")==1
        assert "_extern _FAR_CALL32" in raw[:begin]
        edited="\n"*raw[:begin].count("\n")+raw[begin:]
        procedures=[f for f in items if f.path==pci_path and f.kind=="HolyC"]
        assert len(procedures)==7
        for f in procedures:
            assert edited.count(f.body)==1
            body=pcidata.inventory_query(f,f.body)
            assert body!=f.body
            # Compact only these generated bodies, which contain no
            # literals with whitespace. Keep later diagnostics in place.
            body=re.sub(r"//[^\n]*|/\*.*?\*/","",body,flags=re.S)
            body=" ".join(body.split())
            edited=edited.replace(f.body,body+"\n"*f.body.count("\n"))
        assert edited.count("\n")==raw.count("\n")
        assert "FarCall32" not in edited and "c32_" not in edited
        return edited
    ports[pci_path]=mounted_pci
    keyboard="Kernel/SerialDev/Keyboard.HC"
    mouse="Kernel/SerialDev/Mouse.HC"
    def mounted_input(path):
        # Use the same event/FIFO boundaries and grid geometry as the
        # linked units. Browser callbacks run as normal procedures.
        def edit(raw):
            out=linked_unit(path)(raw)
            if path==keyboard:
                # The DU8 data, parsed by keydata.key_tables, already
                # lives in world.array_data. Keep the two HolyC maps.
                data=out[:out.index("U0 KbdCmdSend")]
                assert data.startswith("asm {") and data.count("_KEY_SCAN_DECODE_TABLE::")==3
                out="\n"*data.count("\n")+out[len(data):]
            assert out.count("interrupt U0 IRQ")==1
            out=out.replace("interrupt U0 IRQ","U0 IRQ")
            assert out.count("\n")==raw.count("\n")
            assert not re.search(r"\b(?:InU8|OutU8|CLI|POPF[D]?|IntEntrySet)\b",out)
            return out
        return edit
    for path in (keyboard,mouse):
        ports[path]=mounted_input(path)
    loader="Kernel/SerialDev/MakeSerialDev.HC"
    def input_loader(raw):
        # Keep both original Cd calls and the normal child file reads.
        # A compile-only pass also resolves the files on its active drive.
        assert raw.startswith("#exe {Cd(__DIR__);};\n")
        assert raw.endswith('#exe {Cd("..");};\n')
        edited,count=re.subn(r'^#include "(\w+)"$',r'#include "/Kernel/SerialDev/\1"',raw,flags=re.M)
        assert count==3
        return edited
    ports[loader]=input_loader
    import bootstart
    bootstart.register(ports,items,emit_file)
    config="Kernel/KCfg.HC"
    ports[config]=linked_unit(config)
    messages="Kernel/SerialDev/Message.HC"
    ports[messages]=linked_unit(messages)
    ports["Kernel/Job.HC"]=linked_unit("Kernel/Job.HC")
    # Preserve the same file validation, document and playback handling
    # when a library is included directly instead of through Load.HC.
    for unit in ("BgtStrs","BgtAccts","BgtTemplate","BgtFile","BgtMain"):
        path="Apps/Budget/"+unit+".HC"
        ports[path]=linked_unit(path)
    for unit in ("JukeBox","JukePuppet","PsalmodyFile","PsalmodyMain"):
        path="Apps/Psalmody/"+unit+".HC"
        ports[path]=linked_unit(path)
    def score_drawing(raw):
        # The AOT body references compiled attachments. The mounted
        # procedure must resolve them inside the original DolDoc file.
        source=raw[:raw.index("\0")]
        text=linked_unit("Apps/Psalmody/PsalmodyDraw.HC")(source)
        def tag(m):
            n=m[1]
            return f'$IB,"<{n}>",BI={n}$'
        return re.sub(r"\b__binary_(\d+)\b",tag,text)
    ports["Apps/Psalmody/PsalmodyDraw.HC"]=score_drawing
    # ACInit and AutoComplete share the completion window with the
    # browser. Use the same V5.03 adaptations as the linked procedures.
    import acport
    def ac_unit(path):
        def rewrite(raw):
            for f in items:
                if f.path!=path or f.name not in ("AutoComplete","ACInit","ACMainFileLstTraverse","ACDWordPtAt"):
                    continue
                body=acport.adapt(f,f.body)
                assert raw.count(f.body)==1 and body.count("\n")<=f.body.count("\n")
                raw=raw.replace(f.body,body+"\n"*(f.body.count("\n")-body.count("\n")))
            return raw
        return rewrite
    for unit in ("ACInit","ACTask","ACFill"):
        path="Adam/AutoComplete/"+unit+".HC"
        ports[path]=ac_unit(path)
    import screenport, windowdrive, consoleport
    # The final procedure in InFile passes a sleeping visitor to Line.
    # Reuse the linked port's specialization of the actual GrMath loop.
    # This preserves the fixed-point segment and callback locals over
    # Sleep, without exposing a sleeping function as a synchronous one.
    def input_visit(raw):
        f=next(f for f in items if f.path=="Adam/InFile.HC" and f.name=="InSetMs")
        assert raw.rstrip().endswith(f.body.rstrip())
        part=consoleport.adapt(f,f.body)
        assert part!=f.body and "InSetMsPlot(mS," in part
        return raw.replace(f.body,part)
    ports["Adam/InFile.HC"]=input_visit
    # Keep the mounted and AOT reports on the same guest queues and
    # linear-memory stats. Only the verified device report unit is
    # eligible. User edits still pass through the usual source reader.
    def device_reports(raw):
        import heapreports
        names={"PCIRep","PCILookUpDevs","MemBIOSRep","MemPageRep"}
        for f in items:
            if f.path=="Adam/DevInfo.HC" and f.name in names:
                names.remove(f.name)
                body=heapreports.adapt(f,f.body)
                assert body!=f.body and raw.count(f.body)==1
                raw=raw.replace(f.body,body)
        assert not names
        return raw
    ports["Adam/DevInfo.HC"]=device_reports
    # WallPaper's classes and the global wall pointer already live in
    # the kernel layout. The retained status line and Term bitmap must
    # survive the end of the include. world.py loads BI=1 into pageTerm.
    def wallpaper_unit(raw):
        text=raw.split("\0",1)[0]
        a=text.index("wall->last_calc_idle_delta_time")
        b=text.index("class CTaskWallPaperData")
        c=text.index("U0 WallPaper(")
        text=text[a:b]+text[c:]
        assert text.count("gr.fp_wall_paper=&WallPaper;")==1
        text=text.replace("gr.fp_wall_paper=&WallPaper;","pageWallpaperHook=&WallPaper;")
        start=text.index("{")
        stop=text.index("\n}",start)+2
        text=text[:start]+screenport.wallpaper(text[start:stop])+text[stop:]
        assert text.count('$IB,"<1>",BI=1$')==2 and text.count('$SP,"<1>",BI=1$')==1
        return text.replace('$SP,"<1>",BI=1$',"").replace('$IB,"<1>",BI=1$',"pageTerm")
    ports["Adam/WallPaper.HC"]=wallpaper_unit
    # The active page owns the existing manager. Do not spawn a second
    # infinite input loop from a terminal re-reading StartOS.
    def start_unit(raw):
        action='sys_winmgr_task=Spawn(&WinMgrTask,NULL,"Window Mgr");'
        assert raw.count(action)==1
        return raw.replace(action,"if(!TaskValidate(sys_winmgr_task))throw('NoMgr');")
    ports["StartOS.HC"]=start_unit
    # Compiler.PRJ begins by changing to its own directory.
    # Qualify its direct children on that same volume so nested compiles
    # can resolve source before the Cd continuation runs. Still execute all
    # directives and read every child from the current guest filesystem.
    loaders=("Compiler/Compiler.PRJ",)
    def rooted(path,raw):
        assert "Cd(__DIR__);;" in raw[:30]
        base="/"+path.split("/")[0]+"/"
        return re.sub(r'(?m)^([ \t]*#include ")(?![/:~])',lambda m:m[1]+base,raw)
    for path in loaders:
        assert path not in ports
        ports[path]=lambda raw,path=path:rooted(path,raw)


    # The host must yield to the first user's suspended Once command.
    # Run the linked StartUpTasks from the entry point once the mounted
    # Adam command has returned its foreground Wasm stack. Re-includes in
    # a user task are ordinary HolyC and create their own pair of users.
    def home_unit(raw):
        assert raw.count("\nStartUpTasks;")==1
        return raw.replace("\nStartUpTasks;","\nif(Fs!=adam_task)StartUpTasks;")
    ports["HomeSys.HC"]=home_unit

    # The current registry document and version are kernel state across
    # Adam and both user tasks, not globals private to the included file.
    def registry_unit(raw):
        for declaration in ("CDoc *sys_registry_doc=NULL;", "I64 sys_msg_flags[1]={0};", "F64 registry_version;"):
            assert raw.count(declaration)==1
            raw=raw.replace(declaration,"")
        return raw
    ports["Adam/ARegistry.HC"]=registry_unit

    # MakeBoot declares the public entry points available on a page.
    # There is no boot sector or loader. Bind just the checked data
    # exports and the Wasm warm restart, using the actual declarations.
    def public_imports(path,names):
        result=[]
        for name in names:
            f=next(f for f in items if f.path==path and f.name==name)
            assert f.head.startswith("public "), f.head
            result.append(f.head.replace("public ","extern ",1)+";")
        return "\n".join(result)+"\n"
    def boot_unit(raw):
        assert raw.count('#include')==4
        parts=raw.splitlines(keepends=True)
        assert parts[0].startswith('Cd(__DIR__);;') and parts[-1].startswith('Cd("..");;')
        return (parts[0]+public_imports("Adam/Opt/Boot/DskISORedSea.HC",["RedSeaISO"])
                + public_imports("Adam/Opt/Boot/BootMHDIns.HC",["BootMHDOldRead","BootMHDOldWrite","BootMHDZero","BootMHDIns"])
                + public_imports("Adam/Opt/Boot/BootRAM.HC",["BootRAM"])+parts[-1])
    ports["Adam/Opt/Boot/MakeBoot.HC"]=boot_unit
    import arcjobs
    ports["Kernel/Compress.HC"] = lambda raw: arcjobs.mounted(raw, items)
    import mediafiles
    mediafiles.register(ports, items, source_body)
    import driveunits
    driveunits.register(ports, items, source_body)

    def project_unit(path):
        # Only intact mounted setup sources may select the Wasm project
        # replacements. Discard the loader includes, but keep the entire
        # V5.03 MakeAll and its original in-file call site. Use public
        # drive lookup in place of the linker's private service.
        def rewrite(raw):
            out=raw.splitlines(keepends=True)
            for i,line in enumerate(out):
                if line.startswith("#include"):
                    assert line.strip() in ('#include "BootHD"','#include "BootDVD"','#include "DskISORedSea"')
                    out[i]="\n"
            entry=next(f for f in items if f.path==path and f.name in ("BootHDIns","BootDVDIns"))
            assert raw.count(entry.body)==1
            body=source_body(entry)
            assert body.count("PortReportDrive(drv_let)")==1
            body=body.replace("PortReportDrive(drv_let)","Let2Drv(drv_let,FALSE)")
            return "".join(out).replace(entry.body,body)
        return rewrite
    for path in ("Adam/Opt/Boot/BootHDIns.HC","Adam/Opt/Boot/BootDVDIns.HC"):
        ports[path]=project_unit(path)

    def ram_unit(raw):
        # A file-backed replacement would be a native kernel image. The
        # no-argument branch restarts the same module via the public Reboot.
        fn=next(f for f in items if f.path=="Adam/Opt/Boot/BootRAM.HC" and f.name=="BootRAM")
        body=source_body(fn)
        assert body.count("PortBoot(7);")==1
        at=raw.index('#help_index "Boot"')
        # Preserve the two file-local entry points of this unit. Call only
        # resolves synchronous Wasm handles. The copy returns the final
        # cursor and reads in ascending order even for overlapping spans.
        assert "_HI_CALL::" in raw and "_HI_MEMCPY::" in raw
        helpers="""#help_index "Call"
I64 HiCall(U8 *function)
{
  if (!function) return 0;
  return Call(function);
}
U8 *HiMemCpy(U8 *dst,U8 *src,I64 cnt)
{
  if (cnt<0) throw('BadCount');
  if (!cnt) return dst;
  if (dst>src && dst-src<cnt) {
    while(cnt--) *dst++=*src++;
    return dst;
  }
  MemCpy(dst,src,cnt);
  return dst+cnt;
}
"""
        return (helpers+"\n"*(raw[:at].count("\n")-helpers.count("\n"))+
                raw[at:].replace(fn.body,body.replace('PortBoot(7);','Reboot;')))
    ports["Adam/Opt/Boot/BootRAM.HC"]=ram_unit

    # Heap hooks are already installed by heapreports.trace and can
    # only run synchronously in the allocator. Share the constants and
    # layouts with the caller, not a second private allocator queue.
    def heap_unit(raw):
        return raw[:raw.index("CHeapCtrl *heaplog_hc_watched")]
    ports["Adam/Opt/Utils/HeapLog.HC"]=heap_unit
    def profile_unit(raw):
        return (raw[:raw.index("I64 pf_jiffy_start")]
                +public_imports("Adam/Opt/Utils/Profiler.HC",["Prof","ProfRep"]))
    ports["Adam/Opt/Utils/Profiler.HC"]=profile_unit
    # These installers require the browser volume planner. Keep its
    # transfer services private to the linked bodies in distrojobs.py.
    def setup_unit(raw):
        staff=next(f for f in items if f.path=="Adam/Opt/Utils/TOS.HC" and f.name=="TOSStaffIns")
        assert raw.count(staff.head)==1
        return ("extern "+staff.head+";\n"
                +public_imports(staff.path,["TOSStdIns"]))
    ports["Adam/Opt/Utils/TOS.HC"]=setup_unit
    # fatjobs.adapt returns an owned, isolated image descriptor. The
    # original kernel declaration reported a drive mutation as Bool.
    def kernel_exts(raw):
        old="extern Bool DrvTypeSet("
        assert raw.count(old)==1
        return raw.replace(old,"extern CMasterBoot *DrvTypeSet(")
    ports["Kernel/KHashA.HC"]=hashunit.adapt
    ports["Kernel/KExts.HC"]=kernel_exts
    rows=[]
    # These public declarations belong to the already linked boot module.
    # Match complete original bytes. Edits go to the ordinary source grammar.
    for path in ("Kernel/KernelB.HH", "Kernel/KernelC.HH", "Compiler/CompilerB.HH"):
        raw=Path("T",path).read_bytes().decode("latin1")
        row = [quote(x) for x in ("T:/"+path, "T:/"+path+".Z", raw)]
        rows.append("{"+",".join(row)+",NULL,"+str(len(raw))+",16},")
    # MakeDoc installs long-lived hooks. Identify both the installer and
    # each source unit by their original bytes. Do not rewrite any code.
    hooks=["Adam/DolDoc/"+unit+".HC" for unit in
           ("MakeDoc","DocPutKey","DocPutS","DocGet","DocDblBuf")]
    # The root keyboard installer defines both persistent handlers itself.
    # A custom /Home overlay must go through ordinary source compilation.
    # Like Home, GrEnd and GodBible install persistent callbacks from
    # their own text. Win.HC already has a verified adapted unit below.
    shortcuts=[(75,"Adam/Gr/GrEnd.HC"),(76,"Adam/God/GodBible.HC")]
    for kind,path in [*enumerate(hooks,64),(71,"HomeKeyPlugIns.HC"),*shortcuts]:
        raw=Path("T",path).read_bytes().decode("latin1")
        row=[quote(x) for x in ("T:/"+path,"T:/"+path+".Z",raw)]
        rows.append("{"+",".join(row)+",NULL,"+str(len(raw))+","+str(kind)+"},")
    # The original mounted lexer remains unchanged. Only a verified
    # object include needs the page's immutable compiler declarations.
    path="Compiler/Lex.HC"
    raw=Path("T",path).read_bytes().decode("latin1")
    row=[quote(x) for x in ("T:/"+path,"T:/"+path+".Z",raw)]
    rows.append("{"+",".join(row)+",NULL,"+str(len(raw))+",0,1,"+
                quote(compilerunits.saved_lexer(raw))+"},")
    for path in (*UNITS,*ports):
        raw=Path("T",path).read_bytes().decode("latin1")
        edited=ports[path](raw) if path in ports else raw
        assert "\0" not in edited
        assert "\0" not in raw or path in ("Adam/WallPaper.HC","Apps/Psalmody/PsalmodyDraw.HC")
        for f in items:
            if path not in ports and f.path==path and "PUSHFD" in f.body:
                assert edited.count(f.body)==1
                body=adapt(f)
                if path=="Adam/WinMgr.HC":
                    body=screenport.adapt(f,body)
                if path=="Adam/Win.HC":
                    if f.name=="DrawMs":
                        body=screenport.adapt(f,f.body)
                    else:
                        body=windowdrive.adapt(f,screenport.adapt(f,body))
                    # Preserve line coordinates for later diagnostics.
                    diff=f.body.count("\n")-body.count("\n")
                    if diff<0:
                        body=body.replace("return 0;\n  if (res && update_z_buf)",
                                          "return 0; if (res && update_z_buf)")
                    body+="\n"*(f.body.count("\n")-body.count("\n"))
                    assert body.count("\n")==f.body.count("\n")
                edited=edited.replace(f.body,body)
        if path=="Adam/WinMgr.HC":
            for f in items:
                if f.path==path and f.name in ("WinKeyNavMenu","WinMgrSleep","WinMgrTask"):
                    body=screenport.adapt(f,f.body)
                    body=body.replace("PortScreen(6,0)","(TEXT_COLS*FONT_WIDTH)")
                    body=body.replace("PortScreen(7,0)","(TEXT_ROWS*FONT_HEIGHT)")
                    assert body.count("\n")<=f.body.count("\n")
                    body+="\n"*(f.body.count("\n")-body.count("\n"))
                    edited=edited.replace(f.body,body)
        if path=="Adam/Opt/Utils/MemRep.HC":
            import heapreports
            for f in items:
                if f.path==path and f.name in ("MemRepTask","MemRep"):
                    current=adapt(f) if "PUSHFD" in f.body else f.body
                    assert edited.count(current)==1
                    edited=edited.replace(current,heapreports.adapt(f,current))
        if path=="Adam/DolDoc/DocNew.HC":
            # The mounted StartOS compiles a local DocEntryNewBase.
            # Match dollarjobs.py's full slots for live entries. A
            # packed text node cannot hold the optional editor fields,
            # so the guest validator correctly rejects such a document.
            old="CAlloc(sizeof(CDocEntryBase),doc->mem_task)"
            assert edited.count(old)==1
            edited=edited.replace(old,"CAlloc(sizeof(CDocEntry),doc->mem_task)")
        if path=="Adam/DolDoc/DocRecalc.HC":
            import formjobs
            edited=formjobs.safe_tag_redraw(edited)
            # Large plain files need the bounded non-display sweep from
            # DocRecalc. Keep the source lock and fallback for markup,
            # callbacks, screen drawing and all other recalc modes.
            start="  win_task=doc->win_task;"
            assert edited.count(start)==1
            edited=edited.replace(start,
                "  if ((doc->flags&DOCF_NO_CURSOR) && "
                "(doc->flags&(DOCF_PLAIN_TEXT|DOCF_PLAIN_TEXT_TABS)) && "
                "(recalc_flags==RECALCt_NORMAL || recalc_flags==RECALCt_FIND_CURSOR) && "
                "PortDocBulkLayout(doc,recalc_flags+1)) {if (unlock) DocUnlock(doc);return TRUE;}"
                +start)
        if path=="Adam/Win.HC":
            # The Wasm export registry owns these two function pointers.
            for entry in ("ext[EXT_WIN_TO_TOP]=&WinToTop;", "ext[EXT_WIN_FOCUS]=&WinFocus;"):
                assert entry in edited
                edited=edited.replace(entry,"")
        assert raw!=edited and "\n  CLI" not in edited
        row=[quote(x) for x in ("T:/"+path,"T:/"+path+".Z",raw,edited)]
        # Keep the probe reason with its source, including nested includes.
        source_kind = 70 if path=="Adam/WallPaper.HC" else 69 if path=="Adam/Ctrls/CtrlsA.HC" else 32 if path=="Compiler/CMisc.HC" else 8 if path in ports else 2
        if path in ("Kernel/KDate.HC","Kernel/EdLite.HC"):
            source_kind=2
        if path=="Kernel/Display.HC":
            source_kind="DISPLAY_UNIT"
        if path in compilerunits.PATHS or path in loaders:
            source_kind=1
        if path=="Compiler/CMain.HC":
            source_kind="COMPILE_UNIT"
        if path=="Compiler/PrsLib.HC":
            source_kind="COMPILE_COC"
        if path.startswith(accountunits.BASE):
            source_kind="ACCOUNT_KEYS" if path==accountunits.KEYS else 1
        if path=="Adam/Win.HC":
            source_kind=74
        if path.startswith("Adam/AutoComplete/"):
            source_kind=72
        if path.startswith("Adam/Opt/Boot/"):
            source_kind=1
        if path.startswith("Apps/") or path==appglobals.BOARD:
            source_kind=4
        if path in ("Kernel/KMathA.HC", "Kernel/KUtils.HC"):
            source_kind=1
        if path.startswith("Kernel/Mem/") or path in ("Kernel/KExts.HC", "Kernel/Compress.HC", "Kernel/StrA.HC", "Kernel/KHashA.HC", pci_path):
            source_kind=1
        if path in ("Kernel/KLoad.HC","Compiler/CHash.HC"):
            source_kind=73
        if path==config:
            # A synchronous #exe cannot wait for browser keys. Keep
            # interactive configuration for ordinary file includes.
            import bootport
            batch=bootport.config_defaults(raw)
            header=row[:3]+[quote(batch)]
            rows.append("{"+",".join(header)+","+str(len(raw))+",KCFG_UNIT},")
            source_kind=1
        if path==loader or path in bootstart.PATHS:
            source_kind=1
        if path==keyboard:
            source_kind="KEYBOARD_UNIT"
        if path==mouse:
            source_kind="MOUSE_UNIT"
        if path=="Kernel/KExcept.HC":
            source_kind=1
        if path=="Kernel/KInts.HC":
            source_kind="VECTOR_UNIT"
        if path==messages:
            source_kind="MESSAGE_UNIT"
        if path in taskunits.PATHS:
            source_kind="KMAIN_UNIT" if path=="Kernel/KMain.HC" else 1
        if path in ("Kernel/Job.HC","Kernel/Sched.HC","Kernel/MultiProc.HC"):
            source_kind="JOB_UNIT"
        if path=="Kernel/KMisc.HC" or path.startswith("Kernel/BlkDev/"):
            source_kind=1
        # Expose the retargeted compiler sources to Cmp's separate lexer
        # only for the verified, unedited compiler translation units.
        compiler_target = int(path in compilerunits.PATHS or path=="Compiler/CMisc.HC")
        saved=compilerunits.saved_target(path, edited) if compiler_target else None
        if path=="Compiler/PrsLib.HC":
            coc=next(f for f in items if f.path==path and f.name=="COCCompile")
            body=source_body(coc)
            start=saved.index("  U8 *res;", saved.index(coc.head))
            end=saved.index("\n}",start)
            saved=("import "+compilerunits.SAVED_SERVICES["PortWasmGroup"]+";\n"+
                   saved[:start]+body[body.index("  U8 *res;"):body.rindex("\n}")]+saved[end:])
        rows.append("{"+",".join(row)+","+str(len(raw))+","+str(source_kind)+","+str(compiler_target)+(","+quote(saved) if saved else "")+"},")
    path="Compiler/OptPass6.HC"
    assert path not in ports and path not in UNITS
    raw=Path("T",path).read_text("latin1")
    edited=raw
    for f in items:
        if f.path==path and f.name in ("OptPass6","OptPass6Lag"):
            assert edited.count(f.body)==1
            edited=edited.replace(f.body,source_body(f),1)
    row=[quote(x) for x in ("T:/"+path,"T:/"+path+".Z",raw)]
    rows.append("{"+",".join(row)+",NULL,"+str(len(raw))+",0,1,"+quote(edited)+"},")
    path="Compiler/PrsExp.HC"
    assert path not in ports and path not in UNITS
    raw=Path("T",path).read_text("latin1")
    edited=raw
    import frontend, compilerstmt
    for f in items:
        if f.path==path and f.name in ("PrsFunCall","PrsUnaryTerm","LexExpression2Bin"):
            assert edited.count(f.body)==1
            edited=edited.replace(f.body,frontend.adapt(f,compilerstmt.adapt(f,f.body)))
    edited=("#ifndef WASM_FUN_HEADER\n#define WASM_FUN_HEADER\nimport "+
            compilerunits.SAVED_SERVICES["PortFunHeader"]+";\n#endif\n"+edited)
    row=[quote(x) for x in ("T:/"+path,"T:/"+path+".Z",raw)]
    rows.append("{"+",".join(row)+",NULL,"+str(len(raw))+",0,1,"+quote(edited)+"},")
    # Private parser projects share the linked variable and statement
    # transformations. Keep the mounted inputs byte-for-byte intact.
    for path in ("Compiler/PrsVar.HC","Compiler/PrsStmt.HC"):
        assert path not in ports and path not in UNITS
        raw=Path("T",path).read_text("latin1")
        edited=raw
        for f in items:
            if f.path==path and f.kind=="HolyC":
                assert edited.count(f.body)==1, f.name
                # Saved compiler projects run option and directory
                # directives on their own lexer, not ExeCmdLine's prompt.
                if f.name=="PrsStreamBlk":
                    edited=edited.replace(f.body,compilerunits.project_stream(),1)
                    continue
                body=source_body(f)
                if f.name=="PrsFunJoin":
                    # A saved extern has no executable address until its
                    # definition arrives. Cf_EXTERN and the CHashFun
                    # identity drive unitDeferCall and unitResolveCalls.
                    # An unresolved reference fails the entire link.
                    assert body.count("tmpf->exe_addr=&UndefinedExtern;")==1
                    body=body.replace("tmpf->exe_addr=&UndefinedExtern;","tmpf->exe_addr=NULL;")
                if f.name=="PrsStmt":
                    # The JIT data-block branch requires the interactive
                    # loader. Saved Cmp already excludes it at aot_depth.
                    begin=body.index("case KW_ASM:")
                    end=body.index("start:",begin)
                    body=body[:begin]+'case KW_ASM: LexExcept(cc,"No JIT data blocks in saved projects at "); break;\n'+body[end:]
                edited=edited.replace(f.body,body,1)
        if path=="Compiler/PrsVar.HC":
            edited=edited.replace("U0 base;","U8 base[0];").replace("&tmpvi->base","tmpvi->base")
        else:
            edited=("#ifndef WASM_FUN_HEADER\n#define WASM_FUN_HEADER\nimport "+
                    compilerunits.SAVED_SERVICES["PortFunHeader"]+";\n#endif\n"+edited)
        edited=("#ifndef WASM_JOIN_HEADER\n#define WASM_JOIN_HEADER\nimport "+
                compilerunits.SAVED_SERVICES["PortWasmJoin"]+";\n#endif\n"+edited)
        row=[quote(x) for x in ("T:/"+path,"T:/"+path+".Z",raw)]
        rows.append("{"+",".join(row)+",NULL,"+str(len(raw))+",0,1,"+quote(edited)+"},")
    # Keep typed addresses intact during PrsFunCall's inference passes.
    # Folding a member displacement into a temporary global address would
    # save a pointer from the builder instead of a relocatable field access.
    path="Compiler/OptPass012.HC"
    assert path not in ports and path not in UNITS
    raw=Path("T",path).read_text("latin1")
    opt,=(f for f in items if f.path==path and f.name=="OptPass012")
    assert raw.count(opt.body)==1
    edited=raw.replace(opt.body,frontend.adapt(opt,opt.body))
    row=[quote(x) for x in ("T:/"+path,"T:/"+path+".Z",raw)]
    rows.append("{"+",".join(row)+",NULL,"+str(len(raw))+",0,1,"+quote(edited)+"},")
    # QSort2b in this one saved pass can bind directly to OptMVCompare.
    # The normal live include continues to consume the untouched unit.
    path="Compiler/OptPass3.HC"
    assert path not in ports and path not in UNITS
    raw=Path("T",path).read_text("latin1")
    row=[quote(x) for x in ("T:/"+path,"T:/"+path+".Z",raw)]
    rows.append("{"+",".join(row)+",NULL,"+str(len(raw))+",0,1,"+
                quote(compilerunits.optsort(raw))+"},")
    emit_file("criticalsource",rows)
    # A detached unit can depend on declarations and procedures in the
    # same directory. Retain actual includes in their ISO loader order,
    # without its Cd command, installer, help section or main application.
    rows=[]
    for loader,detached in (
        ("Adam/Gr/MakeGr.HC",{"GrInitB","GrScrn","GrBitMap","GrPrimatives","GrSpritePlot","SpriteEd"}),
        ("Apps/X-Caliber/Load.HC",{"X-Caliber"}),
        ("Apps/GrModels/Load.HC",{"Models"}),
        ("Apps/Budget/Load.HC",{"BgtAccts","BgtEntry","BgtTemplate","BgtFile","BgtMain"}),
        ("Apps/Span/Load.HC",{"Span.HH","SpanDerive","SpanBridge","SpanNew","SpanMain"}),
        ("Apps/Psalmody/Load.HC",{"PsalmodyDraw","PsalmodyFile","PsalmodyMain"}),
    ):
        make=Path("T",loader).read_text("latin1")
        prefix=make[make.index("#include"):]
        base=loader[:loader.rindex("/")+1]
        entries=list(re.finditer(r'(?m)^#include "([\w-]+(?:\.HH)?)"',prefix))
        for i,m in enumerate(entries):
            name=m[1]
            path=base+name+("" if name.endswith(".HH") else ".HC")
            original=Path("T",path).read_bytes().decode("latin1")
            row=[quote("T:/"+path),quote("T:/"+path+".Z"),quote(original),str(len(original)),
                 quote("T:/"+loader)]
            if name in detached:
                row.append(quote(prefix[:m.start()].replace('#include "', '#include "T:/'+base)))
                detached.remove(name)
            else:
                row.append("NULL")
            # Span.HH declares SpanTime and PlaceMass. Their bodies in
            # SpanMain depend on all intermediate units, so compile the
            # cycle in its original include order. Never launch Run.HC.
            if base=="Apps/Span/" and i+1<len(entries):
                row.append(quote("".join('#include "T:/'+base+e[1]+'"\n' for e in entries[i+1:])))
            else:
                row.append("NULL")
            rows.append("{"+",".join(row)+"},")
            if not detached: break
        assert not detached
    ttfunits.dependencies(rows,quote)
    emit_file("graphicsdeps",rows)
