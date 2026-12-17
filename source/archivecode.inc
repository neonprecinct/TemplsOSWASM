static U0 ArcEntryGet(CArcCtrl *c)
{
  I64 i;
  CArcEntry *tmp,**link;

  if (c->entry_used) {
    i=c->free_idx;

    c->entry_used=FALSE;
    c->cur_entry=c->next_entry;
    c->cur_bits_in_use=c->next_bits_in_use;
    if (c->next_bits_in_use<ARC_BITS_MAX) {
      c->next_entry = &c->compress[i++];
      if (i==c->free_limit) {
	c->next_bits_in_use++;
	c->free_limit=1<<c->next_bits_in_use;
      }
    } else {
      do if (++i==c->free_limit)
	  i=c->min_table_entry;
      while (c->hash[i]);
      tmp=&c->compress[i];
      c->next_entry=tmp;
      tmp->used=FALSE;
      link=&c->hash[tmp->basecode];
      while (*link) {
        if (*link==tmp) {
          *link=tmp->next;
          break;
        } else link=&(*link)->next;
      }
    }
    c->free_idx=i;
  }
}

static I64 ArcDetermineCompressionType(U8 *src,I64 size)
{
  while (size--)
    if (*src++&0x80)
      return CT_8_BIT;
  return CT_7_BIT;
}

static U0 ArcCompressBuf(CArcCtrl *c)
{//Use $LK,"CompressBuf",A="MN:CompressBuf"$() unless doing more than one buf.
  CArcEntry *tmp;
  I64 ch,basecode;
  U8 *src_ptr,*src_limit;

  if(!c->src_size)return;
  src_ptr=c->src_buf+c->src_pos;
  src_limit=c->src_buf+c->src_size;

  if (c->saved_basecode==0xFFFFFFFFu)
    basecode=*src_ptr++;
  else
    basecode=c->saved_basecode;

  while (src_ptr<src_limit && c->dst_pos+c->next_bits_in_use<=c->dst_size) {
    ArcEntryGet(c);
ac_start:
    if (src_ptr>=src_limit) goto ac_done;
    ch=*src_ptr++;
    if (tmp=c->hash[basecode])
      do {
	if (tmp->ch==ch) {
	  basecode=tmp-&c->compress[0];
	  goto ac_start;
	}
      } while (tmp=tmp->next);

    arcBitsPut(c,basecode);
    c->dst_pos+=c->cur_bits_in_use;

    c->entry_used=TRUE;
    tmp=c->cur_entry;
    tmp->basecode=basecode;
    tmp->ch=ch;
    tmp->next=c->hash[basecode];c->hash[basecode]=tmp;tmp->used=TRUE;

    basecode=ch;
  }
ac_done:
  c->saved_basecode=basecode;
  c->src_pos=src_ptr-c->src_buf;
}

static Bool ArcFinishCompression(CArcCtrl *c)
{//Do closing touch on archivew ctrl struct.
  if (c->dst_pos+c->next_bits_in_use<=c->dst_size) {
    arcBitsPut(c,c->saved_basecode);
    c->dst_pos+=c->next_bits_in_use;
    return TRUE;
  } else
    return FALSE;
}

static U0 ArcExpandBuf(CArcCtrl *c)
{//Use $LK,"ExpandBuf",A="MN:ExpandBuf"$() unless you know what you're doing.
  U8 *dst_ptr,*dst_limit;
  I64 basecode,lastcode,code;
  CArcEntry *tmp;

  dst_ptr=c->dst_buf+c->dst_pos;
  dst_limit=c->dst_buf+c->dst_size;

  while (dst_ptr<dst_limit && c->stk_ptr!=c->stk_base)
    *dst_ptr++ = * -- c->stk_ptr;

  if (c->stk_ptr==c->stk_base && dst_ptr<dst_limit) {
    if (c->saved_basecode==0xFFFFFFFFu) {
      lastcode=arcBitsGet(c);
      c->src_pos+=c->next_bits_in_use;
      if(lastcode>=c->min_table_entry)return;
      *dst_ptr++=lastcode;
      ArcEntryGet(c);
      c->last_ch=lastcode;
    } else
      lastcode=c->saved_basecode;
    while (dst_ptr<dst_limit && c->src_pos+c->next_bits_in_use<=c->src_size) {
      basecode=arcBitsGet(c);
      c->src_pos+=c->next_bits_in_use;
      if (c->cur_entry==&c->compress[basecode]) {
	*c->stk_ptr++=c->last_ch;
	code=lastcode;
      } else
	code=basecode;
      while (code>=c->min_table_entry) {
        if (code>=(1<<ARC_BITS_MAX) || !c->compress[code].used ||
            c->stk_ptr-c->stk_base >= (1<<ARC_BITS_MAX)-1) return;
	*c->stk_ptr++=c->compress[code].ch;
	code=c->compress[code].basecode;
      }
      if(c->stk_ptr-c->stk_base >= (1<<ARC_BITS_MAX))return;
      *c->stk_ptr++=code;
      c->last_ch=code;

      c->entry_used=TRUE;
      tmp=c->cur_entry;
      tmp->basecode=lastcode;
      tmp->ch=c->last_ch;
      tmp->next=c->hash[lastcode];c->hash[lastcode]=tmp;tmp->used=TRUE;

      ArcEntryGet(c);
      while (dst_ptr<dst_limit && c->stk_ptr!=c->stk_base)
	*dst_ptr++ = * -- c->stk_ptr;
      lastcode=basecode;
    }
    c->saved_basecode=lastcode;
  }
  c->dst_pos=dst_ptr-c->dst_buf;
}

