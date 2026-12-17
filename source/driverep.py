"""DskATAId.HC over mounted browser volumes, without a controller probe.

CATARep.num is an ASCII drive letter (also accepted by VMPrtDsk).
Only type and num describe the mount. The original bus fields stay zero.
The two ATAIDDrvs outputs select a workspace and a source, respectively.
"""
FILE = "Kernel/BlkDev/DskATAId.HC"
REPORTS = {"ATARepEntry", "ATARepExitAllApplications", "ATARep",
           "ATARepFind", "ATAIDDrvs", "ATAMount", "MountIDEAuto"}


def adapt(f, s):
    if f.name == "ATAMount":
        # No port selectors are accepted. A retained volume is never
        # initialized again, because that path can format the RAM disk.
        # A new M: uses MountFile's complete, read-only image validation.
        create = s[s.index("    res=BlkDevNextFreeSlot("):s.index("    res->unit=")]
        add = s[s.index("    if (BlkDevAdd("):].replace(",,FALSE,FALSE",",,FALSE,TRUE")
        return (s[:s.index("  if (0<=")] + """  CDrv *dv;
  U8 *name;
  first_drv_let=ToUpper(first_drv_let);
  if(base0 || base1 || unit || (first_drv_let!='A' && first_drv_let!='M') ||
     type!=Let2BlkDevType(first_drv_let))return NULL;
  dv=Let2Drv(first_drv_let,FALSE);
  if(dv){
    if(!Bt(&dv->fs_type,FStf_DISABLE))return NULL;
    DrvEnable(first_drv_let,TRUE);
    if(PortReportDrive(first_drv_let)==dv){
      if(type==BDT_RAM){
        if(RedSeaValidate(first_drv_let))return dv->bd;
      }else if(ISOInit(dv,16*(DVD_BLK_SIZE/BLK_SIZE)))return dv->bd;
    }
    DrvEnable(first_drv_let,FALSE);
    return NULL;
  }
  if(type==BDT_ISO_FILE_READ){
    name=blkdev.dft_iso_filename;
    if(!name || !FileFind(name,,FUF_JUST_FILES))name=blkdev.dft_iso_c_filename;
    if(!name || !*name || StrLen(name)>=STR_LEN || StrFirstOcc(name,"*?;") ||
       !FileFind(name,,FUF_JUST_FILES) || MountFile(name)!=first_drv_let)return NULL;
    return Let2BlkDev(first_drv_let,FALSE);
  }
  if(type==BDT_RAM){
""" + create + """    if(!res)return NULL;
    res->max_blk=8192-1;
""" + add)
    if f.name == "MountIDEAuto":
        # ATAIDDrvs selects the live workspace and archive. Probe missing
        # roles only. A suspended A: may be resumed, but automatic discovery
        # must not allocate or format a new disk on the user's behalf.
        return ("{\n" + s[s.index("  I64 res=0;"):s.index("  if (ata_drv &&")]
                .replace(",*tmpha;", ";")
                + r'''  if(!ata_drv && blkdev.first_hd_drv_let=='A' && Let2Drv('A',FALSE) &&
     ATAMount(blkdev.first_hd_drv_let,BDT_RAM,0,0,0)){
    "Resumed A:\n";
    res++;
  }
  if((!atapi_drv || atapi_drv->type!=BDT_ISO_FILE_READ) &&
     blkdev.first_dvd_drv_let=='M' &&
     ATAMount(blkdev.first_dvd_drv_let,BDT_ISO_FILE_READ,0,0,0)){
    "Mounted M: read-only\n";
    res++;
  }
''' + s[s.index("  LinkedLstDel(head);"):])
    if f.name == "ATARepExitAllApplications":
        return r'''{
  "\nPress 'p' to list mounted RedSea volumes or 's' to skip.\n";
''' + s[s.index("  if (ToUpper"):]
    if f.name == "ATARepEntry":
        # The first selector is the letter. No port addresses, units or
        # hardware probes. Retain the ISO's hint count and list ownership.
        make = s[s.index("    if (_head)"):s.index("      tmpha->base0=")]
        make = make.replace("      tmpha->next", "      if(!tmpha){*num_hints-=1;return;}\n      tmpha->next")
        make = make.replace("tmpha->num=*num_hints;", "tmpha->num=base0;")
        return (s[:s.index("  base0&=")] + """  CDrv *dv=PortReportDrive(base0);
  if(!dv || base1 || unit || !num_hints)return;
""" + s[s.index("  CATARep *tmpha;"):s.index('    "\\n$$PURPLE$$')] + r'''    "%C: RedSea %d blocks, %d bytes ",base0,dv->size,dv->size*BLK_SIZE;
    if(dv->bd->flags&BDF_READ_ONLY)"read-only";
    else "writable";
    if(msg)" %s",msg;
    "\n";
''' + make + "    }\n  }\n}")
    if f.name == "ATARep":
        # just_ide controls a physical PCI search. Both modes enumerate
        # the same guest volumes. Keep per-device locking and the original
        # release mask, indexed by mounted drive letter.
        setup = s[:s.index("  I64 d1")] + """  I64 i,unlock_flags=0,num_hints=0;
  CDrv *dv;
""" + s[s.index("  if (_head)"):s.index("  for (i=0;i<BLKDEVS_NUM")]
        release = s[s.index("  '\\n\\n';"):]
        release = release.replace("BLKDEVS_NUM", "DRVS_NUM").replace(
            "      BlkDevUnlock(&blkdev.blkdevs[i]);",
            "      BlkDevUnlock(Let2BlkDev('A'+i,FALSE));")
        return setup + r"""  for(i=0;i<DRVS_NUM;i++){
    dv=PortReportDrive('A'+i);
    if(dv){
      BEqu(&unlock_flags,i,BlkDevLock(dv->bd));
      if(dv->bd->type==BDT_RAM)
        ATARepEntry('A'+i,0,0,"RAM",_head,&num_hints);
      else if(dv->bd->type==BDT_ISO_FILE_READ)
        ATARepEntry('A'+i,0,0,"archive",_head,&num_hints);
      else ATARepEntry('A'+i,0,0,"session",_head,&num_hints);
    }
  }
""" + release
    if f.name == "ATARepFind":
        # Bound malformed cycles in user-created lists.
        return s.replace("  while (haystack_head)", """  I64 left=DRVS_NUM;
  while (haystack_head && left-- > 0)""")
    if f.name == "ATAIDDrvs":
        # Re-check current mount identity when consuming a snapshot.
        # Never offer the live boot drive as an install destination.
        return (s[:s.index("  Bool was_silent")] + """  I64 left=DRVS_NUM;
  CDrv *dv;
""" + s[s.index("  bd=Let2BlkDev"):s.index("  Silent(was_silent);")] + """
  while (tmpha && left-- > 0) {
    dv=PortReportDrive(tmpha->num);
    if(dv && dv->bd->type==tmpha->type){
      if(!res && bd && bd==dv->bd)res=tmpha;
      if(!ata_drv && tmpha->type==BDT_RAM && DrvIsWritable(tmpha->num,FALSE))
        ata_drv=tmpha;
      if(!atapi_drv && tmpha->type==BDT_ISO_FILE_READ)atapi_drv=tmpha;
    }
""" + s[s.index("    tmpha=tmpha->next;"):].replace(
            "  if (_ata_drv)", "  if(!atapi_drv)atapi_drv=res;\n  if (_ata_drv)"))
    return s
