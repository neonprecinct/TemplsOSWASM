// The RedSea volume does not expose its backing pointer to HolyC. Establish
// current sector ownership from the live on-disk tree before committing a
// raw write, changing allocation bits or transferring a reserved extent.
enum { GD_FILE = 1, GD_PRIVATE = 2 };
static U8 gdClaims[sizeof volume / BLK_SIZE];
static Bool gdStale[2];
static Bool gdMarkDir(CDrv *disk, U64 block, int depth) {
  if (depth > 128 || block < disk->root_clus || block >= disk->size)
    return FALSE;
  CDirEntry *base = (CDirEntry *)(driveBytes(disk) + block * BLK_SIZE);
  if (base->clus != block || base->size < BLK_SIZE || base->size % BLK_SIZE ||
      base->size > disk->size * BLK_SIZE - block * BLK_SIZE)
    return FALSE;
  for (U64 i = block; i < block + base->size / BLK_SIZE; i++) {
    if (gdClaims[i])
      return FALSE;
    gdClaims[i] = GD_PRIVATE;
  }
  for (int i = 2; i < base->size / sizeof *base; i++) {
    CDirEntry *d = base + i;
    if (!*d->name)
      return TRUE;
    if (d->attr & RS_ATTR_DELETED)
      continue;
    if (d->attr & RS_ATTR_DIR) {
      if (!gdMarkDir(disk,d->clus, depth + 1))
        return FALSE;
    } else if (d->size) {
      if (d->clus < disk->root_clus || d->clus >= disk->size ||
          d->size > disk->size * BLK_SIZE - d->clus * BLK_SIZE)
        return FALSE;
      U64 end = d->clus + (d->size + BLK_SIZE - 1) / BLK_SIZE;
      for (U64 j = d->clus; j < end; j++) {
        if (gdClaims[j])
          return FALSE;
        gdClaims[j] = (d->attr & RS_ATTR_COMPRESSED) ? GD_PRIVATE : GD_FILE;
      }
    }
  }
  return FALSE;
}
static Bool gdOwnership(I64 dv) {
  CDrv *disk=gdBacking(dv);
  if(!driveOnline(disk) || disk==&archiveDrive)return FALSE;
  if ((dv != GD_DV && dv != GD_A) || !gdDrvChk(dv,0) || !gdDrvIsWritable(gdDrv2Let(dv),0))
    return FALSE;
  memset(gdClaims, 0, sizeof gdClaims);
  return gdMarkDir(disk,disk->root_clus, 0);
}
static Bool gdWritableRange(I64 dv, I64 first, I64 count, Bool freeing) {
  CDrv *disk=gdBacking(dv);
  if(!driveOnline(disk) || disk==&archiveDrive)return FALSE;
  if (first < disk->root_clus || count < 1 || count > disk->size ||
      first > disk->size - count || !gdOwnership(dv))
    return FALSE;
  for (I64 i = first; i < first + count; i++)
    if (!isUsed(disk,i) || gdClaims[i] == GD_PRIVATE || (freeing && gdClaims[i]))
      return FALSE;
  return TRUE;
}
static Bool gdDataWrite(I64 dv, I64 address, I64 start, I64 count) {
  CDrv *disk=gdBacking(dv);
  if(!driveOnline(disk) || disk==&archiveDrive)return FALSE;
  if (count > FH_BLOCK_LIMIT || !gdWritableRange(dv, start, count, FALSE) ||
      available(address, 0) < count * BLK_SIZE)
    return FALSE;
  if (!BlkWrite(disk, (U8 *)(U32)address, start, count))
    return FALSE;
  putWorld(GD_SYS(write_cnt), GD_GET(write_cnt, 8) + count, 8);
  return TRUE;
}
// High-level FileWrite, FClose and Del use the same bitmap as DrvFATBlkSet.
// Mirror their writes into a current guest cache sector, retaining dirty
// neighboring bits, and rebuild the free list on the next allocator call.
static void gdBitmapChange(CDrv *disk,int b) {
  U32 dv = disk==&ramDrive ? GD_A : GD_DV;
  gdStale[dv == GD_A] = TRUE;
  I64 offset = b - disk->data_area;
  I64 p = GD_DRIVE(dv,cur_fat_blk, 8);
  if (p && (U64)p <= 0xffffffffU && GD_DRIVE(dv,cur_fat_blk_num, 8) == (offset >> 12) &&
      MSize((U8 *)(U32)p) == BLK_SIZE) {
    U8 *v = (U8 *)(U32)p + ((offset >> 3) & 511);
    int mask = 1 << (offset & 7);
    if (isUsed(disk,b))
      *v |= mask;
    else
      *v &= ~mask;
  }
}
static Bool gdFreeListStale(I64 dv) {
  if (dv != GD_DV && dv != GD_A)
    return FALSE;
  Bool old = gdStale[dv == GD_A];
  gdStale[dv == GD_A] = FALSE;
  return old;
}
static Bool gdFatCommit(I64 dv, I64 address, I64 number) {
  CDrv *disk=gdBacking(dv);
  if(!driveOnline(disk) || disk==&archiveDrive)return FALSE;
  if (number < 0 || number >= disk->data_area || address != GD_DRIVE(dv,cur_fat_blk, 8) ||
      (U64)address > 0xffffffffU || MSize((U8 *)(U32)address) != BLK_SIZE || !gdOwnership(dv))
    return FALSE;
  U8 *p = (U8 *)(U32)address, *original = driveBytes(disk) + (disk->fat1 + number) * BLK_SIZE;
  for (int i = 0; i < BLK_SIZE; i++) {
    int change = p[i] ^ original[i];
    for (int bit = 0; change; bit++, change >>= 1)
      if (change & 1) {
        I64 block = disk->data_area + number * 4096 + i * 8 + bit;
        if (block < disk->root_clus || block >= disk->size || gdClaims[block]) {
          // Failed commit must leave no dirty alias of mounted data.
          memcpy(p, original, BLK_SIZE);
          gdStale[dv == GD_A] = TRUE;
          return FALSE;
        }
      }
  }
  memcpy(original, p, BLK_SIZE);
  putWorld(GD_SYS(write_cnt), GD_GET(write_cnt, 8) + 1, 8);
  return TRUE;
}
static Bool packedRecord(U8 *raw, I64 len);
static Bool gdStoreRecord(I64 dv, I64 path, I64 addr, I64 free_old) {
  CDrv *disk=gdBacking(dv);
  if(!driveOnline(disk) || disk==&archiveDrive)return FALSE;
  U8 *name = gdDirNameAt(dv,path);
  if (!name || *name != '/' || available(addr, 0) < (I64)sizeof(CDirEntry) ||
      !gdOwnership(dv))
    return FALSE;
  CDirEntry de;
  memcpy(&de, (U8 *)(U32)addr, sizeof de);
  int length = 0;
  while (length < sizeof de.name && de.name[length])
    length++;
  if (length == sizeof de.name || !CFileNameTo((U8[38]){0}, de.name) ||
      !FileNameChk(de.name) || de.size >= sizeof readbuf ||
      de.attr & ~(0x1227 | RS_ATTR_CONTIGUOUS | RS_ATTR_COMPRESSED) ||
      !(de.attr & RS_ATTR_CONTIGUOUS))
    return FALSE;
  disk->dir = diskDirectory(disk,(char *)name);
  if (!disk->dir || !canWrite(disk, de.name))
    return FALSE;
  Bool existing = *slot->name && !(slot->attr & RS_ATTR_DELETED);
  Bool same = existing && de.clus == slot->clus && de.size == slot->size &&
              !((de.attr ^ slot->attr) & RS_ATTR_COMPRESSED);
  // Touch can change flags/date without releasing the original storage.
  // A replacement must use a distinct run that was explicitly allocated.
  if (!same) {
    // RedSeaFileWrite is the raw disk API. FileWrite hands it packed
    // bytes and a matching attribute. Never publish undecodable data
    // or a .Z entry whose raw and whole-file reads would disagree.
    Bool packed = !!(de.attr & RS_ATTR_COMPRESSED);
    if ((existing && !free_old) || packed != IsDotZ((char *)de.name))
      return FALSE;
    if (!de.size) {
      if (de.clus != INVALID_CLUS)
        return FALSE;
    } else if (!gdWritableRange(dv, de.clus, (de.size + BLK_SIZE - 1) / BLK_SIZE, TRUE))
      return FALSE;
    if (packed && (!de.size || !packedRecord(driveBytes(disk) + de.clus * BLK_SIZE, de.size)))
      return FALSE;
    if (existing)
      release(disk,slot);
  }
  memcpy(slot, &de, sizeof de);
  putWorld(GD_SYS(write_cnt), GD_GET(write_cnt, 8) + 1, 8);
  return TRUE;
}
static Bool gdCanAllocate(I64 dv, I64 start, I64 count) {
  CDrv *disk=gdBacking(dv);
  if(!driveOnline(disk) || disk==&archiveDrive)return FALSE;
  if (start < disk->root_clus || count < 1 || count > disk->size ||
      start > disk->size - count || !gdOwnership(dv))
    return FALSE;
  for (I64 i = start; i < start + count; i++)
    if (gdClaims[i] || isUsed(disk,i))
      return FALSE;
  return TRUE;
}
static Bool gdPaddedWrite(I64 dv, I64 src, I64 c, I64 size) {
  CDrv *disk=gdBacking(dv);
  if(!driveOnline(disk) || disk==&archiveDrive)return FALSE;
  if (size < 1 || size >= sizeof readbuf || available(src, 0) < size)
    return FALSE;
  I64 count = (size + BLK_SIZE - 1) / BLK_SIZE;
  if (!gdWritableRange(dv, c, count, TRUE))
    return FALSE;
  memcpy(driveBytes(disk) + c * BLK_SIZE, (U8 *)(U32)src, size);
  memset(driveBytes(disk) + c * BLK_SIZE + size, 0, count * BLK_SIZE - size);
  putWorld(GD_SYS(write_cnt), GD_GET(write_cnt, 8) + count, 8);
  return TRUE;
}
static Bool gdMakeDirectory(I64 dv, I64 path, I64 name, I64 n) {
  CDrv *disk=gdBacking(dv);
  if(!driveOnline(disk) || disk==&archiveDrive)return FALSE;
  U8 *dir = gdDirNameAt(dv,path), *file = (U8 *)literal(name);
  if (!dir || *dir != '/' || memoryFault || !FileNameChk(file) || *file == '.' ||
      !gdOwnership(dv))
    return FALSE;
  disk->dir = diskDirectory(disk,(char *)dir);
  if (!disk->dir || !canWrite(disk, file) ||
      (*slot->name && !(slot->attr & RS_ATTR_DELETED)))
    return FALSE;
  return RedSeaMkDir(disk, dir, file, n);
}