static void arcInit(CArcCtrl *c,I64 compression_type) {
  if (compression_type==CT_7_BIT)
    c->min_bits=7;
  else
    c->min_bits=8;
  c->min_table_entry=1<<c->min_bits;
  c->free_idx=c->min_table_entry;
  c->next_bits_in_use=c->min_bits+1;
  c->free_limit=1<<c->next_bits_in_use;
  c->saved_basecode=0xFFFFFFFFu;
  c->entry_used=TRUE;
  ArcEntryGet(c);
  c->entry_used=TRUE;
}

static CArcCtrl *ArcCtrlNew(Bool expand,I64 compression_type)
{//MAlloc archive ctrl struct.
  CArcCtrl *c;
  c=(CArcCtrl*)CAlloc(sizeof(CArcCtrl),NULL);if(!c)return NULL;
  if (expand) {
    c->stk_base=MAlloc(1<<ARC_BITS_MAX,NULL);if(!c->stk_base){Free((U8*)c);return NULL;}
    c->stk_ptr=c->stk_base;
  }
  arcInit(c,compression_type);
  return c;
}

static U0 ArcCtrlDel(CArcCtrl *c)
{//Free archive ctrl struct.
  Free(c->stk_base);
  Free((U8*)c);
}

static U8 *ExpandBuf(CArcCompress *arc,CTask *mem_task)
{//See $LK,"::/Demo/Dsk/SerializeTree.HC"$.
  CArcCtrl *c;
  U8 *res;

  res=MAlloc(arc->expanded_size+1,mem_task);
  if(!res)return NULL;
  res[arc->expanded_size]=0; //terminate
  switch (arc->compression_type) {
    case CT_NONE:
      memcpy(res,arc->body,arc->expanded_size);
      break;
    case CT_7_BIT:
    case CT_8_BIT:
      c=ArcCtrlNew(TRUE,arc->compression_type);if(!c){Free(res);return NULL;}
      c->src_size=arc->compressed_size<<3;
      c->src_pos=sizeof(CArcCompress)<<3;
      c->src_buf=(U8*)arc;
      c->dst_size=arc->expanded_size;
      c->dst_buf=res;
      c->dst_pos=0;
      ArcExpandBuf(c);
      if(c->dst_pos!=arc->expanded_size || !arcAtEnd(c)){Free(res);res=NULL;}
      ArcCtrlDel(c);
      break;
  }
  return res;
}

static CArcCompress *CompressBuf(U8 *src,I64 size,CTask *mem_task)
{//See $LK,"::/Demo/Dsk/SerializeTree.HC"$.
  CArcCompress *arc;
  I64 size_out,compression_type=ArcDetermineCompressionType(src,size);
  CArcCtrl *c=ArcCtrlNew(FALSE,compression_type);
  if(!c)return NULL;
  c->src_size=size;
  c->src_buf=src;
  c->dst_size=(size+sizeof(CArcCompress))<<3;
  if((c->dst_size>>3)<=sizeof readbuf){
    // Reuse the synchronous disk scratch area for non-escaping output.
    // Guest inputs must be live allocations or literals and cannot alias it.
    c->dst_buf=readbuf;
    memset(readbuf,0,c->dst_size>>3);
  } else {
    c->dst_buf=CAlloc(c->dst_size>>3,NULL);
    if(!c->dst_buf){ArcCtrlDel(c);return NULL;}
  }
  c->dst_pos=sizeof(CArcCompress)<<3;
  ArcCompressBuf(c);
  if (size && ArcFinishCompression(c) && c->src_pos==c->src_size) {
    size_out=(c->dst_pos+7)>>3;
    arc=(CArcCompress*)MAlloc(size_out,mem_task);
    if(!arc)goto done;
    memcpy(arc,c->dst_buf,size_out);
    arc->compression_type=compression_type;
    arc->compressed_size=size_out;
  } else {
    arc=(CArcCompress*)MAlloc(size+sizeof(CArcCompress),mem_task);
    if(!arc)goto done;
    if(size)memcpy(arc->body,src,size);
    arc->compression_type=CT_NONE;
    arc->compressed_size=size+sizeof(CArcCompress);
  }
  arc->expanded_size=size;
done:
  if(c->dst_buf!=readbuf)Free(c->dst_buf);
  ArcCtrlDel(c);
  return arc;
}

