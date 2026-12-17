"""V5.03 source and data distribution builders without boot staging."""

from pathlib import Path
import re
import debugdistro

import setupjobs

PERSONAL = "Misc/DoDistro.HC"
TOS = "Demo/AcctExample/TOS/TOSDistro.HC"
PROFILES = ("Std", "Lite", "Staff", "Dbg")
PREP = {kind+"DistroPrep" for kind in PROFILES} | {"DbgDistroFilePrep"}


def public(f):
    if f.path == debugdistro.CFG and f.name in ("TOSInit","TOSDbgDistro1","TOSDbgDistro2"):
        return True
    if f.path == setupjobs.FILE:
        return f.name in ("InstallDrv","VMPrtDsk","VMInstallDrv","VMInstallWiz","RegularInstallWiz","DoInstructions","DoInstall","OSInstall")
    return f.path == TOS and (
        f.name in {"TOSBootHDIns","TOSCopyDrv","TOSPmtAndCopyDrv","TOSRegen","TOSPreRegen","UpdateLineCnts"} or
        f.name in {"Make"+k+"Distro" for k in PROFILES}
    )


def units(scopes,quote):
    setupjobs.unit(quote)
    # Only the original mounted utility can select the AOT implementation.
    source = Path("T", PERSONAL).read_text("latin1")
    action = re.search(r"(?m)^MakeMyISO\(.*?\);", source)[0]
    fields = ("", "", "T:/"+PERSONAL, "T:/"+PERSONAL+".Z", source, action)
    with Path("sysunits.inc").open("a") as out:
        out.write("{" + ",".join(map(quote,fields))
                  + f",{len(source)},{scopes[PERSONAL]},0,1" + "},\n")


def prep(f,s):
    # Lower the directory operations into a private list. Neither the
    # working directory nor /Home and /Tmp on T: are ever removed here.
    # The temporary B: filesystem is represented by a caller-owned image.
    if f.path == PERSONAL:
        boot = Path("T/Adam/Opt/Boot/BootDVDIns.HC").read_text("latin1")
        path = re.search(r'(?m)^#define BOOT_DIR\s+"(.*?)"',boot)[1]
        dirs = re.findall(r'(?m)^  CopyTree\("([^"]+)"',s.replace("BOOT_DIR,",'"'+path+'",'))
        assert len(dirs)==10 and '  Copy("/*","/Distro");' in s
        return stage(dirs+["/Tmp"],["/Tmp"],[])
    assert 'CopyTree("C:/",TOS_DISTRO_DIR "/");' in s
    # A .Z suffix on a deletion applies to both ISO and expanded names.
    removed = re.findall(r'(?m)^  Del(?:Tree)?\(TOS_DISTRO_DIR "([^"]+)"\);',s)
    empty = ["/Tmp"] + re.findall(r'(?m)^  DirMk\(TOS_DISTRO_DIR "([^"]+)"\);',s)
    assert removed
    return stage([],empty,[name for name in removed if name not in empty])


def stage(roots,empty,removed):
    return 'PortDistroImage(' + ','.join('"'+ ';'.join(items)+'"' for items in (roots,empty,removed))+')'


# Commit only a complete image and never overwrite an existing file.
WRITE = r"""
  if(!image){"Unable to stage distribution\n";Free(out_iso_filename);return;}
  RedSeaISO9660(image,'T');
  I64 size=MSize(image);
  if(!PortDistroValidate(image) || !FileWrite(out_iso_filename,image,size,0,RS_ATTR_CONTIGUOUS)){
    "Distribution write failed: %s\n",out_iso_filename;
    Free(image);Free(out_iso_filename);return;
  }
  Free(image);
  "RedSea data archive: %s (%d bytes)\n",out_iso_filename,size;
  Free(out_iso_filename);
"""
CHECK = r"""
  if(!out_iso_filename || *out_iso_filename!='T' || StrLen(out_iso_filename)>=STR_LEN ||
     StrFirstOcc(out_iso_filename,"*?;") || FileFind(out_iso_filename,,FUF_Z_OR_NOT_Z)){
    "Choose a new file on T:\n";
    Free(out_iso_filename);return;
  }
"""


