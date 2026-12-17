"""AOT lowering for V5.03 RedSea on the browser's writable T:, disposable A: and read-only M: volumes."""


import ramjobs
import sectorjobs
import driverep
import opticaljobs


def adapt(f, s):
    if f.path==opticaljobs.PROBE and f.name in opticaljobs.DISCOVERY:
        return opticaljobs.discover(f,s)
    if f.path == "Kernel/BlkDev/DskCDDVD.HC" and f.name == "ISOInit":
        return opticaljobs.init(s)
    if f.path == opticaljobs.FILE and f.name in ("ATAReadBlks","ATAWriteBlks"):
        return sectorjobs.direct(f,s)
    if f.path == opticaljobs.FILE and f.name in opticaljobs.TRANSFERS:
        return opticaljobs.adapt(f,s)
    if f.path == driverep.FILE:
        return driverep.adapt(f,s)
    s = ramjobs.adapt(f, s)
    if f.path == "Kernel/BlkDev/DskCFile.HC" and f.name == "FSetClus":
        return s.replace(
            "  CDrv *dv=f->dv;",
            "  if(!PortFileCache(f,c,blk))return 0; CDrv *dv=f->dv;",
        ).replace(
            "      ClusBlkWrite(dv,f->clus_buf,f->clus,i);",
            "      if(ClusBlkWrite(dv,f->clus_buf,f->clus,i))return 0;",
        )
    if f.path == "Adam/ABlkDev/Mount.HC" and f.name == "MountFile":
        # One read-only slot, the first of the original M:..P: range.
        # No boot descriptor. The RedSea header follows ISO sectors 16..18.
        # A browser upload has no entry on T: or A:. Only a synchronous
        # Wasm call with staged bytes may omit the outer filename.
        s = s.replace("  U8 *filename2=", """  if((!filename && !PortISOInput()) || Let2Drv('M',FALSE) || DrvNextFreeLet('M')!='M')return 0;
  U8 *filename2=NULL,*filename3=NULL;
  if(filename){
    filename2=""").replace(",*filename3=FileNameAbs", ";filename3=FileNameAbs")
        s = s.replace("  CDrv *dv=", """    if(!filename3 || (*filename3!='T' && *filename3!='A')){Free(filename3);Free(filename2);return 0;}
  }
  CDrv *dv=""")
        s = s.replace("  bd->file_dsk_name=AStrNew(filename3);",
                      """  if(filename3)bd->file_dsk_name=AStrNew(filename3);
  else bd->file_dsk_name=AStrNew("Browser upload");""")
        return s.replace(
            "19<<2+(DVD_BLK_SIZE*2+DVD_BOOT_LOADER_SIZE)/BLK_SIZE", "19<<2"
        ).replace(
            "  BlkDevAdd(bd,,TRUE,TRUE);", """  I64 added=0;
  bd->max_blk=PortISOPin(bd,filename3);
  if(bd->max_blk)added=BlkDevAdd(bd,,TRUE,TRUE);"""
        ).replace(
            "  return dv->drv_let;",
            """  if(!added){
    PortISODrop(bd);
    Free(bd->file_dsk_name);
    MemSet(bd,0,sizeof(CBlkDev));
    MemSet(dv,0,sizeof(CDrv));
    return 0;
  }
  return dv->drv_let;""",
        )
    if f.path == "Adam/ABlkDev/Mount.HC" and f.name == "Unmount":
        return s.replace("  BlkDevDel", "  if((Let2Let(drv_let)=='M'||Let2Let(drv_let)=='A') && Let2Drv(drv_let,FALSE))BlkDevDel")
    if f.path == "Kernel/BlkDev/DskBlkDev.HC" and f.name == "BlkDevDel":
        # Keep the page's T: volume and refuse to invalidate live handles.
        return s.replace("  DrvBlkDevDel(bd);", """  if(PortRAMBound(bd)){
    if(!PortRAMDrop(bd)){"Drive in use\\n";return;}
  }else{
    if(!PortISOBound(bd))return;
    if(!PortISODrop(bd)){"Drive in use\\n";return;}
  blkdev.dvd_boot_is_good=FALSE;
  }
  DrvBlkDevDel(bd);""")
    if f.path == "Kernel/BlkDev/DskAddDev.HC":
        if f.name == "DrvEnable":
            return s.replace("if (dv=Let2Drv(drv_let,FALSE))",
                             "if ((dv=Let2Drv(drv_let,FALSE)) && PortDriveEnable(dv,val))")
        if f.name == "BlkDevsInitAll":
            # The two tables have fixed slots in the guest world. Replace
            # the #exe configuration by our one mounted memory volume.
            return (
                s[: s.index("  blkdev.blkdevs=CAlloc")]
                + "  bd=PortBoot(8);if(!bd)return;\n"
                + s[s.index("  for (i=0;i<DRVS_NUM;") : s.index("  #exe")]
                + "  BlkDevAdd(bd,I64_MIN,FALSE,TRUE);\n}"
            )
        if f.name == "BlkDevAdd":
            # Only the boot volume, a pinned archive, or an idle RAM slot.
            return (
                "{\n  I64 res=0,num=0; CDrv *dv;\n"
                + "  if(!bd||!make_free||(!PortISOBound(bd)&&bd!=PortBoot(8)&&!PortRAMBind(bd)))return 0;\n  if(Let2Drv(bd->first_drv_let,FALSE))return 0;\n"
                + s[s.index("  bd->bd_signature=") : s.index("  switch (bd->type)")]
                + s[
                    s.index("      dv->dv_signature=DRV_SIGNATURE_VAL;") : s.index(
                        "//This is to force"
                    )
                ]
                + s[
                    s.index("      if (BlkDevInit(bd))") : s.index(
                        "      break;\n    case BDT_ATA:"
                    )
                ]
                + "  if(!res && PortRAMBound(bd))BlkDevDel(bd);return res;\n}"
            )
    if f.path == "Kernel/BlkDev/DskATA.HC" and f.name in ("ATARBlks","ATAWBlks"):
        return sectorjobs.batches(f,s)
    if f.path == "Kernel/BlkDev/DskBlkDev.HC" and f.name == "BlkDevUnlock":
        # A suspended drive has a valid retained medium. Releasing a task's
        # lock on it must not turn it back into an uninitialized device.
        return s.replace("    if (rst)", """    CDrv *dv=Let2Drv(bd->first_drv_let,FALSE);
    if (rst && (!dv || !Bt(&dv->fs_type,FStf_DISABLE)))""")
    if f.path == "Kernel/BlkDev/DskBlkDev.HC" and f.name == "BlkDevInit":
        # T: and M: require checked RedSea data. A blank A: uses the
        # original RAM branch to create its own RedSea file system.
        return (
            "{\n  if(!BlkDevChk(bd,FALSE))return FALSE;\n"
            + s[s.index("  CDrv *dv=Let2Drv") : s.index("    switch (bd->type)")].replace(
                "  Bool res=FALSE;", "  if(!dv || Bt(&dv->fs_type,FStf_DISABLE))return FALSE; Bool res=FALSE;")
            # Both memory transfer directions use the same logical
            # limit as the stock read branch (128 x 512-byte blocks).
            + s[s.index("\tbd->max_reads=128;"):s.index("\tbd->max_writes=1;")]
            + "    if(bd->flags&BDF_READ_ONLY)bd->max_writes=0;else bd->max_writes=bd->max_reads;\n"
            + s[s.index("\tdv->fs_type=FSt_REDSEA;") : s.index("\telse\n\t  RedSeaFmt")].replace(
                "if (RedSeaValidate(bd->first_drv_let))", """if(PortISOBound(bd)){
          if(!ISOInit(dv,16*(DVD_BLK_SIZE/BLK_SIZE))){
            bd->flags&=~(BDF_INITIALIZED|BDF_INIT_IN_PROGRESS);
            return FALSE;
          }
        }else if (RedSeaValidate(bd->first_drv_let))""")
            + "  else {if(PortRAMBound(bd))RedSeaFmt(bd->first_drv_let);\n  if(!PortRAMBound(bd)||!RedSeaValidate(bd->first_drv_let)){bd->flags&=~(BDF_INITIALIZED|BDF_INIT_IN_PROGRESS);return FALSE;}}\n"
            + "    res=TRUE;\n"
            + s[s.index("    bd->flags&=~BDF_INIT_IN_PROGRESS;") :]
        )
    if f.path == "Kernel/BlkDev/DskDrv.HC":
        if f.name == "DrvSerialNum":
            # Volume identity, not a controller serial. Return precisely
            # the unique_id stored in the RedSea header, including zero.
            return """{
  CBlkDev *bd=Let2BlkDev(drv_let,FALSE);
  if(!bd || !ATAGetDevId(bd,0,TRUE))return NULL;
  CRedSeaBoot *br=bd->dev_id_record;
  return MStrPrint("%016X",br->unique_id);
}"""
        if f.name == "DrvModelNum":
            # The original optional model conversion requires a separate
            # U16 array. Never parse the port's read-only header as one.
            return s.replace("Let2BlkDev(drv_let);","Let2BlkDev(drv_let,FALSE);").replace(
                "if (bd->dev_id_record)", "if (bd && MSize(bd->dev_id_record)>=94)")
        if f.name == "DrvMap":
            # A drive letter names a specific backing store in this port.
            # Never redirect system files or mix a drive's cluster numbers.
            return s.replace("    blkdev.let_to_drv", """    if(!DrvChk(dv,FALSE) || dv!=&blkdev.drvs[drv_let-'A'])return FALSE;
    blkdev.let_to_drv""")
        if f.name == "DrvRep":
            # Use RedSea geometry, rather than controller addresses. The
            # ISO determines the state character but omits it in its Print.
            return (s[:s.index("      attr=DrvTextAttrGet")]
                    + r'''      "%C: %d blocks of %d bytes",drv_let,dv->size,bd->blk_size;
      if(ch=='-')" disabled (Mount to resume)";
      else if(ch==':')" system";
      else if(bd->flags&BDF_READ_ONLY)" read-only";
      "\n";
'''
                    + s[s.index("      if (st=DrvSerialNum"):].replace("Serial#:","RedSea volume ID "))
        if f.name == "DrvFATBlkAlloc":
            return s.replace("  DrvChk(dv);", "  if(!DrvChk(dv,FALSE)||dv->fs_type!=FSt_REDSEA)return;")
        if f.name == "DrvDel":
            # Only a released block device may dismantle its descriptor.
            # Drive slots in active use are owned by BlkDevAdd.
            return s.replace("  if (dv->fs_type", """  if(!dv || dv==Let2Drv('T',FALSE) || PortISOBound(dv->bd) || PortRAMBound(dv->bd))return;
  if (dv->fs_type""").replace("dv->fs_type==FSt_REDSEA", "(dv->fs_type&FSG_TYPE_MASK)==FSt_REDSEA")
        if f.name == "DrvMakeFreeSlot":
            return s.replace("  res=&blkdev.drvs[i];",
                             "  if(Let2Drv(drv_let,FALSE))return NULL;res=&blkdev.drvs[i];")
        if f.name == "DskCacheInvalidate":
            # The memory volume bypasses the optical device cache. Retain
            # drive locking and discard stale derived directory state.
            return (
                s[: s.index("    if (bd->flags & BDF_READ_CACHE)")].replace(
                    "  Bool unlock;", "  if(!DrvChk(dv,FALSE))return; Bool unlock;"
                )
                + "    DrvFATBlkClean(dv);RedSeaFreeFreeLst(dv);\n"
                + s[s.index("    if (unlock)") :]
            )
        if f.name == "DskChg":
            return (
                s[: s.index("    if (bd->type==BDT_ATAPI)")].replace(
                    "Let2Drv(drv_let);", "Let2Drv(drv_let,FALSE); if(!dv || Bt(&dv->fs_type,FStf_DISABLE))return;"
                )
                .replace("else if (bd->flags&BDF_REMOVABLE)",
                         "else if (bd->flags&BDF_REMOVABLE || PortISOBound(bd))")
                + "    if(!ATAInit(bd))return;\n"
                + s[s.index("    DskCacheInvalidate(dv);") :]
            )
    if f.path == "Kernel/BlkDev/DskBlk.HC":
        if f.name in ("BlkRead","BlkWrite"):
            return sectorjobs.request(s)
        if f.name == "BlkWriteZero":
            s = s.replace(
                "  I64 n;", "  if(!PortWritableRange(dv,blk,cnt))return;I64 n;"
            ).replace("    Yield;  //Prevent locking", "")
    if f.path == "Kernel/BlkDev/DskClus.HC" and f.name == "ClusRead":
        s = s.replace("  return ClusBlkRead", "  if(!DrvChk(dv,FALSE)||dv->spc!=1||cnt<0)return 0;\n  return ClusBlkRead")
    if f.path == "Kernel/BlkDev/DskClus.HC" and f.name == "ClusBlkRead":
        # The contiguous RedSea path needs only one transfer. Let BlkRead
        # own the lock so a denied read cannot advance the cluster cursor.
        s = (s[:s.index("  I64 i;")]
             + "  if(!DrvChk(dv,FALSE)||dv->fs_type!=FSt_REDSEA||blks<0)return 0;\n"
             + "  if (blks<=0) return c;\n"
             + s[s.index("    switch (dv->fs_type)") : s.index("      case FSt_FAT32:")]
             + "    }\n  return c;\n}")
        s = s.replace("BlkRead(dv,buf,c,blks);", "if(!BlkRead(dv,buf,c,blks))return 0;")
    if f.path == "Kernel/BlkDev/DskClus.HC" and f.name in ("ClusBlkWrite", "ClusAlloc"):
        a = s.index("    case FSt_FAT32:")
        s = s[:a] + s[s.index("    default:", a) :]
        s = s.replace("  DrvChk(dv);", "  if(!DrvChk(dv,FALSE))return 0;")
        if f.name == "ClusBlkWrite":
            s = s.replace(
                "BlkWrite(dv,buf,c,blks);\n\tc=0;", "if(BlkWrite(dv,buf,c,blks))c=0;"
            )
    if f.path == "Kernel/BlkDev/DskDrv.HC":
        if f.name == "DrvFATBlkSet":
            s = s.replace(
                "  I64 fat_blk_num;",
                """  I64 fat_blk_num;
  if(!DrvChk(dv,FALSE)||c<dv->data_area||c>=dv->size)throw('Drv');
  if(!dv->cur_fat_blk)DrvFATBlkAlloc(dv);""",
            )
        if f.name == "DrvFATBlkClean":
            s = (
                s[: s.index("    if (dv->fat1==dv->fat2)")]
                + """    if(!PortFatCommit(dv,dv->cur_fat_blk,dv->cur_fat_blk_num)){
      LBtr(&dv->fat_blk_dirty,0);
      dv->cur_fat_blk_num=-1;
      throw('FatWrite');
    }
    LBtr(&dv->fat_blk_dirty,0);
  }
}"""
            )
    if f.path == "Kernel/BlkDev/FileSysRedSea.HC":
        if f.name == "RedSeaInit":
            return s.replace("  CRedSeaBoot br;", "  if(!DrvChk(dv,FALSE)||Bt(&dv->fs_type,FStf_DISABLE))return; CRedSeaBoot br;")
        if f.name in ("RedSeaFreeLstBuild", "RedSeaFreeClus", "RedSeaAllocClus"):
            s = s.replace("unlock_break=BreakLock;", "").replace(
                "    if (unlock_break)\n      BreakUnlock;", ""
            )
            s = s.replace("      if (unlock_break)\n\tBreakUnlock;", "")
            if f.name == "RedSeaFreeLstBuild":
                s = s.replace("  try {", "  if(!DrvChk(dv,FALSE)||dv->fs_type!=FSt_REDSEA)return;try {")
            else:
                s = s.replace(
                    "if (!dv->next_free)",
                    "if (!dv->next_free || PortFreeListStale(dv))",
                )
            if f.name == "RedSeaFreeClus":
                s = s.replace(
                    "  if (!c) return;", "  if(!PortCanFree(dv,c,cnt))return;"
                )
            if f.name == "RedSeaAllocClus":
                s = s.replace(
                    "  if (cnt<=0)", "  if (!DrvChk(dv,FALSE)||!DrvIsWritable(Drv2Let(dv))||cnt<=0||cnt>dv->size)"
                )
                s = s.replace(
                    "    first=best_free->start;",
                    """    first=best_free->start;
    if(!PortCanAllocate(dv,first,cnt))throw('Drv');""",
                )
        if f.name in ("RedSeaFileFind", "RedSeaFileRead"):
            # Re-entering a drive (or just its device) must preserve the
            # outer caller's locks on success, failure and caught errors.
            if f.name == "RedSeaFileFind":
                # A missing directory has cluster zero. Never interpret
                # a volume header as a CDirEntry or walk past the last
                # on-disk record. Reserve the original in-memory prefix.
                s = s.replace("  I64 ch;", """  I64 ch,left,skip=offset(CDirEntry.start);
  Bool held;
  if(!_res)return FALSE;""")
                s = s.replace("  DrvChk(dv);", """  if(!name || !DrvChk(dv,FALSE) || PortReportDrive(dv->drv_let)!=dv ||
     cur_dir_clus<=dv->data_area || cur_dir_clus>=dv->drv_offset+dv->size)return FALSE;
  held=dv->bd->owning_task==Fs;""")
                start = s.index("      buf2=MAlloc(")
                end = s.index("      *ptr->name=", start)
                s = s[:start] + """      buf=NULL;
      buf2=MAlloc(BLK_SIZE+skip);
      if(!buf2 || !BlkRead(dv,&buf2->start,cur_dir_clus,1))goto rsff_done;
      if(!(buf2->attr&RS_ATTR_DIR) || buf2->clus!=cur_dir_clus ||
         buf2->size<BLK_SIZE || buf2->size&(BLK_SIZE-1) ||
         buf2->size>>BLK_SIZE_BITS>dv->drv_offset+dv->size-cur_dir_clus)goto rsff_done;
      left=buf2->size/CDIR_SIZE;
      buf=MAlloc(buf2->size+skip);
      if(!buf || !BlkRead(dv,&buf->start,cur_dir_clus,buf2->size>>BLK_SIZE_BITS))goto rsff_done;
      ptr=buf;
""" + s[end:]
                s = s.replace("while (TRUE)", "while (left-->0)").replace(
                    "rsff_done:", "rsff_done:\n      Free(buf2);")
            else:
                s = s.replace("  DrvChk(dv);", """  Bool held,unlock=FALSE;
  if(!_size || !_attr)return NULL;""")
                s = s.replace("  *_attr=0;", """  *_attr=0;
  if(!cur_dir || !filename || !DrvChk(dv,FALSE) ||
     PortReportDrive(dv->drv_let)!=dv)return NULL;
  held=dv->bd->owning_task==Fs;""")
                s = s.replace("      DrvLock(dv);", "      unlock=DrvLock(dv);")
                s = s.replace("if (RedSeaFileFind(", "if (cur_dir_clus && RedSeaFileFind(")
                s = s.replace("c=BlkRead(dv,buf,c,blk_cnt);", """if(!buf || (blk_cnt && !BlkRead(dv,buf,c,blk_cnt))){
          Free(buf);buf=NULL;
        }else {""").replace("*_attr=FileAttr(de.name,de.attr);", "*_attr=FileAttr(de.name,de.attr);}")
                s = s.replace("      DrvUnlock(dv);", "      if(unlock)DrvUnlock(dv);")
            return s.replace("DrvUnlock(dv);", "{DrvUnlock(dv);if(held)BlkDevLock(dv->bd);}")
        if f.name == "RedSeaFileWrite":
            # Keep the old record until both the new extent and its bytes
            # are ready. Do not read beyond the guest buffer for padding.
            s = s.replace(
                "  CDirEntry de;",
                "  if(!DrvChk(dv,FALSE)||!DrvIsWritable(Drv2Let(dv))||!name||!cur_dir||size<0||size>=0x2000000||attr&~(0x1A27|RS_ATTR_COMPRESSED))return 0;CDirEntry de;",
            )
            s = s.replace("    RedSeaFilesDel(dv,cur_dir,de.name,0,FALSE,FALSE);", "")
            s = s.replace(
                "    if (blk_cnt)\n      BlkWrite(dv,buf,c,blk_cnt);\n    RedSeaDirNew(dv,cur_dir,&de,TRUE);",
                """    if(!c)return 0;
    if((blk_cnt && !PortPaddedWrite(dv,buf,c,size)) || !RedSeaDirNew(dv,cur_dir,&de,TRUE)){
      if(blk_cnt)RedSeaFreeClus(dv,c,blk_cnt);
      return 0;
    }""",
            )
        if f.name == "RedSeaMkDir":
            # Use the existing V5.03 directory constructor, shared with
            # DirMk. Never expose a half-initialized directory to the guest.
            s = (
                s[: s.index("  I64")]
                + "  return PortMakeDirectory(dv,cur_dir,name,entry_cnt);\n}"
            )
        if f.name == "RedSeaDirNew":
            # The host validates and copies the on-disk 64-byte record in
            # one operation. Live child directories cannot be moved here.
            s = (
                s[: s.index("  CDirEntry")]
                + """  if(!DrvChk(dv,FALSE)||!tmpde)return FALSE;
  tmpde->attr|=RS_ATTR_CONTIGUOUS;
  return PortStoreRecord(dv,cur_dir,&tmpde->start,free_old_chain);
}"""
            )
    if f.path == "Kernel/BlkDev/DskDirA.HC" and f.name == "DirNew":
        a = s.index("    case FSt_FAT32:")
        s = s[:a] + s[s.index("    default:", a) :]
        s = s.replace(
            "  switch (dv->fs_type)",
            "  if(!DrvChk(dv,FALSE))return FALSE;switch (dv->fs_type)",
        )
    if f.path == "Adam/ABlkDev/ADskA.HC" and f.name in ("DBlk", "DClus"):
        # The browser has no in-place hexadecimal editing widget. Display
        # the V5.03 hex dump and return the allocated bytes for HolyC edits.
        s = s[: s.index("  if (write)")] + s[s.index("  return buf;") :]
        s = s.replace("  U8 *buf=", "  if(write)throw('HexEdit');U8 *buf=")
        s = s.replace(
            "  BlkRead(Fs->cur_dv,buf,blk,1);",
            "  if(!buf || !BlkRead(Fs->cur_dv,buf,blk,1)){Free(buf);return NULL;}",
        )
        s = s.replace(
            "  ClusRead(Fs->cur_dv,buf,c,1);",
            "  if(!buf || !ClusRead(Fs->cur_dv,buf,c,1)){Free(buf);return NULL;}",
        )
        s = s.replace("  DocD(buf,", "  D(buf,")
    if f.path == "Adam/ABlkDev/DskChk.HC":
        if f.name == "DskView":
            # Use the local application's pixel dimensions for the chart.
            s = s.replace("Fs->pix_width", "GR_WIDTH").replace(
                "Fs->pix_height", "GR_HEIGHT"
            )
            s = s.replace("  SettingsPush;", "  if (!bd) {DCDel(dc);return;}SettingsPush;")
        if f.name == "DskChk":
            a = s.index("    case FSt_FAT32:")
            s = s[:a] + s[s.index("    default:", a) :]
            s = s.replace(
                "  switch (dv->fs_type)",
                "  Bool do_fix=fix,ask=confirm;if(!dv)return -1;switch (dv->fs_type)",
            )
            s = s.replace("drv_let,&fix,&confirm", "drv_let,&do_fix,&ask")
        if f.name == "RedSeaChkDsk":
            s = s.replace(
                "  Drv(drv_let);",
                "  if(!dv||!Drv(drv_let)){Free(files_find_mask);Free(old_dir);return -1;}",
            )
            s = s.replace(
                "ptr2=MAlloc(bpc);", "ptr2=MAlloc(bpc+offset(CDirEntry.start));"
            )
            s = s.replace(
                "BlkRead(dv,ptr2,dv->root_clus,1);",
                "BlkRead(dv,&ptr2->start,dv->root_clus,1);",
            )
            s = s.replace("ptr=ptr2(U8 *)-offset(CDirEntry.start);", "ptr=ptr2;")
            s = s.replace(
                "if (ChkDskConfirm(_fix,_confirm))",
                "if (_fix && _confirm && ChkDskConfirm(_fix,_confirm))",
            )
    return s
