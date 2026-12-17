"""V5.03 ISO sector transfers. Only the checked M: data image has native
2048-byte sectors. CDrv and CBlkDev retain 512-byte RedSea geometry."""
FILE = "Kernel/BlkDev/DskATA.HC"
TRANSFERS = ("ATACmd", "ATAPIWritePktWord", "ATAPISetMaxSpeed", "ATABlkSel", "ATAWaitNotBUSY", "ATAWaitDRQ", "ATANop", "ATAGetRes", "ATAPIStartStop", "ATAPIWaitReady", "ATAPISeek",
             "ATAPIReadTrackInfo", "ATAPIReadCapacity", "ATAPIReadBlks2", "ATAPIReadBlks",
             "ATAPIWriteBlks", "ATAPISync", "ATAPIClose",
             "ATAGetDevId", "ATAReadNativeMax", "ATAInit", "ATAProbe")


def adapt(f, s):
    if f.name == "ATABlkSel":
        # There is no controller in the page. Lower the original LBA
        # and count byte selections into local integers. The result is
        # a checked offset into the live volume, never a memory address.
        # The low four bits of the short form carry the top address bits.
        import re
        def select(m):
            expr=m.group(1)
            if expr=="0xEF|bd->unit<<4":
                return ""
            if expr=="0xE0|bd->unit<<4|blk.u8[3]":
                return "    position.u8[3]=blk.u8[3]&15;"
            part=re.fullmatch(r"(cnt|blk)(?:[.]u8\[([0-5])\])?",expr)
            assert part,expr
            dest="count" if part[1]=="cnt" else "position"
            return f"    {dest}.u8[{part[2] or 0}]={expr};"
        body=s[s.index("  if (bd->flags & BDF_EXT_SIZE)"):s.rindex("}")]
        body,n=re.subn(r"    OutU8\(bd->base0\+\w+,(.*)\);",select,body)
        assert n==14 and "OutU8" not in body
        return """{
  if(blk<0 || cnt<=0 || !BlkDevChk(bd,FALSE) || PortISOBound(bd))return -1;
  CDrv *dv=PortReportDrive(bd->first_drv_let);
  if(!dv || dv->bd!=bd || (dv->owning_task && dv->owning_task!=Fs) ||
     Bt(&dv->locked_flags,DVlf_LOCKED)!=(dv->owning_task!=NULL))return -1;
  I64 position=0,count=0;
""" + body + """  if(!count){
    if(bd->flags&BDF_EXT_SIZE)count=65536;
    else count=256;
  }
  if(position!=blk || count!=cnt || position<bd->drv_offset ||
     position>bd->max_blk+1-count)return -1;
  return position*bd->blk_size;
}"""
    if f.name in ("ATAWaitNotBUSY", "ATAWaitDRQ"):
        # The volume is immutable and synchronously available. The three
        # original polls read the actual mount, lock and sector position.
        # A stopped or unmounted volume cannot become ready by spinning.
        idle = f.name == "ATAWaitNotBUSY"
        check = "PortISORange(bd,NULL,0,0)" if idle else "PortISOPosition(bd,4,0)"
        return (s[:s.index("  do {")]
                + "  if(timeout>0 && timeout<tS)return FALSE;\n"
                + s[s.index("    for (i="):s.index("      if (")]
                + f"      if ({check})\n" + s[s.index("\treturn TRUE;"):s.index("    Yield;")]
                + s[s.rindex("  return FALSE;"):])
    if f.name == "ATACmd":
        # The browser has no command register. Timestamp supported image
        # operations on the original block device, without polling a bus.
        return """{
  if((cmd!=ATA_PACKET && cmd!=ATA_NOP) || !PortISORange(bd,NULL,0,0) ||
     (bd->owning_task && bd->owning_task!=Fs))return;
""" + s[s.index("  bd->last_time"):s.index("  PortNop;")] + "}"
    if f.name == "ATAPIWritePktWord":
        # The image operations take native integers. Drop the word swap
        # and the port write. Check the complete request before changing
        # the live cursor. A stopped image can still accept a start call.
        loop=s[s.index("  I64 i;"):s.index("  return TRUE;")]
        loop=loop.replace("ATAWaitDRQ","ATAWaitNotBUSY").replace(
            "OutU16(bd->base0+ATAR0_DATA,EndianU16(argv[i]));","words[i]=argv[i];")
        return """{
  U16 words[6];
  if(argc!=6 || !PortISORange(bd,NULL,0,0) ||
     (bd->owning_task && bd->owning_task!=Fs))return FALSE;
""" + loop + """  if(words[3] || words[4] || words[5])return FALSE;
  switch(words[0]){
    case 0x1B00:
      if(words[1] || (words[2] && words[2]!=0x100))return FALSE;
      return PortISOPosition(bd,words[2]!=0,0);
    case 0x2B00:
      return PortISOPosition(bd,2,(words[1]<<16)|words[2]);
    case 0xBB00:
      if(words[1]!=0xFFFF || words[2]!=0xFFFF)return FALSE;
      bd->max_reads=COPY_BUF_BLKS;
      return TRUE;
  }
  return FALSE;
}"""
    if f.name == "ATAPISetMaxSpeed":
        # For the in-memory medium this sets the maximum safe RedSea
        # transfer length. There is no platter speed or write bandwidth.
        return ("{\n" + s[s.index("  ATACmd("):].replace(
            "  ATAPIWritePktWord(bd,0,0xBB00,0xFFFF,0xFFFF,0,0,0);",
            "  if(!ATAPIWritePktWord(bd,0,0xBB00,0xFFFF,0xFFFF,0,0,0))return FALSE;"))
    if f.name == "ATANop":
        # Drop the device selection and command writes. Keep the source
        # readiness check against the mounted image without moving its cursor.
        return "{\n" + s[s.index("  return ATAWaitNotBUSY"):]
    if f.name == "ATAGetRes":
        # Use DVD sectors from the current position. Validate the entire
        # destination, including any one_read zero padding, before writing.
        # A partial final read still consumes one whole sector.
        return (s[:s.index("  bd->flags")]
                + """  if((_avail && _avail!=DVD_BLK_SIZE) || (timeout>0 && timeout<tS) ||
     !PortISOResponse(bd,buf,cnt,one_read))return FALSE;
""" + s[s.index("  bd->flags"):s.index("      avail=InU8")]
                .replace("  MemSet(buf,0,cnt);", "  if(one_read && cnt>DVD_BLK_SIZE)MemSet(buf,0,cnt);")
                + "      avail=DVD_BLK_SIZE;\n"
                + s[s.index("    if (avail)"):s.index("      if (avail&2)")]
                + """      if(!PortISOReadChunk(bd,buf,avail,overflow))return FALSE;
""" + s[s.index("      cnt-=avail;"):s.index("      while (overflow>0)")]
                + s[s.index("      if (one_read)"):].replace("      Yield;","      return FALSE;")
                .replace("ATAWaitNotBUSY(bd,timeout)","ATAWaitNotBUSY(bd,0)"))
    if f.name == "ATAPIStartStop":
        return (s[:s.index("  if (bd->flags")]
                .replace("  if (start)", "  if (timeout>0 && timeout<tS)return FALSE;\n  if (start)")
                + s[s.index("  ATACmd("):])
    if f.name == "ATAPIWaitReady":
        # A mounted image is immediately accessible. V5.03 invokes
        # StartStop(TRUE) before a read, including after a manual stop.
        return ("{\n  if (" + s[s.index("!ATAWaitNotBUSY"):s.index("    if (InU8")]
                + "  return TRUE;\n}")
    if f.name == "ATAPISeek":
        return ("""{
  if(!PortISORange(bd,NULL,0,0) || native_blk<0 ||
     native_blk>bd->max_blk/(DVD_BLK_SIZE/BLK_SIZE) ||
     !ATAPIWaitReady(bd,0))return FALSE;
""" + s[s.index("  ATACmd("):].replace(
            "  ATAPIWritePktWord(bd,0,0x2B00,native_blk>>16,native_blk,0,0,0);",
            "  if(!ATAPIWritePktWord(bd,0,0x2B00,native_blk>>16,native_blk,0,0,0))return FALSE;"))
    if f.name == "ATAPIReadTrackInfo":
        # Return one complete, read-only data extent in the ISO's packed,
        # big-endian CATAPITrack representation. The caller owns the result.
        return (s[:s.index("  if (ATAWaitNotBUSY")]
                .replace("  CATAPITrack *res=", """  if(!PortISORange(bd,NULL,0,0))return NULL;
  I64 last=ATAPIReadCapacity(bd);
  if(!last || blk<0 || blk>last)return NULL;
  CATAPITrack *res=""")
                .replace("  Bool unlock=", "  if(!res)return NULL;\n  Bool unlock=")
                + """  if(ATAPIWaitReady(bd,0)){
    res->track_info_len=EndianU16(sizeof(CATAPITrack)-2);
    res->track_lo=1;
    res->session_lo=1;
    res->misc1=0x0104;
    res->misc2=2;
    res->track_size=EndianU32(last+1);
    res->last_recorded=EndianU32(last);
""" + s[s.index("  } else {\n    Free(res);"):])
    if f.name == "ATAProbe":
        # CATARep identifies each page volume by its uppercase letter.
        # Retain the ISO's local descriptor and timed, non-retaining ID
        # read. Resolve that descriptor to the live device so the read
        # goes through its real RedSea locks and header validation.
        return (s[:s.index("  CBlkDev bd;")] + """  if(base0<'A' || base0>'Z' || base1 || unit)return BDT_NULL;
""" + s[s.index("  CBlkDev bd;"):s.index("  return ATAGetDevId(")]
                .replace("bd.type=BDT_ATAPI;", "bd.type=Let2BlkDevType(base0);")
                .replace("bd.base0=base0;", "bd.first_drv_let=base0;")
                .replace("bd.blk_size=DVD_BLK_SIZE;", "bd.blk_size=BLK_SIZE;")
                + """  CDrv *dv=PortReportDrive(bd.first_drv_let);
  if(!dv || dv->bd->type!=bd.type || dv->bd->blk_size!=bd.blk_size ||
     dv->bd->base0 || dv->bd->base1!=bd.base1 || dv->bd->unit!=bd.unit)
    return BDT_NULL;
""" + s[s.index("  return ATAGetDevId("):].replace("ATAGetDevId(&bd,", "ATAGetDevId(dv->bd,"))
    if f.name == "ATAGetDevId":
        # Read actual RedSea metadata through the kernel's locked BlkRead.
        # Return the already assigned volume type. Retained data has the
        # CRedSeaBoot layout and is owned by the mount, never the caller.
        return (s[:s.index("  if (bd->type!=")] + """  U16 *snapshot;
  if(!BlkDevChk(bd,FALSE) || (timeout>0 && timeout<tS))return res;
  CDrv *dv=PortReportDrive(bd->first_drv_let);
  if(!dv || dv->bd!=bd)return res;
""" + s[s.index("      id_record=ACAlloc("):s.index("      if (ATAGetRes(")]
            + """  if(!id_record)return res;
  if(BlkRead(dv,id_record,dv->drv_offset,1) &&
     (snapshot=PortMediaHeader(bd,id_record,keep_id_record))){
    res=bd->type;
    if(keep_id_record)bd->dev_id_record=snapshot;
  }
  Free(id_record);
  return res;
}""")
    if f.name == "ATAReadNativeMax":
        # CBlkDev.max_blk always uses 512-byte units. Only the optical
        # ATAPIReadCapacity interface uses 2048-byte native ISO sectors.
        return (s[:s.index("  if (bd->type==")] + s[s.index("    if (ATAGetDevId("):s.index("    else\n      BEqu(")]
                + """  if(!okay)return 0;
  CRedSeaBoot *br=bd->dev_id_record;
  res=br->drv_offset+br->sects-1;
""" + s[s.index("  return bd->max_blk=res;"):])
    if f.name == "ATAInit":
        # Refresh the retained metadata and check the header, including
        # both ISO descriptors on M:. Do not toggle any controller flags.
        return ("""{
  if(!BlkDevChk(bd,FALSE))return FALSE;
  CDrv *dv=PortReportDrive(bd->first_drv_let);
  if(!dv || dv->bd!=bd)return FALSE;
""" + s[s.index("  Bool unlock="):s.index("  if (bd->type==")]
            + s[s.index("  if (ATAReadNativeMax("):s.index("    ATABlkSel(")]
            + """    if(PortISOBound(bd))okay=ISOInit(dv,16*(DVD_BLK_SIZE/BLK_SIZE));
    else okay=RedSeaValidate(dv->drv_let);
  }
""" + s[s.index("  if (unlock)"):])
    if f.name == "ATAPIWriteBlks":
        # V5.03 writes U32 batches, clips the final batch to the end of
        # the buffer, and accounts in RedSea blocks. Preflight the entire
        # native-sector span against a private, unmounted output stream.
        return (s[:s.index("  ATAWaitNotBUSY(")]
                + """  I64 batch=PortISOWriteChunk(bd,buf,native_blk,cnt,0);
  if(!batch)return FALSE;
  bd->flags|=BDF_LAST_WAS_WRITE;
"""
                + s[s.index("  buf2=buf+"):s.index("    ATAWaitDRQ(")]
                + "    U32s_avail=batch;\n"
                + s[s.index("    if (buf+U32s_avail"):s.rindex("  ATAWaitNotBUSY(")]
                  .replace("buf+U32s_avail<<2","buf+(U32s_avail<<2)")
                  .replace("RepOutU32(buf,U32s_avail,bd->base0+ATAR0_DATA);",
                           "if(!PortISOWriteChunk(bd,buf,native_blk,cnt,U32s_avail))return FALSE;")
                + "  return TRUE;\n}")
    # Sync and close contain only controller commands in V5.03. Their
    # browser replacements seal a complete, byte-verified data image and
    # publish it via the regular MountFile and ISOInit path. There are
    # no numbered tracks or second physical close operation.
    if f.name == "ATAPISync":
        return "{return PortISOWriteCheck(bd,1);}"
    if f.name == "ATAPIClose":
        return """{
  if(close_field!=0x200 || track || !PortISOWriteCheck(bd,2))return FALSE;
  return MountFile(bd->file_dsk_name)=='M';
}"""
    if f.name == "ATAPIReadCapacity":
        # Return the final native LBA (zero-based), plus the block size.
        # The mounted geometry was checked against the ISO volume header.
        return ("{\n  if(!PortISORange(bd,_blk_size,0,0))return 0;\n"
                + s[s.index("  Bool unlock="):s.index("  U32 buf[2];")]
                + "  I64 last=(bd->max_blk+1)/(DVD_BLK_SIZE/BLK_SIZE)-1;\n"
                + s[s.index("  if (unlock)"):]
                    .replace("EndianU32(buf[1])","DVD_BLK_SIZE")
                    .replace("EndianU32(buf[0])","last"))
    if f.name == "ATAPIReadBlks2":
        # Select a checked request, then use the original result loop,
        # accounting and unlock. Expiration is tested before the first
        # byte. An accepted in-memory request completes synchronously.
        head = s[:s.index("  if (ATAPIWaitReady")].replace(
            "if (cnt<=0)", "if (cnt<=0 || !PortISORange(bd,NULL,0,0))")
        read = s[s.index("ATAGetRes(bd,timeout,buf,"):s.index("//  ATAPIStartStop")]
        return (head + "  if (ATAPIWaitReady(bd,timeout)) {\n"
                + "    if (PortISOSelect(bd,buf,native_blk,cnt) &&\n        "
                + read.replace("bd->blk_size", "DVD_BLK_SIZE").replace(
                    "ATAGetRes(bd,timeout,", "ATAGetRes(bd,0,")
                + s[s.index("  if (lock && unlock)"):])
    if f.name == "ATAPIReadBlks":
        # Keep the ISO's read window, alignment and end clipping. A
        # non-multiple-of-four max_reads needs room for the final sector.
        # Propagate failure before touching the logical destination.
        prefix = s[:s.index("    retry=4;")]
        prefix = (prefix.replace("  CDrv *dv=Let2Drv(bd->first_drv_let);",
                                 """  if(cnt<=0 || !PortISORange(bd,buf,blk,cnt))return FALSE;
  CDrv *dv=Let2Drv(bd->first_drv_let);
  Bool res=FALSE;""")
                  .replace("retry,spc=bd->blk_size","spc=DVD_BLK_SIZE")
                  .replace("l2=bd->max_reads<<1+spc<<1","l2=(bd->max_reads<<1)+(spc<<1)")
                  .replace("MAlloc(l2<<BLK_SIZE_BITS);",
                           "MAlloc(((l2+spc-1)/spc)*DVD_BLK_SIZE);\n  if(!dvd_buf)return FALSE;"))
        read = s[s.index("ATAPIReadBlks2(bd,0,"):].split(";")[0]
        copy = s[s.index("    MemCpy("):s.index("  }\n  Free(")]
        return (prefix + "    if("+read+"){\n  " +
                copy.replace("dvd_buf+(blk-blk2)<<BLK_SIZE_BITS","dvd_buf+((blk-blk2)<<BLK_SIZE_BITS)")
                + "      res=TRUE;\n    }\n  }\n  Free(dvd_buf);\n  return res;\n}")
    return s