def adapt(f,s):
    if f.path == debugdistro.CFG and f.name == "TOSInit":
        return debugdistro.config(s).replace("{","{\n  TOSDbgDistro2;",1)
    if f.path == debugdistro.CFG and f.name in ("TOSDbgDistro1","TOSDbgDistro2"):
        return debugdistro.placement(f,s)
    if f.path==setupjobs.FILE:
        return setupjobs.adapt(f,s)
    if f.path == "Adam/Opt/Utils/TOS.HC" and f.name in ("TOSStdIns","TOSStaffIns"):
        return install_home(s)
    if f.path == "Adam/ABlkDev/DskPrt.HC" and f.name == "DskPrt":
        return drive_plan(s)
    if f.path == PERSONAL and f.name == "MakeMyISO":
        a=s.index("  U8 *out_iso_filename")
        b=s.index('  DelTree("/Distro");')
        return "{\n" + s[a:b].replace("    return;", "    Free(out_iso_filename);return;") + CHECK + (
            "  U8 *image="+prep(f,s)+";\n"+WRITE+"}")
    if f.path != TOS:
        return s
    if f.name == "TOSBootHDIns":
        # TOS_CFG answers questions about the physical controller and
        # BIOS. The scratch drive is already configured. Resolve the
        # account's live master list only after successful staging. The
        # browser TOSInit declares an empty list by default.
        return (s.replace("  In(TOS_CFG);", """  if(drv_let!='A' || !PortReportDrive(drv_let) ||
     FileFind("A:/Kernel.WASM"))return;
  if(!Define("TOS_MASTER_BOOT_DRVS"))TOSInit;""")
                .replace("  if (StrOcc(TOS_MASTER_BOOT_DRVS,drv_let))",
                         """  U8 *masters=Define("TOS_MASTER_BOOT_DRVS");
  if (masters && FileFind("A:/Kernel.WASM",,FUF_JUST_FILES) &&
      StrOcc(masters,drv_let))"""))
    if f.name == "TOSPreRegen":
        return preregen(s)
    if f.name == "TOSRegen":
        # The page is already running the compiled tools. Invoke the
        # original Once action now, without modifying startup scripts.
        action=re.search(r'Once\("([^"]+)"\);',s)[1]
        return "{"+action+"}"
    if f.name == "TOSRegen2":
        return regenerate(s)
    if f.name == "TOSProgress":
        return s.replace("  progress4_max=9+", "  if(!progress4_max)progress4_max=9+")
    if f.name == "UpdateLineCnts":
        return count_lines(s)
    if f.name == "UpdateISODocDefines":
        s=s.replace("D:/Downloads/TOS_Distro.ISO", "T:/Tmp/TOS_Distro.ISO.C")
        s=re.sub(r'\$TX,"([^"]+)",D="DD_OS_NAME_VERSION"\$',r"\1",s)
        return s.replace("Download ","").replace("Standard Distro","Standard data archive")
    if f.name == "TOSPmtAndCopyDrv":
        return s
    if f.name == "TOSCopyDrv":
        # Only a checked M: data archive can seed the disposable A:.
        # Keep the original prompt, RedSea format, tree copy and drive
        # selection. There is no partition, boot installer or reboot.
        return (
            s[:s.index("  if (dst=='D')")]
            + r"""  if(src!='M'||dst!='A'){
    "Use M: as source and empty A: as destination\n";return;
  }
  I64 planned=PortRAMCopyPlan;
  if(!planned){"Mount M: and an empty, idle A: first\n";return;}
  if(planned<0){"Archive empty or too large for A:\n";return;}
"""
            + s[s.index("    Fmt(dst,,FALSE,FSt_REDSEA);"):s.index("  CopyTree(")]
            + r"""  if(CopyTree(buf_s,buf_d)!=planned||!PortRAMCopyCheck){
    "Copy incomplete. Check A: before use.\n";return;
  }
"""
            + s[s.index("  DocClear;"):s.index("  TOSBootHDIns(")]
            + r"""  "Verified %d entries from M: on disposable A:\n",planned;
}"""
        )
    if f.name == "DbgDistroFilePrep":
        return debugdistro.subset(s)
    if f.name == "DbgDistroPrep":
        return debugdistro.outer(s,prep(f,s))
    if f.name in PREP:
        return "{\n  return "+prep(f,s)+";\n}"
    if not public(f):
        return s
    # The original TOSRegen2 moves a shared TOS_ISO_NAME into separate
    # download filenames. Write directly to distinct T:/Tmp names.
    kind = f.name[4:-6]
    filename = "Distro" if kind=="Std" else kind
    start=s.index("  DefinePrint(")
    info=s[start:s.index("  Drv('C');",start)]
    info=re.sub(r'\$TX,"([^"]+)",D="DD_OS_NAME_VERSION"\$',r"\1",info)
    info=info.replace("TOS_ISO_NAME", "out_iso_filename").replace("Download ","")
    info=info.replace("Standard Distro",kind+" data archive").replace("T.S. Company Internal Distro","Staff data archive")
    info=info.replace("Debug Distro","Debug source archive")
    call=re.search(r"(?m)^  (\w+DistroPrep);",s)[1]
    code = WRITE.replace("  Free(out_iso_filename);\n",info+"  Free(out_iso_filename);\n")
    return '{\n  U8 *out_iso_filename=StrNew("T:/Tmp/TOS_'+filename+'.ISO.C");\n' + CHECK + (
        "  U8 *image="+call+";\n"+code+"}")


