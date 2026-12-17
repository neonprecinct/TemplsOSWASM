
static void gxLocate(CDC *dc,I64 x,I64 y){
  GXDevice *m=gxMeta(dc);
  I64 dist;
  if (dc->flags & DCF_LOCATE_NEAREST) {
    dist=DistSqrI64(x,y,m->cur_x,m->cur_y);
    if (dist<=m->nearest_dist)
      m->nearest_dist=dist;
  }
}
static void gxLocateRect(CDC *dc,I64 x,I64 y,I64 w,I64 h){
  GXDevice *m=gxMeta(dc);
  I64 dist;
  if (dc->flags & DCF_LOCATE_NEAREST) {//TODO:Untested
    if (x<=m->cur_x && m->cur_x<=x+w && y<=m->cur_y && m->cur_y<=y+h)
      dist=0;
    else
      dist=DistSqrI64(x+(w>>1),y+(h>>1),m->cur_x,m->cur_y);
    if (dist<=m->nearest_dist)
      m->nearest_dist=dist;
  }
}
static void gxLocateBegin(CDC *dc){
  if (dc->flags & DCF_LOCATE_NEAREST)
    gxMeta(dc)->nearest_dist=0x7fffffffffffffffLL;
}
#define GX_DCF_NO_TRANSPARENTS 4
#define GX_ROPF_DITHER 1073741824
#define ROPB_EQU 0
#define ROPB_MONO 3
#define ROPBF_PROBABILITY_DITHER 128
#define ROPBF_DITHER 64
#define ROPB_XOR 1
#define ROPB_COLLISION 2
static Bool gxSpecialInk(U32 ink){
  U8 op=ink>>8;
  return op==ROPB_XOR||op==ROPB_COLLISION||(ink&0xc0000000U);
}
static void gxWritePixel(CDC *dc,U8 *dst,I64 x,I64 y){
  GXDevice *m=gxMeta(dc);
  GXPen color={.raw=m->ink};
  color.c0.color=dc->color;
  U8 c;
  if (color.c1.rop&(ROPBF_DITHER|ROPBF_PROBABILITY_DITHER)) {
    if (color.c1.rop&ROPBF_PROBABILITY_DITHER) {
      if (RandU16()<m->probability) {
	color.c1.rop=color.c0.rop;
	color.c0=color.c1;
      }
    } else {
      if ((x^y)&1) {
	color.c1.rop=color.c0.rop;
	color.c0=color.c1;
      }
    }
  }
  
  switch (color.c0.rop) {
    default:
    case ROPB_EQU:
    case ROPB_MONO:
      *dst=color.c0.color;
      break;
    case ROPB_COLLISION:
      c=*dst;
      if (c!=255 && c!=(U8)m->bkcolor)
	m->collision_cnt++;
      break;
    case ROPB_XOR:
      *dst^=color.c0.color;
      break;
  }
}
