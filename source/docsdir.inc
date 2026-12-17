// V5.03 DskDirA, DskDirB, DskFind, DskStrA, FileSysRedSea and list sorting.
typedef struct DdFile {
  struct DdFile *next,*sub;
  char *full_name;
  union { CDirEntry record; struct { U16 attr; char name[38]; U64 clus,size,date; }; };
} DdFile;
_Static_assert(sizeof(CDirEntry)==64, "RedSea on-disk directory record");
static void Free(U8*);
static U8 *MAlloc(I64, CTask*);
static U0 DirEntryDel(DdFile *tmpde)
{//Free node returned from $LK,"FilesFind",A="MN:FilesFind"$().  Doesn't Free user_data.
//Does not change the directory on disk.
  if (tmpde) {
    Free((U8*)tmpde->full_name);
    Free((U8*)tmpde);
  }
}
static U0 DirTreeDel(DdFile *tmpde)
{//Free tree returned from $LK,"FilesFind",A="MN:FilesFind"$().  Doesn't Free user_data.
//Does not change the directory on disk.
  DdFile *tmpde2;
  while (tmpde) {
    tmpde2=tmpde->next;
    if (tmpde->sub)
      DirTreeDel(tmpde->sub);
    DirEntryDel(tmpde);
    tmpde=tmpde2;
  }
}
static I64 DirEntryCompareName(DdFile *e1,DdFile *e2)
{
  char buf1[38],buf2[38],
	buf3[38],buf4[38];
  I64 d1=0,d2=0;
  if (e1->attr & RS_ATTR_DIR)
    d1=1;
  if (e2->attr & RS_ATTR_DIR)
    d2=1;
  if (d1!=d2)
    return d2-d1;
  else {
    StrCpy(buf1,e1->name);
    StrCpy(buf2,e2->name);
    FileExtRem(buf1,buf3);
    FileExtRem(buf2,buf4);
    if (d1=StrCmp((U8*)buf3,(U8*)buf4))
      return d1;
    return StrCmp((U8*)buf1,(U8*)buf2);
  }
}
static I64 ddLinkedLstCnt(DdFile *_lst)
{//Count of nodes in linked-list.
  I64 res=0;
  while (_lst) {
    res++;
    _lst=_lst->next;
  }
  return res;
}static void ddSwap(DdFile**a,DdFile**b){DdFile*tmp=*a;*a=*b;*b=tmp;}
static U0 ddQuickSort(DdFile **base,I64 num, I64 (*fp_compare)(DdFile *e1,DdFile *e2))
{/*Quick Sort for width==8.
fp_compare() passes by value instead of ref.

For ascending strings: return StrCmp(e1,e2);
For ascending ints   : return e1-e2;

Maybe, look at $LK,"::/Demo/MultiCore/MPRadix.HC"$.
*/
  I64 i;DdFile **left,**right,*pivot;
  if (num>1) {
    left =base;
    right=base+num-1;
    pivot=base[num/2];
    do {
      while ((*fp_compare)(*left,pivot)<0)
	left++;
      while ((*fp_compare)(*right,pivot)>0)
	right--;
      if (left<=right)
	ddSwap(left++,right--);
    } while (left<=right);
    i=right+1-base;
    if (1<i && i<num)
      ddQuickSort(base,i,fp_compare);
    i=base+num-left;
    if (1<i && i<num)
      ddQuickSort(left,i,fp_compare);
  }
}
static U0 DirFilesSort(DdFile **_tmpde,I64 key)
{
  I64 i,cnt;
  DdFile *tmpde=*_tmpde,*tmpde1,**sort_buf;
  if (tmpde) {
    cnt=ddLinkedLstCnt(tmpde);
    if (cnt>1) {
      sort_buf=(DdFile**)MAlloc((cnt+1)*sizeof(DdFile*),NULL);if(!sort_buf)return;sort_buf++;
      i=0;
      tmpde1=tmpde;
      while (tmpde1) {
	sort_buf[i++]=tmpde1;
	tmpde1=tmpde1->next;
      }
      ddQuickSort(sort_buf,cnt,&DirEntryCompareName);
      tmpde=sort_buf[0];
      *_tmpde=tmpde;
      for (i=0;i<cnt-1;i++) {
	tmpde1=sort_buf[i];
	tmpde1->next=sort_buf[i+1];
      }
      tmpde1=sort_buf[i];
      tmpde1->next=NULL;
      Free((U8*)(sort_buf-1));

      tmpde1=tmpde;
      while (tmpde1) {
	if (tmpde1->sub)
	  DirFilesSort(&tmpde1->sub,key);
	tmpde1=tmpde1->next;
      }
    } else
      if (tmpde->sub)
	DirFilesSort(&tmpde->sub,key);
  }
}
static Bool FilesFindMatch(char *_test_name,char *files_find_mask,I64 fuf_flags)
{//Does filename meet $LK,"Files Find",A="FI:::/Doc/FileUtils.DD"$ mask?
  I64 tn_len=StrLen(_test_name),mask_len=StrLen(files_find_mask);
  char mask1[512],mask2[512],*ptr,*test_name1,*test_name2;
    char first[512],second[512];
    if (tn_len>=512||mask_len>=512)return FALSE;
  Bool res=FALSE;
  StrCpy(mask1,files_find_mask);
  if (StrOcc(_test_name,'/')) {
    test_name1=first;
    test_name2=second;
    StrCpy(test_name1,_test_name);
    StrLastRem(test_name1,"/",test_name2);
  } else {
    test_name1=NULL;
    test_name2=NULL;
  }
  while (TRUE) {
    StrFirstRem(mask1,";",mask2);
    if (!test_name2 || StrOcc(mask2,'/'))
      ptr=_test_name;
    else
      ptr=test_name2;
    if (*mask2) {
      if (*mask2=='!') {
	if (ddWild(ptr,mask2+1)) {
	  res=FALSE;
	  break;
	}
      } else {
	if (ddWild(ptr,mask2)) {
	    res=TRUE;
	}
      }
    } else
      break;
  }
 return res;}
