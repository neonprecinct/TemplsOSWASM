typedef struct {
  unsigned short attr;
  U8 name[38];
  U64 clus, size, date;
} CDirEntry;
typedef struct run {
  struct run *next;
  I64 start, size;
} CFreeLst;
typedef struct {
  int dir, fs_type, spc;
  I64 root_clus, size, data_area, fat1, fat2, drv_offset;
  CFreeLst *next_free;
} CDrv;
#define RS_ATTR_DELETED 256
#define RS_ATTR_DIR 16
#define FUF_JUST_DIRS 1024
#define FUF_JUST_FILES 2048
#define BLK_SIZE 512
#define BLK_SIZE_BITS 9
static U8 volume[64 << 20], readbuf[32 << 20];
// M: is a private snapshot of one checked image. It cannot become stale
// when the original archive is deleted or replaced on the editable T:.
// A: is an optional page-local RedSea RAM disk. Keep it outside the
// exported T: backup and M: snapshot, with no guest-accessible base.
static CDrv ramDrive, archiveDrive, fatDrive;
static U8 fmDisk[sizeof volume];
static I64 fatAdvance(I64,I64);
static Bool fatMkDir(int,char *);
static CDirEntry *fatEntries(int);
static Bool fatFind(int,U8 *,CDirEntry *,I64);
static U8 *fatRead(CDirEntry *);
static I64 fatWrite(int,char *,U8 *,I64,I64,I64);
static Bool fatMove(char *,char *);
static Bool fatDelete(int,char *);
// A full-volume installation can request the size of T:. Untouched
// sectors stay zero-filled until use. Ordinary Mount still caps at 8 MiB.
static U8 ramBytes[sizeof volume];
static U8 archiveBytes[sizeof readbuf];
// Each file-writing suite peer gets a short-lived RedSea Home. No
// letter, sector cache or handle links it to a mounted volume.
static CDrv suiteHome;
static U8 suiteData[6*1024*1024];
static CTask *suiteUser;
static U64 suiteId;
static U8 *driveBytes(CDrv *dv) {
  if(dv==&suiteHome)return suiteData;
  if(dv==&fatDrive)return fmDisk;
  return dv == &archiveDrive ? archiveBytes : dv == &ramDrive ? ramBytes : volume;
}
#include "volumesize.inc"
API U8 *mount() { return volume; }
API U32 volumeBytes() { return SC_VOLUME_BYTES; }
static int StrCmp(U8 *a, U8 *b) {
  while (*a && *a == *b)
    a++, b++;
  return *a - *b;
}
#include "redsea.inc"

