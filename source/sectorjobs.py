"""V5.03 logical block requests. No controller commands or physical I/O."""

# The drive and device locks must refer to the same letter and task.
# A nested request must not drop either of the caller's locks.
CHECK = """  if(!DrvChk(dv,FALSE) || cnt<0 || blk<0)return FALSE;
  CBlkDev *bd=dv->bd;
  if(!bd || Let2Drv(dv->drv_let,FALSE)!=dv || Let2BlkDev(dv->drv_let,FALSE)!=bd ||
     bd->lock_fwding || bd->first_drv_let!=dv->drv_let)return FALSE;
  if((dv->owning_task && dv->owning_task!=Fs) ||
     (bd->owning_task && bd->owning_task!=Fs) ||
     Bt(&dv->locked_flags,DVlf_LOCKED)!=(dv->owning_task!=NULL) ||
     Bt(&bd->locked_flags,BDlf_LOCKED)!=(bd->owning_task!=NULL))return FALSE;
  Bool held=bd->owning_task==Fs;"""
RELEASE = "{DrvUnlock(dv);if(held)BlkDevLock(bd);}"


def request(s):
    # Select the original call to the transfer loop, without dispatching
    # by hardware type. The class of each volume is only metadata here.
    name="ATARBlks" if "res=ATARBlks(" in s else "ATAWBlks"
    call=s[s.index("res="+name):].splitlines()[0]
    start=s.index("    if (bd->flags & BDF_READ_CACHE)") if name=="ATARBlks" else s.index("    if (cnt>0)")
    s=s[:start]+"    else {\n      "+call+"\n      if(res)bd->last_time=tS;\n    }\n"+s[s.index("    if (unlock)",start):]
    s=s.replace("  CBlkDev *bd=dv->bd;",CHECK).replace("  DrvChk(dv);","")
    s=s.replace("    BlkDevInit(bd);", """    if(!unlock && dv->owning_task!=Fs)return FALSE;
    if(!BlkDevInit(bd))res=FALSE;
    else""")
    s=s.replace("throw('Drv');","res=FALSE;").replace("throw('BlkDev');","res=FALSE;\n    else")
    return s.replace("      DrvUnlock(dv);","      "+RELEASE)


def batches(f,s):
    # Retain DskATA.HC's count limits, sector and buffer progression, and
    # write accounting. The lower-level physical routines are never linked.
    # Validate the complete span before copying even the first chunk.
    read=f.name=="ATARBlks"
    call="PortDataRead" if read else "PortDataWrite"
    loop=s[s.index("  while (cnt>0)"):s.index("    if (bd->type==BDT_ATAPI)")]
    # Keep oversized software limits within the source selector width.
    # A native optical read has its own limits and 2048-byte addressing.
    loop+="    if(n>256 && !(bd->flags&BDF_EXT_SIZE) && !PortISOBound(bd))n=256;\n"
    advance=s[s.index("    buf+="):s.index("  }\n",s.index("    buf+="))]
    single="ATAReadBlks" if read else "ATAWriteBlks"
    request=s[s.index(single+"(bd,buf,blk,n)"):].split(";")[0]
    transfer="    if(!"+request+")goto done;\n"
    if read:
        # Only the mounted read-only ISO has native optical sectors.
        # ATAPIReadBlks2 counts the underlying 512-byte blocks it fetched.
        iso=s[s.index("ATAPIReadBlks(bd,buf,blk,n)"):].split(";")[0]
        transfer=("    if(PortISOBound(bd)){\n      if(!"+iso+")goto done;\n"
                  "    }else{\n  "+transfer+"    }\n")
    return ("{\n"+CHECK+"""
  Bool unlock=FALSE,res=FALSE;
  I64 n;
  if(!cnt)return TRUE;
  if(!dv->owning_task)unlock=DrvLock(dv);
  if(!"""+call+"(dv,buf,blk,cnt,TRUE))goto done;\n"+loop+
            transfer+advance+
            """  }
  res=TRUE;
done:
  if(unlock)"""+RELEASE+"\n  return res;\n}")


def direct(f,s):
    # T: and A: expose the ISO low-level single-batch interfaces. Their
    # backing memory is synchronous. There is no retry loop or port access.
    # Mode 2 either checks an enclosing ATARBlks/ATAWBlks range or starts
    # a fresh checked span when this entry point was called directly.
    read=f.name=="ATAReadBlks"
    limit="max_reads" if read else "max_writes"
    hook="PortDataRead" if read else "PortDataWrite"
    lock=s[s.index("  Bool unlock=BlkDevLock"):].splitlines()[0]
    selection=s[s.index("ATABlkSel(bd,blk,cnt);"):].splitlines()[0]
    start="""{
  if(!BlkDevChk(bd,FALSE) || PortISOBound(bd) || cnt<=0 || blk<0)return FALSE;
  CDrv *dv=PortReportDrive(bd->first_drv_let);
  if(!dv || dv->bd!=bd || cnt>bd->"""+limit+""" ||
      (dv->owning_task && dv->owning_task!=Fs) ||
      Bt(&dv->locked_flags,DVlf_LOCKED)!=(dv->owning_task!=NULL))return FALSE;
  I64 offset_bytes;
  Bool release=FALSE,res=FALSE;
""" + lock + """
  if(!dv->owning_task)release=DrvLock(dv);
  offset_bytes=""" + selection + """
  if(offset_bytes<0)goto finish_batch;
  if(!"""+hook+"""(dv,buf,blk,cnt,2))goto finish_batch;
"""
    if read:
        body=("  if(!PortDataRead(dv,buf,offset_bytes,cnt,FALSE))goto finish_batch;\n"
               +s[s.index("  blkdev.read_cnt+="):s.index("  if (unlock)")])
    else:
        # The original loop advances by a single sector after each
        # successful write. The caller performs bulk write accounting.
        move=s[s.index("    sects_avail=1;"):s.index("    retries=3;")]
        move=move.replace("    RepOutU32(buf,U32s_avail,bd->base0+ATAR0_DATA);",
                          """    if(!PortDataWrite(dv,buf,offset_bytes,sects_avail,FALSE))goto finish_batch;
    offset_bytes+=sects_avail*BLK_SIZE;""")
        body="  I64 sects_avail,U32s_avail;\n  while (cnt>0) {\n"+move+"  }\n"
    return (start+body+"""  res=TRUE;
finish_batch:
  if(release){DrvUnlock(dv);if(!unlock)BlkDevLock(bd);}
  else """+s[s.index("if (unlock) BlkDevUnlock(bd);"):].splitlines()[0]+"""
  return res;
}""")
