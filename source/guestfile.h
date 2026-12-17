// The packed CFile is built from KernelA.HH offsets, independently of the
// native C layout. Do not follow mutable guest pointers for writes on close.
_Static_assert(GUEST_FILE_SIZE == sizeof fileViews[0], "CFile size");
#define FILE_GET(field) getWorld(v + OFF_file_##field, 8)
#define FILE_SET(field, x) putWorld(v + OFF_file_##field, x, 8)
static void refreshFileView(CFile *f) {
  U8 *v = (U8 *)f->token;
  int i = f - openFiles;
  FILE_SET(flags, f->flags);
  memcpy(v + OFF_file_de + __builtin_offsetof(GfEntry, record), &f->de, sizeof(f->de));
  putWorld(v + OFF_file_de + __builtin_offsetof(GfEntry, full_name), (U32)fileNames[i], 8);
  FILE_SET(dv, f->dv == &drive ? GD_DV : f->dv == &ramDrive ? GD_A : GD_M);
  FILE_SET(fblk_num, f->fblk_num);
  FILE_SET(clus, f->clus);
  FILE_SET(file_clus_num, f->file_clus_num);
  FILE_SET(max_blk, f->max_blk);
  FILE_SET(clus_buf, (U32)fileBlocks[i]);
}
static void startFileView(CFile *f, const char *path) {
  int i = f - openFiles;
  memset((U8 *)f->token, 0, GUEST_FILE_SIZE);
  memset(fileBlocks[i], 0, 512);
  memset(fileNames[i], 0, 512);
  if (StrLen((char *)path) < 512)
    StrCpy((char *)fileNames[i], path);
  refreshFileView(f);
}
static Bool validCluster(CFile *f, I64 cluster, I64 blk) {
  return (U64)blk < ((f->de.size + 511) >> 9) && cluster == f->de.clus + blk &&
         cluster >= f->dv->root_clus && cluster < f->dv->size + f->dv->drv_offset;
}
static Bool validFileCache(CFile *f) {
  U8 *v = (U8 *)f->token;
  if (FILE_GET(dv) != (f->dv == &drive ? GD_DV : f->dv == &ramDrive ? GD_A : GD_M) || FILE_GET(clus_buf) != (U32)fileBlocks[f - openFiles] ||
      FILE_GET(max_blk) != f->max_blk || GD_DRIVE(FILE_GET(dv),spc,8) != 1)
    return FALSE;
  if (FILE_GET(flags) & FF_BUF_DIRTY)
    return (f->flags & FF_WRITE) && validCluster(f, FILE_GET(clus), FILE_GET(file_clus_num));
  return TRUE;
}
static Bool canSetCluster(I64 id, I64 cluster, I64 blk) {
  CFile *f = openFileByToken(id);
  return f && validCluster(f, cluster, blk) && validFileCache(f);
}
static Bool flushFileView(CFile *f) {
  U8 *v = (U8 *)f->token;
  if (!(FILE_GET(flags) & FF_BUF_DIRTY))
    return TRUE;
  if (f->dv == &archiveDrive || !validFileCache(f) ||
      !gdDataWrite(FILE_GET(dv), (U32)fileBlocks[f - openFiles], FILE_GET(clus), 1))
    return FALSE;
  FILE_SET(flags, FILE_GET(flags) & ~FF_BUF_DIRTY);
  return TRUE;
}
static Bool prepareTransfer(CFile *f) {
  U8 *v = (U8 *)f->token;
  I64 cursor = FILE_GET(fblk_num);
  if ((U64)cursor > FH_BLOCK_LIMIT || !flushFileView(f))
    return FALSE;
  f->fblk_num = cursor;
  return TRUE;
}
#undef FILE_GET
#undef FILE_SET
