#define GF_FILEMASK_JIT	"*.HC*;*.HH*"
#define GF_FILEMASK_AOT	"*.HC*;*.HH*;*.PRJ*"
#define GF_FILEMASK_SRC	"*.HC*;*.HH*;*.IN*;*.PRJ*"
#define GF_FILEMASK_DD	GF_FILEMASK_SRC ";*.DD*"
#define GF_FILEMASK_TXT	GF_FILEMASK_DD ";*.TXT*"
#define GF_FILEMASK_GR	"*.GR*"
#define GF_FUF_RECURSE		0x0000001
#define GF_FUF_DIFF		0x0000002
#define GF_FUF_DEL			0x0000002
#define GF_FUF_IGNORE		0x0000004
#define GF_FUF_ALL			0x0000008
#define GF_FUF_CANCEL		0x0000010
#define GF_FUF_REPLACE		0x0000020
#define GF_FUF_RISKY		0x0000020
#define GF_FUF_PUBLIC		0x0000040
#define GF_FUF_MAP			0x0000080
#define GF_FUF_EXPAND		0x0000100
#define GF_FUF_SINGLE		0x0000200
#define GF_FUF_JUST_TXT		0x0001000
#define GF_FUF_JUST_DD		0x0002000
#define GF_FUF_JUST_SRC		0x0004000
#define GF_FUF_JUST_AOT		0x0008000
#define GF_FUF_JUST_JIT		0x0010000
#define GF_FUF_JUST_GR		0x0020000
#define GF_FUF_Z_OR_NOT_Z		0x0040000
#define GF_FUF_CLUS_ORDER	0x0080000
#define GF_FUF_SCAN_PARENTS	0x0100000
#define GF_FUF_FLATTEN_TREE	0x0200000
#define GF_FUF_WHOLE_LABELS	0x0400000
#define GF_FUF_WHOLE_LABELS_BEFORE	0x0800000
#define GF_FUF_WHOLE_LABELS_AFTER	0x1000000
#define GF_FUG_FILES_FIND	(GF_FUF_RECURSE|GF_FUF_SINGLE|GF_FUF_CLUS_ORDER|   FUF_JUST_DIRS|FUF_JUST_FILES|GF_FUF_JUST_TXT|GF_FUF_JUST_DD|   GF_FUF_JUST_SRC|GF_FUF_JUST_AOT|GF_FUF_JUST_JIT|GF_FUF_JUST_GR|GF_FUF_FLATTEN_TREE)
#define GF_FUG_FILE_FIND	(FUF_JUST_DIRS|FUF_JUST_FILES|GF_FUF_Z_OR_NOT_Z|   GF_FUF_SCAN_PARENTS)
#define FMP_SCf_SHIFT	9
#define FMP_SC_CURSOR_UP	0x48
#define FMP_SC_CURSOR_DOWN	0x50
#define FMP_SC_CURSOR_LEFT	0x4B
#define FMP_SC_CURSOR_RIGHT 0x4D
#define FMP_SC_PAGE_UP	0x49
#define FMP_SC_PAGE_DOWN	0x51
#define FMP_SC_HOME		0x47
#define FMP_SC_END		0x4F
static U0 gfDirEntryDel(GfEntry *tmpde)
{//Free node returned from $LK,"gfFilesFind",A="MN:gfFilesFind"$().  Doesn't Free user_data.
//Does not change the directory on disk.
  if (tmpde) {
    Free(tmpde->full_name);
    Free((U8*)tmpde);
  }
}
static U0 gfDirEntryDel2(GfEntry *tmpde)
{//Free node returned from $LK,"gfFilesFind",A="MN:gfFilesFind"$().  Frees user_data
//Does not change the directory on disk.
  if (tmpde) {
    Free(tmpde->full_name);
    Free(tmpde->user_data);
    Free((U8*)tmpde);
  }
}
static U0 gfDirTreeDel(GfEntry *tmpde)
{//Free tree returned from $LK,"gfFilesFind",A="MN:gfFilesFind"$().  Doesn't Free user_data.
//Does not change the directory on disk.
  GfEntry *tmpde2;
  while (tmpde) {
    tmpde2=tmpde->next;
    if (tmpde->sub)
      gfDirTreeDel(tmpde->sub);
    gfDirEntryDel(tmpde);
    tmpde=tmpde2;
  }
}
static U0 gfDirTreeDel2(GfEntry *tmpde)
{//Free tree returned from $LK,"gfFilesFind",A="MN:gfFilesFind"$().  Frees user_data
//Does not change the directory on disk.
  GfEntry *tmpde2;
  while (tmpde) {
    tmpde2=tmpde->next;
    if (tmpde->sub)
      gfDirTreeDel2(tmpde->sub);
    gfDirEntryDel2(tmpde);
    tmpde=tmpde2;
  }
}
static I64 gfDirEntryCompareName(GfEntry *e1,GfEntry *e2)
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
static I64 gfDirEntryCompareClus(GfEntry *e1,GfEntry *e2)
{
  return (U64)e1->clus-e2->clus;
}
static GfEntry **gfDirFilesFlatten(GfEntry *tmpde,GfEntry **_res,I64 fuf_flags)
{//Returns last node
  GfEntry *tmpde1;
  Bool del;
  if (tmpde)
    while (TRUE) {
      tmpde1=tmpde->next;
      if (!(tmpde->attr&RS_ATTR_DIR)||!(fuf_flags&FUF_JUST_FILES)) {
	*_res=tmpde;_res=&tmpde->next;
        if(fuf_flags&FUF_JUST_FILES)tmpde->parent=NULL;
	del=FALSE;
      } else
	del=TRUE;
      if (tmpde->sub) {
	_res=gfDirFilesFlatten(tmpde->sub,_res,fuf_flags);
	tmpde->sub=NULL;
      }
      if (del)
	gfDirEntryDel(tmpde);
      if (tmpde1)
	tmpde=tmpde1;
      else
	break;
    }
  *_res=NULL;
  return _res;
}
static I64 gfLinkedLstCnt(GfEntry *_lst)
{//Count of nodes in linked-list.
  I64 res=0;
  while (_lst) {
    res++;
    _lst=_lst->next;
  }
  return res;
}static void gfSwap(GfEntry**a,GfEntry**b){GfEntry*tmp=*a;*a=*b;*b=tmp;}
static U0 gfQuickSort(GfEntry **base,I64 num, I64 (*fp_compare)(GfEntry *e1,GfEntry *e2),int depth)
{/*Quick Sort for width==8.
fp_compare() passes by value instead of ref.

For ascending strings: return StrCmp(e1,e2);
For ascending ints   : return e1-e2;

Maybe, look at $LK,"::/Demo/MultiCore/MPRadix.HC"$.
*/
  I64 i;GfEntry **left,**right,*pivot;
  if (num>1) {
    if(depth>=48){
      for(i=1;i<num;i++){
        GfEntry *p=base[i];I64 k=i;
        while(k&&fp_compare(base[k-1],p)>0){base[k]=base[k-1];k--;}
        base[k]=p;
      }
      return;
    }
    left =base;
    right=base+num-1;
    pivot=base[num/2];
    do {
      while ((*fp_compare)(*left,pivot)<0)
	left++;
      while ((*fp_compare)(*right,pivot)>0)
	right--;
      if (left<=right)
	gfSwap(left++,right--);
    } while (left<=right);
    i=right+1-base;
    if (1<i && i<num)
      gfQuickSort(base,i,fp_compare,depth+1);
    i=base+num-left;
    if (1<i && i<num)
      gfQuickSort(left,i,fp_compare,depth+1);
  }
}
static U0 gfDirFilesSort(GfEntry **_tmpde,I64 key)
{
  I64 i,cnt;
  GfEntry *tmpde=*_tmpde,*tmpde1,**sort_buf;
  if (tmpde) {
    cnt=gfLinkedLstCnt(tmpde);
    if (cnt>1) {
      sort_buf=(GfEntry**)MAlloc((cnt+1)*sizeof(GfEntry*),NULL);if(!sort_buf)return;sort_buf++;
      i=0;
      tmpde1=tmpde;
      while (tmpde1) {
	sort_buf[i++]=tmpde1;
	tmpde1=tmpde1->next;
      }
      gfQuickSort(sort_buf,cnt,key==1?&gfDirEntryCompareClus:&gfDirEntryCompareName,0);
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
	  gfDirFilesSort(&tmpde1->sub,key);
	tmpde1=tmpde1->next;
      }
    } else
      if (tmpde->sub)
	gfDirFilesSort(&tmpde->sub,key);
  }
}

