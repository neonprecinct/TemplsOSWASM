// The output is a data image in a new allocation. No input sector,
// allocation bit or directory on any guest volume is changed.
enum { FAT_BLOCKS=131072, FAT_START=2048, FAT_SPAN=FAT_BLOCKS-FAT_START,
       FAT_LENGTH=(FAT_SPAN>>7)+1, FAT_DATA=32+2*FAT_LENGTH };
_Static_assert(FAT_BLOCKS*BLK_SIZE==sizeof volume,"unexpected data image size");
typedef struct {
  U32 *fat[2];
  U8 *clusters;
  int next,end,records,alias;
} FatImage;
#include "fatcopy.inc"

static Bool fatSame(const char *a,const char *b) {
  while(*a && ToUpper(*a)==ToUpper(*b)){a++;b++;}
  return !*a && !*b;
}
static Bool fatLegal(CDirEntry *base,CDirEntry *de) {
  char *name=(char*)de->name;
  int len=0;
  for(;len<sizeof de->name && name[len];len++)
    if ((U8)name[len]<32 || (U8)name[len]>126 ||
        StrFirstOcc("<>:\"/\\|?*",(char[]){name[len],0}))
      return FALSE;
  if(!len || len>=sizeof de->name || name[len-1]==' ' || name[len-1]=='.')
    return FALSE;
  for(CDirEntry *p=base+2;p<de;++p)
    if(!(p->attr&RS_ATTR_DELETED) && fatSame(name,(char*)p->name))
      return FALSE;
  // Reserved DOS device names are not portable even with an extension.
  char root[6]={0};
  int k=0;
  while(k<5 && name[k] && name[k]!='.') {root[k]=ToUpper(name[k]);k++;}
  return !(equal(root,"CON") || equal(root,"PRN") || equal(root,"NUL") ||
           equal(root,"AUX") || (k==4 && root[3]>='1' && root[3]<='9' &&
           (match(root,"COM") || match(root,"LPT"))));
}
static Bool fatKey(char c) {
  return (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='-' || c=='_' || c=='~';
}
// Exact 8.3 names remain short. For other names, use a unique short
// alias while keeping the complete original including case in VFAT.
static Bool fatShort(const char *name,U8 *dst) {
  int i=0;
  memset(dst,' ',11);
  for(; *name && *name!='.'; name++) {
    if(i==8 || !fatKey(*name))return FALSE;
    dst[i++]=*name;
  }
  if(!i)return FALSE;
  if(*name)name++;
  for(i=8; *name; name++) {
    if(i==11 || !fatKey(*name))return FALSE;
    dst[i++]=*name;
  }
  return TRUE;
}
static void fatAlias(FatImage *im,CDirEntry *dir,char *name,U8 *dst) {
  const char *ext=NULL;
  for(char *p=name; *p; ++p)if(*p=='.')ext=p+1;
  for(;;) {
    memset(dst,' ',11);dst[0]='T';dst[1]='~';
    int x=++im->alias;
    for(int j=7;j>=2;--j){dst[j]='0'+x%10;x/=10;}
    char label[13];
    memcpy(label,dst,8);
    int n=8;
    if(ext) {
      label[n++]='.';
      for(int j=0;j<3 && ext[j];++j) {
        U8 c=ToUpper(ext[j]);
        label[n++]=dst[8+j]=fatKey(c)?c:'_';
      }
    }
    label[n]=0;
    Bool available=TRUE;
    for(int k=2;k<dir->size/64 && *dir[k].name;k++)
      if(!(dir[k].attr&RS_ATTR_DELETED) && fatSame(label,(char*)dir[k].name)) {
        available=FALSE;break;
      }
    if(available)return;
  }
}
static U8 *fatRecord(U8 *slot,const U8 *key,int attr,U32 cluster,U32 size,U64 date) {
  U16 t,d;
  fatDate(&t,&d,(CDate){.raw=date});
  memcpy(slot,key,11);slot[11]=attr&0x37;
  putWorld(slot+20,cluster>>16,2);
  putWorld(slot+22,t,2);putWorld(slot+24,d,2);
  putWorld(slot+26,cluster,2);putWorld(slot+28,size,4);
  return slot+32;
}
// FileSysFAT.HC FAT32DirFill writes the fragments from last to first.
// Generalize its two explicit passes to the whole 37-byte CDirEntry name.
static U8 *fatLong(U8 *slot,const char *name,U8 *key) {
  static const U8 map[]={1,3,5,7,9,14,16,18,20,22,24,28,30};
  int len=StrLen(name),count=(len+12)/13;
  U8 sum=fatXSum(key);
  for(int n=count;n;--n) {
    slot[0]=n|(n==count?0x40:0);slot[11]=15;slot[13]=sum;
    for(int i=0;i<13;i++) {
      int j=(n-1)*13+i;
      putWorld(slot+map[i],j<=len?(U8)name[j]:0xffff,2);
    }
    slot+=32;
  }
  return slot;
}
static int fatTree(FatImage *im,U64 block,int parent,int depth) {
  if(depth>128 || block<ramDrive.root_clus || block>=ramDrive.size)return 0;
  CDirEntry *dir=(CDirEntry*)(ramBytes+block*BLK_SIZE);
  int slots=depth?3:1,count=0;
  U8 key[11];
  for(int i=2;i<dir->size/64 && *dir[i].name;i++){
    CDirEntry *de=dir+i;
    if(de->attr&RS_ATTR_DELETED)continue;
    if(++count>1024 || ++im->records>8192 || !fatLegal(dir,de))return 0;
    if(!fatShort((char*)de->name,key))slots+=(StrLen(de->name)+12)/13;
    slots++;
  }
  int start=fatReserve(im,(slots+15)/16);
  if(!start)return 0;
  U8 *out=im->clusters+(start-2)*BLK_SIZE;
  if(depth) {
    out=fatRecord(out,(U8*)".          ",16,start,0,dir->date);
    out=fatRecord(out,(U8*)"..         ",16,parent==2?0:parent,0,dir->date);
  }
  for(int i=2;i<dir->size/64 && *dir[i].name;i++) {
    CDirEntry *de=dir+i;
    if(de->attr&RS_ATTR_DELETED)continue;
    int first=0,size=0;
    if(de->attr&RS_ATTR_DIR) {
      first=fatTree(im,de->clus,start,depth+1);
      if(!first)return 0;
    } else if(de->size) {
      // gdOwnership checked every source extent. Keep .Z dictionaries
      // in their stored form and never copy unused tail or deleted data.
      size=de->size;
      first=fatReserve(im,(size+511)/512);
      if(!first)return 0;
      U8 *source=ramBytes+de->clus*BLK_SIZE,*dest=im->clusters+(first-2)*BLK_SIZE;
      if((de->attr&RS_ATTR_COMPRESSED) && !packedRecord(source,size))return 0;
      memcpy(dest,source,size);
      if(MemCmp(source,dest,size))return 0;
    }
    if(!fatShort((char*)de->name,key)) {
      fatAlias(im,dir,(char*)de->name,key);
      out=fatLong(out,(char*)de->name,key);
    }
    out=fatRecord(out,key,de->attr,first,size,de->date);
  }
  return start;
}
static U8 *fatImage(I64 partition,I64 header,I64 info,I64 erase) {
  U32 id=heapCaller(0);
  if(!id || id>ITEMS(nativeDecls) || !equal(nativeDecls[id-1].name,"FAT32Fmt") ||
     !ramReady(GD_A) || GD_DRIVE(GD_A,fat_blk_dirty,8) || !gdOwnership(GD_A) ||
     (U64)partition>0xffffffffU || (U64)header>0xffffffffU || (U64)info>0xffffffffU)
    return NULL;
  for(int i=ramDrive.root_clus;i<ramDrive.size;i++)
    if(!!gdClaims[i]!=!!isUsed(&ramDrive,i))return NULL;
  U8 *mbr=(U8*)(U32)partition,*br=(U8*)(U32)header,*fis=(U8*)(U32)info;
  if(MSize(mbr)!=512 || MSize(br)!=512 || MSize(fis)!=512 ||
     mbr[446] || mbr[450]!=11 || getWorld(mbr+454,4)!=FAT_START ||
     getWorld(mbr+458,4)!=FAT_SPAN || getWorld(mbr+510,2)!=0xaa55 ||
     getWorld(br+11,2)!=512 || br[13]!=1 || getWorld(br+14,2)!=32 ||
     br[16]!=2 || br[21]!=248 || getWorld(br+28,4)!=FAT_START ||
     getWorld(br+32,4)!=FAT_SPAN || getWorld(br+36,4)!=FAT_LENGTH ||
     getWorld(br+44,4)!=2 || getWorld(br+48,2)!=1 || getWorld(br+50,2)!=6 ||
     getWorld(br+510,2)!=0xaa55 || getWorld(fis,4)!=0x41615252 ||
     getWorld(fis+484,4)!=0x61417272 || getWorld(fis+508,4)!=0xaa550000 ||
     (erase!=FAT_SPAN && erase!=FAT_DATA+4))return NULL;
  U8 *data=CAlloc(FAT_BLOCKS*BLK_SIZE,Fs);
  if(!data)return NULL;
  U8 *base=data+FAT_START*BLK_SIZE;
  // Only the partition and filesystem data fields survive. No boot code.
  memcpy(data+446,mbr+446,16);
  memcpy(data+510,mbr+510,2);
  memcpy(base+3,br+3,87);
  memcpy(base+510,br+510,2);
  FatImage im={.next=2,.end=FAT_SPAN-FAT_DATA+2,.clusters=base+FAT_DATA*BLK_SIZE};
  for(int n=0;n<2;n++) {
    im.fat[n]=(U32*)(base+(32+n*FAT_LENGTH)*BLK_SIZE);
    im.fat[n][0]=0x0ffffff8;im.fat[n][1]=0x0fffffff;
  }
  if(fatTree(&im,ramDrive.root_clus,0,0)!=2 ||
     MemCmp((U8*)im.fat[0],(U8*)im.fat[1],FAT_LENGTH*BLK_SIZE)) {
    Free(data);return NULL;
  }
  memcpy(base+BLK_SIZE,fis,BLK_SIZE);
  putWorld(base+BLK_SIZE+488,im.end-im.next,4);
  putWorld(base+BLK_SIZE+492,im.next<im.end?im.next:0xffffffff,4);
  memcpy(base+6*BLK_SIZE,base,2*BLK_SIZE);
  return data;
}

// Shift+F2 requests a synchronous copy into a Blob and releases it in
// finally. The menu never retains a pointer across asynchronous work.
#include "fatmount.h"
static U8 *fatCopy;
API U8 *fatDownload(void) {
  if(!started || !Fs || question || anim || editing || reentry || jitDepth || fatCopy)return NULL;
  int oldFuel=fuel, oldFault=memoryFault, oldTrap=trap, oldException=exceptionPending;
  fuel=2000000;
  memoryFault=trap=exceptionPending=0;
  I64 image=isoRoutine("FAT32Fmt",'A',TRUE,0,0,0,0);
  if((U64)image<=0xffffffffU && MSize((U8*)(U32)image)==FAT_BLOCKS*BLK_SIZE)
    fatCopy=(U8*)(U32)image;
  fuel=oldFuel;memoryFault=oldFault;trap=oldTrap;exceptionPending=oldException;
  return fatCopy;
}
API void fatRelease(void) {
  Free(fatCopy);
  fatCopy=NULL;
}
