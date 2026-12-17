// F: holds a private, writable copy of the FAT32Fmt data image. No RedSea
// bitmap or synthetic directory is placed in the image. Convert one VFAT
// directory at a time to the CDirEntry records expected by FilesFind.
enum { FM_END=FAT_SPAN-FAT_DATA+2, FM_MAX=1024, FM_SLOTS=4112,
       FM_EOC=0x0fffffff };
static int fmRecords;
#define FM_BOOT (fmDisk + FAT_START*BLK_SIZE)
#define FM_FIRST (FM_BOOT + 32*BLK_SIZE)
#define FM_SECOND (FM_FIRST + FAT_LENGTH*BLK_SIZE)
#define FM_ROOT (FM_BOOT + FAT_DATA*BLK_SIZE)
static int fmFreeCount, fmCount, fmSlots, fmSize;
static CDirEntry fmList[FM_MAX+4];
static struct { int first,count; } fmPos[FM_MAX+4];
static U8 fmScratch[FM_SLOTS*32],fmSeen[FM_END];
static U8 *fmBlock(U32 n) { return FM_ROOT+(n-2)*BLK_SIZE; }
static U32 fmNext(U32 n) { return getWorld(FM_FIRST+n*4,4)&FM_EOC; }
// Kernel/BlkDev/DskClus.HC ClusNumNext, reading from the live table.
static I64 fatAdvance(I64 c,I64 cnt) {
  if(!fatDrive.size || cnt>FM_END)return INVALID_CLUS;
  while(cnt-->0 && c>=2 && c<FM_END)c=fmNext(c);
  return c>=2 && c<FM_END?c:INVALID_CLUS;
}
static void fmLink(U32 n,U32 value) {
  putWorld(FM_FIRST+n*4,value,4);
  putWorld(FM_SECOND+n*4,value,4);
}
static U32 fmCluster(U8 *record) {
  return (getWorld(record+20,2)<<16) | getWorld(record+26,2);
}
static U64 fmDate(U8 *record) {
  U16 t=getWorld(record+22,2),d=getWorld(record+24,2);
  CDateStruct ds={0};
  ds.year=1980+(d>>9);ds.mon=(d>>5)&15;ds.day_of_mon=d&31;
  ds.hour=t>>11;ds.min=(t>>5)&63;ds.sec=2*(t&31);
  if(!ds.mon || ds.mon>12 || !ds.day_of_mon)return 0;
  return Struct2Date(&ds).raw;
}
// Each cluster must be owned exactly once. This also rejects cycles before
// following a chain to read a file or find a directory's end.
static int fmMark(U32 n) {
  int count=0;
  while(n<0x0ffffff8) {
    if(n<2 || n>=FM_END || fmSeen[n])return -1;
    fmSeen[n]=1;count++;n=fmNext(n);
  }
  return count;
}
static Bool fmKey(U8 *key,char *text) {
  int n=0;
  for(int j=0;j<11;j++) {
    if(key[j]==' ')continue;
    if(!fatKey(key[j]))return FALSE;
    if(j==8)text[n++]='.';
    text[n++]=key[j];
  }
  text[n]=0;
  return n>0;
}
static int fmIndex(char *name) {
  for(int i=2;i<fmCount;i++)
    if(fatSame((char*)fmList[i].name,name))return i;
  return 0;
}
static Bool fmScan(int cluster) {
  fmSlots=0;fmCount=2;
  for(U32 n=cluster;n<0x0ffffff8;n=fmNext(n)) {
    if(n<2 || n>=FM_END || fmSlots+16>FM_SLOTS)return FALSE;
    memcpy(fmScratch+fmSlots*32,fmBlock(n),BLK_SIZE);
    fmSlots+=16;
  }
  if(!fmSlots)return FALSE;
  memset(fmList,0,2*sizeof(CDirEntry));
  fmList[0].attr=fmList[1].attr=RS_ATTR_DIR;
  fmList[0].clus=cluster;
  StrCpy((char*)fmList[0].name,".");StrCpy((char*)fmList[1].name,"..");
  int start=0;
  if(cluster!=2) {
    if(MemCmp(fmScratch,(U8*)".          ",11)||
       MemCmp(fmScratch+32,(U8*)"..         ",11) ||
       fmCluster(fmScratch)!=cluster || fmScratch[11]!=16 || fmScratch[43]!=16)
      return FALSE;
    fmList[1].clus=fmCluster(fmScratch+32);
    if(!fmList[1].clus)fmList[1].clus=2;
    fmList[0].date=fmDate(fmScratch);
    start=2;
  }else fmList[1].clus=2;
  int seq=0,first=0;U8 sum=0;
  char name[40]={0},shortName[13];
  static const U8 map[]={1,3,5,7,9,14,16,18,20,22,24,28,30};
  for(fmSize=start;fmSize<fmSlots;fmSize++) {
    U8 *r=fmScratch+fmSize*32;
    if(!*r)break;
    if(*r==0xe5 || fmCount>=FM_MAX+2)return FALSE;
    if(r[11]==15) {
      if(*r&64) {
        if(seq || *name || *r<65 || *r>67)return FALSE;
        seq=*r-64;sum=r[13];first=fmSize;
      }
      if(!seq || (*r&~64)!=seq || sum!=r[13] || r[12] || getWorld(r+26,2))return FALSE;
      for(int j=0;j<13;j++) {
        U16 ch=getWorld(r+map[j],2);
        if(ch==65535)ch=0;
        if(ch>126)return FALSE;
        name[(seq-1)*13+j]=ch;
      }
      seq--;
      continue;
    }
    if(seq || (r[11]&~0x37) || !fmKey(r,shortName))return FALSE;
    if(*name) {
      if(sum!=fatXSum(r) || StrLen(name)>37)return FALSE;
    }else {
      StrCpy(name,shortName);first=fmSize;
    }
    CDirEntry *de=fmList+fmCount;
    memset(de,0,sizeof *de);
    StrCpy((char*)de->name,name);
    if(!fatLegal(fmList,de))return FALSE;
    de->clus=fmCluster(r);de->attr=r[11];de->size=getWorld(r+28,4);
    de->date=fmDate(r);
    if(IsDotZ(name))de->attr|=RS_ATTR_COMPRESSED;
    fmPos[fmCount].first=first;
    fmPos[fmCount].count=fmSize-first+1;
    fmCount++;memset(name,0,sizeof name);
  }
  if(seq || *name || fmSize==fmSlots)return FALSE;
  memset(fmList+fmCount,0,sizeof *fmList);
  fmList[0].size=(fmCount+1)*sizeof(CDirEntry);
  return TRUE;
}
// Support the exact, single-partition geometry emitted by FAT32Fmt. No
// boot payloads, foreign partition offsets, or unclaimed chains.
static Bool fmValidate(void) {
  U8 *br=FM_BOOT,*info=br+BLK_SIZE;
  if(fmDisk[446] || fmDisk[450]!=11 || getWorld(fmDisk+454,4)!=FAT_START ||
     getWorld(fmDisk+458,4)!=FAT_SPAN || getWorld(fmDisk+510,2)!=0xaa55 ||
     getWorld(br+11,2)!=512 || br[13]!=1 || getWorld(br+14,2)!=32 ||
     br[16]!=2 || getWorld(br+28,4)!=FAT_START || getWorld(br+32,4)!=FAT_SPAN ||
     getWorld(br+36,4)!=FAT_LENGTH || getWorld(br+44,4)!=2 ||
     getWorld(br+48,2)!=1 || getWorld(br+50,2)!=6 || getWorld(br+510,2)!=0xaa55 ||
     getWorld(info,4)!=0x41615252 || getWorld(info+484,4)!=0x61417272 ||
     getWorld(info+508,4)!=0xaa550000 || MemCmp(br,br+6*BLK_SIZE,1024) ||
     MemCmp(FM_FIRST,FM_SECOND,FAT_LENGTH*BLK_SIZE) ||
     fmNext(0)!=0x0ffffff8 || fmNext(1)!=FM_EOC)return FALSE;
  for(int i=0;i<446;i++)if(fmDisk[i])return FALSE;
  for(int i=0;i<510;i++)if((i<3 || i>=90) && br[i])return FALSE;
  static struct { int first,parent; } dirs[8193];
  memset(fmSeen,0,sizeof fmSeen);
  dirs[0].first=dirs[0].parent=2;
  int count=1,records=0;
  for(int i=0;i<count;i++) {
    int n=dirs[i].first;
    if(fmMark(n)<=0 || !fmScan(n) || fmList[1].clus!=dirs[i].parent)return FALSE;
    for(int j=2;j<fmCount;j++) {
      if(++records>8192)return FALSE;
      CDirEntry *de=fmList+j;
      if(de->attr&RS_ATTR_DIR) {
        if(!de->clus || de->size)return FALSE;
        dirs[count].first=de->clus;dirs[count++].parent=n;
      }else if(de->size) {
        if(de->size>=sizeof readbuf || fmMark(de->clus)!=(de->size+511)/512)return FALSE;
      }else if(de->clus)return FALSE;
    }
  }
  fmFreeCount=0;
  for(int i=2;i<FM_END;i++) {
    if(!!fmNext(i)!=!!fmSeen[i])return FALSE;
    if(!fmSeen[i])fmFreeCount++;
  }
  fmRecords=records;
  return getWorld(info+488,4)==fmFreeCount;
}
static CDirEntry *fatEntries(int cluster) {
  return fatDrive.size && fmScan(cluster)?fmList:NULL;
}
static Bool fatFind(int dir,U8 *name,CDirEntry *out,I64 flags) {
  if(!fatEntries(dir))return FALSE;
  int i=fmIndex((char*)name);
  if(!i) {
    if(equal((char*)name,".."))i=1;
    else if(!equal((char*)name,"."))return FALSE;
  }
  if(flags&(fmList[i].attr&RS_ATTR_DIR ? FUF_JUST_FILES:FUF_JUST_DIRS))return FALSE;
  *out=fmList[i];
  return TRUE;
}
static U8 *fatRead(CDirEntry *de) {
  if(de->size>=sizeof readbuf)return NULL;
  U32 n=de->clus;
  for(int pos=0;pos<de->size;pos+=512) {
    if(n<2 || n>=FM_END)return NULL;
    int bytes=de->size-pos;
    memcpy(readbuf+pos,fmBlock(n),bytes>512?512:bytes);
    n=fmNext(n);
  }
  readSize=de->size;readAttr=de->attr;readbuf[readSize]=0;
  return readbuf;
}

