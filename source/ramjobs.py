"""Lower the RedSea RAM branch only, with one private, page-local A:."""


import fatjobs


def _select_image(s):
    # The base is the active source volume. Replace the physical DVD
    # probe with discovery of data files on it and select a digit in
    # each page of ten. The drive and selected entry must still match
    # after GetChar yields. MountFile performs full image validation.
    read = s[s.index("      do ch=GetChar"):s.index("      bd->unit=ch-")]
    read = read.replace("!('0'<=ch<='1')", r"""!(('0'<=ch<='9' && ch-'0'<count) ||
             (next_page && ToUpper(ch)=='N') || (offset && ToUpper(ch)=='P') ||
             ch=='\n' || ch==13 || ch==CH_ESC)""")
    read = read.replace("      '' ch;", "      if(ch=='\\n' || ch==13 || ch==CH_ESC)break;\n      '' ch;")
    return (s[:s.index("  #exe")] + r'''  I64 letter=Let2Let,offset=0,i,count,unit;
  CDrv *dv=PortReportDrive(letter);
  CDirEntry *head,*page,*entry,*next_page,found;
  if(!bd || !dv || dv->bd!=bd || (letter!='T' && letter!='A'))return FALSE;
  probe=Let2Drv('M',FALSE)!=NULL;
  if(!probe){
    head=FilesFind("*.ISO;*.ISO.C",FUF_JUST_FILES);
    if(!head){"No .ISO or .ISO.C files here.\n";return FALSE;}
    while(TRUE){
      page=head;
      for(i=0;i<offset;i++)page=page->next;
      "\n%C: data images for M: (page %d)\n",letter,offset/10+1;
      entry=page;
      count=0;
      while(entry && count<10){
        "%d  %s  %d bytes\n",count,entry->name,entry->size;
        entry=entry->next;
        count++;
      }
      next_page=entry;
      if(offset)"P previous  ";
      if(next_page)"N next  ";
      "Enter to cancel\nUnit: ";
''' + read + r'''      '\n';
      if(ToUpper(ch)=='N'){offset+=10;continue;}
      if(ToUpper(ch)=='P'){offset-=10;continue;}
      unit=ch-'0';
      entry=page;
      for(i=0;i<unit;i++)entry=entry->next;
      if(PortReportDrive(letter)==dv && dv->bd==bd && Let2Let()==letter &&
         !Let2Drv('M',FALSE) && entry->full_name && *entry->full_name==letter &&
         FileFind(entry->full_name,&found,FUF_JUST_FILES)){
        probe=found.clus==entry->clus && found.size==entry->size &&
              found.datetime==entry->datetime;
        Free(found.full_name);
        if(probe && MountFile(entry->full_name)=='M'){
          "Mounted M: read-only\n";
          blkdev.dvd_boot_is_good=BootDVDProbeAll(bd);
          DirTreeDel(head);
          return TRUE;
        }
      }
      "Image invalid or changed. M: was not mounted.\n";
      break;
    }
    DirTreeDel(head);
  }else "M: already mounted\n";
  return FALSE;
}''')


