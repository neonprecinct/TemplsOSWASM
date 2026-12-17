// Additional V5.03 primitives. The destination is an indexed graphics window.
// The 2D pen remains in local device coordinates. See graphics3d.h for transforms.
#define GX_TAU 6.283185307179586
#define GX_POINTS 512
#define GX_VERTICES 4096
#define GX_FACES 8192
typedef struct __attribute__((packed)) {
  I32 x, y, z;
} GXPoint;
static GXPoint curveWork[3 * (GX_POINTS + 1)], gxCtrl[GX_POINTS];
static int gxThick = 1, gxAlt = -1;
static I64 graphicCoord(I64 v) { return v < -16384 ? -16384 : v > 16384 ? 16384 : v; }
static I64 gxRad(I64 v) { return v < 0 ? 0 : v > 2048 ? 2048 : v; }
static I64 gxSides(I64 n) { return n < 0 ? 0 : n > 512 ? 512 : n; }
static I64 gxStep(I64 n) { return n <= 0 || n > 2048 ? 1 : n; }
static I64 gxSquare(I64 n) { return n * n; }
static I64 gxMax(I64 a, I64 b) { return a > b ? a : b; }
static void gxSwap(I64 *a, I64 *b) {
  I64 k = *a;
  *a = *b;
  *b = k;
}
static F64 gxAngle(I64 bits) {
  F64 f;
  memcpy(&f, &bits, 8);
  return __builtin_isfinite(f) ? f : 0;
}
static I32 gxRead32(U8 *p) {
  I32 v;
  memcpy(&v, p, 4);
  return v;
}
static I64 gxRead64(U8 *p) {
  I64 v;
  memcpy(&v, p, 8);
  return v;
}
static int gxBits(U8 *p, int i, int n) {
  int a = p[i >> 3];
  if ((i >> 3) + 1 < (n + 7) / 8)
    a |= p[(i >> 3) + 1] << 8;
  return (a >> (i & 7)) & 7;
}
static int gxShift(U8 *p, U8 axis) {
  if (p[0] != '$' || p[1] != 'S' || p[2] != axis || p[3] != ',')
    return 0;
  int i = p[4] == '-' ? 5 : 4;
  return digit(p[i]) && p[i + 1] == '$';
}
static void gxTrim(U8 *s) {
  U8 *p = s;
  while (*p == ' ')
    p++;
  int n = 0;
  while (*p)
    s[n++] = *p++;
  while (n && s[n - 1] == ' ')
    n--;
  s[n] = 0;
}
static Bool gxStroke(U8 *raw, I64 x, I64 y, I64 z);
#define DCF_RECORD_EXTENTS 0x10000
#include "graphicsdevice.h"
#include "graphicsrop.inc"
#include "graphicsbitmap.inc"
static int gxFillDithers(CDC *dc) {
  return (gxMeta(dc)->ink & 0xc0000000U) != 0;
}
static int gxFillSolid(CDC *dc) {
  return !gxFillDithers(dc) || dc->color == ((gxMeta(dc)->ink >> 16) & 255);
}
static Bool gxLinePlot(U8 *raw, I64 x, I64 y, I64 z);
static Bool gxTextAnchor(CDC *dc, I64 *x, I64 *y, I64 *z);
static void gxWindowPan(CDC *dc, I64 *x, I64 *y);
#include "graphicsbody.inc"
#include "graphicswalk.inc"