// Preflight both the new file and any extra directory clusters. The two
// FATs, the primary/backup FSInfo and the directory commit synchronously.
static void fmRelease(U32 n) {
  while(n>=2 && n<FM_END) {
    U32 next=fmNext(n);
    fmLink(n,0);memset(fmBlock(n),0,512);
    fmFreeCount++;n=next;
  }
}
static int fmAllocate(int count,U8 *data,int size) {
  int first=0,last=0;
  if(!count)return 0;
  for(int n=2;n<FM_END;n++)if(!fmNext(n)) {
    if(last)fmLink(last,n);
    else first=n;
    int bytes=size>512?512:size;
    memset(fmBlock(n),0,512);
    if(bytes){memcpy(fmBlock(n),data,bytes);data+=bytes;size-=bytes;}
    fmLink(n,FM_EOC);last=n;
    fmFreeCount--;
    if(!--count)return first;
  }
  return 0;
}
static void fmCommit(int cluster,int slots) {
  int extend=(slots+1+15)/16-fmSlots/16;
  if(extend>0) {
    int n=cluster;
    while(fmNext(n)<0x0ffffff8)n=fmNext(n);
    fmLink(n,fmAllocate(extend,NULL,0));
    fmSlots+=extend*16;
  }
  memset(fmScratch+slots*32,0,(fmSlots-slots)*32);
  int pos=0;
  for(U32 n=cluster;n<0x0ffffff8;n=fmNext(n)) {
    memcpy(fmBlock(n),fmScratch+pos,512);
    pos+=512;
  }
  int next=2;
  while(next<FM_END && fmNext(next))next++;
  U8 *info=FM_BOOT+BLK_SIZE;
  putWorld(info+488,fmFreeCount,4);
  putWorld(info+492,next<FM_END?(U32)next:0xffffffffu,4);
  memcpy(info+6*BLK_SIZE,info,512);
}
static Bool fmAliasUsed(U8 *key,int except) {
  char text[13];
  if(!fmKey(key,text))return TRUE;
  for(int i=2;i<fmCount;i++)if(i!=except) {
    U8 *record=fmScratch+32*(fmPos[i].first+fmPos[i].count-1);
    if(!MemCmp(key,record,11) || fatSame((char*)fmList[i].name,text))return TRUE;
  }
  return FALSE;
}
// Rewrite the requested record only. The other long and short names,
// timestamps, clusters and file contents are retained byte for byte.
static I64 fmEdit(int dir,int old,char *name,U8 *data,int length,U64 date,int attr) {
  if(old && (fmList[old].attr&(1|RS_ATTR_DIR)))return 0;
  if(!old && (fmCount>FM_MAX+1 || fmRecords>=8192 || !name))return 0;
  U8 key[11],entry[128]={0},*shortRecord=entry;
  int slots=0;
  if(name) {
    int len=StrLen(name);
    if(len<1 || len>37 || name[0]=='.')return 0;
    CDirEntry check[3]={0};
    StrCpy((char*)check[2].name,name);
    if(!fatLegal(check,check+2))return 0;
    int other=fmIndex(name);
    if(other && other!=old)return 0;
    if(!fatShort(name,key)) {
      FatImage im={0};
      do fatAlias(&im,fmList,name,key);while(fmAliasUsed(key,old));
      shortRecord=fatLong(entry,name,key);
    }else if(fmAliasUsed(key,old))return 0;
    slots=(shortRecord-entry)/32+1;
  }
  int removed=old?fmPos[old].count:0,start=old?fmPos[old].first:fmSize;
  int total=fmSize-removed+slots;
  int extra=total<fmSlots?0:(total+16)/16-fmSlots/16;
  int need=data?(length+511)/512:0;
  if(total>=FM_SLOTS || need+extra>fmFreeCount)return 0;
  U32 first=0;
  if(name && data) {
    first=fmAllocate(need,data,length);
    if(attr&RS_ATTR_DIR) {
      fatRecord(fmBlock(first),(U8*)".          ",16,first,0,date);
      fatRecord(fmBlock(first)+32,(U8*)"..         ",16,dir==2?0:dir,0,date);
      length=0;
    }
    fatRecord(shortRecord,key,attr,first,length,date);
  } else if(name) {
    U8 *before=fmScratch+32*(start+removed-1);
    memcpy(shortRecord,before,32);memcpy(shortRecord,key,11);
    first=fmList[old].clus;
  }
  if(old && (data||!name))fmRelease(fmList[old].clus);
  U8 *dst=fmScratch+32*start;
  int bytes=32*(fmSize-start-removed);
  if(slots>removed)for(int i=bytes-1;i>=0;i--)dst[32*slots+i]=dst[32*removed+i];
  else for(int i=0;i<bytes;i++)dst[32*slots+i]=dst[32*removed+i];
  memcpy(dst,entry,32*slots);
  fmRecords+=!old-!name;
  fmCommit(dir,total);
  return first?first:1;
}
static I64 fatWrite(int dir,char *part,U8 *data,I64 size,I64 date,I64 attr) {
  if(attr&~(RS_ATTR_COMPRESSED|RS_ATTR_CONTIGUOUS|0x1227) ||
     size<0 || size>=sizeof readbuf || !fatEntries(dir))return 0;
  int old=fmIndex(part);
  char alt[38];
  if(!old && alternateFileName(alt,part))old=fmIndex(alt);
  if(old && !IsDotZ(part))part=(char*)fmList[old].name;
  CArcCompress *arc=NULL;
  if(IsDotZ(part)) {
    arc=CompressBuf(data,size,NULL);
    if(!arc || arc->compressed_size>=sizeof readbuf){Free((U8*)arc);return 0;}
    data=(U8*)arc;size=arc->compressed_size;
  }
  I64 result=fmEdit(dir,old,part,data,size,date?date:fileNow(),attr);
  Free((U8*)arc);
  return result;
}
static Bool fatMkDir(int dir,char *part) {
  U8 blank[BLK_SIZE]={0};
  if(!fatEntries(dir) || fmIndex(part))return FALSE;
  return fmEdit(dir,0,part,blank,BLK_SIZE,fileNow(),RS_ATTR_DIR)!=0;
}
static Bool fatDelete(int dir,char *part) {
  if(!fatEntries(dir))return FALSE;
  int old=fmIndex(part);
  return old && fmEdit(dir,old,NULL,NULL,0,0,0);
}
static Bool fatMove(char *from,char *to) {
  char dir1[512],dir2[512],oldName[512],newName[512];
  if(*to!='F' || readContext(from,dir1,oldName)<0 || readContext(to,dir2,newName)<0 ||
     !fatSame(dir1,dir2) || IsDotZ(oldName)!=IsDotZ(newName))return FALSE;
  int dir=readDirectory(dir1);
  if(!dir || !fatEntries(dir))return FALSE;
  int old=fmIndex(oldName);
  return old && fmEdit(dir,old,newName,NULL,0,0,0);
}
static Bool fmActivate(void) {
  if(fatDrive.size ||
     GD_DRIVE(GD_F,dv_signature,4) || GD_DEVICE(GD_FB,bd_signature,4) ||
     getWorld(GD_SYS(let_to_drv)+8*('F'-'A'),8)!=GD_F)return FALSE;
  if(!fmValidate())return FALSE;
  fatDrive=(CDrv){.fs_type=2,.spc=1,.root_clus=2,.size=FAT_SPAN,.drv_offset=FAT_START,
     .fat1=FAT_START+32,.fat2=FAT_START+32+FAT_LENGTH,.data_area=FAT_START+FAT_DATA-2};
#define FM_DV(field,n,v) putWorld((U8*)GD_F+OFF_guest_drvs_##field,v,n)
#define FM_BD(field,n,v) putWorld((U8*)GD_FB+OFF_guest_bds_##field,v,n)
  FM_DV(dv_signature,4,GD_DRV_SIGNATURE_VAL);FM_DV(drv_let,1,'F');
  FM_DV(fs_type,2,2);FM_DV(bd,8,GD_FB);FM_DV(drv_offset,8,FAT_START);
  FM_DV(size,8,FAT_SPAN);FM_DV(data_area,8,fatDrive.data_area);FM_DV(spc,8,1);
  FM_DV(root_clus,8,2);FM_DV(fat1,8,fatDrive.fat1);FM_DV(fat2,8,fatDrive.fat2);
  FM_DV(file_system_info_sect,8,FAT_START+1);
  FM_BD(bd_signature,4,GD_BD_SIGNATURE_VAL);FM_BD(type,4,GD_BDT_RAM);
  FM_BD(first_drv_let,1,'F');FM_BD(blk_size,4,512);
  FM_BD(max_reads,4,256);FM_BD(drv_offset,8,FAT_START);
  FM_BD(max_blk,8,FAT_BLOCKS-1);FM_BD(flags,4,GD_BDF_INITIALIZED);
#undef FM_DV
#undef FM_BD
  return TRUE;
}
static Bool fmMount(I64 image) {
  if(fatDrive.size || (U64)image>0xffffffffU || MSize((U8*)(U32)image)!=sizeof fmDisk)
    return FALSE;
  memcpy(fmDisk,(U8*)(U32)image,sizeof fmDisk);
  return fmActivate();
}
API U8 *incomingFAT(int bytes) {
  if(!started || question || anim || editing || jitDepth || fatDrive.size ||
      bytes!=sizeof fmDisk)return NULL;
  return fmDisk;
}
API Bool mountIncomingFAT(int bytes) {
  return incomingFAT(bytes) && fmActivate();
}
static Bool fmUnmount(void) {
  if(!fatDrive.size || GD_DRIVE(GD_F,locked_flags,8) || GD_DEVICE(GD_FB,locked_flags,8))
    return FALSE;
  for(int i=0;i<TASK_SLOTS;i++)
    if(TaskValidate(tasks+i) && tasks[i].dir[0]=='F')return FALSE;
  if(Fs && Fs->dir[0]=='F')return FALSE;
  memset((U8*)GD_F,0,sizeof world.guest_drvs[0]);
  memset((U8*)GD_FB,0,sizeof world.guest_bds[0]);
  memset(&fatDrive,0,sizeof fatDrive);
  return TRUE;
}
static U8 *fmExport(void) {
  if(!fatDrive.size)return NULL;
  U8 *copy=MAlloc(sizeof fmDisk,Fs);
  if(copy)memcpy(copy,fmDisk,sizeof fmDisk);
  return copy;
}
API U8 *mountedFAT(void) {
  return started && !question && !anim && !editing && !jitDepth && fatDrive.size ? fmDisk:NULL;
}