def adapt(f, s):
    if f.path == "Kernel/BlkDev/DskAddDev.HC" and f.name == "GetBaseUnit":
        return _select_image(s)
    s=fatjobs.adapt(f,s)
    if f.path == "Kernel/BlkDev/FileSysRedSea.HC" and f.name == "RedSeaFmt":
        # The V5.03 boot-record data fields, erase extent and native dot
        # entries are built by HolyC. Do not change any partition table.
        # Reserve cluster zero and the root together on the empty bitmap.
        return (
            s[:s.index("  CRedSeaBoot *br=")]
            + r'''  CDrv *dv=Let2Drv(drv_let,FALSE);
  if(!PortRAMReady(dv)){PrintErr("Only an idle A: RAM disk can be formatted\n");return;}
  CRedSeaBoot *br=CAlloc(BLK_SIZE);
  I64 i,n,root_dir_blks;
  if(!br)return;
'''
            + s[s.index("    dv->fs_type="):s.index("    BlkWriteZero(")]
              .replace("GetTSC^Now()(U64)", "Now")
            + '''    root_dir_blks=dv->bd->init_root_dir_blks;
    if(root_dir_blks!=8){Free(br);return;}
    br->root_clus=n+1;
    root_dir=CAlloc(BLK_SIZE*root_dir_blks+offset(CDirEntry.start));
    if(!root_dir){Free(br);return;}
    d_native=root_dir;
'''
            + s[s.index("    d_native->attr="):s.index("    BlkWrite(dv,root_dir,")]
              .replace("d_native(U8 *)+=CDIR_SIZE;", "d_native=d_native(U8 *)+CDIR_SIZE;")
            + '''    if(PortRAMFormat(dv,br,root_dir,i))RedSeaInit(dv);
'''
            + s[s.index("  Free(br);"):]
        )
    if f.path == "Kernel/BlkDev/DskFmt.HC" and f.name == "Fmt":
        return (
            s[:s.index("  CDrv *dv=")]
            + r'''  CDrv *dv=Let2Drv(drv_let,FALSE);
  if(!PortRAMReady(dv)){PrintErr("Only an idle A: RAM disk can be formatted\n");return;}
  if (confirm && !AreYouSure)return;
  if(!PortRAMReady(dv))return;
'''
            + s[s.index("  switch (type)"):s.index("      if (dv->bd->type==BDT_ATA)")]
            + s[s.index('      "Using RedSea'):s.index("      Silent;",s.index('      "Using RedSea'))]
            + s[s.index("      RedSeaFmt("):]
        )
    if f.path == "Adam/ABlkDev/Mount.HC" and f.name == "Mount2":
        # The stock menu generates a Doc containing the BlkDevAdd call.
        # Invoke the linked RAM and ISO branches directly. The slots are
        # fixed. A disabled volume resumes without rebuilding its contents.
        return (
            s[:s.index("  I64 cnt,")]
            + r'''  I64 cnt,drv_let,type; U8 blks_buf[STR_LEN],*filename; CBlkDev *bd; CDrv *dv;
  if(_doc || boot_drv_let || _caller_is_prtdsk)throw('NoKCfg');
  DrvRep;
  "\n****** Mount Drives ******\nA = disposable RedSea RAM drive.\nM = read-only RedSea data ISO.\n? = pick a data ISO in this directory.\n* = resume drives and find the default data ISO.\n";
'''
            + s[s.index('\t  "\\nDrive Letter ('):s.index("    if (type=Let2BlkDevType")]
            + r'''    if(drv_let=='?'){
      if(GetBaseUnit(Let2BlkDev(0,FALSE)))return 'M';
      return 0;
    }
    if(drv_let=='*'){
      cnt=MountIDEAuto;
      if(!cnt)"No additional drives found.\n";
      return 0;
    }
    type=Let2BlkDevType(drv_let);
    if(drv_let!='A' && drv_let!='M')return 0;
    dv=Let2Drv(drv_let,FALSE);
    if(dv){
      if(!Bt(&dv->fs_type,FStf_DISABLE)){"%C: already mounted\n",drv_let;return 0;}
      DrvEnable(drv_let,TRUE);
      if(PortReportDrive(drv_let)!=dv){"Drive still disabled\n";return 0;}
      "Resumed %C:\n",drv_let;
      return drv_let;
    }
    if(type==BDT_ISO_FILE_READ){
'''
            + s[s.index('\t  filename=GetStr("File Name:");'):s.index('\t  break;',s.index('\t  filename=GetStr("File Name:");'))]
            + r'''      cnt=0;
      if(filename && *filename)cnt=MountFile(filename);
      Free(filename);
      if(cnt)"Mounted M: read-only\n";
      else "Use a RedSea data ISO on T: or A:\n";
      return cnt;
    }
    if(type!=BDT_RAM)return 0;
    "64 to 16384 blocks (<ENTER> for 8192).\n";
'''
            + s[s.index('\t  "Blks of 512 bytes:'):s.index('\t  break;',s.index('\t  "Blks of 512 bytes:'))]
            + r'''    cnt=8192;
    if(*blks_buf)cnt=Str2I64(blks_buf);
    if(cnt<64||cnt>16384){"Invalid RAM drive size\n";return 0;}
    if(Let2Drv('A',FALSE))return 0;
    bd=BlkDevNextFreeSlot(drv_let,type);
    if(!bd)return 0;
    bd->max_blk=cnt-1;
    if(BlkDevAdd(bd,I64_MIN,FALSE,TRUE))return drv_let;
    return 0;
}'''
        )
    return s