def init(s):
    # ISO descriptors live before the RedSea partition. Read them through
    # ATAPIReadBlks2 without ever clearing the guest CDrv. Validate both
    # endian copies of the published size, block size and root. The data
    # format has no optional boot record, so sector 18 must terminate it.
    head = s[:s.index("  CISODirEntry *de;")].replace("bd->blk_size","DVD_BLK_SIZE")
    head = head.replace("  CBlkDev *bd=", """  if(!dv || dv!=PortReportDrive('M') || blk!=16*(DVD_BLK_SIZE/BLK_SIZE) ||
     !PortISORange(dv->bd,NULL,0,0))return FALSE;
  CBlkDev *bd=""")
    check=s[s.index("      buf[0]"):s.index("\t    case ISOT_BOOT_RECORD:")]
    check=check.replace("      buf[0](U32)=iso->id[0](U32);\n      buf[4](U16)=iso->id[4](U8);",
                        "      MemCpy(buf,iso->id,5);buf[5]=0;")
    free=s[s.index("di_done:"):s.index("  } catch")]
    free=free.replace("      DrvUnlock(dv);", "      {DrvUnlock(dv);if(held)BlkDevLock(bd);}")
    return head + """  CPalindromeU32 *de;
  CRedSeaBoot *br=iso;
  I64 size=0,root=0;
  Bool unlock,res=FALSE,held=bd->owning_task==Fs;
  U8 buf[8];
  if(!iso)return FALSE;
  unlock=DrvLock(dv);
  while(i<=18){
    if(!ATAPIReadBlks2(bd,0,iso,i,1,TRUE) || iso->version!=1)goto di_done;
""" + check + """            case ISOT_PRI_VOL_DESC:
            case ISOT_SUPPLEMENTARY_DESC:
              if(iso->type!=i-15 || iso->file_structure_version!=1 ||
                iso->vol_set_size.little!=1 || iso->vol_set_size.big!=EndianU16(1) ||
                iso->vol_seq_num.little!=1 || iso->vol_seq_num.big!=EndianU16(1) ||
                iso->log_block_size.little!=DVD_BLK_SIZE ||
                iso->log_block_size.big!=EndianU16(DVD_BLK_SIZE) ||
                MemCmp(iso->publisher_id,"TempleOS RedSea",16))goto di_done;
              de=&iso->root_dir_record;
              if(de->big!=EndianU32(de->little) ||
                 iso->vol_space_size.big!=EndianU32(iso->vol_space_size.little))
                goto di_done;
              if(i==16){
                size=iso->vol_space_size.little*spc;
                root=de->little;
              }else if(size!=iso->vol_space_size.little*spc || root!=de->little)
                goto di_done;
              break;
            case ISOT_TERMINATOR:
              if(i!=18 || size!=bd->max_blk+1)goto di_done;
              drv_offset=(i+1)*spc;
              if(drv_offset!=dv->drv_offset || size-drv_offset!=dv->size ||
                 !ATAPIReadBlks2(bd,0,br,i+1,1,TRUE) ||
                 br->drv_offset!=drv_offset || br->sects!=dv->size ||
                 br->bitmap_sects!=(dv->size+4095)/4096 ||
                 root!=drv_offset+1+br->bitmap_sects || root!=br->root_clus ||
                 !RedSeaValidate(dv->drv_let))goto di_done;
              if(!dv->cur_fat_blk){
                if(!(bd->flags&BDF_INIT_IN_PROGRESS))goto di_done;
                RedSeaInit(dv);
              }
              if(dv->root_clus!=root || MSize(dv->cur_fat_blk)!=BLK_SIZE ||
                 dv->data_area!=root-1 || dv->spc!=1 ||
                 dv->fat1!=drv_offset+1 || dv->fat2!=dv->fat1)goto di_done;
              res=TRUE;
              goto di_done;
            default:goto di_done;
          }
          break;
        default:goto di_done;
      }
      i++;
    }
""" + free + "  return res;\n}"

