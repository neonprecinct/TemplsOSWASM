U0 RedSeaFreeLstBuild(CDrv *dv)
{
  Bool unlock;
  CFreeLst *tmpf;
  I64 i,first=dv->data_area,max_blk=dv->size+dv->drv_offset;
  dv->next_free=NULL;
  static CFreeLst list[65536]; int cnt=0;
    while (first<max_blk) {
      i=0;  //count free clus
      while (first+i<max_blk) {
	
	if (isUsed(dv,first+i))
	  break;
	else
	  i++;
      }
      if (i) {
	tmpf=&list[cnt++];
	tmpf->size=i;
	tmpf->start=first;
	tmpf->next=dv->next_free;dv->next_free=tmpf;
      }
      first+=i+1;
    }
}