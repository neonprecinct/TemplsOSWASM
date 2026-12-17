"""Produce TempleOS RedSea data discs without a boot record or boot stages."""


import re

DISC = "Adam/Opt/Boot/DskISORedSea.HC"
EXTENT = "RedSeaISO9660Stage1"
READER = "DVDReadExtent"
ARGUMENTS = "I64 clus,I64 size"


def extent_source(f):
    return (f.path, f.name) == (DISC, EXTENT)


def extent_body(source):
    """Preserve the V5.03 sector math. Return its three fields packed in
    the same 32+16+16 bits. Keep byte-range and overlap checks in the
    caller. No file writes, stage image or loader addresses are retained.
    """
    raw = source[source.index("    *(BDVD_BLK_LO"):source.index("    FBlkWrite")]
    fields = {"BDVD_BLK_LO": "sector", "BDVD_BLK_CNT": "count", "BDVD_SHIFT_BLKS": "quarter"}
    body, writes = re.subn(
        r"\*\((BDVD_\w+)\s*-BDVD_START\+stage1_buf\)\(U(?:16|32) \*\)",
        lambda m: fields[m[1]], raw)
    assert writes == 4 and "BDVD" not in body
    assert body.count("de.clus") == 3 and body.count("de.size") == 1
    return """{
  I64 sector,count,quarter;
  if (clus<0 || clus>0x3FFFFFFFF || size<=0 || size>65535*DVD_BLK_SIZE)return 0;
""" + body.replace("de.", "") + """  if (count>65535)return 0;
  return sector|(count<<32)|(quarter<<48);
}"""


def staged_output(dvd):
    return "/0000Boot/0000Kernel.WASM" if dvd else "/Kernel.WASM"


def stage_projects(f,s):
    """Build two guest-provided projects in a scratch RAM drive.

    The ISO project roots include real-mode and long-mode code and cannot
    be rebuilt at the prompt. Keep the MakeAll transaction for portable
    replacements. Neither path modifies a partition or installs a loader.
    """
    dvd=f.name=="BootDVDIns"
    output=staged_output(dvd)
    declare = "  CDrv *dv;\n  CDirEntry de;\n" if not dvd else ""
    code = s[s.index("  try {"):s.index("    MakeAll;")]
    code = code.replace("    if (!Drv(drv_let))","""    if (drv_let!='A' || !PortReportDrive(drv_let) ||
        Let2BlkDevType(drv_let)!=BDT_RAM)return;
    if (!Drv(drv_let))""")
    code += """    if (!Cd("A:/"))return;
    if (!FileFind("/Compiler/Compiler.PRJ.Z",,FUF_JUST_FILES) ||
        !FileFind("/Kernel/Kernel.PRJ.Z",,FUF_JUST_FILES)){
      "Both .PRJ.Z files are required in A:/Compiler and A:/Kernel.\\n";
      return;
    }
    if (FileFind("/Compiler/Compiler.WASM") || FileFind("/Kernel/Kernel.WASM") ||
        FileFind("/Compiler.MAP.Z") || FileFind("/Kernel.MAP.Z") ||
        FileFind("OUTPUT")){
      "Project output already exists.\\n";
      return;
    }
""".replace("OUTPUT",output)
    if dvd:
        code+='    if(!FileFind("/0000Boot") && !DirMk("/0000Boot"))return;\n'
    code += s[s.index("    MakeAll;"):s.index("    MakeAll;")+len("    MakeAll;\n")]
    code += """    if(Fs->cur_dv!=Let2Drv('A',FALSE) ||
       !FileFind("/Compiler/Compiler.WASM",,FUF_JUST_FILES) ||
       !FileFind("/Kernel/Kernel.WASM",,FUF_JUST_FILES) || FileFind("OUTPUT"))return;
""".replace("OUTPUT",output)
    if dvd:
        move = s[s.index("    Move("):s.index("  } catch {")]
        code += move.replace("Move(", "if(!Move(").replace('BOOT_DIR_KERNEL_BIN_C','"'+output+'"').replace(');','))return;').replace("Kernel.BIN.Z","Kernel.WASM")
    else:
        check = s[s.index("    switch (Let2BlkDevType"):s.index('\t  "Modifying partition boot record.')]
        check = check.replace("      case BDT_ATA:","").replace('"/" KERNEL_BIN_C','"'+output+'"')
        check = check.replace("Kernel.BIN.Z","Kernel.WASM").replace("No Kernel.BIN.C","No Kernel.WASM")
        code += check.replace("Move(","if(!Move(").replace('WASM");','WASM"))return;') + """
          if (!de.size)return;
        }
        break;
      default:return;
    }
"""
    code += '    "Staged A:'+output+' as data.\\n";\n'
    return "{\n"+declare+code+s[s.index("  } catch {"):].replace("    Beep;", "    Fs->catch_except=TRUE;")


