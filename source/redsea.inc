Bool RedSeaFileFind(CDrv *dv,I64 cur_dir_clus,U8 *name,
	CDirEntry *_res,I64 fuf_flags)
{//$LK,"FUF_JUST_DIRS",A="MN:FUF_JUST_DIRS"$, $LK,"FUF_JUST_FILES",A="MN:FUF_JUST_FILES"$
  CDirEntry *buf,*buf2,*ptr;

  I64 ch;
  Bool res=FALSE;
  U8 *dname=name;
  ptr=(CDirEntry*)(driveBytes(dv)+cur_dir_clus*512);
  CDirEntry*end=ptr+ptr->size/64;
      while (ptr<end) {
	if (!(ch=*ptr->name))
	  break;
	else if (!(ptr->attr & RS_ATTR_DELETED) &&
	      !(fuf_flags&FUF_JUST_DIRS && !(ptr->attr & RS_ATTR_DIR)) &&
	      !(fuf_flags&FUF_JUST_FILES && ptr->attr & RS_ATTR_DIR) &&
	      !StrCmp(dname,ptr->name)) {
	  *_res=*ptr;
	  res=TRUE;
	  goto rsff_done;
	}
	ptr++;
      }
rsff_done:return res;}
U8 *RedSeaFileRead(CDrv *dv,U8 *cur_dir,U8 *filename,I64 *_size,I64 *_attr)
{
  U8 *buf=NULL;
  CDirEntry de;
  I64 c,blk_cnt,cur_dir_clus;
      cur_dir_clus=dv->dir;
      if (RedSeaFileFind(dv,cur_dir_clus,filename,&de,FUF_JUST_FILES)) {
	blk_cnt=(de.size+BLK_SIZE-1)>>BLK_SIZE_BITS;
	buf=readbuf;
	c=de.clus;
	if(c+blk_cnt>dv->size+dv->drv_offset || de.size>=sizeof readbuf)return NULL; memcpy(buf,driveBytes(dv)+c*512,de.size);
	buf[de.size]=0; //Terminate
	*_size=de.size;
	*_attr=de.attr;
      }
 return buf; }