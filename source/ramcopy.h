// TOSCopyDrv uses a complete data archive and a blank, idle RAM volume.
// Check before Fmt, including raw reserved clusters invisible to Dir.
static I64 ramBlankSpace(void) {
  if (!archiveBD || !driveOnline(&archiveDrive) || gdLet2Drv('M',0)!=GD_M || gdLet2BlkDev('M',0)!=archiveBD ||
      !ramReady(GD_A) || !gdOwnership(GD_A) ||
      GD_DRIVE(GD_A,fat_blk_dirty,8))
    return 0;
  I64 capacity=ramDrive.size-ramDrive.root_clus-RAM_ROOT_BLOCKS;
  if (treeSlots(&ramDrive,ramDrive.root_clus)!=RAM_ROOT_BLOCKS*8-3 ||
      (RedSeaUnusedDrvSpace('A')>>9)!=capacity)
    return 0;
  return capacity;
}
static I64 ramCopyPlan(I64 source,I64 target,I64 extra) {
  I64 capacity=ramBlankSpace();
  if(!capacity)return 0;
  TreePlan plan={.mask="*"};
  // A subdirectory import asks for required sectors instead of the
  // full-drive record count. The target will be created by CopyTree.
  if (source || target) {
    if (!source || !target || (U64)extra>7)
      return -1;
    char *src=literal(source), *dst=literal(target);
    if (memoryFault || !match(src,"M:/") || !match(dst,"A:/") ||
        !treePathText(src) || !treePathText(dst))
      return -1;
    int root=readDirectory(src);
    if (!root)
      return -1;
    int count=treePlanDir(&plan,src,root,dst,0,0);
    if (count<0 || (extra && count+3+__builtin_popcount((U32)extra)>treeBlocks(count)*8))
      return -1;
    // Do not merge a supplemental with a pre-existing file or folder.
    for (int i=0; i<3; ++i) {
      CDirEntry old;
      char name[]="Sup1";
      name[3]+=i;
      if ((extra & (1<<i)) && diskLookup(&archiveDrive,root,name,&old,0))
        return -1;
    }
    return plan.sectors;
  }
  if (treePlanDir(&plan,"M:/",archiveDrive.root_clus,"A:/",ramDrive.root_clus,0)<1 ||
      plan.sectors>capacity)
    return -1;
  return plan.records;
}

// V5.03 CopyTree2 counts directory visits even when DirMk fails. Validate
// each relative name, directory and file against the pinned source. The
// port's RedSeaISO and CopySingle use the same deterministic .Z codec.
static Bool ramCopyCheckDir(U64 source,U64 target,int depth) {
  if (depth>128 || source<archiveDrive.root_clus ||
      source>=archiveDrive.size+archiveDrive.drv_offset ||
      target<ramDrive.root_clus || target>=ramDrive.size)
    return FALSE;
  CDirEntry *from=(CDirEntry*)(archiveBytes+source*BLK_SIZE);
  CDirEntry *to=(CDirEntry*)(ramBytes+target*BLK_SIZE);
  I64 count=0;
  for (int i=2; i<from->size/sizeof *from && *from[i].name; ++i) {
    CDirEntry found,*item=from+i;
    if (!RedSeaFileFind(&ramDrive,target,item->name,&found,0) ||
        (found.attr^item->attr)&(RS_ATTR_DIR|RS_ATTR_COMPRESSED))
      return FALSE;
    if (item->attr & RS_ATTR_DIR) {
      if (!ramCopyCheckDir(item->clus,found.clus,depth+1))
        return FALSE;
    } else if (item->size!=found.size ||
               (item->size && MemCmp(archiveBytes+item->clus*BLK_SIZE,
                                      ramBytes+found.clus*BLK_SIZE,item->size)))
      return FALSE;
    ++count;
  }
  return count==to->size/sizeof *to-3-treeSlots(&ramDrive,target);
}
static Bool ramCopyCheck(I64 source,I64 target) {
  if (!archiveBD || !driveOnline(&archiveDrive) || !ramReady(GD_A) || !gdOwnership(GD_A))
    return FALSE;
  if (!source && !target)
    return ramCopyCheckDir(archiveDrive.root_clus,ramDrive.root_clus,0);
  if (!source || !target)
    return FALSE;
  char *src=literal(source), *dst=literal(target);
  if (memoryFault || !match(src,"M:/") || !match(dst,"A:/") ||
      !treePathText(src) || !treePathText(dst))
    return FALSE;
  return ramCopyCheckDir(readDirectory(src),readDirectory(dst),0);
}

// Flat Copy masks in TOSPreRegen deliberately omit subdirectories.
// Use the same file selection and names as Copy, including .Z. Return
// the total sector cost (including the new directory) or the checked
// number of files. A zero result means no matching regular files.
static I64 ramCopyFiles(I64 mask,I64 target,I64 verify) {
  if (!archiveBD || !driveOnline(&archiveDrive) || !ramReady(GD_A) ||
      !gdOwnership(GD_A) || !mask || !target || (!verify && !ramBlankSpace()))
    return -1;
  char *src=literal(mask),*dst=literal(target);
  if (memoryFault || !match(src,"M:/") || !match(dst,"A:/") ||
      !treePathText(src) || !treePathText(dst) ||
      StrLen(src)>254 || StrLen(dst)>254)
    return -1;
  int root=verify?readDirectory(dst):0;
  if (verify && !root)return -1;
  DdFile *files=FilesFind(src);
  I64 sectors=0,count=0;
  for (DdFile *file=files;file;file=file->next) {
    if (file->attr & RS_ATTR_DIR)continue;
    char out[512];
    if (!treeName(file->name) || !copyChild(out,dst,file->name) || ++count>61)
      goto bad;
    sectors+=(file->size+511)/512;
    if (verify) {
      CDirEntry entry;
      if (!RedSeaFileFind(&ramDrive,root,(U8 *)file->name,&entry,0) ||
          ((file->attr^entry.attr)&(RS_ATTR_DIR|RS_ATTR_COMPRESSED)) ||
          file->size!=entry.size ||
          (file->size && MemCmp(archiveBytes+file->clus*BLK_SIZE,
                              ramBytes+entry.clus*BLK_SIZE,file->size)))
        goto bad;
    }
  }
  DirTreeDel(files);
  if (verify)return treeSlots(&ramDrive,root)==61-count?count:-1;
  return count?sectors+treeBlocks(count):0;
bad:
  DirTreeDel(files);
  return -1;
}
