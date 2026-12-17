char *FileExtDot(char *src)
{//Find dot char in name.
  I64 ch;
  while (ch=*src++)
    if (ch=='.' && *src!='/' && *src!='.')
      return src-1;
  return NULL;
}
char *FileExtRem(char *src,char *dst)
{//Remove filename extension from str.
  char *ptr;
  if (ptr=FileExtDot(src)) {
    if (dst)
      StrCpy(dst,ptr+1);
    *ptr=0;
  } else if (dst)
    *dst=0;
  return dst;
}
Bool IsDotZ(char *filename)
{//Does name end in .Z?
  I64 i=StrLen(filename);
  if (StrOcc(filename,'.')>1 && filename[i-1]=='Z' && filename[i-2]=='.')
    return TRUE;
  else
    return FALSE;
}
Bool IsDotC(char *filename)
{//Does name end in .C?
  I64 i=StrLen(filename);
  if (StrOcc(filename,'.')>1 && filename[i-1]=='C' && filename[i-2]=='.')
    return TRUE;
  else
    return FALSE;
}
static int DirContextNew(char *mask,char*dir,char*part){
  char buf[512];
  if(StrLen(mask)>510)return -1;
  if (*mask && mask[1]==':') {
    if (*mask!='T' && *mask!=':')
      return -1;
    mask+=2;
  }
  StrCpy(buf,mask);
  StrLastRem(buf,"/",part);
  if (*mask=='/' && !*buf)
    StrCpy(buf,"/");
  if(*buf){if(!resolve(dir,buf))return -1;return 1;}
  StrCpy(dir,Fs->dir+2);
  return 0;
}
static int dirNameAbs(char*dirname,char*res){
  char drv[3]="T:",buf2[512],buf3[512],buf4[512];
  if(StrLen(dirname)>510)return 0;
  if(Fs->dir[0]=='M'||Fs->dir[0]=='A'||Fs->dir[0]=='F')*drv=Fs->dir[0];
  if (*dirname && dirname[1]==':') {
    if (*dirname==':')
      *drv='T';
    else if (*dirname=='~')
      *drv='T';
    else
      *drv=*dirname;
    dirname=dirname+2;
    StrCpy(buf3,"/");
  } else
    StrCpy(buf3,Fs->dir[0]?Fs->dir+2:"/");
  if (*dirname=='/') {
    
    StrCpy(buf3,"/");
    dirname++;
  }
  if(*drv=='t'||*drv=='m'||*drv=='a'||*drv=='f')*drv-=32; if(*drv!='T'&&(*drv!='F'||!driveOnline(&fatDrive))&&(*drv!='M'||!driveOnline(&archiveDrive))&&(*drv!='A'||!driveOnline(&ramDrive)))return 0; StrCpy(buf2,dirname);
  while (*buf2) {
    StrFirstRem(buf2,"/",buf4);
    if (!*buf4)
      StrCpy(buf3,"/");
    else if (!StrCmp((U8*)buf4,(U8*)"..")) {
      StrLastRem(buf3,"/",NULL);
      if (!*buf3)
	StrCpy(buf3,"/");
    } else if (!StrCmp((U8*)buf4,(U8*)"~")) {
      
      
      StrCpy(buf3,"/Home");
      *drv='T';
    } else if (!StrCmp((U8*)buf4,(U8*)"."));
    else if (*buf4) {
      if(StrLen(buf3)+StrLen(buf4)>506)return 0;
      if (StrCmp((U8*)buf3,(U8*)"/"))
	StrCpy(buf3+StrLen(buf3),"/");
      StrCpy(buf3+StrLen(buf3),buf4);
    }
  }

  StrCpy(res,drv);StrCpy(res+2,buf3);return 1;
}
static int fileNameAbs(char*filename,char*res){
  char free_buf[512],buf_file[512],buf_dir[512],*buf=free_buf;
  while(*filename==' '||*filename=='\t')filename++;
  if(StrLen(filename)>510)return 0;
  StrCpy(free_buf,filename);
  if (*buf && buf[1]==':') {
    buf+=2;
    filename+=2;
  }

  StrLastRem(buf,"/",buf_file);
  if (*filename=='/' && !*buf)
    StrCpy(buf,"/");

  if(!dirNameAbs(free_buf,buf_dir)||StrLen(buf_file)+StrLen(buf_dir)>509)return 0;
  StrCpy(res,buf_dir);
  if (res[StrLen(res)-1]!='/')
    StrCpy(res+StrLen(res),"/");
  StrCpy(res+StrLen(res),buf_file);
  return 1;
}
static void ExtDft(char *res,char *filename,char *extension){
  StrCpy(res,filename);
  if (!FileExtDot(filename))
    { StrCpy(res+StrLen(res),".");StrCpy(res+StrLen(res),extension); }
}