def drive_plan(s):
    # DskPrt can compute and display a queue of candidate sizes for a
    # virtual disk. Do not run the MBR writer, remount, or format pass.
    declarations = s[s.index("  CBlkDev *bd;"):s.index('  "This command')]
    declarations = declarations.replace("  CMasterBoot mbr;\n", "")
    declarations = declarations.replace("ext_base,drv_let2,pri_cnt=0,i,start_offset,offset,",
                                        "free_bytes,drv_let2,pri_cnt=0,i,")
    setup = s[s.index("  total=bd->max_blk+1;"):s.index("    do {")]
    setup = setup.replace("  QueInit", r'''  free_bytes=DrvUnused(drv_let);
  "Drive report %C: %d blocks of %d bytes\n",drv_let,total,BLK_SIZE;
  "Volume %d bytes, used %d, free %d\n",
      dv->size*BLK_SIZE,dv->size*BLK_SIZE-free_bytes,free_bytes;
  if(!argc)return total;
  "Read-only partition preview. No drive changes.\n";
  for(i=0;i<argc;i++){
    fraction=argv[i](F64);
    if(!(fraction>0.0 && fraction<=1.0 && fraction*total>=1.0)){
      "Use positive fractions of the disk size.\n";return 0;
    }
  }
  QueInit''')
    setup = setup.replace("while (FloorU64", "while (cur_arg<argc && drv_let2<='Z' && FloorU64")
    sizing = s[s.index("      tmppp->pri=FALSE;"):s.index("      else\n\ttmppp->size=CeilU64")]
    sizing = sizing.replace("if (argc>cur_arg || YorN)", "if (argc>cur_arg)")
    queue = s[s.index("    QueIns("):s.index('  "\\n\\n!!!')]
    report = s[s.index("  tmppp=head.next;"):s.index("  if (!argc && !AreYouSure)")]
    return ("{\n" + declarations + r'''  CDrv *dv=Let2Drv(drv_let,FALSE);
  F64 fraction;
  if(!dv)return 0;
  drv_let=Drv2Let(dv);
  bd=Let2BlkDev(drv_let,FALSE);
  if(!bd || dv->bd!=bd || dv->fs_type!=FSt_REDSEA ||
      dv->size<=0 || dv->size>131072 || dv->drv_offset<0 || dv->drv_offset>131072 ||
      bd->max_blk!=dv->drv_offset+dv->size-1)return 0;
''' + setup + """    if(!tmppp){total=0;goto pd_done;}
""" + sizing + """    if(tmppp->size<ROUND_DRV_TO || tmppp->size>remaining){
      Free(tmppp);total=0;goto pd_done;
    }
""" + queue + report + r'''  if(cur_arg<argc)"Unallocated requests: %d\n",argc-cur_arg;
  "Unplanned blocks: %d\n",remaining+total%ROUND_DRV_TO;
''' + s[s.index("    pd_done:"):])


