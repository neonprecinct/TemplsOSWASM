"""V5.03 OSInstall. One new, temporary RedSea volume. No changes to boot."""
from pathlib import Path
import re

FILE = "Misc/OSInstall.HC"


def unit(quote):
    source = Path("T",FILE).read_text("latin1")
    action = re.search(r"(?m)^OSInstall\(TRUE\);", source)[0]
    # RunFile compiles synchronous functions on a child stack. A wizard
    # needs the input continuation of the caller. Inline its entry call
    # only for an exact Once and an exact mounted installer, at use time.
    once = Path("T/Once.HC").read_text("latin1")
    run = 'RunFile("::/Misc/OSInstall",,TRUE);'
    assert once.count(run)==1
    answer = once.replace(run,
        'if(PortOriginal("::/Misc/OSInstall"))'+action+
        'else "Installer changed or missing. Check ::/Misc/OSInstall.HC\\n";')
    with Path("sysunits.inc").open("a") as out:
        for path,body,code in ((FILE,source,action),("Once.HC",once,answer)):
            fields = ("","","T:/"+path,"T:/"+path+".Z",body,code)
            out.write("{" + ",".join(map(quote,fields)) + f",{len(body)},0,0,1" + "},\n")
    with Path("ostests.inc").open("a") as out:
        out.write('{"::/Misc/OSInstall",'+quote(source)+f',{len(source)}'+'},\n')


# Both installer workflows can consume the mounted read-only image.
# Always stage to a new A: and restore the invoking task's directory.
COPY_IMAGE = r'''    if(!PortReportDrive('M') || FileFind("M:/0000Boot/0000Kernel.BIN.C") ||
       FileFind("M:/Compiler/Compiler.BIN"))return FALSE;
    old=DirCur;
    if(!old)return FALSE;
    bd=BlkDevNextFreeSlot(drv_let,BDT_RAM);
    if(!bd){Free(old);return FALSE;}
    bd->max_blk=131071;
    if(!BlkDevAdd(bd,I64_MIN,FALSE,TRUE)){Free(old);return FALSE;}
    if(PortRAMCopyPlan<=0){
      Unmount(drv_let);Free(old);return FALSE;
    }
    TOSCopyDrv('M',drv_let);
    ok=PortRAMCopyCheck;
    Cd(old);
    Free(old);
    if(!ok){Unmount(drv_let);return FALSE;}
    return TRUE;
'''


