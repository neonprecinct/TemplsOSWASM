#define GD_BDT_NULL 0
#define GD_BDT_RAM 1
#define GD_BDT_ATA 2
#define GD_BDT_ISO_FILE_READ 3
#define GD_BDT_ISO_FILE_WRITE 4
#define GD_BDT_ATAPI 5
#define GD_BDT_TYPES_NUM 6
#define GD_BDF_INITIALIZED 0x002
#define GD_BDF_READ_ONLY 0x004
#define GD_BDF_READ_ONLY_OVERRIDE 0x008
#define GD_BDF_EXT_SIZE 0x100
#define GD_BD_SIGNATURE_VAL 0x56534442
#define GD_FStf_DISABLE 15
#define GD_DRV_SIGNATURE_VAL 0x56535644
static const U8 blkdev_text_attr_guest[GD_BDT_TYPES_NUM]={0,11,15,10,12,9};
static const U8 drv_text_attr_guest[3]={0,1,4};
static I64 gdDrvChk(I64 dv,Bool except)
{//Check for valid drv. Return zero for invalid records.
  if (!gdPublished(dv) || GD_DRIVE(dv,dv_signature,4)!=GD_DRV_SIGNATURE_VAL) {
    return 0;
  } else
    return dv;
}
static U8 gdDrv2Let(I64 dv)
{//Drv ptr to Drv letter.
  if (!dv)
    dv=gdCurDv();
  if (!gdDrvChk(dv,0)) return 0;
  return GD_DRIVE(dv,drv_let,1);
}
static U8 gdLet2Let(U8 drv_let)
{//Drv letter to Drv letter.
  if (!drv_let)
    drv_let=gdDrv2Let(gdCurDv());
  else if (drv_let==':')
    drv_let=GD_GET(boot_drv_let,1);
  else if (drv_let=='~')
    drv_let=*world.drive_home;
  return ToUpper(drv_let);
}
static I64 gdLet2BlkDevType(U8 drv_let)
{//Drv letter to BlkDev Type. drv_let=0 not allowed. See $LK,"GD_BDT_NULL",A="MN:GD_BDT_NULL"$.
  drv_let=gdLet2Let(drv_let);if(drv_let=='F' && fatDrive.size)return GD_BDT_RAM;
  if ('A'<=drv_let && drv_let<='B')
    return GD_BDT_RAM;
  if ('C'<=drv_let && drv_let<='L')
    return GD_BDT_ATA;
  if ('M'<=drv_let && drv_let<='P')
    return GD_BDT_ISO_FILE_READ;
  if ('Q'<=drv_let && drv_let<='S')
    return GD_BDT_ISO_FILE_WRITE;
  if ('T'<=drv_let && drv_let<='Z')
    return GD_BDT_ATAPI;
  return GD_BDT_NULL;
}
static I64 gdLet2Drv(U8 drv_let,Bool except)
{//Drv letter to Drv ptr.
  I64 dv;
  if (!drv_let)
    dv=gdCurDv();
  else {
    drv_let=gdLet2Let(drv_let);
    if (!('A'<=drv_let && drv_let<='Z')) {
      return 0;
    }
    dv=getWorld(GD_SYS(let_to_drv)+8*(drv_let-'A'),8);
  }
  if(drv_let && (!gdDrvChk(dv,0) || gdDrv2Let(dv)!=drv_let))return 0;
  return gdDrvChk(dv,except);
}
static I64 gdBlkDevChk(I64 bd,Bool except)
{//Check for valid BlkDev. Return zero for invalid records.
  if ((bd!=GD_BD && (!archiveBD || bd!=archiveBD) && (!ramBD || bd!=ramBD) && (!fatDrive.size || bd!=GD_FB)) || GD_DEVICE(bd,bd_signature,4)!=GD_BD_SIGNATURE_VAL ||
	!(GD_BDT_NULL<GD_DEVICE(bd,type,4) && GD_DEVICE(bd,type,4)<GD_BDT_TYPES_NUM)) {
    return 0;
  } else
    return bd;
}
static I64 gdLet2BlkDev(U8 drv_let,Bool except)
{//Drv letter to BlkDev ptr.
  I64 dv;
  if (dv=gdLet2Drv(drv_let,except))
    return GD_DRIVE(dv,bd,8) == (dv==GD_F?GD_FB:dv==GD_M?archiveBD:dv==GD_A?ramBD:GD_BD) ? gdBlkDevChk(GD_DRIVE(dv,bd,8),except) : 0;
  else
    return 0;
}
static I64 gdDrvIsWritable(U8 drv_let,Bool except)
{//Is drive writable?
  I64 bd;
  if (!(bd=gdLet2BlkDev(drv_let,except)) || (bd!=GD_BD && (bd!=GD_FB || !fatDrive.size) && (bd!=ramBD || !driveOnline(&ramDrive))) || GD_DEVICE(bd,flags,4) & GD_BDF_READ_ONLY) {
    return 0;
  } else
    return bd;
}
static U8 gdDrvTextAttrGet(U8 drv_let)
{//Get color of drive.
  drv_let=gdLet2Let(drv_let);
  if ('A'<=drv_let && drv_let<='Z')
    return blkdev_text_attr_guest[gdLet2BlkDevType(drv_let)]<<4|
	  drv_text_attr_guest[drv_let%sizeof(drv_text_attr_guest)];
  else
    return (0<<4)|15;
}
static Bool gdDrv(U8 drv_let)
{//Change drive.  You can set drive with $LK,"Cd",A="MN:Cd"$() as well.
  I64 dv=gdLet2Drv(drv_let,0);if(!driveOnline(gdPublished(dv)))return FALSE;
  I64 bd;
  bd=gdBlkDevChk(GD_DRIVE(dv,bd,8),0);if(!bd)return FALSE;
  if(!Cd(dv==GD_F?"F:/":dv==GD_M?"M:/":dv==GD_A?"A:/":"T:/"))return FALSE;
  publishGuestDirectory();
  switch (drive.fs_type) {
    case FSt_REDSEA:
      return TRUE;
    default:
      return FALSE;
  }
}
static U8 *gdDirCur(CTask *task,CTask *mem_task)
{//MAlloc copy of cur dir with drv letter.
  U8 *st;
  if (!task) task=Fs;
  if (!task->dir[0] || !task->dir[1])
    return 0;
  st=MAlloc(StrLen(task->dir+2)+3,mem_task);
  if(!st)return 0;
  *st=gdDrv2Let(gdCurrentDrive(task));
  st[1]=':';
  StrCpy((char*)st+2,task->dir+2);
  return st;
}
// Accept ISO cur_dir paths and the port's drive-qualified working directories.
static U8 *gdDirNameAt(I64 dv,I64 arg) {
  if(!driveOnline(gdPublished(dv)) || !arg || arg==-1)return NULL;
  char *p=literal(arg);
  if (memoryFault || StrLen(p)>510)return NULL;
  if (*p && p[1]==':') {
    if(gdLet2Drv(*p,0)!=dv)return NULL;
    p+=2;
  }
  return (U8*)p;
}
static U8 *gdDirName(I64 arg){return gdDirNameAt(GD_DV,arg);}

