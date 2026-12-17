#define FFB_NEXT_BLK 0x7fffffffffffffffLL
#define FF_WRITE 1
#define FF_NEW_FILE 2
#define FF_BUF_DIRTY 4
#define FF_NEEDS_WRITE 8
#define FF_CONTIGUOUS 16
#define FF_USE_OLD_DATETIME 32
static I64 Clus2Blk(CDrv *dv,I64 c)
{//Drv clus num to blk num.

  switch (dv->fs_type) {
    case FSt_REDSEA:
      return c;
    case 2: return c>=2 && c<dv->size-dv->data_area+dv->drv_offset ? dv->data_area+c*dv->spc : -1;
    default: return -1;
  }
}
static Bool BlkRead(CDrv *dv,U8 *buf, I64 blk, I64 cnt)
{//Read blk cnt from Drv to buf.
  if(!driveOnline(dv)||!buf||blk<0||cnt<0||cnt>FH_BLOCK_LIMIT||blk>sizeof volume/BLK_SIZE-cnt)return FALSE;
    if (dv->drv_offset && blk<dv->drv_offset ||
	  blk+cnt>dv->drv_offset+dv->size)
      return FALSE;
  memcpy(buf,driveBytes(dv)+(blk<<BLK_SIZE_BITS),cnt<<BLK_SIZE_BITS);
  return TRUE;
}
static Bool BlkWrite(CDrv *dv,U8 *buf, I64 blk, I64 cnt)
{//Write blk cnt from buf to Drv.
  if(!driveOnline(dv)||!buf||blk<0||cnt<0||cnt>FH_BLOCK_LIMIT||blk>sizeof volume/BLK_SIZE-cnt)return FALSE;
    if (dv->drv_offset && blk<dv->drv_offset ||
	  blk+cnt>dv->drv_offset+dv->size)
      return FALSE;
  if(dv!=&drive && dv!=&ramDrive)return FALSE;
  memcpy(driveBytes(dv)+(blk<<BLK_SIZE_BITS),buf,cnt<<BLK_SIZE_BITS);
  return TRUE;
}
static U0 BlkWriteZero(CDrv *dv,I64 blk,I64 cnt)
{//Fill blk cnt with zeros in Drv.
  I64 n;
  enum{ZERO_BUF_SIZE=1};static U8 z[BLK_SIZE];
  while (cnt>0) {
    n=cnt;
    if (n>ZERO_BUF_SIZE)
      n=ZERO_BUF_SIZE;
    BlkWrite(dv,z,blk,n);
    blk+=n;
    cnt-=n;
  }
}
static Bool RedSeaValidate(U8 drv_let)
{
  CDrv *dv;
  CRedSeaBoot br;
  if ((dv=drv_let=='T'?&drive:(drv_let=='A'&&ramDrive.size)?&ramDrive:(drv_let=='M'&&archiveDrive.size)?&archiveDrive:NULL) && dv->fs_type==FSt_REDSEA &&
	BlkRead(dv,(U8*)&br,dv->drv_offset,1) && br.signature==MBR_PT_REDSEA &&
	br.signature2==0xAA55)
    return TRUE;
  else
    return FALSE;
}
