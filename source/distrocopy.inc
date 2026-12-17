static I64 distroSize(GfEntry *tmpde)
{
  I64 dir_entry_cnt=3+gfLinkedLstCnt(tmpde),res=0;
  while (tmpde) {
    if (tmpde->attr & RS_ATTR_DIR) {
      if (tmpde->sub)
	res+=distroSize(tmpde->sub);
      else
	res+=BLK_SIZE; //Empty dir
    } else
      res+=CeilU64(tmpde->size,BLK_SIZE);
    tmpde=tmpde->next;
  }
  res+=CeilU64(dir_entry_cnt<<6,BLK_SIZE); //Size in bytes

  return res;
}
static I64 distroCopyTree2(GfEntry *tmpde,CDirEntry *dst_dir) {
  I64 res=1;
  while (tmpde) {
    if(stageOmit(tmpde)) {
      tmpde=tmpde->next;
      continue;
    }
    if (tmpde->attr & RS_ATTR_DIR) {
      I64 count=gfLinkedLstCnt(tmpde->sub);
      
      CDirEntry *child=stageRedSeaMkDir(dst_dir,tmpde->name,
                          stageRoom(tmpde,count),tmpde->date);
      if(!child)return 0;
      I64 copied=distroCopyTree2(tmpde->sub,child);
      if(!copied)return 0;
      res+=copied;
    } else
      if (distroCopyNode(tmpde,dst_dir))
	res++;
      else return 0;
    tmpde=tmpde->next;
  }
  return res;
}