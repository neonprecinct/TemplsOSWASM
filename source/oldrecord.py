"""V5.03 saved-sector operations on explicit, non-mounted guest data."""

FILE = "Adam/Opt/Boot/BootMHDIns.HC"
PORTABLE = ("BootMHDOldRead", "BootMHDOldWrite", "BootMHDZero", "BootMHDIns")
IMAGE = "A:/ScratchMBR.IMG.C"
BACKUP = "A:/0000Boot/OldMBR.BIN.C"

# No drive letter is registered. 'S' selects a one-block data file which
# the user must first create on A:. The ISO file APIs operate under A:'s
# existing lock. Disallow a future real S: binding, busy media, and the
# alternate compressed spelling. Never create a missing image with FOpen.
MEDIA = """  CDrv *ram=PortReportDrive('A');
  CFile *scratch;
  CDirEntry de;
  Bool unlock;
  if(!ram || !RedSeaValidate('A') || !DrvIsWritable('A',FALSE) ||
     (ram->owning_task && ram->owning_task!=Fs) ||
     Bt(&ram->locked_flags,DVlf_LOCKED)!=(ram->owning_task!=NULL))return;
"""


def existing(filename):
    return f'''  if(!FileFind("{filename}",&de,FUF_JUST_FILES))return;
  Free(de.full_name);
  if(de.size!=BLK_SIZE || de.attr!=RS_ATTR_CONTIGUOUS ||
     StrCmp(de.name,"{filename.split('/')[-1]}"))return;
'''


MENU = "A:/0000Boot/BootMenu.TXT"


def menu_preview(s):
    """Extract the ISO's menu builder, never the loader or sector updates."""
    head = s[:s.index("  try {")]
    head = head.replace("  CMasterBoot mbr;", "  I64 offsets[8];\n  U8 menu[512];")
    head += f'''  if(drv_let!='A' || !(dv=PortReportDrive(drv_let)) ||
     !DrvIsWritable(drv_let,FALSE) || !RedSeaValidate(drv_let) ||
     (dv->owning_task && dv->owning_task!=Fs) ||
     Bt(&dv->locked_flags,DVlf_LOCKED)!=(dv->owning_task!=NULL) ||
     (drv_lst && StrLen(drv_lst)>=STR_LEN) ||
     FileFind("{MENU}",,FUF_Z_OR_NOT_Z))return FALSE;
'''
    # Preserve the supplied list and default A-Z loop, the original
    # device comparison, order and numbering. An existing backup is
    # optional. Creating one is a separate explicit guest operation.
    setup = s[s.index("    if (drv_lst)"):s.index("      if (!FileFind(BOOT_DIR_OLDMBR_BIN_C")]
    setup = setup.replace("    dv=Fs->cur_dv;", "    if(Fs->cur_dv!=dv)return FALSE;")
    rows = s[s.index("      _q=BMHD2_BLK_ARRAY;"):s.index("      size=BMHD2_END")]
    rows = (rows.replace("BMHD2_BLK_ARRAY", "offsets")
            .replace("BMHD2_BOOT_MSG", "menu")
            .replace("BOOT_DIR_OLDMBR_BIN_C", f'"{BACKUP}"')
            .replace('StrPrint(menu_ptr,"', 'StrPrint(menu_ptr,"Menu preview only')
            .replace("Free(de.full_name);", """Free(de.full_name);
        if(de.attr!=RS_ATTR_CONTIGUOUS || de.size!=BLK_SIZE ||
           StrCmp(de.name,"OldMBR.BIN.C"))return FALSE;""")
            .replace("*_q++=Clus2Blk(dv,de.clus);", """*_q++=Clus2Blk(dv,de.clus);
        if(offsets[0]<=dv->root_clus || offsets[0]>=dv->drv_offset+dv->size)return FALSE;""")
            .replace("      ptr=buf;", f'''      else if(FileFind("{BACKUP}",,FUF_Z_OR_NOT_Z))return FALSE;
      ptr=buf;''')
            .replace("*_q=p1->drv_offset;", """if(j>=8)return FALSE;
          *_q=p1->drv_offset;"""))
    publish = f'''      size=StrLen(menu);
      if(!j || !size || FileFind("{MENU}",,FUF_Z_OR_NOT_Z))return FALSE;
      if(!IsDir("A:/0000Boot") && !DirMk("A:/0000Boot"))return FALSE;
      if(FileWrite("{MENU}",menu,size)){{
        "Saved menu preview {MENU}\\n";
        res=TRUE;
      }}
    }}
'''
    result = head + setup + rows + publish + s[s.rindex("  return res;"):]
    assert not any(word in result for word in ("BMHD", "ATAWrite", "ATARead", "BootMHDOldRead"))
    return result