#define FSt_REDSEA 1
#define MBR_PT_REDSEA 0x88
#define RS_ATTR_CONTIGUOUS 0x800
#define INVALID_CLUS 1
typedef struct {
  U8 skip[3], signature, reserved[4];
  I64 drv_offset, sects, root_clus, bitmap_sects, unique_id;
  U8 code[462];
  unsigned short signature2;
} CRedSeaBoot;
static CDrv drive;
// Retain the slot, geometry and bytes of a disabled drive. Only the
// private backing state can authorize access to this page's storage.
static Bool driveOnline(CDrv *dv) {
  return dv && (dv==&drive || (dv==&fatDrive && dv->size && dv->fs_type==2) || (dv->size && dv->fs_type==FSt_REDSEA));
}
static Bool findRecord(CDrv *dv,I64 dir,U8 *name,CDirEntry *de,I64 flags) {
  return dv==&fatDrive?fatFind(dir,name,de,flags):RedSeaFileFind(dv,dir,name,de,flags);
}
static int diskDirectory(CDrv *dv, char *path) {
  CDirEntry entry;
  if (!driveOnline(dv))return 0;
  int b = dv->root_clus;
  if (!b)
    return 0;
  if (*path && path[1] == ':') {
    char letter = dv==&fatDrive ? 'F' : dv==&archiveDrive ? 'M' : dv==&ramDrive ? 'A' : 'T';
    if (path[2]!='/' || (*path!=letter && !(*path==':' && letter=='T')))return 0;
    path+=2;
  }
  while (*path) {
    if (*path == '/') {
      path++;
      continue;
    }
    U8 name[38];
    int n = 0;
    while (*path && *path != '/') {
      if (n >= 37)
        return 0;
      name[n++] = *path++;
    }
    name[n] = 0;
    if (!findRecord(dv, b, name, &entry, FUF_JUST_DIRS))
      return 0;
    b = entry.clus;
  }
  return b;
}
// Unqualified internal directory strings belong to T:. Each other drive keeps its
// letter even after splitting a path, so a write cannot use a cluster
// obtained from one drive as a writable offset in the other.
static CDrv *pathDrive(char *path) {
  if(suiteUser && Fs==suiteUser && Fs->task_num==suiteId &&
     (equal(path,"/Home") || equal(path,"T:/Home")))return &suiteHome;
  return match(path,"F:") ? &fatDrive : match(path,"M:") ? &archiveDrive : match(path,"A:") ? &ramDrive : &drive;
}
static int directory(char *path) { return diskDirectory(&drive, path); }
static int readDirectory(char *path) { return diskDirectory(pathDrive(path), path); }
static void gdBitmapChange(CDrv *dv,int b);
static void setUsed(CDrv *dv, int b, int used) {
  int n = b - dv->data_area;
  U8 *p = driveBytes(dv) + 512 + n / 8;
  if (used)
    *p |= 1 << (n & 7);
  else
    *p &= ~(1 << (n & 7));
  if(dv!=&suiteHome)gdBitmapChange(dv,b);
}
static int isUsed(CDrv *dv,int b) {
  int n = b - dv->data_area;
  return driveBytes(dv)[512 + n / 8] & (1 << (n & 7));
}
#include "free.inc"
static CDirEntry *slot;
static int canWrite(CDrv *dv, U8 *name) {
  if (!driveOnline(dv) || (dv!=&drive && dv!=&ramDrive && dv!=&suiteHome))return FALSE;
  CDirEntry *d = (CDirEntry *)(driveBytes(dv) + dv->dir * 512);
  slot = NULL;
  for (int j = 2; j + 1 < d->size / 64; j++) {
    if (!*d[j].name || d[j].attr & 256) {
      if (!slot)
        slot = &d[j];
      if (!*d[j].name)
        break;
    } else if (!StrCmp(d[j].name, name)) {
      if (d[j].attr & 16)
        return 0;
      slot = &d[j];
      return 1;
    }
  }
  return slot != NULL;
}
static void release(CDrv *dv, CDirEntry *d) {
  if (!(d->attr & 256))
    for (U64 j = 0; j < (d->size + 511) / 512; j++)
      setUsed(dv,d->clus + j, 0);
  d->attr |= 256;
}
static void RedSeaDirNew(CDrv *dv, U8 *dir, CDirEntry *entry, int replace) {
  if (*slot->name)
    release(dv,slot);
  *slot = *entry;
}
static int CFileNameTo(U8 *dst, U8 *name) {
  if (!*name || StrLen(name) > 37 || *name == '.')
    return 0;
  StrCpy((char *)dst, (char *)name);
  return 1;
}
HOST("date") U64 fileNow(void);
static Bool FileNameChk(U8 *);
static U8 *CAlloc(I64, CTask *);
static void Free(U8 *);
#include "drive.inc"
static Bool beginSuiteHome(CTask *task) {
  if(!task || suiteUser || task==Fs)return FALSE;
  memset(suiteData,0,sizeof suiteData);
  int rootBlock=1+(sizeof suiteData/512+4095)/4096;
  suiteHome=(CDrv){.fs_type=FSt_REDSEA,.dir=rootBlock,.root_clus=rootBlock,.spc=1,.size=sizeof suiteData/512,.data_area=1};
  CDirEntry *root=(CDirEntry*)(suiteData+512*rootBlock);
  root->size=512;root->clus=rootBlock;root->attr=RS_ATTR_DIR;
  StrCpy((char*)root->name,".");
  root[1]=*root;StrCpy((char*)root[1].name,"..");
  for(int b=1;b<=rootBlock;b++)setUsed(&suiteHome,b,1);
  if(!RedSeaMkDir(&suiteHome,(U8*)"/",(U8*)"Home",0))return FALSE;
  suiteUser=task;suiteId=task->task_num;
  return TRUE;
}
#include "strings.inc"
#include "cd.inc"
static int resolvePath(char *out, char *path, int create) {
  return resolveDrivePath(&drive,out,path,create);
}
static int resolve(char *out, char *path) { return resolvePath(out, path, 0); }
static int dirNameAbs(char *, char *);
static int changeDirectory(char *path, int create) {
  char absolute[512];
  if (Fs->dir[0] == 'F' || Fs->dir[0] == 'M' || Fs->dir[0] == 'A' || (path && *path && path[1]==':')) {
    if (!dirNameAbs(path ? path : "~",absolute) || StrLen(absolute) >= sizeof Fs->dir)
      return FALSE;
    if (*absolute == 'M' || *absolute == 'F') {
      if (create || !readDirectory(absolute))
        return FALSE;
      StrCpy(Fs->dir, absolute);
      return TRUE;
    }
    if (*absolute=='A') {
      char local[512];
      if (!resolveDrivePath(&ramDrive,local,absolute+2,create))return FALSE;
      StrCpy(Fs->dir,absolute);
      return TRUE;
    }
    path = absolute;
  }
  char dir[512];
  if (!resolvePath(dir, path ? path : "~", create))
    return 0;
  StrCpy(Fs->dir, "T:");
  StrCpy(Fs->dir + 2, dir);
  return 1;
}
static int Cd(char *path) { return changeDirectory(path, 0); }
static I64 readSize, readAttr, writeCluster;
#include "filenames.inc"
#define RS_ATTR_COMPRESSED 0x400

