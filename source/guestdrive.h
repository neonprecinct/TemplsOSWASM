// The backing RedSea volume and its compact native CDrv stay private. The guest
// uses the packed V5.03 CDrv, CBlkDev and CBlkDevGlbls layouts from KernelA.
// Never narrow a guest-supplied address before proving which object it names.
#define GD_INDEX ('T' - 'A')
#define GD_DV ((U32)world.guest_drvs[GD_INDEX])
#define GD_BD ((U32)world.guest_bds[GD_INDEX])
#define GD_A ((U32)world.guest_drvs[0])
#define GD_F ((U32)world.guest_drvs['F'-'A'])
#define GD_FB ((U32)world.guest_bds['F'-'A'])
#define GD_M ((U32)world.guest_drvs['M'-'A'])
#define GD_DRIVE(dv,field,n) getWorld((U8*)(U32)(dv)+OFF_guest_drvs_##field,n)
#define GD_DEVICE(bd,field,n) getWorld((U8*)(U32)(bd)+OFF_guest_bds_##field,n)
static U32 archiveBD, ramBD;
static CDrv *gdBacking(I64 dv) {
  return dv == GD_DV ? &drive : dv == GD_A && ramDrive.size ? &ramDrive : dv == GD_M && archiveDrive.size ? &archiveDrive : NULL;
}
// Keep the raw RedSea allocation and sector services isolated from F:.
static CDrv *gdPublished(I64 dv) {
  if(dv==GD_F && fatDrive.size)return &fatDrive;
  return gdBacking(dv);
}
static I64 gdCurrentDrive(CTask *task) {
  if(task->dir[0]=='F' && fatDrive.size)return GD_F;
  return task->dir[0] == 'A' && ramDrive.size ? GD_A : task->dir[0] == 'M' && archiveDrive.size ? GD_M : GD_DV;
}
#define GD_SYS(field) (world.blkdev[0] + OFF_blkdev_##field)
#define GD_GET(field, n) getWorld(GD_SYS(field), n)
#define GD_READ_DV(field, n) getWorld(world.guest_drvs[GD_INDEX] + OFF_guest_drvs_##field, n)
#define GD_READ_BD(field, n) getWorld(world.guest_bds[GD_INDEX] + OFF_guest_bds_##field, n)
static I64 gdCurDv(void) {
  U8 *p = guestTask();
  return p ? getWorld(p + OFF_tasks_cur_dv, 8) : 0;
}
static CTask *gdTask(I64 ptr) {
  if (!ptr)
    return Fs;
  for (int i = 0; i < TASK_SLOTS; i++)
    if (ptr == (U32)world.tasks[i] && TaskValidate(tasks + i))
      return tasks + i;
  return NULL;
}
// Drv and Cd own these two fields only. DirContextDel calls Drv
// while a nested guest editor is unwinding. Re-copying the entire host
// task here would destroy the active HolyC title, attributes and flags.
static void publishGuestDirectory(void) {
  if (Fs != &program && guestTask()) {
    memcpy(world.dir[Fs - tasks], Fs->dir, sizeof Fs->dir);
    putWorld(guestTask() + OFF_tasks_cur_dv, gdCurrentDrive(Fs), 8);
  }
}
#include "guestdrive.inc"