def regenerate(s):
    # A default 64 MiB T: has room for Standard and Lite, but not also
    # Staff. Require a deliberate choice before including private Home
    # files or supplementals. Keep the stock order and mapped filenames.
    source = Path("T", TOS).read_text("latin1")
    switches = dict(re.findall(r"(?m)^#define (MAKE_\w+)\s+(\d+)", source))
    assert switches == {"MAKE_LITE": "1", "MAKE_DBG": "0", "MAKE_STAFF": "1"}
    jobs = []
    for step, action, out in re.findall(
        r'  TOSProgress\("(Make [^"]+ Distro ISO)"\);\s+'
        r'(Make\w+Distro);\s+DocClear;\s+Move\(TOS_ISO_NAME,"D:/Downloads/([^"]+)"\);', s
    ):
        kind = action[4:-6]
        if kind != "Std" and switches["MAKE_"+kind.upper()] != "1":
            continue
        when = {"Std": "ch=='S'||ch=='B'", "Lite": "ch=='L'||ch=='B'", "Staff": "ch=='H'"}[kind]
        jobs.append((when, step, action+";", "T:/Tmp/"+out+".C"))
    assert len(jobs)==3
    for step, out, src in re.findall(
        r'  TOSProgress\("(Make Supplemental\d ISO)"\);\s+'
        r'RedSeaISO\("D:/Downloads/([^"]+)","C:([^"]+)"\);', s
    ):
        when = f'ch==\'U\' && IsDir("T:{src}")'
        action = f'RedSeaISO("T:/Tmp/{out}","T:{src}");'
        jobs.append((when, step, action, "T:/Tmp/"+out+".ISO.C"))
    assert len(jobs)==6
    checks, run = [], []
    for i, (when, step, action, path) in enumerate(jobs):
        checks.append(f'''  if({when}){{
    if(FileFind("{path}",,FUF_Z_OR_NOT_Z)){{
      "Already present: {path}\\n";return;
    }}
    selected|=1<<{i};steps++;
  }}''')
        run.append(f'''  if(selected&(1<<{i})){{
    TOSProgress("{step}");
    Yield;
    {action}
    bytes=PortDistroFile("{path}");
    if(!bytes){{"Build or verification failed: {path}\\n";goto regen_exit;}}
    "Verified {path} (%d bytes)\\n",bytes;
    written+=bytes;count++;
  }}''')
    start = s[s.index("  SettingsPush;"):s.index("  RegExe(")]
    first = s[s.index('  TOSProgress("DskChk All");'):s.index('  TOSProgress("Update Line Cnts");')]
    first = first.replace("  AutoComplete;\n  WinBorder;\n  WinMax;", "  Yield;")
    first += s[s.index('  TOSProgress("Update Line Cnts");'):s.index('  TOSProgress("Copy C to D");')].replace(
        "  UpdateLineCnts;", "  Yield;\n  UpdateLineCnts;")
    last = s[s.rindex('  TOSProgress("DskChk All");'):s.index('  "F2(')]
    last = last.replace("  Drv('C');","  Yield;").replace("  SettingsPop;","regen_exit:\n  SettingsPop;")
    return r'''{
  I64 ch,selected=0,steps=0,bytes,count=0,written=0;
  "Build RedSea data images in T:/Tmp\n"
  "S Standard  L Lite  B Both  H Staff (includes Home)\n"
  "U Home/Sup1-3 archives  Esc cancel\n";
  ch=ToUpper(GetChar(,FALSE));
  if(ch==CH_ESC)return;
''' + "\n".join(checks) + r'''
  if(!selected){"No matching source directories or profile.\n";return;}
''' + start + "  progress4_max=steps+3;\n" + first + "\n".join(run) + """
  if(selected&1)UpdateISODocDefines;
""" + last + r'''  "Verified images: %d (%d bytes)\n",count,written;
''' + s[s.index('  "Elapsed Time'):].replace('ProgressBarsRst("TempleOS/TOSRegen")', 'ProgressBarsRst')


