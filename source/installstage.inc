static Bool stageRedSeaFmt(I64 root_dir_blks,U64 source_date) {
  CRedSeaBoot *br=(CRedSeaBoot *)stageDir(stageOffset);
  I64 n;
    br->signature=MBR_PT_REDSEA;
    br->signature2=0xAA55;
    br->drv_offset=stageOffset; //For CD/DVD image copy.
    br->sects=stageLimit-stageOffset;
    n=(br->sects+(BLK_SIZE<<3)-1)/(BLK_SIZE<<3);
    br->bitmap_sects=n;
    br->unique_id=((CRedSeaBoot *)volume)->unique_id;
    br->root_clus=0;

  stageNext=stageOffset+n;
  if (!stageAlloc(1))return FALSE;
  br->root_clus=stageAlloc(root_dir_blks);
  if (!br->root_clus)return FALSE;
  CDirEntry *d_native=stageRoot=stageDir(br->root_clus);
    d_native->attr=RS_ATTR_DIR|RS_ATTR_CONTIGUOUS;
    *d_native->name='.';
    d_native->clus=br->root_clus;
    d_native->size=BLK_SIZE*root_dir_blks;
    d_native->date=source_date;

    d_native++;

    *d_native->name='.';
    d_native->name[1]='.';
    d_native->attr=RS_ATTR_DIR|RS_ATTR_CONTIGUOUS;
    d_native->clus=br->root_clus;
    d_native->date=source_date;

  return TRUE;
}

static I64 stageRedSeaFileWrite(CDirEntry *parent,U8 *name,U8 *buf,I64 size,
                                 U64 cdt,I64 attr) {
  CDirEntry de;
  I64 c=0,blk_cnt;
  MemSet(&de,0,sizeof(CDirEntry));
  if (size<0) size=0;

  if (!CFileNameTo(de.name,name))return 0;
  {
    de.size=size;
    if (blk_cnt=(size+BLK_SIZE-1)>>BLK_SIZE_BITS)
      c=stageAlloc(blk_cnt); //Always contiguous
    else
      c=INVALID_CLUS;
    if (!c)return 0;de.clus=c;
    de.attr=attr|RS_ATTR_CONTIGUOUS;
    de.date=cdt;
    if (blk_cnt && buf)memcpy(staged+c*BLK_SIZE,buf,size);
    if(!stageAppend(parent,&de))return 0;
  }
  return c;
}

static CDirEntry *stageRedSeaMkDir(CDirEntry *parent,char *name,I64 entry_cnt,U64 date) {
  I64 size=(stageOffset ? (entry_cnt+10)/8 : treeBlocks(entry_cnt))*BLK_SIZE;
  I64 c=stageRedSeaFileWrite(parent,(U8 *)name,NULL,size,date,RS_ATTR_DIR);
  if (!c)return NULL;
  CDirEntry *d_native=stageDir(c);
    d_native->attr=RS_ATTR_DIR|RS_ATTR_CONTIGUOUS;
    *d_native->name='.';
    d_native->clus=c;
    d_native->size=size;
    d_native->date=date;
    d_native++;

    d_native->attr=RS_ATTR_DIR|RS_ATTR_CONTIGUOUS;
    *d_native->name='.';
    d_native->name[1]='.';
    d_native->name[2]=0;
    d_native->clus=parent->clus;
    d_native->size=0;
    d_native->date=date;
  return stageDir(c);
}

static I64 stageCopyTree2(GfEntry *tmpde,CDirEntry *dst_dir) {
  I64 res=1;
  while (tmpde) {
    if(stageOmit(tmpde)) {
      tmpde=tmpde->next;
      continue;
    }
    if (tmpde->attr & RS_ATTR_DIR) {
      I64 count=gfLinkedLstCnt(tmpde->sub);
      if(count!=stageCountAt(pathDrive((char*)tmpde->full_name),tmpde->clus))return 0;
      CDirEntry *child=stageRedSeaMkDir(dst_dir,tmpde->name,
                          stageRoom(tmpde,count),tmpde->date);
      if(!child)return 0;
      I64 copied=stageCopyTree2(tmpde->sub,child);
      if(!copied)return 0;
      res+=copied;
    } else
      if (stageCopySingle(pathDrive((char*)tmpde->full_name),&tmpde->record,dst_dir,tmpde->name,FALSE))
	res++;
      else return 0;
    tmpde=tmpde->next;
  }
  return res;
}

static Bool stageInstallDrv(GfEntry *tree)
{
  char *st;
  if(!stageCopyTree2(tree,stageRoot))return FALSE;
  if(!stageEnsureDir("/Tmp"))return FALSE;
  if(!stageEnsureDir("/Tmp/ScrnShots"))return FALSE;
  if(!stageEnsureDir("/Home"))return FALSE;

  st="/Home/DoDistro.HC.Z";
  if (!stageExists(st))
    if(!stageHomeCopy("::/Misc/DoDistro.HC.Z",st))return FALSE;


  st="/Home/MakeHome.HC.Z";
  if (!stageExists(st))
    if(!stageHomeCopy("::/MakeHome.HC.Z",st))return FALSE;

  return TRUE;
}