static I64 gdName2DirClus(I64 dv,U8 *dirname)
{
  if(!dirname)return 0;
  Bool cont=TRUE;
  I64 cur_dir_clus;
  CDirEntry de;
  U8 *buf=StrNew(dirname,0),*buf2=StrNew(dirname,0);
  if(!buf||!buf2){Free(buf);Free(buf2);return 0;}

    cur_dir_clus=gdPublished(dv)->root_clus;
    while (*buf && cont) {
      StrFirstRem((char*)buf,"/",(char*)buf2);
      if (*buf2) {
	cont=findRecord(gdPublished(dv),cur_dir_clus,buf2,&de,FUF_JUST_DIRS);
	    if(cont)cur_dir_clus=de.clus;
      }
    }
    if (!cont) {
      cur_dir_clus=0;
    }
  Free(buf);
  Free(buf2);
  return cur_dir_clus;
}
static I64 gdName2ParentDirClus(I64 dv,U8 *dirname)
{
  if(!dirname)return 0;
  Bool cont=TRUE;
  I64 cur_dir_clus,cur_dir_clus2;
  CDirEntry de;
  U8 *buf=StrNew(dirname,0),*buf2=StrNew(dirname,0);
  if(!buf||!buf2){Free(buf);Free(buf2);return 0;}

    cur_dir_clus=cur_dir_clus2=gdPublished(dv)->root_clus;
    while (*buf && cont) {
      cur_dir_clus2=cur_dir_clus;
      StrFirstRem((char*)buf,"/",(char*)buf2);
      if (*buf2) {
	cont=findRecord(gdPublished(dv),cur_dir_clus,buf2,&de,FUF_JUST_DIRS);
	    if(cont)cur_dir_clus=de.clus;
      }
    }
    if (!cont) {
      cur_dir_clus2=0;
    }
  Free(buf);
  Free(buf2);
  return cur_dir_clus2;
}
static I64 gdClusNumNext(I64 dv,I64 c,I64 cnt)
{//Return next cnt'th clus in chain.
  if(!gdDrvChk(dv,0)||!driveOnline(gdPublished(dv)))return 0;
  if(cnt<=0)return c;
  if(dv==GD_F)return fatAdvance(c,cnt);

	c=(U64)c+cnt;
	  return c;
}