// Keep A:, F: and M: qualified when splitting a canonical path. The T:
// lowering still uses unqualified directory strings internally.
static int readContext(char *path, char *dir, char *leaf) {
  if (!match(path, "F:") && !match(path, "M:") && !match(path, "A:"))
    return DirContextNew(path,dir,leaf);
  if (!pathDrive(path)->size || path[2]!='/' || StrLen(path)>510)
    return -1;
  StrCpy(dir,path);
  StrLastRem(dir,"/",leaf);
  if (!dir[2])
    StrCpy(dir+2,"/");
  return readDirectory(dir) ? 1 : -1;
}
static void pathAppendSlash(char *dir) {
  int n = StrLen(dir);
  if (n && dir[n-1] != '/')
    StrCpy(dir+n,"/");
}

// The shipped drive contains expanded ISO files. Try an exact record
// first, then its alternate spelling (Kernel/BlkDev/DskFile: FileRead).
// A new compressed file keeps its physical .Z name and 17-byte header.
static int alternateFileName(char *dst, char *part) {
  int n = StrLen(part);
  if (n > 2 && n <= 39 && equal(part + n - 2, ".Z")) {
    memcpy(dst, part, n - 2);
    dst[n - 2] = 0;
  } else if (n && n <= 35) {
    StrCpy(dst, part);
    StrCpy(dst + n, ".Z");
  } else
    return FALSE;
  return TRUE;
}
static Bool diskLookup(CDrv *dv, int dir, char *part, CDirEntry *de, I64 flags) {
  if (!dir)
    return FALSE;
  if (findRecord(dv, dir, (U8 *)part, de, flags))
    return TRUE;
  char alternate[38];
  return !(flags & FUF_JUST_DIRS) && alternateFileName(alternate, part) &&
         findRecord(dv, dir, (U8 *)alternate, de, flags | FUF_JUST_FILES);
}
static Bool fileLookup(int dir, char *part, CDirEntry *de, I64 flags) {
  return diskLookup(&drive,dir,part,de,flags);
}
static U8 *expandDiskFile(U8 *raw);
static I64 storeDiskFile(char *dir, char *part, U8 *data, I64 len, I64 date, I64 attr,
                         Bool recode);
