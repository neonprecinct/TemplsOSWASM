static Bool IsDir(char *dir_name)
{//Is a str a valid, existing Dir?
  char path[512];
  Bool res;
  if (dir_name && StrLen(dir_name)<=510 && dirNameAbs(dir_name,path)
      && readDirectory(path)) {
    res=TRUE;
  } else
    res=FALSE;
  return res;
}
#define COPY_BUF_BLKS	0x80
static Bool CopySingleZ(char *f1,char *f2,CDirEntry de,Bool recode){
  if(!fileIO(f1,NULL))return FALSE;
  I64 size=readSize,attr=readAttr;
  U8 *file_buf=MAlloc(size+1,NULL);
  if(!file_buf)return FALSE;
  memcpy(file_buf,readbuf,size+1);
  puts1("Copying ");puts1(f1);puts1(" to ");puts1(f2);RawPutChar(10);
  Bool c=accessMetadata(f2,(char*)file_buf,recode?FILE_RECODE:0,size,de.date,attr)!=NULL;
      Free(file_buf);
      return c;
}
static Bool CopySingle(char *src, char *dst) {
  char f1[512],f2[512];
  if (!copyPath(src,f1)||!copyPath(dst,f2)||*f2=='M'||copySame(f1,f2))return FALSE;
  CDirEntry from,to;
  if(!copyInfo(f1,&from))return FALSE;
  if(*f1=='F' || *f2=='F' || (from.attr&RS_ATTR_COMPRESSED)||IsDotZ(f2)||
     (copyInfo(f2,&to)&&(to.attr&RS_ATTR_COMPRESSED)))
    return CopySingleZ(f1,f2,from,FALSE);
  I64 in_file,out_file,cnt,n,size;
  U8 *buf=MAlloc(COPY_BUF_BLKS<<BLK_SIZE_BITS,NULL);
  if (!buf)return FALSE;
  in_file=FOpen(f1,"rc",0);
  if (in_file) {
    size=FSize(in_file);
    cnt=(size+BLK_SIZE-1)>>BLK_SIZE_BITS;
    out_file=FOpen(f2,"wc",cnt);
    if (out_file) {
      puts1("Copying ");puts1(f1);puts1(" to ");puts1(f2);RawPutChar(10);
      while (cnt>0) {
	if (cnt>COPY_BUF_BLKS) {
	  n=COPY_BUF_BLKS;
	} else {
	  n=cnt;
	}
	if(!FBlkRead(in_file, buf,FFB_NEXT_BLK,n))goto failed;
	if(!FBlkWrite(out_file,buf,FFB_NEXT_BLK,n))goto failed;
	cnt-=n;
      }
      if(!copyFinish(in_file,out_file))goto failed;
      FClose(out_file);
      FClose(in_file);
      Free(buf);
      return TRUE;
failed:
      FClose(out_file);
    }
    FClose(in_file);
  }
  Free(buf);
  return FALSE;
}
static Bool Copy(char *src_files_find_mask,char *dst_files_find_mask) {
  char dirc[512],st[512],mask[512];
  if (!src_files_find_mask||!*src_files_find_mask||!dst_files_find_mask
      ||!fileNameAbs(src_files_find_mask,mask))return FALSE;
  Bool res=TRUE;
  DdFile *tmpde,*tmpde1;
  if (!(tmpde1=FilesFind(mask)))
    return FALSE;
  if (IsDir(dst_files_find_mask)) {
    if (dirNameAbs(dst_files_find_mask,dirc)) {
      tmpde=tmpde1;
      while (tmpde) {
	if (!(tmpde->attr & RS_ATTR_DIR)) {
	  if (!copyChild(st,dirc,tmpde->name))res=FALSE;
          else
	  if (!CopySingle(tmpde->full_name,st))
	    res=FALSE;
	}
	tmpde=tmpde->next;
      }
    }
    DirTreeDel(tmpde1);
    return res;
  } else {
    DirTreeDel(tmpde1);
    return CopySingle(src_files_find_mask,dst_files_find_mask);
  }
}
static Bool Move(char *f1,char *f2) {
  char path[512],target[512];
  if (!copyPath(f1,path)||*path=='M')return FALSE;
  if(*path=='F')return copyPath(f2,target) && fatMove(path,target);
  // Both spellings resolve to one logical RedSea file. Replace its slot
  // only after the new bytes are ready. Del would erase this same slot.
  if (copyPath(f2,target) && copySame(path,target) && !IsDir(target)) {
    CDirEntry old;
    return recodeSource(path,target,&old) && CopySingleZ(path,target,old,TRUE);
  }
  if (Copy(f1,f2)) {
    if(!accessFile(path,NULL,3))return FALSE;
    return TRUE;
  }
  return FALSE;
}