static DdFile *RedSeaFilesFind(char *files_find_mask,I64 fuf_flags,char *dir){
  int b=readDirectory(dir); if(!b)return NULL;
  CDrv *volume=pathDrive(dir);
  CDirEntry *base=volume==&fatDrive?fatEntries(b):(CDirEntry*)(driveBytes(volume)+b*512);
  if(!base)return NULL;
  CDirEntry *ptr=base,*end=ptr+ptr->size/64;
  DdFile *tmpde,*res=NULL;
  I64 ch;
    while (ptr<end) {
      if (!(ch=*ptr->name))
	break;
      else if (!(ptr->attr & RS_ATTR_DELETED)) {

    tmpde=(DdFile*)MAlloc(sizeof(DdFile),NULL);
    if(!tmpde)goto failed;
    tmpde->record=*ptr;tmpde->sub=NULL;
    char *path=(char*)MAlloc(StrLen(dir)+StrLen(tmpde->name)+5,NULL);
    if(!path){Free((U8*)tmpde);goto failed;}
    StrCpy(path,pathDrive(dir)==&drive?"T:":"");StrCpy(path+StrLen(path),dir);
    pathAppendSlash(path);
    StrCpy(path+StrLen(path),tmpde->name);
    tmpde->full_name=path;
    if(tmpde->name[0]=='.'&&tmpde->attr&RS_ATTR_DIR){tmpde->size=0;tmpde->date=base->date;}
    if(FilesFindMatch(tmpde->full_name,files_find_mask,fuf_flags)) {
	    tmpde->next=res;
	    res=tmpde;
	  } else
	    DirEntryDel(tmpde);
      }
      ptr++;
    }

  return res;
failed: DirTreeDel(res);message("Directory allocation failed");return NULL;
}
static DdFile *FilesFind2(char *files_find_mask,I64 fuf_flags,char*dir)
{
  CDrv *dv=&drive;
  DdFile *res=NULL;

  switch (dv->fs_type) {
    case FSt_REDSEA:
      res=RedSeaFilesFind(files_find_mask,fuf_flags,dir);
      break;
    default:
      message("File system not supported");
      res=NULL;
  }
  if (res) {
    DirFilesSort(&res,0);
  }return res;}
static DdFile* FilesFind(char *files_find_mask){
 DdFile*res;char dir[512],mask[512];I64 fuf_flags=0;
 char abs[512];
 if(fileNameAbs(files_find_mask,abs) && readContext(abs,dir,mask)>=0){
   if(!*mask)StrCpy(mask,"*");
    res=FilesFind2(mask,fuf_flags,dir);

  } else
    return NULL;
  return res;
}
static void PutFileLink(char*filename,char *full_name){  if (!filename) return;
ddDirectoryLink(filename,full_name,0);}
static void PutDirLink(char*dirname,char *full_name){  if (!dirname) return;
ddDirectoryLink(dirname,full_name,1);}
static I64 DirList(char*files_find_mask,int full){  DdFile *tmpde1=NULL,*tmpde2;
  char st[512];
  CDateStruct ds;
  I64 csize=0xFFFF,c=0xFFFF,res=0;
  tmpde1=FilesFind(files_find_mask);
  if(tmpde1){
      StrCpy(st,tmpde1->full_name);
      StrLastRem(st,"/",NULL);
      if (!st[2])
	StrCpy(st+2,"/");
//Find max columns
      tmpde2=tmpde1;
      while (tmpde2) {
	if (tmpde2->size>csize)
	  csize=tmpde2->size;
	if (tmpde2->clus>c)
	  c=tmpde2->clus;
	tmpde2=tmpde2->next;
      }
      csize=Bsr(csize)/4+1;
      c=Bsr(c)/4+1;

  ddDirectoryHead(st,full,csize,c);
      while (tmpde1) {
	tmpde2=tmpde1->next;
	res++;

    ddDirectoryRow(tmpde1->date,tmpde1->size,tmpde1->clus,full,csize,c);
	if (tmpde1->attr & RS_ATTR_DIR)
	  PutDirLink(tmpde1->name,tmpde1->full_name);
	else
	  PutFileLink(tmpde1->name,tmpde1->full_name);
	RawPutChar(10);
	DirEntryDel(tmpde1);
	tmpde1=tmpde2;
      }
    } else
      puts1("No matching entries\n");
return res;}