def adapt(f, s):
    if f.name in ("BootHDIns","BootDVDIns") and f.path=="Adam/Opt/Boot/"+f.name+".HC":
        return stage_projects(f,s)
    if f.path == "Kernel/BlkDev/DskCDDVD.HC" and f.name == "DVDImageWriteTask":
        # Both halves respect the private ISO stream's burst limit.
        # Signal a short read before releasing the input file.
        return (s.replace("  while (cnt>0)", "  if(!f){d->cnt=-1;return;}\n  while (cnt>0)")
                .replace("    FBlkRead(f,buf,blk,n);",
                         "    if(!FBlkRead(f,buf,blk,n)){d->cnt=-1;break;}"))
    if f.path == "Kernel/BlkDev/DskCDDVD.HC" and f.name == "DVDImageWrite":
        # Use the ISO's alternating CDualBuf slots and separate producer.
        # The virtual medium is an empty M: slot. Publish it read-only via
        # MountFile only after matching the complete, checked source again.
        sizing = s[s.index("  in_name3=ExtDft("):s.index("  if (bd->type!=")]
        # Prefer the stock .ISO default from DVDImageRead, then try
        # RedSeaISO's .ISO.C spelling if that file does not exist.
        sizing = sizing.replace("  in_name2=FileNameAbs", """  if(!in_name3)goto done;
  if(!FileFind(in_name3,,FUF_JUST_FILES)){
    Free(in_name3);
    in_name3=ExtDft(in_name,"ISO.C");
    if(!in_name3)goto done;
  }
  in_name2=FileNameAbs""")
        sizing = sizing.replace("  f=FOpen", "  if(!in_name2)goto done;\n  f=FOpen")
        sizing = sizing[:sizing.index("  if (!f)")] + "  if(!f)goto done;\n" + sizing[sizing.index("  cnt=(FSize"):]
        setup = s[s.index("  d->filename="):s.index("  while (d->in_buf")]
        setup = setup.replace('  task=Spawn(&DVDImageWriteTask,d,"Write CD/DVD");',
                              '  if(!d->buf0||!d->buf1)goto done;\n  task=Spawn(&DVDImageWriteTask,d,"Write M:",,Fs);')
        loop = s[s.index("  progress1=0; progress1_max=cnt;"):s.index("  ATAPISync(")]
        write = loop[loop.index("ATAPIWriteBlks("):].split(";")[0]
        loop = loop[:loop.index("    while (d->in_buf")] + """    while (d->in_buf<=d->out_buf) {
      if(d->cnt<0 || !TaskValidate(task) || task->task_num!=identity)break;
      Yield;
    }
    if(d->in_buf<=d->out_buf || d->cnt<0 || !""" + write + """)break;
""" + loop[loop.index("    d->out_buf++;"):]
        return (s[:s.index("  I64 i,n,spc,")] + r"""  I64 n,blk=0,cnt,identity,spc;
  CBlkDev *bd=NULL;
  CTask *task=NULL;
  CFile *f;
  Bool saved=FALSE;
  if(!d)return;
  in_name2=in_name3=NULL;
  if(!in_name){
    in_name=blkdev.dft_iso_filename;
    if(!in_name || !FileFind(in_name,,FUF_JUST_FILES))in_name=blkdev.dft_iso_c_filename;
  }
  if((dvd_drv_let!='M' && dvd_drv_let!='m') || Let2Drv('M',FALSE) ||
      (media_type!=MT_CD && media_type!=MT_DVD) ||
      !in_name || !*in_name || StrLen(in_name)>=STR_LEN-6)goto done;
""" + sizing + """  bd=CAlloc(sizeof(CBlkDev));
  if(!bd)goto done;
  bd->first_drv_let='M';
  bd->type=BDT_ISO_FILE_WRITE;
  bd->file_dsk_name=in_name2;
  bd->owning_task=Fs;
  bd->blk_size=DVD_BLK_SIZE;
  bd->max_writes=COPY_BUF_BLKS;
  bd->max_blk=cnt-1;
  spc=bd->blk_size>>BLK_SIZE_BITS;
  if(!PortISOWriteCheck(bd,0))goto done;
""" + setup + """  if(!task)goto done;
  identity=task->task_num;
  try {
""" + loop + """  } catch {Fs->catch_except=TRUE;cnt=-1;}
  if(!cnt && ATAPISync(bd))saved=ATAPIClose(bd,0x200);
""" + s[s.index("  *progress1_desc=0;"):s.index("  bd->flags&=~BDF_READ_ONLY_OVERRIDE;")]
                + r"""done:
  if(bd)PortISOWriteCheck(bd,3);
  if(task && cnt && TaskValidate(task) && task->task_num==identity)Kill(task);
  Free(bd);
  if(saved)"Wrote and mounted M: read-only (%d bytes)\n",blk*BLK_SIZE;
  else "Need an empty M: and a valid RedSea data ISO on T: or A:\n";
""" + s[s.index("  Free(d->buf0);"):])
    if f.path == "Kernel/BlkDev/DskCDDVD.HC" and f.name == "DVDImageRead":
        # M: owns a complete, validated nonbootable archive. Its ISO
        # descriptors precede the RedSea partition, so the image read
        # includes them while ordinary BlkRead still rejects that range.
        return (
            s[:s.index("  CDrv *dv=")]
            + r"""  CDrv *dv=Let2Drv(dvd_drv_let,FALSE);
  if(!out_name)out_name=blkdev.dft_iso_filename;
  if(!dv || !out_name || !*out_name || StrLen(out_name)>=STR_LEN-4)return;
"""
            + s[s.index("  U8 *buf=MAlloc"):s.index("  CFile *f=")]
            + r"""  CBlkDev *bd=dv->bd;
  I64 n,blk=0,cnt=PortISOReadCount(dv,out_name2),native_size=0,spc=DVD_BLK_SIZE/BLK_SIZE;
  CFile *f=NULL;
  if(cnt && (cnt!=(ATAPIReadCapacity(bd,&native_size)+1)*spc || native_size!=DVD_BLK_SIZE))cnt=0;
  if(buf && cnt>0)f=FOpen(out_name2,"wc",cnt);
  if(!f){
    Free(buf);Free(out_name2);
    "Read M: into a new .ISO or .ISO.C file on T: or A:
";return;
  }
"""
            + s[s.index("  while (cnt>0)"):s.index("    if (n>bd->max_reads)")]
            + "    if(!"+s[s.index("ATAPIReadBlks2(bd,0,"):].split(";")[0]
            + r""" || !FBlkWrite(f,buf,blk,n))break;
"""
            + s[s.index("    cnt-=n;"):s.index("  Free(buf);")]
            + r"""  if(cnt){
    Del(out_name2);
    "Image read failed
";
  }else "Saved %s (%d bytes)
",out_name2,blk*BLK_SIZE;
"""
            + s[s.index("  Free(buf);"):]
        )
    if extent_source(f):
        return extent_body(s)
    if f.path != DISC:
        return s
    if f.name == "RedSeaISO9660":
        # ISOInit adds 12 blocks only when an El Torito descriptor exists.
        # The data-only layout has descriptors 16..18 and RedSea at 19.
        # Work on the isolated allocation before the one FileWrite commit.
        a = s.index("    iso_pri->type")
        b = s.index("    iso_boot->type")
        c = s.index("    iso_term->type")
        d = s.index("    d=iso_boot")
        return """{
  I64 bytes=MSize(iso_filename),iso_size=bytes/DVD_BLK_SIZE;
  CISOPriDesc *iso_pri,*iso_sup,*iso_term;
  CRedSeaBoot *br;
  if(drv_let!='T' || bytes<20*DVD_BLK_SIZE || bytes%DVD_BLK_SIZE)return;
  br=iso_filename+19*DVD_BLK_SIZE;
  if(br->drv_offset!=76 || br->sects!=bytes/BLK_SIZE-76 ||
     br->signature!=MBR_PT_REDSEA || br->signature2!=0xAA55)return;
  iso_pri=iso_filename+16*DVD_BLK_SIZE;
  iso_sup=iso_filename+17*DVD_BLK_SIZE;
  iso_term=iso_filename+18*DVD_BLK_SIZE;
  MemSet(iso_filename,0,19*DVD_BLK_SIZE);
""" + s[a:b].replace("dv->root_clus", "br->root_clus") + s[c:d] + "}"
    if f.name != "RedSeaISO":
        return s
    # Retain the original tree size pass and packed-directory calculation.
    # No boot-file path or writable virtual device is accepted. The stage
    # hook allocates the required sectors and runs RedSeaFmt/CopyTree2.
    head = s[:s.index("  CDrv *dv=")].replace("i,res,", "i,res=0,")
    head = head.replace("*stage2_filename;", "*image,*leaf,*name,*parent;")
    check = s[s.index("  if (!IsDir("):s.index("    iso_filename=ExtChg(")]
    sizing = s[s.index("    tmpde=FilesFind("):s.index("      bd->drv_offset=")]
    bitmap = s[s.index("      bitmap_blks=1;"):s.index("      bd->max_blk=")]
    bitmap = bitmap.replace("(res+bitmap_blks+BLK_SIZE<<3-1)/BLK_SIZE<<3",
                            "(res+1+bitmap_blks+(BLK_SIZE<<3)-1)/(BLK_SIZE<<3)")
    return head + """  if(_stage2_filename || !_src_dir || !*_src_dir)return 0;
""" + check + """    if(!_iso_filename || !*_iso_filename)return 0;
    parent=FileNameAbs(_iso_filename);
    if(!parent || StrLen(parent)>=STR_LEN){Free(parent);return 0;}
    leaf=StrNew(parent);
    StrLastRem(parent,"/",leaf);
    if(!*leaf || *leaf=='.'){Free(parent);Free(leaf);return 0;}
    name=ExtChg(leaf,"ISO.C");
    iso_filename=MStrPrint("%s/%s",parent,name);
    Free(leaf);
    Free(name);
    Free(parent);
    src_dir=DirNameAbs(_src_dir);
    if(!src_dir || !iso_filename || StrLen(src_dir)>=STR_LEN ||
       StrFirstOcc(src_dir,"*?;") || StrFirstOcc(iso_filename,"*?;")){
      Free(src_dir);Free(iso_filename);return 0;
    }
""" + sizing + bitmap + """      i=CeilI64((19<<2)+1+bitmap_blks+res,4);
      image=PortISOStage(src_dir,i,root_dir_blks,iso_filename);
      if(image){
        RedSeaISO9660(image,'T');
        if(image[16*DVD_BLK_SIZE]!=ISOT_PRI_VOL_DESC ||
            !FileWrite(iso_filename,image,i*BLK_SIZE,0,RS_ATTR_CONTIGUOUS))res=0;
        Free(image);
      }else res=0;
    }
    DirTreeDel(tmpde);
""" + s[s.index("    Free(src_dir);"):]