// The volume and array addresses belong to the page. BlkDevsInitAll
// builds the drive-letter map, BlkDevAdd creates the actual drive, and
// BlkDevInit calls RedSeaInit to populate it from the disk. Do not reset
// their data when changing focus, repainting or dispatching a command.
static void bindGuestTables(void) {
  U8 *bd = world.guest_bds[GD_INDEX];
  memcpy(world.drive_home, "T:/Home", 8);
  putWorld(GD_SYS(boot_drv_let), 'T', 1);
  // Discovery targets the optional volumes. T: stays the system drive.
  putWorld(GD_SYS(first_hd_drv_let), 'A', 1);
  putWorld(GD_SYS(first_dvd_drv_let), 'M', 1);
  putWorld(GD_SYS(home_dir), (U32)world.drive_home, 8);
  putWorld(GD_SYS(drvs), (U32)world.guest_drvs, 8);
  putWorld(GD_SYS(blkdevs), (U32)world.guest_bds, 8);
  // T: retains the ISO letter classification. Its writable browser volume
  // presents 512-byte logical blocks and has no controller or device registers.
  putWorld(bd + OFF_guest_bds_first_drv_let, 'T', 1);
  putWorld(bd + OFF_guest_bds_type, gdLet2BlkDevType('T'), 4);
  putWorld(bd + OFF_guest_bds_flags, GD_BDF_READ_ONLY_OVERRIDE, 4);
  putWorld(bd + OFF_guest_bds_blk_size, BLK_SIZE, 4);
  putWorld(bd + OFF_guest_bds_max_blk, drive.size - 1, 8);
}

static void syncGuestDrive(void) {
  for (int i = 0; i < TASK_SLOTS; i++)
    putWorld(world.tasks[i] + OFF_tasks_cur_dv, gdCurrentDrive(tasks+i), 8);
}

#include "redseawrite.h"
// Each activated volume may retain its own RedSea header. The snapshot
// is a byte-for-byte copy of a guest filesystem sector, never an ATA
// identify packet. Its lifetime ends with the mount or a reformat.
static int gdHeaderSlot(I64 bd) {
  return bd==GD_BD ? 0 : bd && bd==ramBD ? 1 : bd && bd==archiveBD ? 2 : -1;
}
static void gdForgetHeader(I64 bd) {
  int slot=gdHeaderSlot(bd);
  if(slot<0)return;
  memset(mediaHeaders[slot],0,BLK_SIZE);
  putWorld((U8 *)(U32)bd+OFF_guest_bds_dev_id_record,0,8);
}

#include "ramdrive.h"

// Never overwrite an uncommitted CFile block via a raw sector request.
// FSetClus itself flushes exactly one sector from its own cluster buffer.
static Bool gdCacheSafe(I64 dv,I64 addr,I64 blk,I64 cnt,Bool write) {
  CDrv *disk=gdBacking(dv);
  for (int i=0;i<ITEMS(openFiles);++i) {
    CFile *f=&openFiles[i];
    U8 *view=(U8*)f->token;
    if (!view || !(getWorld(view+OFF_file_flags,8)&FF_BUF_DIRTY))
      continue;
    if (!write && addr==(U32)fileBlocks[i])
      return FALSE;
    if (write && f->dv==disk) {
      I64 cluster=getWorld(view+OFF_file_clus,8);
      if (cluster>=blk && cluster<blk+cnt &&
          (cnt!=1 || addr!=(U32)fileBlocks[i]))
        return FALSE;
    }
  }
  if (!write) {
    // DrvFATBlkAlloc/Set may read the current bitmap page. Do not let
    // arbitrary reads corrupt a live allocation cache on any drive.
    U32 drives[]={GD_DV,GD_A,GD_M};
    for (int i=0;i<ITEMS(drives);++i) {
      I64 other=drives[i];
      if (gdBacking(other) && GD_DRIVE(other,cur_fat_blk,8)==addr)
        return other==dv && cnt==1 && !GD_DRIVE(dv,fat_blk_dirty,8) &&
               blk>=disk->fat1 && blk<disk->root_clus &&
               blk-disk->fat1==GD_DRIVE(dv,cur_fat_blk_num,8);
    }
  }
  return TRUE;
}

// Use the same geometry checks for displaying a volume and reading it.
static Bool gdGeometry(I64 dv,I64 bd,U8 letter,CDrv *disk) {
  I64 end=disk->drv_offset+disk->size;
  return GD_DEVICE(bd,blk_size,4)==BLK_SIZE &&
         GD_DEVICE(bd,first_drv_let,1)==letter && GD_DEVICE(bd,type,4)==gdLet2BlkDevType(letter) &&
         GD_DEVICE(bd,max_blk,8)==end-1 && GD_DEVICE(bd,drv_offset,8)==disk->drv_offset &&
         GD_DRIVE(dv,drv_offset,8)==disk->drv_offset && GD_DRIVE(dv,size,8)==disk->size;
}

