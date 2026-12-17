static int fatReserve(FatImage *image,int cnt) {
  int first=image->next,i;
  if(cnt<=0 || cnt>image->end-first)return 0;
	for (i=0;i<cnt;i++) {
	  if (i+1==cnt)
	    image->fat[0][first+i]=0x0FFFFFFF;
	  else
	    image->fat[0][first+i]=first+i+1;
  }
	for (i=0;i<cnt;i++) {
	  if (i+1==cnt)
	    image->fat[1][first+i]=0x0FFFFFFF;
	  else
	    image->fat[1][first+i]=first+i+1;
  }
  image->next+=cnt;
  return first;
}
static I64 fatXSum(U8 *src)
{
  I64 i,res=0;
  for (i=0;i<11;i++)
    if (res&1)
      res=(U8)(0x80+(res>>1)+*src++);
    else
      res=(U8)((res>>1)+*src++);
  return res;
}
static void fatDate(U16 *t,U16 *d,CDate cdt)
{
  CDateStruct ds;
  Date2Struct(&ds,cdt);
  if(ds.year<1980 || ds.year>2107){*t=0;*d=33;return;}
  *d=ds.day_of_mon+((ds.mon+((ds.year-1980)<<4))<<5);
  *t=(ds.sec>>1)+((ds.min+(ds.hour<<6))<<5);
}