static I64 RedSeaUnusedDrvSpace(U8 drv_let)
{
  CDrv *dv=gdBacking(gdLet2Drv(drv_let,FALSE));
  if(!dv)return 0;
  I64 res=0,i,l;
  U8 *bitmap;

    l=dv->size+dv->drv_offset-dv->data_area;
    i=(((l+7)>>3)+BLK_SIZE-1)>>BLK_SIZE_BITS;
    bitmap=MAlloc(i<<BLK_SIZE_BITS,NULL);if(!bitmap)return 0;
    if(!BlkRead(dv,bitmap,dv->fat1,i)){Free(bitmap);return 0;}
    for (i=0;i<l;i++)
      if (!(bitmap[i>>3]&(1u<<(i&7))))
	res++;
    Free(bitmap);
  return res*BLK_SIZE*dv->spc;
}

static I64 DrvUnused(U8 drv_let)
{//Returns unused size in bytes.
  CDrv *dv=gdBacking(gdLet2Drv(drv_let,FALSE));
  if(!dv)return 0;
  I64 res=0;
  switch (dv->fs_type) {
    case FSt_REDSEA:
      res=RedSeaUnusedDrvSpace(drv_let);
      break;
  }
  return res;
}

static U0 arcDump(U8 *addr,I64 cnt,Bool show_offset)
{//Dump mem, showing offsets.
//See $LK,"DocD",A="MN:DocD"$() for a live dump.
  I64 i,j,ch;
  U8 *ptr=addr;
  while (cnt) {
    if (show_offset)
      arcHex(ptr-addr,8);
    else
      arcHex((U32)ptr,10);
    if (cnt>16)
      j=16;
    else
      j=cnt;
    for (i=0;i<j;i++)
      arcHex(ptr[i],2);
    for (;i<16;i++)
      puts1("   ");
    for (i=0;i<j;i++) {
      ch=ptr[i];
      if (ch<32 || ch==127)
	ch='.';
      RawPutChar(ch);
    }
    RawPutChar(10);
    cnt-=j;
    ptr+=j;
  }
}

static U0 arcDumpAddr(U8 *addr,I64 cnt)
{//Show mem addr, not offsets.
  arcDump(addr,cnt,FALSE);
}

static I64 LineRep1(GfEntry *tmpde)
{
  GDoc *doc;
  I64 res=0,i;
  while (tmpde) {
    i=0;
    if (tmpde->attr&RS_ATTR_DIR)
      i=LineRep1(tmpde->sub);
    else {
      doc=arcTextDoc(tmpde->full_name);
      if (doc && doc->head.next!=(U32)doc)
	i=GE(doc->head.last)->y+2;
      if(doc)GDocDel(doc);
    }
    tmpde->user_data=(U8*)(U32)i;tmpde->data_hi=0;
    res+=i;
    tmpde=tmpde->next;
  }
  return res;
}

static I64 writeRedSeaFile(char *dir,char *existing,char *dest,
                         U8 *fbuf,I64 size,I64 cdt,I64 attr){
  U8 *fbuf2;
  I64 c=0;
    attr=FileAttr(dest,attr);
    if (attr&RS_ATTR_COMPRESSED) {
      CArcCompress *arc=CompressBuf(fbuf,size,NULL);
      if(!arc)return 0;
      fbuf=(U8*)arc;
      size=arc->compressed_size;
      fbuf2=fbuf;
    } else
      fbuf2=NULL;
    if (!cdt) cdt=fileNow();

  if(size<sizeof readbuf)
    c=RedSeaFileWrite(pathDrive(dir),(U8*)dir,(U8*)existing,fbuf,size,cdt,attr);
  Free(fbuf2);
  return c;
}