// Draw the indexed pen using GrSetUpTables' scanline limits. Like the
// original odd/even brushes, the dither stays anchored to the page.
static Bool gxStroke(U8 *raw, I64 x, I64 y, I64 z) {
  CDC *dc = (CDC *)raw;
  if (gxRecord(dc, x - (gxThick >> 1), y - (gxThick >> 1), gxThick, gxThick))
    return TRUE;
  if (gxThick == 1 && gxAlt < 0)
    return GrPlot1(dc, x, y);
  int color = dc->color, w = gxThick >> 1;
  if (x + w < 0 || x - w >= dc->width || y + w < 0 || y - w >= dc->height)
    return TRUE;
  gxPens();
  for (int i = 0; i < gxThick; i++) {
    I64 l = x + circle_lo[gxThick][i], r = x + circle_hi[gxThick][i], yy = y + i - w;
    if (gxAlt < 0)
      GrHLine(dc, l, r, yy, z, z);
    else
      for (I64 xx = l; xx <= r; xx++) {
        dc->color = ((xx ^ yy) & 1) ? gxAlt : color;
        GrPlot(dc, xx, yy);
      }
  }
  dc->color = color;
  return TRUE;
}
#include "graphicspalette.h"
#include "graphics3d.h"
// Sprite commands provide an already formatted string. Transform the
// anchor only, like GrPrint3. The eight-pixel glyphs stay screen aligned.
static Bool gxTextAnchor(CDC *dc, I64 *x, I64 *y, I64 *z) {
  if (!gxReady(dc)) return FALSE;
  if (dc->flags & DCF_TRANSFORMATION)
    gxTransform(dc, x, y, z);
  gxWindowPan(dc, x, y);
  return TRUE;
}
static I64 gxText3(CDC *dc, I64 x, I64 y, I64 z, U8 *s, Bool vertical) {
  if (!gxTextAnchor(dc,&x,&y,&z)) return 0;
  return vertical ? GrVPutS(dc,x,y,s) : GrPutS(dc,x,y,s);
}
static void gxCircle(CDC *dc, I64 x, I64 y, I64 z, I64 r) {
  GrCircle3(dc, x, y, z, r, 1, 0, GX_TAU);
}
static void gxEllipse(CDC *dc, I64 x, I64 y, I64 z, I64 a, I64 b, F64 angle) {
  GrEllipse3(dc, x, y, z, a, b, angle, 1, 0, GX_TAU);
}
static void gxPoly(CDC *dc, I64 x, I64 y, I64 z, I64 a, I64 b, I64 sides, F64 angle) {
  GrRegPoly3(dc, graphicCoord(x), graphicCoord(y), z, a, b, sides, angle, 1, 0, GX_TAU);
}
static void gxArrow(CDC *dc, I64 x, I64 y, I64 z, I64 a, I64 b, I64 c) {
  GrArrow3(dc, graphicCoord(x), graphicCoord(y), z, graphicCoord(a), graphicCoord(b), c, 2.75,
           1, 0);
}
static void gxLine(CDC *dc, I64 x, I64 y, I64 z, I64 a, I64 b, I64 c) {
  x = graphicCoord(x);
  y = graphicCoord(y);
  a = graphicCoord(a);
  b = graphicCoord(b);
  if (dc->depth_buf || (dc->flags & (DCF_TRANSFORMATION | DCF_SYMMETRY))) {
    GrLine3(dc, x, y, z, a, b, c, 1, 0);
    return;
  }
  if (dc == &gxMeasure.dc || DCClipLine(dc, &x, &y, &a, &b, gxThick >> 1, gxThick >> 1))
    Line((U8 *)dc, x, y, z, a, b, c, gxStroke, 1, 0);
}
// Both GrRect and a sprite's untransformed, depth-free rectangle
// use the same clipped operation, including when the sprite changes
// colors on a collision or XOR pen.
static I64 gxFlatRect(CDC *dc, I64 x, I64 y, I64 w, I64 h) {
  if (!gxSpecialInk(gxMeta(dc)->ink))
    return GrRect(dc,x,y,w,h);
  if (dc->flags & DCF_LOCATE_NEAREST) gxLocateRect(dc,x,y,w,h);
  if (dc->flags & DCF_DONT_DRAW) return 0;
  I64 x0 = gxMax(x,0), y0 = gxMax(y,0);
  I64 x1 = x+w<dc->width ? x+w : dc->width;
  I64 y1 = y+h<dc->height ? y+h : dc->height;
  if (x0 >= x1 || y0 >= y1) return 0;
  for (I64 row=y0; row<y1; row++)
    for (I64 col=x0; col<x1; col++)
      gxWritePixel(dc,dc->body + row * dc->width_internal + col,col,row);
  return (x1-x0)*(y1-y0);
}
static void gxRect(CDC *dc, I64 x, I64 y, I64 z, I64 w, I64 h) {
  if (dc->depth_buf || (dc->flags & (DCF_TRANSFORMATION | DCF_SYMMETRY))) {
    GrRect3(dc, graphicCoord(x), graphicCoord(y), z, graphicCoord(w), graphicCoord(h));
    return;
  }
  if (w < 0) {
    x += w;
    w = -w;
  }
  if (h < 0) {
    y += h;
    h = -h;
  }
  if (gxRecord(dc, x, y, w, h))
    return;
  gxFlatRect(dc,x,y,w,h);
}
static int gxControl(GXPoint *p, I64 n, I64 x, I64 y, I64 z) {
  if (n < 1 || n > GX_POINTS || !p)
    return 0;
  for (int j = 0; j < n; j++) {
    I64 a = p[j].x + x, b = p[j].y + y, c = p[j].z + z;
    if (a != graphicCoord(a) || b != graphicCoord(b) || c != graphicCoord(c))
      return 0;
    gxCtrl[j] = (GXPoint){a, b, c};
  }
  return 1;
}
static Bool gxCurve(CDC *dc, int which, I64 addr, I64 n, I64 closed) {
  if (which < 2)
    n = 3 + which;
  if (n < 3 || n > GX_POINTS || !gxReady(dc))
    return FALSE;
  GXPoint *p = (GXPoint *)checked(addr, 12 * n, 0);
  if (!gxControl(p, n, 0, 0, 0))
    return FALSE;
  switch (which) {
  case 0:
    return Gr2Bezier(dc, gxCtrl);
  case 1:
    return Gr3Bezier(dc, gxCtrl);
  case 2:
    return Gr2BSpline(dc, gxCtrl, n, closed);
  default:
    return Gr3BSpline(dc, gxCtrl, n, closed);
  }
}
// GrPrint uses the same formatting rules as the prompt, including F64
// engineering notation. Copy the result into the bounded drawing buffer.
static U8 *StrPrintJoin(U8 *, U8 *, I64, I64 *);
static U8 *gxFmt(char *fmt, I64 a, I64 b) {
  static U8 buf[4096];
  I64 args[] = {a, b};
  U8 *formatted = StrPrintJoin(NULL, (U8 *)fmt, 2, args);
  if (!formatted) {
    buf[0] = 0;
    return buf;
  }
  int n = StrLen(formatted);
  if (n >= sizeof buf)
    n = sizeof(buf) - 1;
  memcpy(buf, formatted, n);
  buf[n] = 0;
  Free(formatted);
  return buf;
}
static U8 *gxSource(I64 id, U8 **end, int writing) {
  U8 *p = checked(id, 1, writing);
  if (p)
    *end = p + available(id, writing);
  return p;
}
static I64 gxSpriteSize(I64 id) {
  U8 *end, *p = gxSource(id, &end, 0);
  return p ? SpriteSize(p, end) : 0;
}
static I64 gxSpriteMask(I64 id) {
  U8 *end, *p = gxSource(id, &end, 0);
  return p && SpriteSize(p, end) ? SpriteTypeMask(p, end) : 0;
}
static void gxSelect(I64 id, Bool value) {
  U8 *end, *p = gxSource(id, &end, 1);
  if (p && SpriteSize(p, end))
    SpriteSelAll(p, end, value);
}
static int gxSpriteMesh(CDC *, I64, I64, I64, U8 *, int);
static int gxRender(CDC *dc, I64 x, I64 y, I64 z, U8 *p, U8 *end, int one) {
  CDC bitmap = {0}, *img;
  U8 *ptr;
  I64 x1, y1, x2, y2, i, j, k;
  gxLocateBegin(dc);
  while (p < end && (*p & SPG_TYPE_MASK)) {
    CSprite *tmpg = (CSprite *)p;
    int bytes = gxElemSize(tmpg, end);
    if (!bytes)
      return 0;
    int tag = tmpg->type & SPG_TYPE_MASK;
    if (dc == &gxMeasure.dc && (tag == SPT_FLOOD_FILL || tag == SPT_FLOOD_FILL_NOT)) {
      p += bytes;
      continue;
    }
    switch (tag) {
#include "graphicssprite.inc"
    case SPT_MESH:
    case SPT_SHIFTABLE_MESH:
      if (!gxSpriteMesh(dc, x, y, z, p, tag))
        return 0;
      break;
    case SPT_BSPLINE2:
    case SPT_BSPLINE2_CLOSED:
    case SPT_BSPLINE3:
    case SPT_BSPLINE3_CLOSED: {
      int type = tmpg->type & SPG_TYPE_MASK;
      if (!gxControl((GXPoint *)(p + 5), tmpg->x1, x, y, z))
        return 0;
      if (type < SPT_BSPLINE3)
        Gr2BSpline3(dc, gxCtrl, tmpg->x1, type == SPT_BSPLINE2_CLOSED);
      else
        Gr3BSpline3(dc, gxCtrl, tmpg->x1, type == SPT_BSPLINE3_CLOSED);
      break;
    }
    default:
      return 0;
    }
    if (one)
      return 1;
    p += bytes;
  }
  return p < end;
}
static int gxSprite(CDC *dc, I64 x, I64 y, I64 z, I64 id, int one) {
  if (!gxReady(dc))
    return 0;
  return gxSpriteValidated(dc, x, y, z, id, one);
}
static int gxSpriteValidated(CDC *dc, I64 x, I64 y, I64 z, I64 id, int one) {
  U8 *end, *p = gxSource(id, &end, 0);
  if (!p)
    return 0;
  GXDevice *m = gxMeta(dc);
  __typeof__(m->sym) old_sym = m->sym;
  U32 old_ink = m->ink, old_flags = dc->flags;
  int color = dc->color, old_thick = gxThick, old_alt = gxAlt;
  gxThick = m->thick;
  gxAlt = -1;
  int ok = gxRender(dc, x, y, z, p, end, one);
  dc->color = color;
  m->sym = old_sym;
  m->ink = old_ink;
  dc->flags = old_flags;
  gxThick = old_thick;
  gxAlt = old_alt;
  if (!ok)
    message("Unsupported sprite data");
  return ok;
}
// Talons, among others, translates mesh vertices in world space.
// Apply the drawing limits to projected points. Raster primitives still
// get the bounded arguments used by their stepping algorithms.
static int gxSpriteWorld(CDC *dc,I64 x,I64 y,I64 z,I64 id,int one) {
  if ((dc->flags&DCF_TRANSFORMATION) && available(id,0)>0 &&
      (*(U8 *)(U32)id & SPG_TYPE_MASK)==SPT_MESH) {
    U8 *p=(U8 *)(U32)id;
    I64 n=available(id,0);
    int len=gxElemSize((CSprite *)p,p+n);
    if (len>0 && len<n && !p[len])
      return gxSprite(dc,(I32)x,(I32)y,(I32)z,id,one);
  }
  return gxSprite(dc,graphicCoord(x),graphicCoord(y),graphicCoord(z),id,one);
}
static Bool SpriteExtents(I64, I64 *, I64 *, I64 *, I64 *);
// A packed DC2Sprite bitmap already contains the ISO color indices.
// Keep the original 0xff holes distinct from WHITE, drop row padding,
// and avoid cropping larger .GR pictures to the demo surface.
static int terminalBitmap(U8 *pixels, I64 size) {
  CSprite *bmp=(CSprite *)pixels;
  if (size<18 || !Fs->put_doc || bmp->type!=SPT_BITMAP ||
      gxElemSize(bmp,pixels+size)!=size-1 || pixels[size-1]!=SPT_END)
    return 0;
  int w=bmp->x2,h=bmp->y2;
  Picture *p=terminalPicture(Fs->put_doc,w*h);
  if (!p)return 0;
  p->w=w;p->h=h;
  p->left=graphicCoord(bmp->x1);
  p->top=graphicCoord(bmp->y1);
  pixels+=gxSizes[SPT_BITMAP];
  for (int y=0;y<h;y++)
    memcpy(p->body+w*y,pixels+((w+7)&~7)*y,w);
  return (h+7)/8;
}
static U0 DCRst(CDC *);
// DocRecalc resets a device for Sprite3. Use an isolated byte surface,
// so an application's screen pen, depth buffer or transform cannot
// change the document and the scratch rows retain the transparent index.
static U8 *pictureRaster(I64 x, I64 y, I64 id) {
  static U8 pixels[640*480];
  GXDevice surface={0};
  CDC *dc=&surface.dc;
  dc->body=pixels;
  dc->width=dc->width_internal=640;
  dc->height=480;
  DCRst(dc);
  memset(pixels,PICTURE_TRANSPARENT,sizeof pixels);
  int drawn=gxSprite(dc,x,y,0,id,0);
  if (surface.ownR)Free((U8 *)surface.ownR);
  return drawn ? pixels : NULL;
}
static void drawDocumentSprite(I64 id) {
  CTask *saved = Fs;
  if (Fs == &program)
    Fs = sys_focus_task;
  U8 *end, *data=gxSource(id,&end,0);
  if (data && *data==SPT_BITMAP) {
    I64 size=gxElemSize((CSprite *)data,end);
    if (size && size<end-data && data[size]==SPT_END) {
      terminalBitmap(data,size+1);
      Fs=saved;
      return;
    }
  }
  // The origin of a model may be its center. Keep the complete negative
  // side of the sprite on the document canvas without moving other drawings.
  I64 left = 0, top = 0;
  if (!SpriteExtents(id, &left, NULL, &top, NULL))
    left = top = 0;
  int x = gxMax(-graphicCoord(left), 0), y = gxMax(-graphicCoord(top), 0);
  U8 *raster=pictureRaster(x,y,id);
  if (raster && Fs->put_doc && keepPicture(raster)) {
    Picture *savedImage = &Fs->put_doc->images[Fs->put_doc->np - 1];
    savedImage->left = -x;
    savedImage->top = -y;
  }
  Fs = saved;
}
#include "graphicsbase.h"
