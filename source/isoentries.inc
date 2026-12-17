
static GfEntry *isoWalk(DataImage *im,U64 sector,char *files_find_mask,
                        I64 fuf_flags,GfEntry *parent){
  GfEntry *tmpde,*res=NULL;
  CDirEntry *ptr=(CDirEntry*)(im->data+sector*BLK_SIZE)+2;
  I64 ch;
    while (TRUE) {
      if (!(ch=*ptr->name))
	break;
      else if (!(ptr->attr & RS_ATTR_DELETED)) {
	tmpde=(GfEntry*)CAlloc(sizeof(GfEntry),NULL);
	
        if(!tmpde){im->failed=TRUE;break;}
        tmpde->record=*ptr;
        char *dir=parent?(char*)parent->full_name:"ISO:";
        I64 n=StrLen(dir),m=StrLen((char*)ptr->name);
        if(n+m+1>=510 || !(tmpde->full_name=MAlloc(n+m+2,NULL))){
          Free((U8*)tmpde);im->failed=TRUE;break;
        }
        char *full=(char*)tmpde->full_name;
        StrCpy(full,dir);full[n]='/';StrCpy(full+n+1,(char*)ptr->name);
	tmpde->parent=parent;
	if ((fuf_flags&GF_FUF_RECURSE) && tmpde->attr&RS_ATTR_DIR &&
	      *tmpde->name!='.') {
	  tmpde->next=res;
	  res=tmpde;
	  tmpde->sub=isoWalk(im,tmpde->clus,files_find_mask,fuf_flags,tmpde);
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
      }
      ptr++;
      if(im->failed)break;
    }
  return res;
}
static GfEntry *isoFinish(GfEntry *res,I64 fuf_flags) {
  if (res) {
    gfDirFilesSort(&res,0);
    if (fuf_flags&(GF_FUF_FLATTEN_TREE|FUF_JUST_FILES))
      gfDirFilesFlatten(res,&res,fuf_flags);
    if (fuf_flags&GF_FUF_CLUS_ORDER)
      gfDirFilesSort(&res,1);
  }
  return res;
}
