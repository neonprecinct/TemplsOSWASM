"""Retarget V5.03 installation media entry points to this task's Wasm projects.

The live browser kernel is already linked. These four units belong to the
optional installer. Keep source document definitions, sizes and menu data.
No firmware, sector code, execution of raw files or implicit restart.
"""
from pathlib import Path
import re

import isojobs
import oldrecord

ROOT="Adam/Opt/Boot/"


def prefix(raw,kind):
    # These are documentation substitutions in the ISO, never addresses
    # accepted by the launcher. Keep each original HolyC expression.
    head,asm=raw.split("asm {")
    assert asm.startswith("\nUSE16\n") and "DD_BOOT_HIGH_LOC_"+kind+'"' in head
    assert head.count("DefinePrint")==1+(kind=="DVD")
    return head.replace("MODULE_SIZE","BOOT_MODULE_SIZE_"+kind).replace("\\\n","")


def slots():
    # V5.03 sizes declared by the second stage, shared by both stages.
    source=Path("T",ROOT+"BootMHD2.HC").read_text("latin1")
    def count(name,width):
        return int(re.search(r"(?m)^BMHD2_"+name+r"::\s+DU"+width+r"\s+(\d+) DUP\(0\);",source)[1])
    return count("BLK_ARRAY","64"),count("BOOT_MSG","8")


def project(raw,dvd):
    kind="DVD" if dvd else "HD"
    tag="B"+kind
    entry=tag+("_START" if dvd else "_CODE")
    assert entry+"::" in raw
    assert re.search("(?m)^"+tag+r"_BLK_CNT::\s+DU16\s+0;",raw)
    # Load is the actual port of KLoad.HC. LDF_JUST_LOAD verifies every
    # byte against the task's recent Cmp result before yielding a handle.
    # The compiler output is checked, never called as part of the kernel.
    # Count the staged project's blocks, without reading a drive offset.
    blk="DVD_BLK_SIZE" if dvd else "BLK_SIZE"
    return prefix(raw,kind)+f'''I64 {tag}_BLK_CNT;
I64 {entry}()
{{
  CBinFile *img=NULL;
  I64 result;
  {tag}_BLK_CNT=0;
  if(!Let2Drv('A',FALSE) || Let2BlkDevType('A')!=BDT_RAM ||
     !RedSeaValidate('A'))return 0;
  try {{
    img=Load("A:/Compiler/Compiler.WASM",LDF_JUST_LOAD);
    if(!img)return 0;
    Free(img);
    img=Load("A:{isojobs.staged_output(dvd)}",LDF_JUST_LOAD);
  }} catch {{
    Fs->catch_except=TRUE;
    "Unverified staged Wasm project.\\n";
    return 0;
  }}
  if(!img)return 0;
  {tag}_BLK_CNT=(img->file_size+{blk}-1)/{blk};
  result=Call(img->org);
  Free(img);
  return result;
}}
'''


def selector(raw):
    # The installer's BootMenu.TXT is the only available list. Decode
    # the whole grammar before asking for a key. Zero slots, including
    # the old sector backup, do not have a callable target on the page.
    count,size=slots()
    assert count==8 and size==256
    return prefix(raw,"MHD2")+r'''U8 BMHD2_START(U8 *menu,I64 size,I64 choice=0)
{
  U8 *title="Menu preview only\n\r\n\rTempleOS Boot Loader\n\r\n\r";
  U8 *old="0. Old Boot Record\n\r",*tail="\n\rSelection:",*p;
  I64 drives[SLOTS],i=0,key;
  Bool active=FALSE;
  if(!menu || size<=0 || size>CAPACITY || StrLen(menu)!=size ||
     StrMatch(title,menu)!=menu)return 0;
  MemSet(drives,0,sizeof(drives));
  p=menu+StrLen(title);
  if(StrMatch(old,p)==p){
    p+=StrLen(old);
    i++;
  }
  while(i<SLOTS && *p=='0'+i){
    if(StrMatch(". Drive A\n\r",p+1)!=p+1)return 0;
    drives[i++]='A';
    active=TRUE;
    p+=1+StrLen(". Drive A\n\r");
  }
  if(!active || StrCmp(p,tail))return 0;
  while(TRUE){
    if(choice)key=choice;
    else {
      if(!drives[0])"Old Boot Record is data only.\n";
      "%s",menu+StrLen("Menu preview only");
      key=GetChar;
      if(key==CH_ESC || key==CH_SHIFT_ESC)return 0;
    }
    if(key>='0' && key<'0'+SLOTS && drives[key-'0'])
      return drives[key-'0'];
    if(choice)return 0;
  }
}
'''.replace("SLOTS",str(count)).replace("CAPACITY",str(size))


def master(raw):
    assert "BMHD_START::" in raw and "BMHD2_START" in raw
    assert re.search(r"(?m)^BMHD_BLK_CNT::\s+DU16\s+0;",raw)
    _,size=slots()
    # Supply the original two target units via the boot volume. Keep
    # the text alive only while selecting, not during the project call.
    return prefix(raw,"MHD")+f'''#include "::/{ROOT}BootHD"
#include "::/{ROOT}BootMHD2"
I64 BMHD_BLK_CNT;
I64 BMHD_START(I64 choice=0)
{{
  CDirEntry de;
  I64 n=0,drive=0;
  U8 *menu;
  BMHD_BLK_CNT=0;
  if(!Let2Drv('A',FALSE) || Let2BlkDevType('A')!=BDT_RAM ||
     !RedSeaValidate('A') || !FileFind("{oldrecord.MENU}",&de,FUF_JUST_FILES))return 0;
  Free(de.full_name);
  if(de.size<=0 || de.size>{size} || StrCmp(de.name,"BootMenu.TXT"))return 0;
  menu=FileRead("{oldrecord.MENU}",&n);
  if(menu && n==de.size){{
    BMHD_BLK_CNT=(n+BLK_SIZE-1)/BLK_SIZE;
    drive=BMHD2_START(menu,n,choice);
  }}
  Free(menu);
  if(drive=='A')return BHD_CODE;
  return 0;
}}
'''


def register(ports):
    ports[ROOT+"BootDVD.HC"]=lambda raw:project(raw,True)
    ports[ROOT+"BootHD.HC"]=lambda raw:project(raw,False)
    ports[ROOT+"BootMHD.HC"]=master
    ports[ROOT+"BootMHD2.HC"]=selector
