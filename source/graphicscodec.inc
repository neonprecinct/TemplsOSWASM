
#define DCSF_COMPRESSED 1
#define DCSF_PALETTE_GET 2
#define DCF_COMPRESSED 1
#define DCF_PALETTE 2
typedef struct __attribute__((packed)) {
  I64 cdt;
  I32 x0,y0,width,width_internal,height,flags;
} GXDiskHeader;
_Static_assert(sizeof(GXDiskHeader)==32,"V5.03 GR header");
static int MemCmp(U8 *a,U8 *b,int n);
static U8 *DCSave(CDC *dc,I64 *_size,I64 dcsf_flags)
{//Stores device context to mem, perhaps, with compression.
  U8 *res,*ptr,*body;
  CArcCompress *arc;
  I64 body_size=dc->width_internal*dc->height,total_size,flags;
  U64 palette[16];

  if (dcsf_flags&DCSF_COMPRESSED) {
    arc=CompressBuf(dc->body,body_size,NULL);
    if(!arc)return NULL;
    body_size=arc->compressed_size;
    body=(U8*)arc;
  } else {
    arc=NULL;
    body=dc->body;
  }

  total_size=sizeof(GXDiskHeader)+body_size;
  if (dcsf_flags&DCSF_COMPRESSED)
    flags=DCF_COMPRESSED;
  else
    flags=0;

  if (dcsf_flags&DCSF_PALETTE_GET)
    GrPaletteGet(palette);
  else
    memcpy(palette,dc==&demo?gr_palette_std:gxMeta(dc)->palette,16*sizeof(U64));
  if (MemCmp((U8*)palette,(U8*)gr_palette_std,16*sizeof(U64))) {
    flags|=DCF_PALETTE;
    total_size+=16*sizeof(U64);
  }

  ptr=res=MAlloc(total_size,NULL);


  if(!res){Free((U8*)arc);return NULL;}
  GXDevice *m=gxMeta(dc);
  GXDiskHeader hdr={m->cdt,m->x0,m->y0,dc->width,dc->width_internal,dc->height,flags};
  memcpy(ptr,&hdr,sizeof hdr);
  ptr+=sizeof hdr;
  if (flags&DCF_PALETTE) {
    memcpy(ptr,palette,16*sizeof(U64));
    ptr+=16*sizeof(U64);
  }

  memcpy(ptr,body,body_size);
  ptr+=body_size;

  Free((U8*)arc);
  if (_size) *_size=total_size;
  return res;
}
static CDC *DCLoad(U8 *src,I64 *_size,CTask *task,I64 len)
{//Loads device context from mem.
  CDC *res;
  U8 *ptr=src;
  CArcCompress *arc;
  I64 body_size;

  if(len<sizeof(GXDiskHeader))return NULL;
  GXDiskHeader hdr;
  memcpy(&hdr,ptr,sizeof hdr);
  ptr+=sizeof hdr;
  if(hdr.width<1||hdr.height<1||hdr.width>4096||hdr.height>4096||
     hdr.width_internal!=((hdr.width+7)&~7)||
     (hdr.flags & ~(DCF_COMPRESSED|DCF_PALETTE)))return NULL;
  I64 offset=sizeof hdr+((hdr.flags&DCF_PALETTE)?sizeof gr_palette_std:0);
  if(len<offset)return NULL;
  body_size=hdr.width_internal*hdr.height;
  if(hdr.flags&DCF_COMPRESSED){
    arc=(CArcCompress*)(src+offset);
    if(!validArchive(arc,len-offset)||arc->expanded_size!=body_size)return NULL;
  }else if(len-offset<body_size)return NULL;
  if(!task)task=Fs==&program?sys_focus_task:Fs;
  res=gxReserve();
  if(!res)return NULL;
  DCRst(res);
  GXDevice *m=gxMeta(res);
  m->cdt=hdr.cdt;m->x0=hdr.x0;m->y0=hdr.y0;
  res->width=hdr.width;res->width_internal=hdr.width_internal;
  res->height=hdr.height;res->flags=hdr.flags;
  if (res->flags&DCF_PALETTE) {
    memcpy(m->palette,ptr,16*sizeof(U64));
    ptr+=16*sizeof(U64);
  } else
    memcpy(m->palette,gr_palette_std,16*sizeof(U64));

  body_size=res->width_internal*res->height;
  if (res->flags&DCF_COMPRESSED) {
    res->flags&=~DCF_COMPRESSED;
    arc=(CArcCompress*)ptr;
    res->body=ExpandBuf(arc,task);
    ptr+=arc->compressed_size;
  } else {
    res->body=MAlloc(body_size,task);
    if(res->body)memcpy(res->body,ptr,body_size);
    ptr+=body_size;
  }

  if(!res->body){DCDel(res);return NULL;}
  if (_size) *_size=ptr-src;
  return res;
}
