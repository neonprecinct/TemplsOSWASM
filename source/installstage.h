// Non-bootable file installation. The destination has no drive letter or
// guest-visible handle. Its lifetime is the menu's synchronous copy into
// a Uint8Array. No live file, current directory or sector is changed.
#define STAGE_BLOCKS (sizeof volume / BLK_SIZE)
static U8 *staged;
static CDirEntry *stageRoot;
static I64 stageNext, stageOffset, stageLimit;
static CDirEntry *stageDir(I64 block) {
  return (CDirEntry *)(staged + block * BLK_SIZE);
}

// A newly zeroed disk only has one free extent. RedSeaInit counts the
// final bitmap block as its first cluster, which RedSeaFmt reserves.
static I64 stageAlloc(I64 count) {
  if (count < 1 || count > stageLimit - stageNext)
    return 0;
  I64 first = stageNext;
  stageNext += count;
  CRedSeaBoot *header = (CRedSeaBoot *)stageDir(stageOffset);
  U8 *map = staged + (stageOffset + 1) * BLK_SIZE;
  for (I64 i = first; i < stageNext; i++) {
    I64 bit = i - stageOffset - header->bitmap_sects;
    map[bit >> 3] |= 1 << (bit & 7);
  }
  return first;
}

static Bool stageAppend(CDirEntry *dir, CDirEntry *entry) {
  for (int i = 2; i + 1 < dir->size / sizeof *dir; i++) {
    if (!*dir[i].name) {
      dir[i] = *entry;
      return TRUE;
    }
    if (!StrCmp(dir[i].name, entry->name))
      return FALSE;
  }
  return FALSE;
}

// Check each source list against the raw directory before accepting it.
// A failed allocation or an overly deep child must not silently turn a
// populated directory into an empty one.
static I64 stageCountAt(CDrv *disk,I64 block) {
  if (block<disk->root_clus || block>=disk->size)return -1;
  CDirEntry *dir = (CDirEntry *)(driveBytes(disk) + block * BLK_SIZE);
  int count = 0;
  for (int i = 2; i < dir->size / sizeof *dir && *dir[i].name; i++)
    if (!(dir[i].attr & RS_ATTR_DELETED))
      count++;
  return count;
}

static I64 stageCount(I64 block) { return stageCountAt(&drive,block); }

static I64 stageRoom(GfEntry *entry, I64 count) {
  if (stageOffset)
    return count; // RedSeaISOPass1 reserves compact directories.
  // Leave the same spare room as the source wherever possible. The
  // installer can add two files to Home and one directory to Tmp.
  I64 room = entry->size / sizeof(CDirEntry) - 3;
  if (!equal((char *)entry->full_name, "T:/Home") &&
      !equal((char *)entry->full_name, "T:/Tmp"))
    return room > count ? room : count;
  return room > count + 2 ? room : count + 2;
}

static Bool stageOmit(GfEntry *entry) {
  // These two original programs are not used by the Wasm port.
  if (entry->attr & RS_ATTR_DIR)
    return FALSE;
  char *name = (char *)entry->full_name;
  if (*name && name[1]==':')name+=2;
  return copySame(name, "/0000Boot/0000Kernel.BIN.C") ||
         copySame(name, "/Compiler/Compiler.BIN");
}

static Bool stageCopySingle(CDrv *, CDirEntry *, CDirEntry *, char *, Bool);
static Bool stageEnsureDir(char *);
static Bool stageExists(char *);
static Bool stageHomeCopy(char *, char *);
#include "installstage.inc"

static Bool stageCopySingle(CDrv *disk, CDirEntry *file, CDirEntry *dest, char *name, Bool packed) {
  if (disk==&archiveDrive || (file->attr & RS_ATTR_DIR) ||
      (file->size && (file->clus < disk->root_clus || file->clus >= disk->size ||
                      file->size > (disk->size-file->clus)*BLK_SIZE)))
    return FALSE;
  U8 *data = file->size ? driveBytes(disk) + file->clus * BLK_SIZE : NULL;
  U64 size = file->size;
  int attr = file->attr;
  CArcCompress *arc = NULL;
  if (attr & RS_ATTR_COMPRESSED) {
    if (!data || !packedRecord(data, size))
      return FALSE;
  } else if (packed) {
    // Only the two optional Home defaults request a new .Z archive.
    // CompressBuf can borrow readbuf. Restore its bytes before returning
    // control to a suspended editor or program.
    if (size >= sizeof readbuf - sizeof(CArcCompress))
      return FALSE;
    I64 length = size + sizeof(CArcCompress);
    U8 *saved = MAlloc(length, NULL);
    if (!saved)
      return FALSE;
    memcpy(saved, readbuf, length);
    arc = CompressBuf(data, size, NULL);
    memcpy(readbuf, saved, length);
    Free(saved);
    if (!arc)
      return FALSE;
    data = (U8 *)arc;
    size = arc->compressed_size;
    attr |= RS_ATTR_COMPRESSED;
  }
  I64 c = stageRedSeaFileWrite(dest, (U8 *)name, data, size, file->date, attr);
  Bool ok=c && (staged!=ramBytes || !size || !MemCmp(data,ramBytes+c*BLK_SIZE,size));
  Free((U8 *)arc);
  return ok;
}

