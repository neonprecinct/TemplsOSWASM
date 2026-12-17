"""Specialize the disc's archive compressor, free-space report and bounded memory dump."""


def lower_archives():
    unit_arc = "Kernel/Compress"
    # The ISO includes a high-level reference implementation immediately before
    # the native binding. Only the HolyC comment is used, never the assembly.
    entry = src(unit_arc).split("/****", 1)[1].split("****/", 1)[0].strip()
    assert entry.startswith("U0 ArcEntryGet(") and entry.endswith("}")
    # Follow hash links as pointers to links rather than punning the head cell.
    entry = entry.replace("CArcEntry *tmp,*tmp1;", "CArcEntry *tmp,**link;")
    p = entry.index("      tmp1=&c->hash")
    q = entry.index("    }\n    c->free_idx", p)
    entry = entry[:p] + """      tmp->used=FALSE;
      link=&c->hash[tmp->basecode];
      while (*link) {
        if (*link==tmp) {
          *link=tmp->next;
          break;
        } else link=&(*link)->next;
      }
""" + entry[q:]
    parts = [entry]
    arc_names = [
        "ArcDetermineCompressionType",
        "ArcCompressBuf",
        "ArcFinishCompression",
        "ArcExpandBuf",
        "ArcCtrlNew",
        "ArcCtrlDel",
        "ExpandBuf",
        "CompressBuf",
    ]
    for name in arc_names:
        code = fn(unit_arc, name)
        # HolyC permits a pointer to the hash slot to serve as a fake list
        # entry. The equivalent C update needs only the slot itself.
        code = re.sub(
            r"tmp1=&c->hash\[(\w+)\];\s*tmp->next=tmp1->next;\s*tmp1->next=tmp;",
            r"tmp->next=c->hash[\1];c->hash[\1]=tmp;tmp->used=TRUE;",
            code,
        )
        code = code.replace("*tmp,*tmp1;", "*tmp;").replace("U32_MAX", "0xFFFFFFFFu")
        if name in ("ArcFinishCompression", "ArcCompressBuf"):
            # The next code can be one bit wider at a dictionary transition.
            code = code.replace(
                "c->dst_pos+c->cur_bits_in_use", "c->dst_pos+c->next_bits_in_use"
            )
            code = code.replace("BFieldOrU32(c->dst_buf,c->dst_pos,", "arcBitsPut(c,")
            if name == "ArcCompressBuf":
                code = code.replace(
                    "  src_ptr=", "  if(!c->src_size)return;\n  src_ptr=", 1
                )
        elif name == "ArcExpandBuf":
            code = re.sub(
                r"BFieldExtU32\(c->src_buf,c->src_pos,\s*c->next_bits_in_use\)",
                "arcBitsGet(c)",
                code,
            )
            code = code.replace(
                "      *dst_ptr++=lastcode;",
                "      if(lastcode>=c->min_table_entry)return;\n      *dst_ptr++=lastcode;",
            )
            code = code.replace(
                "      while (code>=c->min_table_entry) {",
                """      while (code>=c->min_table_entry) {
        if (code>=(1<<ARC_BITS_MAX) || !c->compress[code].used ||
            c->stk_ptr-c->stk_base >= (1<<ARC_BITS_MAX)-1) return;""",
            )
            code = code.replace(
                "      *c->stk_ptr++=code;",
                "      if(c->stk_ptr-c->stk_base >= (1<<ARC_BITS_MAX))return;\n      *c->stk_ptr++=code;",
            )
        elif name == "ArcCtrlNew":
            code = code.replace("compression_type=CT_8_BIT", "compression_type")
            code = code.replace(
                "c=CAlloc(sizeof(CArcCtrl));",
                "c=(CArcCtrl*)CAlloc(sizeof(CArcCtrl),NULL);if(!c)return NULL;",
            )
            code = code.replace(
                "c->stk_base=MAlloc(1<<ARC_BITS_MAX);",
                "c->stk_base=MAlloc(1<<ARC_BITS_MAX,NULL);if(!c->stk_base){Free((U8*)c);return NULL;}",
            )
            # Archive verification uses the same V5.03 dictionary setup
            # with a bounded stack, without touching the running guest heap.
            p = code.index("  if (compression_type==CT_7_BIT)")
            q = code.index("  return c;", p)
            parts.append("void arcInit(CArcCtrl *c,I64 compression_type) {\n" + code[p:q] + "}")
            code = code[:p] + "  arcInit(c,compression_type);\n" + code[q:]
        elif name == "ArcCtrlDel":
            code = code.replace("Free(c);", "Free((U8*)c);")
        elif name == "ExpandBuf":
            code = code.replace("mem_task=NULL", "mem_task")
            p = code.index("  if (!(CT_NONE")
            q = code.index("  res=MAlloc")
            code = code[:p] + code[q:]
            code = code.replace(
                "res[arc->expanded_size]=0;",
                "if(!res)return NULL;\n  res[arc->expanded_size]=0;",
            )
            code = code.replace(
                "switch [arc->compression_type]", "switch (arc->compression_type)"
            )
            code = code.replace("MemCpy(res,&arc->body", "memcpy(res,arc->body")
            code = code.replace(
                "c=ArcCtrlNew(TRUE,arc->compression_type);",
                "c=ArcCtrlNew(TRUE,arc->compression_type);if(!c){Free(res);return NULL;}",
            )
            code = code.replace("c->src_buf=arc;", "c->src_buf=(U8*)arc;")
            # A last code ending exactly at a width transition can have an
            # extra zero byte (Load.HC.Z and F64FileGen.HC.Z on this ISO).
            code = code.replace(
                "      ArcCtrlDel(c);",
                """      if(c->dst_pos!=arc->expanded_size || !arcAtEnd(c)){Free(res);res=NULL;}
      ArcCtrlDel(c);""",
            )
        elif name == "CompressBuf":
            code = code.replace("mem_task=NULL", "mem_task")
            code = code.replace(
                "  c->src_size=size;", "  if(!c)return NULL;\n  c->src_size=size;"
            )
            code = code.replace(
                "c->dst_buf=CAlloc(c->dst_size>>3);",
                """if((c->dst_size>>3)<=sizeof readbuf){
    // Reuse the synchronous disk scratch area for non-escaping output.
    // Guest inputs must be live allocations or literals and cannot alias it.
    c->dst_buf=readbuf;
    memset(readbuf,0,c->dst_size>>3);
  } else {
    c->dst_buf=CAlloc(c->dst_size>>3,NULL);
    if(!c->dst_buf){ArcCtrlDel(c);return NULL;}
  }""",
            )
            code = code.replace(
                "if (ArcFinishCompression(c)", "if (size && ArcFinishCompression(c)"
            )
            code = code.replace("arc=MAlloc(", "arc=(CArcCompress*)MAlloc(")
            code = code.replace(
                "    MemCpy(arc,", "    if(!arc)goto done;\n    memcpy(arc,"
            )
            code = code.replace(
                "    MemCpy(&arc->body,src,size);",
                "    if(!arc)goto done;\n    if(size)memcpy(arc->body,src,size);",
            )
            code = code.replace(
                "  Free(c->dst_buf);",
                "done:\n  if(c->dst_buf!=readbuf)Free(c->dst_buf);",
            )
        parts.append(code)

    free_space = fn("Adam/ABlkDev/DskChk", "RedSeaUnusedDrvSpace")
    free_space = (
        free_space[: free_space.index("  } catch")]
        + free_space[free_space.index("  return res*BLK_SIZE") :]
    )
    free_space = free_space.replace("U8 drv_let=0", "U8 drv_let").replace(
        "CDrv *dv=Let2Drv(drv_let);",
        "CDrv *dv=gdBacking(gdLet2Drv(drv_let,FALSE));\n  if(!dv)return 0;",
    )
    free_space = free_space.replace("  try {", "")
    free_space = free_space.replace(
        "i=((l+7)>>3+BLK_SIZE-1)>>BLK_SIZE_BITS;",
        "i=(((l+7)>>3)+BLK_SIZE-1)>>BLK_SIZE_BITS;",
    )
    free_space = free_space.replace(
        "bitmap=MAlloc(i<<BLK_SIZE_BITS);",
        "bitmap=MAlloc(i<<BLK_SIZE_BITS,NULL);if(!bitmap)return 0;",
    )
    free_space = free_space.replace(
        "BlkRead(dv,bitmap,dv->fat1,i);",
        "if(!BlkRead(dv,bitmap,dv->fat1,i)){Free(bitmap);return 0;}",
    )
    free_space = free_space.replace("!Bt(bitmap,i)", "!(bitmap[i>>3]&(1u<<(i&7)))")
    parts.append(free_space)
    drv = fn("Adam/ABlkDev/DskChk", "DrvUnused")
    p = drv.index("  CDrv *dv=")
    q = drv.index("  switch (dv->fs_type)")
    drv = (
        drv[:p]
        + """  CDrv *dv=gdBacking(gdLet2Drv(drv_let,FALSE));
  if(!dv)return 0;
  I64 res=0;
"""
        + drv[q : drv.index("    case FSt_FAT32")]
        + """  }
  return res;
}"""
    )
    parts.append(drv.replace("U8 drv_let=0", "U8 drv_let"))

    # The diagnostic D command displays guest bytes. Addresses have already
    # been checked against live allocations or read-only literals at dispatch.
    dump = fn("Kernel/KDbg", "D").replace(
        "I64 cnt=0x80,Bool show_offset=TRUE", "I64 cnt,Bool show_offset"
    )
    dump = (
        dump.replace('"%08X\x1f",ptr-addr;', "arcHex(ptr-addr,8);")
        .replace('"%010X\x1f",ptr;', "arcHex((U32)ptr,10);")
        .replace('"%02X ",ptr[i];', "arcHex(ptr[i],2);")
    )
    dump = (
        dump.replace('"\x1f\x1f\x1f";', 'puts1("   ");')
        .replace("CH_SHIFT_SPACE", "32")
        .replace("CH_BACKSPACE", "127")
    )
    dump = dump[: dump.index("      '' ch;")] + """      RawPutChar(ch);
""" + dump[dump.index("    '\\n';") - 6 :]
    dump = dump.replace("'\\n';", "RawPutChar(10);")
    parts.append(dump.replace("U0 D(", "U0 arcDump("))
    parts.append(
        fn("Kernel/KDbg", "Dm")
        .replace("I64 cnt=0x80", "I64 cnt")
        .replace("Dm(", "arcDumpAddr(")
        .replace("  D(", "  arcDump(")
    )

    # The ordinary writable DocRead rejects binary documents to preserve their
    # attachments. LineRep only needs the textual prefix for counting.
    line = fn("Adam/Opt/Utils/LineRep", "LineRep1")
    line = line.replace("CDirEntry", "GfEntry").replace("CDoc", "GDoc")
    line = line.replace(
        "doc=DocRead(tmpde->full_name);", "doc=arcTextDoc(tmpde->full_name);"
    )
    line = line.replace(
        "if (doc->head.next!=doc)", "if (doc && doc->head.next!=(U32)doc)"
    )
    line = line.replace("doc->head.last->y", "GE(doc->head.last)->y")
    line = line.replace("DocDel(doc);", "if(doc)GDocDel(doc);")
    line = line.replace(
        "tmpde->user_data=i;", "tmpde->user_data=(U8*)(U32)i;tmpde->data_hi=0;"
    )
    parts.append(line)
    # Kernel/BlkDev/DskFile: specialize FileWrite to the current drive
    # after resolving an expanded ISO alias to its existing directory slot.
    writer = fn("Kernel/BlkDev/DskFile", "FileWrite")
    writer = writer[
        writer.index("    attr=FileAttr") : writer.index("    switch (dirc->dv")
    ]
    writer = writer.replace("dirc->mask", "dest").replace("cdt=Now", "cdt=fileNow()")
    writer = writer.replace(
        "fbuf=CompressBuf(fbuf,size);",
        """CArcCompress *arc=CompressBuf(fbuf,size,NULL);
      if(!arc)return 0;
      fbuf=(U8*)arc;""",
    ).replace("fbuf(CArcCompress *)->", "arc->")
    parts.append(
        """I64 writeRedSeaFile(char *dir,char *existing,char *dest,
                         U8 *fbuf,I64 size,I64 cdt,I64 attr){
  U8 *fbuf2;
  I64 c=0;
"""
        + writer
        + """
  if(size<sizeof readbuf)
    c=RedSeaFileWrite(pathDrive(dir),(U8*)dir,(U8*)existing,fbuf,size,cdt,attr);
  Free(fbuf2);
  return c;
}"""
    )
    save("archivecode", "\n".join("static " + s + "\n" for s in parts))
    save(
        "archivedefs",
        """{"DrvUnused",1470,0,1,0},
{"RedSeaUnusedDrvSpace",1471,0,1,0},
{"CompressBuf",1472,2,3,0},
{"ExpandBuf",1473,1,2,0},
{"D",1474,1,3,1},
{"Dm",1475,1,2,1},
{"ArcDetermineCompressionType",1476,2,2,0},
{"LineRep1",1477,1,1,0},
{"PortArcSpan",1478,3,3,0},
""",
    )
    save(
        "archivecalls",
        """case 1470: return DrvUnused(a);
case 1471: return RedSeaUnusedDrvSpace(a);
case 1472: return arcEncode(a,b,c);
case 1473: return arcDecode(a,b);
case 1474: case 1475:{
  if(b<0||b>1048576)return 0;
  U8 *p=checked(a,b,0);
  if(p){if(id==1474)arcDump(p,b,c);else arcDumpAddr(p,b);}
  return 0;
}
case 1477:return LineRep1(gfSafeTree(a,1));
case 1478:return b>=0 && b<=sizeof readbuf && (!b || available(a,c!=0)>=b);
case 1476:return b>=0 && b<=sizeof readbuf && checked(a,b,0)?ArcDetermineCompressionType((U8*)(U32)a,b):0;
""",
    )


lower_archives()
