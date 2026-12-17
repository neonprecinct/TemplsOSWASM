static Bool gfFileFind(char*filename,I64 dst,I64 fuf_flags){
    char dir[512],mask[512];CDirEntry de;
    if (fuf_flags&~GF_FUG_FILE_FIND)
    return FALSE;
  if (!filename || *filename && filename[1]==':' && !gdLet2Drv(*filename,FALSE))
    return FALSE;

    if(gfContext(filename,dir,mask,0)){
      do{
        I64 cur_dir_clus=readDirectory(dir);
        Bool res=FALSE;
        if(cur_dir_clus)res=diskLookup(pathDrive(dir),cur_dir_clus,mask,
		&de,fuf_flags);
        if(res)
          return gfWriteRecord(dst,&de,dir);
        if(!(fuf_flags&GF_FUF_SCAN_PARENTS)||equal(dir,"/")||equal(dir,"M:/")||equal(dir,"A:/")||equal(dir,"F:/"))break;
        StrLastRem(dir,"/",NULL);if(!*dir)StrCpy(dir,"/");else if(equal(dir,"M:")||equal(dir,"A:")||equal(dir,"F:"))StrCpy(dir+2,"/");
      }while(TRUE);
    }
    if(dst)gfWriteRecord(dst,NULL,NULL);
    return FALSE;
}
static GfEntry *gfFilesFind2(char *files_find_mask,I64 fuf_flags,char*dir)
{
  GfEntry *res=gfRedSeaFilesFind(files_find_mask,fuf_flags,dir,NULL,0);
  if (res) {
    gfDirFilesSort(&res,0);
    if (fuf_flags&(GF_FUF_FLATTEN_TREE|FUF_JUST_FILES))
      gfDirFilesFlatten(res,&res,fuf_flags);
    if (fuf_flags&GF_FUF_CLUS_ORDER)
      gfDirFilesSort(&res,1);
  }
  return res;
}
static GfEntry *gfFilesFind(char *files_find_mask,I64 fuf_flags)
{/* See $LK,"::/Doc/FileUtils.DD"$.

Find files and make a directory tree in memory.

When done, you free with $LK,"gfDirEntryDel",A="MN:gfDirEntryDel"$(),$LK,"gfDirEntryDel2",A="MN:gfDirEntryDel2"$(),
$LK,"gfDirTreeDel",A="MN:gfDirTreeDel"$() or $LK,"gfDirTreeDel2",A="MN:gfDirTreeDel2"$().

*/
  GfEntry *res;
  char dir[512],mask[512];
  if (fuf_flags&~GF_FUG_FILES_FIND)
    return NULL;
  if (fuf_flags&GF_FUF_SINGLE) {
    res=(GfEntry*)MAlloc(sizeof(GfEntry),NULL);if(!res)return NULL;
    if (!gfFileFind(files_find_mask,(U32)res,0)) {
      Free((U8*)res);
      return NULL;
    }
  } else if (gfContext(files_find_mask,dir,mask,TRUE)) {
    res=gfFilesFind2(mask,fuf_flags,dir);
    
  } else
    return NULL;
  return res;
}
