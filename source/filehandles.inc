static I64 openSize(CFile *f)
{//Report size of opened file in bytes.
  if (f)
    return f->de.size;
  else
    return 0;
}
static Bool openRedSea(CFile *f,char *flags,I64 cnt){
  Bool contiguous=StrOcc(flags,'c');

  f->clus=INVALID_CLUS;
  f->fblk_num=0;
  if (cnt>0)
    f->max_blk=cnt-1;
  else
    f->max_blk=FFB_NEXT_BLK;
  f->file_clus_num=INVALID_CLUS;
  if (f->dv->fs_type==FSt_REDSEA)
    contiguous=TRUE;
  if (contiguous) {
    f->flags|=FF_CONTIGUOUS;
  }
  if (StrOcc(flags,'w')) {
    f->flags=f->flags|FF_WRITE|FF_NEEDS_WRITE;
    if (StrOcc(flags,'+')) {
      if (lookupEntry(f,&f->de)) {
	
	if (contiguous)
	  f->max_blk=((openSize(f)+BLK_SIZE-1)>>BLK_SIZE_BITS)-1;
	return TRUE;
      }
    }
    f->flags|=FF_NEW_FILE;
    return reserveFile(f,cnt,FALSE);
  } else {
    if (lookupEntry(f,&f->de)) {
      
      f->max_blk=((openSize(f)+BLK_SIZE-1)>>BLK_SIZE_BITS)-1;
      return TRUE;
    }
  }
  return FALSE;
}
static void closeRedSea(CFile *f){
    if (f->flags & FF_NEEDS_WRITE) {
      f->dv->dir=f->directory;
      if (canWrite(f->dv,f->de.name)) {
	if (!(f->flags & FF_USE_OLD_DATETIME))
	  f->de.date=fileNow();
        *slot=f->de;
      }
    }
}
static Bool FBlkRead(I64 handle,U8*buf,I64 blk,I64 cnt){
  CFile *f=openFileByToken(handle);
  if(!f||!buf||cnt<0||cnt>FH_BLOCK_LIMIT||!prepareTransfer(f))return FALSE;
  CDrv*dv=f->dv;
  if (blk==FFB_NEXT_BLK)
    blk=f->fblk_num;
  if (blk<0||blk>FH_BLOCK_LIMIT-cnt||blk+cnt-1>f->max_blk)
    return FALSE;
  if (cnt<=0) return TRUE;

  if (f->flags & FF_CONTIGUOUS) {
    if(blk+cnt>(I64)((f->de.size+BLK_SIZE-1)>>BLK_SIZE_BITS))return FALSE;
    I64 c=f->de.clus;
    if(!BlkRead(dv,buf,Clus2Blk(dv,c)+blk,cnt))return FALSE;
    I64 tail=(blk+cnt)*BLK_SIZE-(I64)f->de.size;
    if(tail>0)memset(buf+cnt*BLK_SIZE-tail,0,tail);
    blk+=cnt;
  } else return FALSE;
  f->fblk_num=blk;refreshFileView(f);
  return TRUE;
}
static Bool FBlkWrite(I64 handle,U8*buf,I64 blk,I64 cnt){
  CFile *f=openFileByToken(handle);
  if(!f||!buf||cnt<0||cnt>FH_BLOCK_LIMIT||!prepareTransfer(f))return FALSE;
  CDrv*dv=f->dv;
  if (blk==FFB_NEXT_BLK)
    blk=f->fblk_num;
  if (blk<0||blk>FH_BLOCK_LIMIT-cnt||blk+cnt-1>f->max_blk)
    return FALSE;
  if (!(f->flags & FF_WRITE))
    return FALSE;
  if (cnt<=0) return TRUE;
  if (f->flags & FF_CONTIGUOUS) {
    if(!reserveFile(f,blk+cnt,TRUE))return FALSE;
    I64 c=f->de.clus;
    if(!BlkWrite(dv,buf,Clus2Blk(dv,c)+blk,cnt))return FALSE;
    blk+=cnt;
  } else return FALSE;
  f->fblk_num=blk;refreshFileView(f);
  return TRUE;
}