def adapt(f,s):
    if f.name=="VMPrtDsk":
        # The guest report number is a mounted drive letter. Run the
        # stock half-and-half preview directly on the requesting task.
        fractions=re.search(r'DskPrt\(,([0-9.,]+)\);',s)[1]
        return s[:s.index('    XTalkWait')]+(
            "    if(task!=Fs || ata_drv->num<'A' || ata_drv->num>'Z')return FALSE;\n"
            "    if(!DskPrt(ata_drv->num,"+fractions+"))return FALSE;\n"
        )+s[s.index('    return TRUE;'):]
    if f.name=="VMInstallDrv":
        # No boot sector, device selection or write outside this page.
        return r"""{
  CBlkDev *bd;
  CDrv *dv;
  U8 *old;
  Bool ok;
  if(task!=Fs || ToUpper(drv_let)!='A' || Let2Drv('A',FALSE) || ata_drv)return FALSE;
  drv_let='A';
  if(atapi_drv){
    dv=PortReportDrive(atapi_drv->num);
    if(!dv || dv->bd->type!=atapi_drv->type)return FALSE;
    if(atapi_drv->num=='M'){
""" + COPY_IMAGE + """    }
    if(atapi_drv->num!='T')return FALSE;
  }
  return """+s[s.index("InstallDrv("):s.index("  XTalkWait")]+"}"
    if f.name=="VMInstallWiz":
        # Reuse the mounted-volume reports and selection logic. Confirm
        # before taking a report so no lock or list survives an input wait.
        # Preview the source in this terminal. The destination is a new
        # RAM drive, never a partition of the source.
        report=s[s.index("  ATARep(FALSE,TRUE,&head);"):s.index("  if (VMPrtDsk(")]
        run=s[s.index("  if (VMPrtDsk("):s.index("    VMInstallDrv(task,'D'")]
        run=run.replace("if (VMPrtDsk(task,ata_drv))",
            "if (!ata_drv && atapi_drv && atapi_drv->num==source && VMPrtDsk(task,atapi_drv))")
        run=run.replace("VMInstallDrv(task,'C'", "ok=VMInstallDrv(task,'A'")
        release=s[s.index("  LinkedLstDel(head);"):s.index("  WinVert(task->win_top")]
        return (s[:s.index('  CTask *task;')+len('  CTask *task;\n')] + r"""  Bool ok=FALSE;
  U8 source='T';
  if(Let2Drv('A',FALSE)){"A: already mounted. No files changed.\n";return FALSE;}
  if(Let2Drv('M',FALSE))source='M';
  if(!PortReportDrive(source)){"Source %C: disabled or busy.\n",source;return FALSE;}
  "Temporary RedSea setup. No boot loader.\n"
  "Create A: from %C: (unmount or reload discards A:) ",source;
  if(!YorN)return FALSE;
  if(Let2Drv('A',FALSE))return FALSE;
  task=Fs;
""" + report + run + "  }\n" + release + r"""  if(!ok){"Could not install from %C: to A:\n",source;return FALSE;}
  if(!RedSeaValidate('A') || DskChk('A')){
    "Check failed. Inspect A: before use.\n";return FALSE;
  }
  "Verified A: from %C:. Use Cd(\x22A:/\x22); and Dir;\n",source;
  return TRUE;
}""")
    if f.name=="InstallDrv":
        # Resolve the four fixed ExePrint calls before AOT. Stage only
        # the CopyTree part here. The directory checks and two optional
        # compressed copies run on the new drive as guest HolyC.
        cp = r'ExePrint("CopyTree(\"::/\",\"%C:/\");",drv_let);'
        assert cp in s
        s=s.replace(cp, r'''CBlkDev *bd;
  if(ToUpper(drv_let)!='A' || Let2Drv('A',FALSE))return FALSE;
  drv_let='A';
  bd=BlkDevNextFreeSlot(drv_let,BDT_RAM);
  if(!bd)return FALSE;
  bd->max_blk=131071;
  if(!BlkDevAdd(bd,I64_MIN,FALSE,TRUE))return FALSE;
  if(!PortInstallTree(drv_let))goto fail;
  RedSeaInit(Let2Drv(drv_let));''')
        s=re.sub(r'ExePrint\("DirMk\(\\"%C:([^"]+)\\"\);",drv_let\);',
                 r'if(!IsDir("A:\1")&&!DirMk("A:\1"))goto fail;',s)
        assert s.count('!DirMk(')==3
        # CopySingle resolves expanded and packed source aliases. Copy's
        # wildcard lookup would miss an expanded source named with .Z.
        s=s.replace("  if (!FileFind(st))","  if(!st)goto fail;\n  if (!FileFind(st,,FUF_Z_OR_NOT_Z|FUF_JUST_FILES))")
        s=re.sub(r'    Copy\(([^;]+)\);',r'    if(!CopySingle(\1)){Free(st);goto fail;}',s)
        s=re.sub(r'  st=MStrPrint\("%C:([^"]+)\.Z",drv_let\);',
                 r'  if(IsDir("A:\1")||IsDir("A:\1.Z"))goto fail;\n  st=MStrPrint("%C:\1.Z",drv_let);',s)
        return s[:-1]+r'''  return TRUE;
fail:
  Unmount('A');
  "Install failed. Check free space, open files and Home defaults.\n";
  return FALSE;
}'''
    if f.name=="DoInstructions":
        # Display the browser instructions where the original selects
        # another terminal. Avoid opening a guide to PC partitioning.
        return (s.replace("  AutoComplete;",r'''  "\nRedSea setup for this browser session.\n"
  "A: is temporary. T: stays in place.\n"
  "Unmount or reload discards A:.\n";''')
          .replace('      XTalk(task,"Ed(\\"::/Doc/Install.DD.Z\\");\\n");',
                   r'''      DocPrint(task->put_doc,"\nBrowse with Cd(\x22A:/\x22); and Dir;\n"
               "Copy files to T: to keep them before saving the drive.\n");'''))
    if f.name=="RegularInstallWiz":
        # Fixed A: replaces the partition and filesystem selectors.
        # The alternate source is the mounted, validated data image.
        return r'''{
  I64 drv_let='A',use_image=FALSE;
  CBlkDev *bd;
  CDrv *mounted=Let2Drv('M',FALSE);
  U8 *old;
  Bool ok;
''' + s[s.index("  DrvRep;"):s.index("  do {",s.index("  DrvRep;"))] + r'''  if(mounted) {
    "Copy M: instead of T: ";
    use_image=YorN;
  }
  if(Let2Drv(drv_let,FALSE)){"A: already mounted\n";return FALSE;}
  if(use_image){
''' + COPY_IMAGE + r'''  }
  return '''+s[s.index('InstallDrv(drv_let);'):s.index('  XTalkWait(task,"BootHDIns')]+r'''}'''
    if f.name=="DoInstall":
        return r'''{
  I64 res=FALSE;
  if(Let2Drv('A',FALSE)){"A: already mounted. No files changed.\n";return FALSE;}
  DocBottom;
  "Create A: from T: or a mounted M:.\n"
  "Data only. No devices or boot loader.\n"
''' + s[s.index('	  "Continue Install Wizard '):s.index('      RegularInstallWiz();')] + r'''      res=RegularInstallWiz();
      if(res){
        if(!RedSeaValidate('A') || DskChk('A')){
          "Check failed. Inspect A: before use.\n";return FALSE;
        }
        "Verified A:. Use Cd(\x22A:/\x22); and Dir;\n";
      } else "Could not install to A:\n";
    }
''' + s[s.index('  return res;'):]
    return s
