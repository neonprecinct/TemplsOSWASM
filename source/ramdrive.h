// Independent, disposable A: only. Guest descriptors describe this volume,
// but cannot choose its backing address, geometry or a different target.
enum { RAM_ROOT_BLOCKS = 8, RAM_MIN_BLOCKS = 64 };
// Only the linked installer can request the full-size A:. Use the
// active, host-owned Wasm call stack, never a guest-supplied name.
static U32 heapCaller(int depth);
static Bool ramSetupFrame(int depth) {
  U32 id=heapCaller(depth);
  if(!id || id>ITEMS(nativeDecls))return FALSE;
  const NativeDecl *caller=nativeDecls+id-1;
  return equal(caller->file,"Misc/OSInstall.HC") &&
    (equal(caller->name,"InstallDrv") ||
     (depth && (equal(caller->name,"RegularInstallWiz") || equal(caller->name,"VMInstallDrv"))));
}
static Bool ramBind(I64 bd) {
  U32 start = (U32)world.guest_bds;
  if (ramBD || bd < start || bd >= start + sizeof world.guest_bds ||
      (bd - start) % sizeof world.guest_bds[0] || bd == GD_BD || bd == archiveBD ||
      GD_GET(drvs,8) != (U32)world.guest_drvs || GD_GET(blkdevs,8) != start ||
      GD_GET(let_to_drv,8) != GD_A || GD_DRIVE(GD_A,dv_signature,4) ||
      GD_DEVICE(bd,bd_signature,4) || GD_DEVICE(bd,first_drv_let,1) != 'A' ||
      GD_DEVICE(bd,type,4) != GD_BDT_RAM || GD_DEVICE(bd,flags,4) ||
      GD_DEVICE(bd,RAM_dsk,8) || GD_DEVICE(bd,drv_offset,8) ||
      GD_DEVICE(bd,lock_fwding,8) || GD_DEVICE(bd,locked_flags,8) ||
      GD_DEVICE(bd,blk_size,4) != BLK_SIZE ||
      GD_DEVICE(bd,max_blk,8) < RAM_MIN_BLOCKS-1 ||
      ((U64)GD_DEVICE(bd,max_blk,8) >= 16384 &&
       (GD_DEVICE(bd,max_blk,8) != sizeof ramBytes / BLK_SIZE - 1 || !ramSetupFrame(1))))
    return FALSE;
  ramBD = bd;
  ramDrive = (CDrv){.size = GD_DEVICE(bd,max_blk,8) + 1, .spc = 1, .fs_type = FSt_REDSEA};
  putWorld((U8*)(U32)bd + OFF_guest_bds_init_root_dir_blks, RAM_ROOT_BLOCKS, 8);
  return TRUE;
}
static Bool ramBusy(Bool drop) {
  if (GD_DRIVE(GD_A,locked_flags,8) || GD_DEVICE(ramBD,locked_flags,8))
    return TRUE;
  for (int i = 0; i < TASK_SLOTS; i++)
    if (TaskValidate(tasks+i) && tasks[i].dir[0]=='A' && (drop || tasks[i].dir[3]))
      return TRUE;
  if (Fs && Fs->dir[0]=='A' && (drop || Fs->dir[3]))
    return TRUE;
  for (int i=0; i<ITEMS(openFiles); ++i)
    if (openFiles[i].token && openFiles[i].dv == &ramDrive)
      return TRUE;
  return FALSE;
}
static Bool ramReady(I64 dv) {
  return ramBD && dv == GD_A && gdDrvIsWritable('A',0)==ramBD &&
    GD_DRIVE(dv,size,8)==ramDrive.size && !GD_DRIVE(dv,drv_offset,8) &&
    GD_DEVICE(ramBD,max_blk,8)==ramDrive.size-1 &&
    GD_DEVICE(ramBD,type,4)==GD_BDT_RAM && !GD_DEVICE(ramBD,drv_offset,8) &&
    GD_DEVICE(ramBD,first_drv_let,1)=='A' && !ramBusy(FALSE);
}
static Bool ramDrop(I64 bd) {
  if (!ramBD || bd!=ramBD || ramBusy(TRUE))
    return FALSE;
  gdForgetHeader(bd);
  memset(ramBytes,0,ramDrive.size * BLK_SIZE);
  ramDrive=(CDrv){0};
  ramBD=0;
  return TRUE;
}
// Commit the RedSeaFmt layout atomically, outside the ordinary BlkWrite
// path, which deliberately rejects all writes to headers and directories.
// Only the checked data fields survive. No code or partition table.
static Bool ramFormat(I64 dv, I64 br, I64 root, I64 erase) {
  if (!ramReady(dv) || (U64)br>0xffffffffU || (U64)root>0xffffffffU ||
      MSize((U8*)(U32)br)!=BLK_SIZE ||
      MSize((U8*)(U32)root)!=RAM_ROOT_BLOCKS*BLK_SIZE+48)
    return FALSE;
  CRedSeaBoot *h=(CRedSeaBoot*)(U32)br;
  CDirEntry *base=(CDirEntry*)((U8*)(U32)root+48);
  I64 n=(ramDrive.size+4095)/4096;
  if (h->signature!=MBR_PT_REDSEA || h->signature2!=0xAA55 || h->drv_offset ||
      h->sects!=ramDrive.size || h->bitmap_sects!=n || h->root_clus!=n+1 ||
      (erase!=n+1 && erase!=ramDrive.size) ||
      base[0].attr!=(RS_ATTR_DIR|RS_ATTR_CONTIGUOUS) || base[1].attr!=base[0].attr ||
      base[0].name[0]!='.' || base[0].name[1] || base[1].name[0]!='.' ||
      base[1].name[1]!='.' || base[1].name[2] || base[0].clus!=n+1 ||
      base[1].clus!=n+1 || base[0].size!=BLK_SIZE*RAM_ROOT_BLOCKS || base[1].size)
    return FALSE;
  CRedSeaBoot header={.signature=h->signature,.signature2=h->signature2,
    .sects=h->sects,.bitmap_sects=n,.root_clus=n+1,.unique_id=h->unique_id};
  gdForgetHeader(ramBD);
  memset(ramBytes,0,erase*BLK_SIZE);
  memcpy(ramBytes,&header,sizeof header);
  // Cluster zero is the final bitmap sector, followed by the root.
  for(int bit=0; bit<=RAM_ROOT_BLOCKS; bit++)
    ramBytes[BLK_SIZE+(bit>>3)] |= 1<<(bit&7);
  U8 *dir=ramBytes+(n+1)*BLK_SIZE;
  memset(dir,0,BLK_SIZE*RAM_ROOT_BLOCKS);
  memcpy(dir,base,2*sizeof(CDirEntry));
  ramDrive.root_clus=n+1;
  ramDrive.data_area=n;
  ramDrive.fat1=ramDrive.fat2=1;
  gdStale[1]=TRUE;
  return TRUE;
}
