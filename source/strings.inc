I64 StrOcc(char *src, I64 ch)
{//Count occurrences of a char.
  I64 i=0;
  if (!src) return 0;
  while (*src)
    if (*src++==ch)
      i++;
  return i;
}
char *StrFirstOcc(char *src,char *marker)
{//Point to 1st occurrence of marker set in str.
  I64 ch;
  while ((ch=*src++) && !StrOcc(marker,ch));
  if (ch)
    return src-1;
  else
    return NULL;
}
char *StrFirstRem(char *src,char *marker,char *dst)
{//Remove first str segment and place in dst buf or NULL.
  I64 ch;
  char *ptr=src,*res=dst;
  if (dst) {
    while ((ch=*ptr++) && !StrOcc(marker,ch))
      *dst++=ch;
    *dst=0;
  } else
    while ((ch=*ptr++) && !StrOcc(marker,ch));
  if (ch)
    StrCpy(src,ptr);
  else
    *src=0;
  return res;
}
char *StrLastOcc(char *src,char *marker)
{//Point to last occurrence of market set in str.
  I64 ch;
  char *res=NULL;
  while (ch=*src++)
    if (StrOcc(marker,ch))
      res=src-1;
  return res;
}
char *StrLastRem(char *src,char *marker,char *dst)
{//Remove last str segment and place in dst buf or NULL.
  char *ptr;
  if (ptr=StrLastOcc(src,marker)) {
    if (dst)
      StrCpy(dst,ptr+1);
    *ptr=0;
  } else {
    if (dst)
      StrCpy(dst,src);
    *src=0;
  }
  return dst;
}U8 *StrPrintHex(U8 *dst,I64 num,I64 width)
{
  U8 *res=dst+width;
  dst=res;
  while (width--) {
    *--dst="0123456789ABCDEF"[num&15];
    num>>=4;
  }
  return res;
}U0 PutHex(I64 num,I64 width)
{
  U8 buf[17];
  if (width>16) width=16;
  *StrPrintHex(buf,num,width)=0;
  puts1((char*)buf);
}