static CDirEntry *stageEntry(CDirEntry *dir, char *name) {
  for (int i = 2; i < dir->size / sizeof *dir && *dir[i].name; i++)
    if (!StrCmp(dir[i].name, (U8 *)name))
      return dir + i;
  return NULL;
}

// Only called with the fixed absolute destination literals from InstallDrv.
static CDirEntry *stageParent(char *path, char *name) {
  CDirEntry *dir = stageRoot;
  char parent[128], part[128];
  StrCpy(parent, path + 1);
  StrLastRem(parent, "/", name);
  while (*parent) {
    StrFirstRem(parent, "/", part);
    CDirEntry *entry = stageEntry(dir, part);
    if (!entry || !(entry->attr & RS_ATTR_DIR))
      return NULL;
    dir = stageDir(entry->clus);
  }
  return dir;
}
static Bool stageEnsureDir(char *path) {
  char name[128];
  CDirEntry *parent = stageParent(path, name);
  if (!parent)
    return FALSE;
  CDirEntry *entry = stageEntry(parent, name);
  if (entry)
    return !!(entry->attr & RS_ATTR_DIR);
  return stageRedSeaMkDir(parent, name, stageOffset ? 0 : 61, parent->date) != NULL;
}
static Bool stageExists(char *path) {
  char name[128], alternate[38];
  CDirEntry *parent = stageParent(path, name);
  if (!parent)
    return FALSE;
  CDirEntry *entry = stageEntry(parent, name);
  if (!entry && alternateFileName(alternate, name))
    entry = stageEntry(parent, alternate);
  return entry && !(entry->attr & RS_ATTR_DIR);
}
static Bool stageHomeCopy(char *source, char *dest) {
  char path[128], part[128], name[128], alternate[38];
  CDirEntry de;
  CDirEntry *parent = stageParent(dest, name);
  // A directory using either spelling cannot stand in for a Home file.
  if (!parent || stageEntry(parent, name) ||
      (alternateFileName(alternate, name) && stageEntry(parent, alternate)))
    return FALSE;
  StrCpy(path, source + 2);
  StrLastRem(path, "/", part);
  return fileLookup(directory(path), part, &de, FUF_JUST_FILES) &&
         stageCopySingle(&drive, &de, parent, name, TRUE);
}

API void discardInstall(void) {
  Free(staged);
  staged = NULL;
  stageRoot = NULL;
}
API U8 *stageInstall(void) {
  if (staged || !Fs || drive.size != STAGE_BLOCKS || !gdOwnership(GD_DV))
    return NULL;
  GfEntry *tree = gfRedSeaFilesFind("*", GF_FUF_RECURSE, "/", NULL, 0);
  I64 count = stageCount(drive.root_clus);
  if (!tree || gfLinkedLstCnt(tree) != count) {
    gfDirTreeDel(tree);
    return NULL;
  }
  gfDirFilesSort(&tree, 0);
  CDirEntry *root = (CDirEntry *)(volume + drive.root_clus * BLK_SIZE);
  I64 blocks = treeBlocks(count + 2);
  if (root->size / BLK_SIZE > blocks)
    blocks = root->size / BLK_SIZE;
  stageOffset = 0;
  stageLimit = STAGE_BLOCKS;
  staged = CAlloc(sizeof volume, adam_task);
  Bool ok = staged && stageRedSeaFmt(blocks, root->date) && stageInstallDrv(tree);
  gfDirTreeDel(tree);
  if (!ok)
    discardInstall();
  return staged;
}

