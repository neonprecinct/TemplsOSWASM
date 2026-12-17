CHashAC *ACHashAdd(U8 *w)
{
  CHashAC *tmpw=HashFind(w);
  if (tmpw) {
    tmpw->hits++;
    return tmpw;
  }
  tmpw=(CHashAC*)ACAlloc(sizeof(CHashAC));
  if(!tmpw)return NULL; tmpw->str=(U32)AStrNew(w); if(!tmpw->str){Free((U8*)tmpw);return NULL;}
  tmpw->type=HTT_WORD;
  tmpw->use_cnt=1;
  tmpw->hits=1;
  HashAdd(tmpw);
  ac.num_words++;
  return tmpw;
}U0 ACSingleFileAdd(U8 *buf)
{
  I64 ch;
  U8 *ptr=buf,*ptr2,*ptr3;
  while (TRUE) {
    while (TRUE) {
      if (ch=*ptr++) {
	if (alpha(ch))
	  break;
      } else
	return;
    }
    ptr3=ptr;
    ptr2=ptr;
    ptr--;
    while (TRUE) {
      if (ch=*ptr2++) {
	if (alpha(ch))
	  *ptr3++=ch;
	else if (ch!=CH_CURSOR)
	  break;
      } else {
	ptr2--;
	break;
      }
    }
    *ptr3=0;
    ACHashAdd(ptr);
    ptr=ptr2;
  }
}I64 ACSkipCrap(U8 *src,I64 len)
{
  I64 j;
  j=len-1;
  while (j>=0) {
    if (alpha(src[j]))
      break;
    else
      j--;
  }
  return j+1;
}I64 ACPriorWordInStr(U8 *src,U8 *dst,I64 len,I64 buf_size)
{
  I64 i,j=0,k;
  i=len-1;
  while (i>=0)
    if (!alpha(src[i]))
      break;
    else
      i--;
  if (i>=-1 && len>0)
    for (k=i+1;k<len && j<buf_size-1;k++)
      dst[j++]=src[k];
  dst[j]=0;
  return i+1;
}U0 ACFillInAdd(CHashAC *tmpw)
{
  I64 k;
  if (ac.num_fillins<AC_FILLINS_NUM ||
	tmpw->hits>ac.fillin_hits[ac.num_fillins-1]) {
    for (k=ac.num_fillins-1;k>=0;k--) {
      if (tmpw->hits<=ac.fillin_hits[k])
	break;
      else {
	ac.fillin_matches[k+1]=ac.fillin_matches[k];
	ac.fillin_hits[k+1]   =ac.fillin_hits[k];
      }
    }
    ac.fillin_matches[k+1]=(U32)tmpw;
    ac.fillin_hits[k+1]   =tmpw->hits;
    if (ac.num_fillins<AC_FILLINS_NUM)
      ac.num_fillins++;
  }
}
static void acMatch(U8 *buf){
  ac.num_fillins=0;
  if (!*buf || !ac.hash_table) return;
  if (acReindex || ac.hash_table!=indexTable) acBuildIndex();
  if (memoryFault) return;
  for (U32 i=initial[*buf];i;i=candidates[i].next) {
    CHashAC *tmpw=acEntry(candidates[i].address);
    if (!tmpw)continue;
if (!MemCmp(buf,(U8*)literal(tmpw->str),StrLen(buf)))
	    ACFillInAdd(tmpw);
    if (memoryFault)return;
  }
}