static Bool gfMatch(char*_test_name,char*mask,I64 fuf_flags){
    if(!FilesFindMatch(_test_name,mask,0))return FALSE;
    if ((fuf_flags&GF_FUF_JUST_TXT) &&
		!FilesFindMatch(_test_name,GF_FILEMASK_TXT,0)) {
	    return FALSE;
	  } else if ((fuf_flags&GF_FUF_JUST_DD) &&
		!FilesFindMatch(_test_name,GF_FILEMASK_DD,0)) {
	    return FALSE;
	  } else if ((fuf_flags&GF_FUF_JUST_SRC) &&
		!FilesFindMatch(_test_name,GF_FILEMASK_SRC,0)) {
	    return FALSE;
	  } else if ((fuf_flags&GF_FUF_JUST_AOT) &&
		!FilesFindMatch(_test_name,GF_FILEMASK_AOT,0)) {
	    return FALSE;
	  } else if ((fuf_flags&GF_FUF_JUST_JIT) &&
		!FilesFindMatch(_test_name,GF_FILEMASK_JIT,0)) {
	    return FALSE;
	  } else if ((fuf_flags&GF_FUF_JUST_GR) &&
		!FilesFindMatch(_test_name,GF_FILEMASK_GR,0)) {
	    return FALSE;
	  } else
	    return TRUE;
}
static void gfSelectEntry(GfEntry **head,GfEntry*tmpde,char*files_find_mask,I64 fuf_flags,int depth){
    GfEntry *res=*head;
    if ((fuf_flags&GF_FUF_RECURSE) && tmpde->attr&RS_ATTR_DIR &&
	      *tmpde->name!='.') {
	  tmpde->next=res;
	  res=tmpde;
	  tmpde->sub=gfRedSeaFilesFind(files_find_mask,fuf_flags,(char*)tmpde->full_name+(*tmpde->full_name=='T'?2:0),tmpde,depth+1);
        } else {
          if ((tmpde->attr&RS_ATTR_DIR ||
		!(fuf_flags&FUF_JUST_DIRS)) &&
		!((fuf_flags&GF_FUF_RECURSE) && *tmpde->name=='.' &&
		tmpde->attr&RS_ATTR_DIR) &&
		gfMatch((char*)tmpde->full_name,files_find_mask,fuf_flags)) {
	    tmpde->next=res;
	    res=tmpde;
	  } else
	    gfDirEntryDel(tmpde);
	}
 *head=res;
}