// Nonbootable TempleOS RedSea data discs. Unlike a full installation,
// only the requested tree is copied. ISOInit starts data at 19*2048
// without a boot descriptor. Directory and bitmap entries use absolute
// 512-byte cluster numbers and a compact slot count, as in the ISO pass.
static U8 *stageDataImage(I64 source, I64 blocks, I64 rootBlocks, I64 destination) {
  enum { offset = 19 * 4 };
  if (staged || !Fs || drive.size != STAGE_BLOCKS || blocks < offset + 4 || blocks % 4 ||
      blocks >= sizeof readbuf / BLK_SIZE || !gdOwnership(GD_DV))
    return NULL;
  char *src = literal(source), *dst = literal(destination);
  char dir[512], part[512];
  if (memoryFault || (!match(src,"T:/") && !match(src,"A:/")) ||
      (!match(dst,"T:/") && !match(dst,"A:/")) ||
      !treePathText(src) || !treePathText(dst) ||
      readContext(dst, dir, part) < 0 || !treeName(part))
    return NULL;
  CDrv *input=pathDrive(src), *output=pathDrive(dst);
  if(input==&fatDrive || output==&fatDrive)return NULL;
  if ((input==&ramDrive || output==&ramDrive) && !gdOwnership(GD_A))
    return NULL;
  int out=readDirectory(dir), in=readDirectory(src);
  CDirEntry old;
  if (!in || !out || !treeSlots(output,out) || diskLookup(output,out,part,&old,0) ||
      rootBlocks != (stageCountAt(input,in) + 10) / 8)
    return NULL;
  // Never follow guest-provided list pointers in this allocator. Rebuild
  // from the owned disk and verify each directory before committing.
  GfEntry *tree = gfRedSeaFilesFind("*", GF_FUF_RECURSE, src + (input==&drive?2:0), NULL, 0);
  if (gfLinkedLstCnt(tree) != stageCountAt(input,in)) {
    gfDirTreeDel(tree);
    return NULL;
  }
  gfDirFilesSort(&tree, 0);
  CDirEntry *root = (CDirEntry *)(driveBytes(input) + in * BLK_SIZE);
  stageOffset = offset;
  stageLimit = blocks;
  staged = CAlloc(blocks * BLK_SIZE, Fs);
  Bool ok = staged && stageRedSeaFmt(rootBlocks, root->date) && stageCopyTree2(tree, stageRoot);
  gfDirTreeDel(tree);
  U8 *result = ok ? staged : NULL;
  if (!ok)
    Free(staged);
  staged = NULL;
  stageRoot = NULL;
  stageOffset = stageLimit = 0;
  return result;
}

#include "isoread.h"
#include "distroimage.h"

// Setup has just created its own blank A:. Reuse the source CopyTree2
// pass, omitting the two PC binaries and preserving real file payloads.
// Run in the current activation. No yields or exposure of staged pointers.
static Bool ramInstallTree(I64 letter) {
  if (!ramSetupFrame(0) || letter!='A' || staged || !Fs || drive.size != STAGE_BLOCKS ||
      !ramReady(GD_A) || ramDrive.size!=STAGE_BLOCKS ||
      GD_DRIVE(GD_A,fat_blk_dirty,8) || GD_DRIVE(GD_DV,fat_blk_dirty,8) ||
      !gdOwnership(GD_A) || !gdOwnership(GD_DV) ||
      treeSlots(&ramDrive,ramDrive.root_clus)!=RAM_ROOT_BLOCKS*8-3 ||
      (RedSeaUnusedDrvSpace('A')>>9)!=ramDrive.size-ramDrive.root_clus-RAM_ROOT_BLOCKS)
    return FALSE;
  for(int i=0;i<ITEMS(openFiles);++i)
    if(openFiles[i].token && openFiles[i].dv==&drive &&
       (openFiles[i].flags&FF_WRITE))
      return FALSE;
  GfEntry *tree=gfRedSeaFilesFind("*",GF_FUF_RECURSE,"/",NULL,0);
  I64 count=stageCount(drive.root_clus);
  if(!tree || gfLinkedLstCnt(tree)!=count) {
    gfDirTreeDel(tree);
    return FALSE;
  }
  gfDirFilesSort(&tree,0);
  stageOffset=0;
  stageLimit=ramDrive.size;
  staged=ramBytes;
  stageRoot=stageDir(ramDrive.root_clus);
  stageNext=ramDrive.root_clus+RAM_ROOT_BLOCKS;
  // A formatted root starts at eight sectors. Grow it into the still
  // empty free run before the first file, leaving room for Tmp and Home.
  I64 extra=treeBlocks(count+2)-RAM_ROOT_BLOCKS;
  Bool ok=!extra || stageAlloc(extra);
  if(ok) {
    stageRoot->size+=extra*BLK_SIZE;
    ok=stageCopyTree2(tree,stageRoot)!=0;
  }
  gfDirTreeDel(tree);
  staged=NULL;
  stageRoot=NULL;
  stageOffset=stageLimit=0;
  gdStale[1]=TRUE;
  return ok && gdOwnership(GD_A);
}

#include "fatimage.h"