def adapt(f, s):
    if f.path != FILE or f.name not in PORTABLE:
        return s
    if f.name == "BootMHDIns":
        return menu_preview(s)
    s = s.replace("BOOT_DIR_OLDMBR_BIN_C", f'"{BACKUP}"').replace("BOOT_DIR", '"A:/0000Boot"')
    s = s.replace("//Bypass partition bounds-checking", "")
    s = s.replace("BlkDevLock(bd);", "unlock=BlkDevLock(bd);")
    s = s.replace("BlkDevUnlock(bd);", "if(unlock)BlkDevUnlock(bd);")
    if f.name == "BootMHDOldRead":
        # Preserve ATAReadBlks for the existing T:/A: backup path.
        # Never replace an existing record, even when reading scratch.
        return (s.replace("CBlkDev *bd=Let2BlkDev(src_drv);", """CBlkDev *bd;
  if(src_drv=='S')bd=Let2BlkDev('A',FALSE);
  else bd=Let2BlkDev(src_drv,FALSE);""")
                .replace("  CMasterBoot mbr;", "  CMasterBoot mbr;\n" + MEDIA + f'''  Bool ok=FALSE;
  if(dst_drv!='A' || !bd || PortISOBound(bd) ||
     FileFind("{BACKUP}",,FUF_Z_OR_NOT_Z))return;
  if(src_drv=='S'){{
    if(Let2Drv('S',FALSE))return;
''' + existing(IMAGE) + """  }else if(!PortReportDrive(src_drv))return;""")
                .replace("    ATAReadBlks(bd,&mbr,0,1);", f'''    if(src_drv=='S'){{
      if(scratch=FOpen("{IMAGE}","r")){{
        if(FSize(scratch)==BLK_SIZE)ok=FBlkRead(scratch,&mbr,0,1);
        FClose(scratch);
      }}
    }}else ok=ATAReadBlks(bd,&mbr,0,1);''')
                .replace("    if(unlock)BlkDevUnlock(bd);", "    if(unlock)BlkDevUnlock(bd);if(!ok)return;"))
    # Retain the original FileRead / MemSet, lock, single-sector transfer,
    # unlock and Free. The transfer targets a CFile and cannot issue a raw
    # write to any drive. Block numbers are relative to that file.
    restore = f.name == "BootMHDOldWrite"
    check = "src_drv!='A' || " if restore else ""
    guard = f"""  if({check}dst_drv!='S' || Let2Drv('S',FALSE))return;
  CBlkDev *bd=Let2BlkDev('A',FALSE);
""" + MEDIA + existing(IMAGE)
    if restore:
        guard += existing(BACKUP)
    s = s.replace("  CBlkDev *bd=Let2BlkDev(dst_drv);", guard)
    ptr = "mbr" if restore else "&mbr"
    # Fail the build if a source change prevents complete replacement
    # of the hardware write with a file-relative operation.
    transfer = f"ATAWriteBlks(bd,{ptr},0,1);"
    assert s.count(transfer) == 1 and s.count("ATAWriteBlks(") == 1
    return s.replace(transfer,
                     f'''if(scratch=FOpen("{IMAGE}","wc+")){{
      if(FSize(scratch)==BLK_SIZE)FBlkWrite(scratch,{ptr},0,1);
      FClose(scratch);
    }}''')