def count_lines(s):
    # Compute the same four totals without moving Home or editing the
    # master ADefine source. Use the counting half of LineRep: printing a
    # document tree for every file would bury the build summary.
    src = Path("T/Adam/Opt/Utils/LineRep.HC").read_text("latin1")
    scan = src[src.index("  ScanFlags("):src.index("    DocPrint(doc,", src.index("  ScanFlags("))]
    calls = re.findall(r'LineRep\("C:([^"]+)"(?:,("[^"]*"))?\)',s)
    assert len(calls)==4
    text = "{\n  I64 fuf_flags,res=0; CDirEntry *tmpde1;\n"
    for path, flags in calls:
        body=scan.replace("files_find_mask", '"T:'+path+'"')
        body=body.replace(",fu_flags);", ","+(flags or "NULL")+");")
        text += "  fuf_flags=0;\n" + body.replace("res=LineRep1", "res+=LineRep1")
        text += "    DirTreeDel(tmpde1);\n  }\n"
    return text + s[s.index('  DefinePrint("DD_TEMPLEOS_LOC"'):]


def install_home(s):
    # Adam/Opt/Utils/TOS.HC completes Home after the main installation.
    # Export just that tree on A:, with the ISO read slot standing in for
    # HostChgDsk. Do not replace ~/ on T:, run Once, or modify registration.
    main = re.search(r"from (TOS_[a-zA-Z]+\.ISO)",s)[1]
    standard = 'if (FileFind("/Demo/AcctExample"))' in s
    home = "M:/Demo/AcctExample" if standard else "M:/Home"
    jobs = [(main+".C",home,"A:/Home")]
    for image,target in re.findall(
        r'HostChgDsk\("/home/tad/Downloads/([^"]+)"\)\)\s+CopyTree\("T:/","~([^"]+)"\);', s
    ):
        jobs.append((image,"M:/","A:/Home"+target))
    assert len(jobs)==4
    # First check the combined size, all packed input streams, names and
    # directory capacities. Do not yield between planning and copying.
    select,plan,copy=[],[],[]
    for i,(name,src,dst) in enumerate(jobs):
        path="T:/Tmp/"+name
        if i:
            select.append(f'  if(FileFind("{path}"))extra|=1<<{i-1};')
        when = f'if(extra & (1<<{i-1}))' if i else ""
        cmd = f'CopyTree("{src}","{dst}")'
        if standard and not i:
            cmd = re.search(r'CopyTree\("::/Demo/AcctExample","~"\)',s)[0]
            cmd = cmd.replace("::/","M:/").replace('"~"','"A:/Home"')
        begin = f'''  {when}{{
    if(MountFile("{path}")!='M'){{
      "Missing or invalid: {path}\\n";goto leave;
    }}
'''
        plan.append(begin + f'''    blocks=PortRAMCopyPlan("{src}","{dst}",{"0" if i else "extra"});
    Unmount('M');
    if(!blocks){{"A: must be empty and idle\\n";goto leave;}}
    if(blocks<0){{"Cannot stage {src} from {name}\\n";goto leave;}}
    needed+=blocks;
  }}''')
        copy.append(begin + f'''    copied={cmd};
    if(!copied || !PortRAMCopyCheck("{src}","{dst}")){{
      Unmount('M');"Copy incomplete. Check A: before use.\\n";goto leave;
    }}
    Unmount('M');
    "Verified {dst} from {name}\\n";
  }}''')
    return (s[:s.index("  AutoComplete;")] + r'''  I64 extra=0,needed=0,blocks,copied;
  if(!Let2Drv('A',FALSE) || Let2Drv('M',FALSE)){
    "Mount an empty A: and unmount M: first\n";goto leave;
  }
''' + f'  "Export Home from T:/Tmp/{main}.C to A:/Home\\n";\n'
        + r'''  "Include any TOS_Supplemental1-3.ISO.C in T:/Tmp. No startup changes.\n"
  "Copy data";
  if(!YorN)goto leave;
  if(Let2Drv('M',FALSE)){"M: in use\n";goto leave;}
''' + "\n".join(select+plan) + r'''
  if(needed>DrvUnused('A')/BLK_SIZE){"Not enough space on A:\n";goto leave;}
''' + "\n".join(copy) + r'''
  "Home export complete. Use Cd(\x22A:/Home\x22); and Dir;\n";
leave:
''' + s[s.index("  SettingsPop;"):])