enum { FILE_RECODE = 4 }; // Explicit pack/unpack of the current directory record.
static U8 *accessRecord(char *path, char *data, int mode, I64 dataLen, I64 date, I64 attr,
                        char *resolved) {
  char dir[512], part[512], absolute[512];
  if (!fileNameAbs(path, absolute) || readContext(absolute, dir, part) < 0 || !*part)
    return NULL;
  CDrv *dv = pathDrive(dir);
  if (dv == &archiveDrive && (mode || data))
    return NULL;
  dv->dir = diskDirectory(dv,dir);
  if (!dv->dir)
    return NULL;
  if(dv==&fatDrive && mode==3)return fatDelete(dv->dir,part)?(U8*)path:NULL;
  if(dv==&fatDrive && mode==2)return fatMkDir(dv->dir,part)?(U8*)path:NULL;
  if (mode == 2) {
    if (!FileNameChk((U8 *)part))
      return NULL;
    if (!canWrite(dv, (U8 *)part) || (*slot->name && !(slot->attr & RS_ATTR_DELETED)))
      return NULL;
    return RedSeaMkDir(dv, (U8 *)dir, (U8 *)part, dataLen) ? (U8 *)path : NULL;
  }
  CDirEntry de;
  if (mode == 3) {
    if (!diskLookup(dv,dv->dir,part,&de,0) || !canWrite(dv, de.name) || !*slot->name ||
        slot->attr & RS_ATTR_DELETED || StrCmp(slot->name, de.name))
      return NULL;
    release(dv,slot);
    return (U8 *)path;
  }
  if (data) {
    if (dataLen < 0 || dataLen >= sizeof readbuf || StrLen(part) > 37)
      return NULL;
    writeCluster = dv==&fatDrive ? fatWrite(dv->dir,part,(U8*)data,dataLen,date,attr) :
                    storeDiskFile(dir, part, (U8 *)data, dataLen, date, attr,
                                 mode == FILE_RECODE);
    return writeCluster ? (U8 *)data : NULL;
  }
  readSize = readAttr = 0;
  do {
    dv->dir = diskDirectory(dv,dir);
    if (diskLookup(dv,dv->dir, part, &de, FUF_JUST_FILES)) {
      // Fix must edit the actual record, including an alternate .Z
      // spelling or a source found in a parent directory.
      if (resolved) {
        int n = StrLen(dir);
        if (n + StrLen(de.name) + 4 > 512)
          return NULL;
        StrCpy(resolved, dv == &drive ? "T:" : "");
        StrCpy(resolved + StrLen(resolved), dir);
        n = StrLen(resolved);
        if (resolved[n - 1] != '/')
          resolved[n++] = '/';
        StrCpy(resolved + n, (char *)de.name);
      }
      U8 *res = dv==&fatDrive ? fatRead(&de) : RedSeaFileRead(dv, (U8 *)dir, de.name, &readSize, &readAttr);
      if (res && (readAttr & RS_ATTR_COMPRESSED))
        return expandDiskFile(res);
      return res;
    }
    if (!dir[1] || equal(dir,"F:/") || equal(dir,"M:/") || equal(dir,"A:/"))
      break;
    StrLastRem(dir, "/", NULL);
    if (equal(dir,"F:") || equal(dir,"M:") || equal(dir,"A:")) StrCpy(dir+2,"/");
    if (!*dir)
      StrCpy(dir, "/");
  } while (1);
  return NULL;
}
static U8 *accessMetadata(char *path, char *data, int mode, I64 dataLen, I64 date, I64 attr) {
  return accessRecord(path, data, mode, dataLen, date, attr, NULL);
}
static U8 *accessSized(char *path, char *data, int mode, I64 len) {
  return accessMetadata(path, data, mode, len, 0, 0);
}
static U8 *accessFile(char *path, char *data, int mode) {
  return accessSized(path, data, mode, data ? StrLen(data) : 0);
}
static U8 *fileIO(char *path, char *data) { return accessFile(path, data, 0); }
API void key(int);
static void complete(char *prefix) {
  U8 *p = fileIO("::/Misc/Bible.TXT", NULL);
  if (!p)
    return;
  while (*p) {
    U8 *s = p;
    while (*p && *p != '\n')
      p++;
    if (*p)
      p++;
    if (!char_bmp_dec_numeric(*s))
      continue;
    while (char_bmp_dec_numeric(*s))
      s++;
    if (*s++ != ':')
      continue;
    while (char_bmp_dec_numeric(*s))
      s++;
    if (*s++ != ' ')
      continue;
    int j = 0;
    while (prefix[j] && upper(prefix[j]) == upper(s[j]))
      j++;
    if (!prefix[j]) {
      for (s += j; *s && *s != '\n'; s++)
        key(*s);
      return;
    }
  }
}
