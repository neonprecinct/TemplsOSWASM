// The RedSea drive is contiguous. A CFile cursor is in 512-byte blocks,
// while FSize is always in bytes. The guest gets a packed CFile in linear
// memory. The backing extent, owner and directory identity stay private.
typedef struct {
  I64 flags;
  CDirEntry de;
  CDrv *dv;
  I64 fblk_num, clus, file_clus_num, max_blk;
  U32 directory, token;
  CTask *owner;
} CFile;
static CFile openFiles[64];
// Rotate identities independently of the 64 scarce open slots. Indexing
// by the low six bits of the row makes live pointer validation constant time.
static U8 fileViews[16384][168], fileBlocks[64][512], fileNames[64][512], fileGeneration[64];
static CFile *fileSlot(I64 id) {
  if ((U64)id > 0xffffffffU || !id)
    return NULL;
  U32 offset = (U32)id - (U32)fileViews;
  if (offset >= sizeof fileViews || offset % sizeof fileViews[0])
    return NULL;
  CFile *f = &openFiles[(offset / sizeof fileViews[0]) % 64];
  return f->token == id ? f : NULL;
}
static void startFileView(CFile *, const char *);
static void refreshFileView(CFile *);
static Bool flushFileView(CFile *);
static Bool prepareTransfer(CFile *);

#define FH_BLOCK_LIMIT ((int)(sizeof readbuf / BLK_SIZE) - 1)
#include "filehandlesdisk.inc"

static Bool lookupEntry(CFile *f, CDirEntry *result) {
  return RedSeaFileFind(f->dv, f->directory, f->de.name, result, FUF_JUST_FILES);
}
static Bool currentEntry(CFile *f) {
  CDirEntry de;
  return lookupEntry(f, &de) && f->de.clus == de.clus && f->de.size == de.size &&
         f->de.date == de.date && de.size < sizeof readbuf &&
         (!de.size || (de.clus >= (U64)f->dv->root_clus && de.clus < (U64)(f->dv->size + f->dv->drv_offset) &&
                       de.size <= ((U64)(f->dv->size + f->dv->drv_offset) - de.clus) * BLK_SIZE));
}

static CFile *openFileByToken(I64 id) {
  CFile *f = fileSlot(id);
  return f && currentEntry(f) ? f : NULL;
}

// Create, truncate or extend atomically at a directory slot. Allocate
// before replacing the original so exhaustion leaves the old file intact.
static Bool reserveFile(CFile *f, I64 blocks, Bool preserve) {
  CDrv *dv = f->dv;
  if (dv == &archiveDrive) return FALSE;
  dv->dir = f->directory;
  if (blocks < 0 || blocks > FH_BLOCK_LIMIT || !canWrite(dv, f->de.name))
    return FALSE;
  U64 bytes = (U64)blocks * BLK_SIZE;
  if (preserve && f->de.size) {
    U64 oldBlocks = (f->de.size + BLK_SIZE - 1) >> BLK_SIZE_BITS;
    // A block update to the final short block keeps the existing byte length.
    if ((U64)blocks <= oldBlocks)
      return TRUE;
    // Try to grow a new contiguous file in place. This avoids recopying
    // its whole content on each sequential FBlkWrite. Check the entire run
    // before setting any new bits in the volume's allocation bitmap.
    U64 first = f->de.clus;
    if (first + blocks <= (U64)dv->size) {
      U64 j = oldBlocks;
      while (j < (U64)blocks && !isUsed(dv,first + j))
        j++;
      if (j == (U64)blocks) {
        for (j = oldBlocks; j < (U64)blocks; j++)
          setUsed(dv,first + j, 1);
        BlkWriteZero(dv, first + oldBlocks, blocks - oldBlocks);
        f->de.size = bytes;
        f->de.date = fileNow();
        *slot = f->de;
        return TRUE;
      }
    }
  }
  I64 first = blocks ? RedSeaAllocClus(dv, blocks) : INVALID_CLUS;
  if (!first)
    return FALSE;
  if (blocks) {
    BlkWriteZero(dv, first, blocks);
    if (preserve && f->de.size)
      memcpy(driveBytes(dv) + first * BLK_SIZE, driveBytes(dv) + f->de.clus * BLK_SIZE, f->de.size);
  }
  f->de.clus = first;
  f->de.size = bytes;
  f->de.attr = RS_ATTR_CONTIGUOUS;
  f->de.date = fileNow();
  RedSeaDirNew(dv, NULL, &f->de, TRUE);
  f->flags &= ~FF_NEW_FILE;
  return TRUE;
}

#include "filehandles.inc"

static I64 FOpen(char *filename, char *flags, I64 cnt) {
  if (!filename || !flags || cnt < 0 || cnt > FH_BLOCK_LIMIT || !RedSeaValidate('T'))
    return 0;
  if ((!!StrOcc(flags, 'r') + !!StrOcc(flags, 'w')) != 1)
    return 0;
  for (char *s = flags; *s; s++)
    if (*s != 'w' && *s != 'r' && *s != '+' && *s != 'c')
      return 0;
  char dir[512], part[512];
  if (readContext(filename, dir, part) < 0)
    return 0;
  CDrv *dv = pathDrive(dir);
  if (dv == &fatDrive)return 0; // streaming handles expect contiguous RedSea extents
  if (dv == &archiveDrive && (StrOcc(flags,'w') || StrOcc(flags,'+')))
    return 0;
  int d = diskDirectory(dv,dir);
  if (!d)
    return 0;
  // Block reads address the actual on-disk archive, just as FSize does.
  // A partial raw write could make a live compressed record unreadable.
  // Replace an archive atomically with FileWrite instead.
  CDirEntry actual;
  if (StrOcc(flags, 'w') && IsDotZ(part))
    return 0;
  if (diskLookup(dv,d, part, &actual, FUF_JUST_FILES)) {
    if (StrOcc(flags, 'w') && (actual.attr & RS_ATTR_COMPRESSED))
      return 0;
    StrCpy(part, (char *)actual.name);
  }
  for (int i = 0; i < 64; i++) {
    CFile *f = &openFiles[i];
    if (f->token)
      continue;
    memset(f, 0, sizeof(*f));
    f->directory = d;
    f->dv = dv;
    f->owner = Fs == &program ? sys_focus_task : Fs;
    if (!CFileNameTo(f->de.name, (U8 *)part) || !openRedSea(f, flags, cnt))
      return 0;
    f->token = (U32)fileViews[64 * fileGeneration[i]++ + i];
    startFileView(f, filename);
    return f->token;
  }
  return 0;
}

static I64 FSize(I64 handle) { return openSize(openFileByToken(handle)); }
static Bool FClose(I64 handle) {
  CFile *f = fileSlot(handle);
  if (!f)
    return FALSE;
  Bool ok = currentEntry(f) && flushFileView(f);
  if (ok)
    closeRedSea(f);
  f->token = 0;
  return ok;
}