def preregen(s):
    """Use the V5.03 copy list, rebased from D: and C: to M: and A:.
    Only an empty A: qualifies. Never run DelTree against working data.
    """
    registry=Path("T/Demo/AcctExample/Registry.HC").read_text("latin1")
    initials=re.search(r'#define INS_REG_PERSONAL_INITIALS "([A-Za-z0-9]+)"',registry)[1]
    s=s.replace('" INS_REG_PERSONAL_INITIALS "',initials).replace('" INS_REG_PERSONAL_INITIALS)',initials+'")')
    jobs=re.findall(r'(Copy(?:Tree)?)\("D:([^"]+)",\s*"C:([^"]+)"\);',s)
    assert [op for op,_,_ in jobs]==["Copy","CopyTree","Copy","CopyTree"],jobs
    # Plan before creating even the parent directories. All four groups
    # are optional on the public CD. Private source files aren't supplied.
    plan,copy,parents=[],[],{}
    for index,(op,inp,out) in enumerate(jobs):
        src='"M:'+inp+'"'
        dst='"A:'+out+'"'
        n="blocks"+str(index)
        parent=out.rsplit("/",1)[0]
        while parent:
            parents.setdefault(parent,[]).append(n)
            parent=parent.rsplit("/",1)[0]
        if op=="CopyTree":
            check=f"PortRAMCopyCheck({src},{dst})"
            size=f"0;\n  if(IsDir({src})){n}=PortRAMCopyPlan({src},{dst})"
            create=""
        else:
            check=f"PortRAMCopyFiles({src},{dst},TRUE)>0"
            size=f"PortRAMCopyFiles({src},{dst})"
            create=f"!DirMk({dst}) || "
        plan.append(f"  I64 {n}={size};\n  if({n}<0)goto unavailable;\n  needed+={n};")
        copy.append(f'''  if({n}){{
    if({create}!{op}({src},{dst}) || !({check}))goto incomplete;
    "Verified A:{out}\\n";
  }}''')
    reserve,create=[],[]
    for parent in sorted(parents,key=len):
        condition='||'.join(parents[parent])
        reserve.append(f'  if({condition})needed+=8;')
        create.append(f'  if(({condition})&&!DirMk("A:{parent}"))goto incomplete;')
    return ('''{
  I64 needed=0;
  if(!Let2Drv('M',FALSE)||!Let2Drv('A',FALSE))goto unavailable;
'''+"\n".join(plan+reserve)+r'''
  if(!needed){"No matching supplemental files on M:\n";return;}
  if(needed>DrvUnused('A')/BLK_SIZE){"Not enough space on A:\n";return;}
'''+"\n".join(create+copy)+r'''
  "Supplemental copy complete\n";return;
unavailable:
  "Use mounted supplemental data on M: and an empty, idle A:\n";return;
incomplete:
  "Copy incomplete. Check A: before use.\n";
}''')
