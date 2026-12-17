Bool RedSeaInit(CDrv *dv){CRedSeaBoot br;memcpy(&br,volume,sizeof br);    if (br.signature!=MBR_PT_REDSEA || br.signature2!=0xAA55)
      return FALSE;
    dv->fs_type=FSt_REDSEA;

    dv->spc=1;
    dv->size=br.sects;
    dv->data_area=dv->drv_offset+br.bitmap_sects;
    dv->root_clus=br.root_clus;
    dv->fat1=dv->fat2=dv->drv_offset+1;
return TRUE;}
I64 RedSeaAllocClus(CDrv *dv,I64 cnt)
{
  CFreeLst *tmpf,*best_free=NULL;
  I64 i,first,best_size=0x7fffffffffffffffLL;
  Bool unlock,unlock_break;
 if(cnt<=0)return 0;RedSeaFreeLstBuild(dv);    tmpf=dv->next_free;
    while (tmpf) {
      if (tmpf->size>=cnt && tmpf->size<best_size) {
	best_free=tmpf;
	best_size=tmpf->size;
	if (tmpf->size==cnt)
	  break;
      }
      tmpf=tmpf->next;
    }
    if (!best_free)
      return 0;
    first=best_free->start;
for(i=0;i<cnt;i++)setUsed(dv,first+i,1);return first;}
I64 RedSeaFileWrite(CDrv *dv,U8 *cur_dir,U8 *name,U8 *buf,I64 size,
	U64 cdt,I64 attr)
{
  CDirEntry de;
  I64 c=0,blk_cnt;
  MemSet(&de,0,sizeof(CDirEntry));
  if (size<0) size=0;
  if (dv->fs_type!=FSt_REDSEA)
    return 0;
  else if (!CFileNameTo(de.name,name))
    return 0;
  else {
    if(!canWrite(dv,de.name))return 0;
    de.size=size;
    if (blk_cnt=(size+BLK_SIZE-1)>>BLK_SIZE_BITS)
      c=RedSeaAllocClus(dv,blk_cnt); //Always contiguous
    else
      c=INVALID_CLUS;
    if(!c)return 0;de.clus=c;
    de.attr=attr|RS_ATTR_CONTIGUOUS;
    de.date=cdt;
    if (blk_cnt)
      memcpy(driveBytes(dv)+c*512,buf,size);
    RedSeaDirNew(dv,cur_dir,&de,TRUE);
  }
  return c;
}
Bool RedSeaCd(CDrv *dv,U8 *name,I64 cur_dir_clus){CDirEntry de;return RedSeaFileFind(dv,cur_dir_clus,name,&de,FUF_JUST_DIRS);}
Bool RedSeaMkDir(CDrv *dv,U8 *cur_dir,U8 *name,I64 entry_cnt){
  if(entry_cnt<0||entry_cnt>8192)return FALSE;
  // Keep room for . and .. and the empty end marker. The drive does
  // not grow directories, so keep the existing eight-sector minimum.
  if(entry_cnt<61)entry_cnt=61;
  I64 cur_dir_clus=dv->dir,size=(((entry_cnt+3)<<6)+BLK_SIZE-1)&-BLK_SIZE;
  U8 *buf=CAlloc(size,NULL);
  if(!buf)return FALSE;
  CDirEntry *d_native=(CDirEntry*)buf;
  I64 c=RedSeaFileWrite(dv,cur_dir,name,buf,size,fileNow(),RS_ATTR_DIR);
  if(!c){Free(buf);return FALSE;}
    d_native->attr=RS_ATTR_DIR|RS_ATTR_CONTIGUOUS;
    StrCpy((char*)d_native->name,".");
    d_native->clus=c;
    d_native->size=size;
    d_native->date=fileNow();
    d_native++;

    d_native->attr=RS_ATTR_DIR|RS_ATTR_CONTIGUOUS;
    *d_native->name='.';
    d_native->name[1]='.';
    d_native->name[2]=0;
    d_native->clus=cur_dir_clus;
    d_native->size=0;
    d_native->date=fileNow();
memcpy(driveBytes(dv)+c*512,buf,512);Free(buf);return TRUE;}