static I64 gdReportDrive(I64 letter) {
  if (letter<'A' || letter>'Z')
    return 0;
  I64 dv=gdLet2Drv(letter,FALSE), bd=gdLet2BlkDev(letter,FALSE);
  CDrv *disk=gdBacking(dv);
  if (!driveOnline(disk) || !bd || GD_DRIVE(dv,fs_type,2)!=FSt_REDSEA ||
      !gdGeometry(dv,bd,letter,disk) || GD_DEVICE(bd,lock_fwding,8) ||
      !(GD_DEVICE(bd,flags,4)&GD_BDF_INITIALIZED) ||
      (dv==GD_M && !(GD_DEVICE(bd,flags,4)&GD_BDF_READ_ONLY)))
    return 0;
  // Skip busy devices. A recursive call may keep a caller-held lock.
  I64 owner=GD_DEVICE(bd,owning_task,8);
  if ((owner && owner!=(U32)guestTask()) ||
      !!(GD_DEVICE(bd,locked_flags,8)&1)!=!!owner)
    return 0;
  return dv;
}

static I64 gdHeaderRemaining(U32 offset) {
  int slot=offset/BLK_SIZE;
  U32 bd=slot==0 ? GD_BD : slot==1 ? ramBD : archiveBD;
  if(!bd || GD_DEVICE(bd,dev_id_record,8)!=(U32)mediaHeaders[slot] ||
     !gdReportDrive(slot==0?'T':slot==1?'A':'M'))return -1;
  return BLK_SIZE-offset%BLK_SIZE;
}
static int MemCmp(U8 *a,U8 *b,int n);
static I64 gdKeepHeader(I64 bd,I64 source,Bool keep) {
  U32 caller=heapCaller(0);
  int slot=gdHeaderSlot(bd);
  if(slot<0 || !caller || caller>ITEMS(nativeDecls) ||
     !equal(nativeDecls[caller-1].name,"ATAGetDevId") ||
     (U64)source>0xffffffffU || MSize((U8 *)(U32)source)!=BLK_SIZE)return 0;
  U8 letter=slot==0?'T':slot==1?'A':'M';
  I64 dv=gdReportDrive(letter);
  CDrv *disk=gdBacking(dv);
  if(!dv || !disk || gdLet2BlkDev(letter,FALSE)!=bd ||
     (GD_DEVICE(bd,dev_id_record,8) &&
      GD_DEVICE(bd,dev_id_record,8)!=(U32)mediaHeaders[slot]))return 0;
  CRedSeaBoot *br=(CRedSeaBoot *)(U32)source;
  if(br->signature!=MBR_PT_REDSEA || br->signature2!=0xAA55 ||
     br->drv_offset!=disk->drv_offset || br->sects!=disk->size ||
     br->root_clus!=disk->root_clus || br->bitmap_sects!=(disk->size+4095)/4096 ||
     br->root_clus!=GD_DRIVE(dv,root_clus,8) ||
     MemCmp((U8 *)br,driveBytes(disk)+disk->drv_offset*BLK_SIZE,BLK_SIZE))return 0;
  if(!keep)return source;
  memcpy(mediaHeaders[slot],br,BLK_SIZE);
  return (U32)mediaHeaders[slot];
}

// A sector read must never overwrite the mounted descriptors or locks.
static Bool gdDestination(I64 addr,I64 bytes) {
  if (bytes<=0 || available(addr,1)<bytes) return FALSE;
  return (U32)addr-(U32)&world>=sizeof world ||
    ((U32)addr-(U32)world.app_data<sizeof world.app_data &&
     addr+bytes<=(U32)world.app_data+sizeof world.app_data);
}

