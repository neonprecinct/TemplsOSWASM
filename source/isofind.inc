static Bool isoFind(U8 *image,I64 cur_dir_clus,U8 *name,
	CDirEntry *_res,I64 fuf_flags)
{//$LK,"FUF_JUST_DIRS",A="MN:FUF_JUST_DIRS"$, $LK,"FUF_JUST_FILES",A="MN:FUF_JUST_FILES"$
  CDirEntry *buf,*buf2,*ptr;

  I64 ch;
  Bool res=FALSE;
  U8 *dname=name;
  ptr=(CDirEntry*)(image+cur_dir_clus*512);
  CDirEntry*end=ptr+ptr->size/64;
      while (ptr<end) {
	if (!(ch=*ptr->name))
	  break;
	else if (!(ptr->attr & RS_ATTR_DELETED) &&
	      !(fuf_flags&FUF_JUST_DIRS && !(ptr->attr & RS_ATTR_DIR)) &&
	      !(fuf_flags&FUF_JUST_FILES && ptr->attr & RS_ATTR_DIR) &&
	      !StrCmp(dname,ptr->name)) {
	  *_res=*ptr;
	  res=TRUE;
	  goto rsff_done;
	}
	ptr++;
      }
rsff_done:return res;}