PROBE = "Kernel/BlkDev/DskATAId.HC"
DISCOVERY = ("BootDVDProbe", "BootDVDProbeAll")


def discover(f, s):
    # Only the pinned read-only data image is an optical candidate in
    # this port. Accept the drive used to select it, or M: itself.
    if f.name == "BootDVDProbeAll":
        return (s[:s.index("  I64 d1")] + """  I64 i;
  CDrv *dv;
  if(!BlkDevChk(bd,FALSE))return FALSE;
  dv=PortReportDrive(bd->first_drv_let);
  if(!dv || dv->bd!=bd)return FALSE;
  for(i='M';i<='P';i++){
    dv=Let2Drv(i,FALSE);
    if(!dv || !PortISOBound(dv->bd))continue;
    bd=dv->bd;
    """ + s[s.index("if (BootDVDProbe(bd))"):s.index("return TRUE;")+len("return TRUE;")] + """
  }
  return FALSE;
}""")
    # Preserve the native-sector read, retry and identity check. The
    # primary descriptor and the two actual source files replace the
    # old address calculation and CKernel.compile_time comparison.
    return (s[:s.index('  "Port:')].replace(
        "  U8 *img=", "  if(!PortISORange(bd,NULL,0,0))return FALSE;\n  U8 *img=")
        + r'''  U8 *p;
  I64 bytes;
  CISOPriDesc *desc=img;
  if(!img)return FALSE;
  if (ATAPIStartStop(bd,tS+5.0,TRUE)) {
''' + s[s.index("      for (i=0;i<2;i++)"):s.index("if ((img+")]
      .replace("sys_boot_blk,1,FALSE","16,1,TRUE")
        + r'''if(desc->type!=ISOT_PRI_VOL_DESC || desc->version!=1 ||
           MemCmp(desc->id,"CD001",5))break;
        bytes=0;
        p=FileRead("M:/Kernel/KMain.HC",&bytes);
        res=p && PortISOEntry(0,p,bytes);
        Free(p);
        if(!res)break;
        bytes=0;
        p=FileRead("M:/Compiler/CMain.HC",&bytes);
        res=p && PortISOEntry(1,p,bytes);
        Free(p);
        break;
      }
    }
  }
  if(res)"M: matching kernel and compiler entry sources.\n";
  else "M: data image without matching entry sources.\n";
''' + s[s.index("  Free(img);"):])