// DskATA.HC groups logical sectors. Validate the whole operation under
// both locks before the first chunk. M: then reads bounded ISO windows.
// Writes cannot yield, allocate or call out mid-transfer.
static Bool gdTransfer(I64 dv,I64 addr,I64 blk,I64 cnt,Bool write,I64 begin) {
  static struct {
    I64 dv,owner,addr,blk,remaining,limit;
    Bool write;
  } span;
  CDrv *disk=gdPublished(dv);
  if(dv==GD_F && write)return FALSE;
  I64 owner=(U32)guestTask();
  if (begin!=1) {
    // Single batches inside the linked kernel loops must stay in their
    // preflighted parent span. A direct HolyC call starts a new one.
    U32 id=heapCaller(0),parent=heapCaller(1);
    if ((begin!=0 && begin!=2) || !id || id>ITEMS(nativeDecls) ||
        !equal(nativeDecls[id-1].name,write?"ATAWriteBlks":"ATAReadBlks"))
      return FALSE;
    if (begin==2 && parent && parent<=ITEMS(nativeDecls) &&
        equal(nativeDecls[parent-1].name,write?"ATAWBlks":"ATARBlks"))
      return span.dv==dv && span.owner==owner && span.addr==addr &&
             span.blk==blk && span.write==write && cnt>0 &&
             cnt<=span.remaining && cnt<=span.limit;
  }
  // The transfer phase uses the ISO selector's byte offset. The
  // parent preflight and counter checks remain in logical blocks.
  if(!begin) {
    if (blk<0 || (blk&(BLK_SIZE-1)))return FALSE;
    blk/=BLK_SIZE;
  }
  if(begin)span.remaining=0;
  if(!owner || !driveOnline(disk) || !gdDrvChk(dv,FALSE) || cnt<=0 || cnt>FH_BLOCK_LIMIT)
    return FALSE;
  U8 letter=dv==GD_F?'F':dv==GD_M?'M':dv==GD_A?'A':'T';
  I64 bd=gdLet2BlkDev(letter,FALSE);
  if(!bd || gdLet2Drv(letter,FALSE)!=dv ||
     GD_DRIVE(dv,owning_task,8)!=owner || GD_DEVICE(bd,owning_task,8)!=owner ||
     !(GD_DRIVE(dv,locked_flags,8)&1) || !(GD_DEVICE(bd,locked_flags,8)&1))
    return FALSE;
  if(begin) {
    I64 end=disk->drv_offset+disk->size;
    I64 limit=write?GD_DEVICE(bd,max_writes,4):GD_DEVICE(bd,max_reads,4);
    if(!limit || limit>FH_BLOCK_LIMIT)return FALSE;
    if (dv!=GD_M && limit>256 && !(GD_DEVICE(bd,flags,4)&GD_BDF_EXT_SIZE))
      limit=256;
    if(!gdGeometry(dv,bd,letter,disk) ||
       blk<disk->drv_offset || blk>end-cnt ||
       (write ? available(addr,0)<cnt*BLK_SIZE : !gdDestination(addr,cnt*BLK_SIZE)) ||
       fuel<128+4*((cnt+limit-1)/limit)+(write?cnt:0))
      return FALSE;
    if(!gdCacheSafe(dv,addr,blk,cnt,write) || (write && !gdWritableRange(dv,blk,cnt,FALSE)))
      return FALSE;
    if (!write && dv==GD_M)
      return gdReportDrive('M')==dv && limit<=COPY_BUF_BLKS;
    span.dv=dv;span.owner=owner;span.addr=addr;span.blk=blk;
    span.remaining=cnt;span.limit=limit;span.write=write;
    return TRUE;
  }
  if(span.dv!=dv || span.owner!=owner || span.addr!=addr || span.blk!=blk ||
     span.write!=write || cnt>span.remaining || cnt>span.limit)
    return FALSE;
  U8 *buf=checked(addr,cnt*BLK_SIZE,!write);
  if(!buf || !(write?BlkWrite(disk,buf,blk,cnt):BlkRead(disk,buf,blk,cnt)))
    return FALSE;
  span.addr+=cnt*BLK_SIZE;
  span.blk+=cnt;
  span.remaining-=cnt;
  return TRUE;
}
