// These points use the same signed 32.32 representation as GrDC. Depth
// surfaces are owned by one device, even when color storage is aliased.
static void gxSwapPt(GXPoint **a, GXPoint **b) {
  GXPoint *p = *a;
  *a = *b;
  *b = p;
}
// GrPrimatives applies task scroll in screen space after rotation and
// reflection. Read it when plotting because draw_it can pan mid-frame.
static void gxWindowPan(CDC *dc, I64 *x, I64 *y) {
  U8 *task = gxMeta(dc)->window;
  if (task) {
    *x += (I32)getWorld(task + OFF_tasks_scroll_x, 8);
    *y += (I32)getWorld(task + OFF_tasks_scroll_y, 8);
  }
}
// GrSetUpTables stores COLOR_MONO or COLOR_INVALID at the participating
// pixels of each mask. A user brush instead skips TRANSPARENT pixels.
static Bool gxPenBlot(CDC *dc, I64 x, I64 y, GXPen pen, int parity, CDC *brush) {
  GXDevice *m = gxMeta(dc);
  int w = brush ? brush->width : gxThick;
  int h = brush ? brush->height : gxThick;
  gxWindowPan(dc,&x,&y);
  if (dc == &gxMeasure.dc) {
    gxRecord(dc,x,y,w,h);
    return TRUE;
  }
  if (x>=dc->width || y>=dc->height || x<=-w || y<=-h) return FALSE;
  CDC *mask = NULL;
  if (!brush) {
    gxPens();
    int bank = parity >= 0 ? 2 + parity : parity == -2;
    if ((unsigned)w >= GX_PEN_COUNT) return FALSE;
    mask = gxLookup(GX_PEN_BASE + bank * GX_PEN_COUNT + w);
    if (!mask) return FALSE;
  }
  int old = dc->color;
  U32 ink = m->ink;
  dc->color = pen.c0.color;
  m->ink = pen.raw & 0xffff;
  for (int j=0; j<h; j++) {
    if ((U64)(y+j) >= dc->height) continue;
    int lo=0, hi=w-1;
    if (!brush) {
      lo=circle_lo[w][j]+(w>>1);
      hi=circle_hi[w][j]+(w>>1);
    }
    for (int i=lo; i<=hi; i++) {
      if ((U64)(x+i) >= dc->width) continue;
      if (mask && !GrPeek0(mask,i,j)) continue;
      if (brush && GrPeek0(brush,i,j)==255) continue;
      GrPlot0(dc,x+i,y+j);
    }
  }
  m->ink = ink;
  dc->color = old;
  return TRUE;
}
static Bool gxPlotThin(CDC *dc,I64 x,I64 y) {
  GXDevice *m = gxMeta(dc);
  if (m->brush) {
    CDC *brush = gxLookup(m->brush);
    if (!brush || brush==dc) return FALSE;
    GXPen pen = {.raw=m->ink};
    if (pen.c0.rop!=ROPB_COLLISION) pen.c0.rop=ROPB_MONO;
    return gxPenBlot(dc,x,y,pen,-1,brush);
  }
  gxWindowPan(dc,&x,&y);
  if (gxRecord(dc,x,y,1,1)) return TRUE;
  return GrPlot1(dc,x,y);
}
static Bool gxStrokeZ(U8 *p, I64 x, I64 y, I64 z) {
  CDC *dc = (CDC *)p;
  gxWindowPan(dc, &x, &y);
  if (!dc->depth_buf && !gxSpecialInk(gxMeta(dc)->ink))
    return gxStroke(p, x, y, z);
  int w = gxThick >> 1;
  if (gxRecord(dc, x - w, y - w, gxThick, gxThick))
    return TRUE;
  if (gxThick > 1)
    gxPens();
  for (int j = 0; j < gxThick; j++) {
    I64 Y = y + j - w;
    if ((U64)Y >= dc->height)
      continue;
    I64 l = x, r = x;
    if (gxThick > 1) {
      l += circle_lo[gxThick][j];
      r += circle_hi[gxThick][j];
    }
    for (I64 X = l; X <= r; X++) {
      if ((U64)X >= dc->width)
        continue;
      if (dc->flags & DCF_LOCATE_NEAREST) gxLocate(dc,X,Y);
      if (dc->flags & DCF_DONT_DRAW) continue;
      int k = Y * dc->width_internal + X;
      if (dc->depth_buf) {
        if (z < 0 || z > dc->depth_buf[k])
          continue;
        dc->depth_buf[k] = z;
      }
      gxWritePixel(dc, dc->body + k, X, Y);
    }
  }
  return TRUE;
}
static Bool gxEdge(CDC *dc, I64 x, I64 y, I64 z, I64 u, I64 v, I64 w, I64 step, I64 start) {
  if (z - w > 65535 || w - z > 65535)
    return FALSE;
  return Line((U8 *)dc, graphicCoord(x), graphicCoord(y), z, graphicCoord(u), graphicCoord(v),
              w, gxStrokeZ, gxStep(step), ClampI64(start, 0, 4096));
}
static U64 gxDistanceSqr(U64 x) { return x * x; }
static int gxTriPoint(const GXPoint *p) {
  return p->x >= -65535 && p->x <= 65535 && p->y >= -65535 && p->y <= 65535 &&
         p->z >= -0x3fffffff;
}
// The ISO places 3D models around GR_Z_ALL, halfway through positive I32
// depth. A 32.32 depth delta has to fit even across the clipping plane.
static int gxTriValid(const GXPoint *p, const GXPoint *q, const GXPoint *r) {
  if (!gxTriPoint(p) || !gxTriPoint(q) || !gxTriPoint(r))
    return 0;
  return AbsI64((I64)p->z - q->z) <= 0x7fffffff && AbsI64((I64)p->z - r->z) <= 0x7fffffff &&
         AbsI64((I64)q->z - r->z) <= 0x7fffffff;
}
typedef struct __attribute__((packed)) {
  I32 color, nums[3];
} GXFace;
static GXPoint gxMeshLocal[GX_VERTICES], gxMeshTransformed[GX_VERTICES],
    gxMeshMirrored[GX_VERTICES];
static F64 gxNormalSquare(F64 x) { return x * x; }
static I64 gxMeshTriangle(CDC *, GXPoint *, GXPoint *, GXPoint *);
static Bool gxArcPlot(U8 *, I64, I64, I64);
static GXPoint gxControl2[GX_POINTS], gxControl3[GX_POINTS];
// Bound adaptive curve sampling by the extent of a local drawing. A large
// common Z offset is fine, including the standard GR_Z_ALL translation.
static Bool gxCurveValid(GXPoint *p, I64 count) {
  for (int i = 0; i < count; i++) {
    if (p[i].x != graphicCoord(p[i].x) || p[i].y != graphicCoord(p[i].y) ||
        AbsI64((I64)p[i].z - p[0].z) > 32767)
      return FALSE;
  }
  return TRUE;
}
static int gxSpriteValidated(CDC *, I64, I64, I64, I64, int);
static CTask *gxOwner(CDC *dc) {
  CTask *task = gxMeta(dc)->owner;
  return task ? task : (Fs==&program ? sys_focus_task : Fs);
}
static int gxLighting(CDC *, GXPoint *, GXPoint *, GXPoint *, U32);
static void gxTransform(CDC *, I64 *, I64 *, I64 *);
#include "graphics3d.inc"
static Bool gxArcPlot(U8 *ctx, I64 x, I64 y, I64 z) { return GrPlot3((CDC *)ctx, x, y, z); }

static I64 gxMeshTriangle(CDC *dc, GXPoint *p, GXPoint *q, GXPoint *r) {
  if (dc->flags & DCF_RECORD_EXTENTS) {
    gxRecord(dc, p->x, p->y, 1, 1);
    gxRecord(dc, q->x, q->y, 1, 1);
    if (gxRecord(dc, r->x, r->y, 1, 1))
      return 0;
  }
  return GrFillTri0(dc, p, q, r);
}
// A direct HolyC call can pass an array overlapping the destination depth
// surface. Snapshot the validated indices for the duration of this draw.
static int gxInLighting;
static GXFace *gxMeshIndices(GXFace *faces, I64 verts, I64 count) {
  if (gxInLighting) {
    memoryFault = 1; // The synchronous mesh walk owns its validated indices.
    return NULL;
  }
  static GXFace copy[GX_FACES];
  for (int i = 0; i < count; i++)
    for (int j = 0; j < 3; j++)
      if ((U32)faces[i].nums[j] >= verts)
        return NULL;
  memcpy(copy, faces, count * sizeof(GXFace));
  return copy;
}

static I64 *gxMatrix(CDC *dc) {
  GXDevice *m = gxMeta(dc);
  if (!m->r)
    m->r = m->ownR = Mat4x4IdentNew(gxOwner(dc));
  if (!m->r || !checked((U32)m->r, 128, 0)) {
    memoryFault = 1;
    return NULL;
  }
  return m->r;
}
static int gxReady(CDC *dc) {
  if (!dc)
    return 0;
  if (dc->depth_buf && !checked((U32)dc->depth_buf, 4 * dc->width_internal * dc->height, 1))
    return 0;
  if (((dc->flags & DCF_TRANSFORMATION) || gxMeta(dc)->r) && !gxMatrix(dc))
    return 0;
  return 1;
}
I64 svc(I64, I64, I64, I64, I64, I64, I64);
// The DC declarations use synchronous U0 callbacks with four or five
// integer/pointer arguments. Native ISO callbacks have stable Wasm slots.
// A prompt callback is callable only by the module whose table owns it.
static int gxValidCallback(I64 fp, int heap, int count) {
  if ((U64)fp - NATIVE_ID < ITEMS(nativeDecls)) {
    int i = fp - NATIVE_ID;
    const NativeDecl *d = nativeDecls + i;
    return tableSlot(i) && !suspends(i) && !d->variadic && !d->kind &&
           !d->realMask && d->params == count;
  }
  if (fp <= 0 || fp > J.nfunc || jitDepth || heap != programHeap ||
      runtimeWait(fp) || runtimeType(fp) != (ARG_VOID | count))
    return 0;
  for (int i = 0; i < count; i++)
    if (runtimeReal(fp,i)) return 0;
  return 1;
}
// Original (*dc->transform) sites dispatch here. A direct DCTransform
// call always names the ISO default and can itself be used by a callback.
static void gxTransform(CDC *dc, I64 *x, I64 *y, I64 *z) {
  U32 fp = gxMeta(dc)->transform;
  if (!fp) {
    DCTransform(dc,x,y,z);
    return;
  }
  if (memoryFault || gxProjecting || !gxValidCallback(fp, gxMeta(dc)->transformHeap, 4)) {
    memoryFault = 1;
    return;
  }
  // Pass checked guest slots, never renderer stack addresses.
  U64 mark = automaticObject(3*sizeof(I64),0,0);
  if (!mark) return;
  I64 *v = (I64 *)(U32)mark;
  v[0] = *x; v[1] = *y; v[2] = *z;
  U32 handle = gxHandle(dc);
  gxProjecting = 1;
  svc(CB_CALL + fp,handle,(U32)v,(U32)(v+1),(U32)(v+2),0,0);
  gxProjecting = 0;
  if (!memoryFault && gxReady(gxLookup(handle))) {
    *x = (I32)v[0]; *y = (I32)v[1]; *z = (I32)v[2];
  }
  automaticObject(0,mark,0);
}
// DC lighting can be a HolyC callback in the active compiled module.
// The guest reads packed V5.03 points, never pointers into renderer storage.
static int gxLighting(CDC *dc, GXPoint *p, GXPoint *q, GXPoint *r, U32 color) {
  GXDevice *m = gxMeta(dc);
  if (!m->lighting) {
    DCLighting(dc, p, q, r, color);
    return 1;
  }
  U32 handle = gxHandle(dc), fp = m->lighting;
  if (memoryFault || gxInLighting || !gxValidCallback(fp, m->lightingHeap, 5)) {
    memoryFault = 1;
    return 0;
  }
  GXPoint *v = (GXPoint *)MAlloc(3 * sizeof(GXPoint), gxOwner(dc));
  if (!v) {
    memoryFault = 1;
    return 0;
  }
  v[0] = *p; v[1] = *q; v[2] = *r;
  gxInLighting = 1;
  svc(CB_CALL + fp, handle, (U32)v, (U32)(v+1), (U32)(v+2), color, 0);
  gxInLighting = 0;
  Free((U8 *)v);
  if (memoryFault || !gxReady(gxLookup(handle))) return 0;
  if (dc->body != demo.body && dc->body != gxOverlay &&
      !checked((U32)dc->body, dc->width_internal * dc->height, 1))
    return 0;
  return 1;
}
#include "perspective.h"
static I64 gxCurveService(int id, I64 handle, I64 ptr, I64 count, I64 closed) {
  CDC *dc = gxTarget(handle);
  if (!gxReady(dc))
    return 0;
  if (id < 1412)
    count = id - 1407;
  if (count < 3 || count > GX_POINTS)
    return 0;
  GXPoint *p = (GXPoint *)checked(ptr, 12 * count, 0);
  if (!p)
    return 0;
  memcpy(gxCtrl, p, 12 * count);
  switch (id) {
  case 1410:
    return Gr2Bezier3(dc, gxCtrl);
  case 1411:
    return Gr3Bezier3(dc, gxCtrl);
  case 1412:
    return Gr2BSpline3(dc, gxCtrl, count, closed);
  default:
    return Gr3BSpline3(dc, gxCtrl, count, closed);
  }
}
static F64 gxArrowWidth(I64 bits) {
  F64 w = gxAngle(bits);
  return w >= -2048 && w <= 2048 ? w : 2.75;
}
static I64 gxArcService(int id, I64 a, I64 b, I64 c, I64 d, I64 e, I64 f) {
  CDC *dc = gxTarget((U32)a);
  if (!gxReady(dc))
    return 0;
  I64 x = graphicCoord((I32)(a >> 32)), y = graphicCoord((I32)b), z = (I32)(b >> 32);
  I64 rx = gxRad((I16)c), ry = gxRad((I16)(c >> 16)), sides = gxSides((I16)(c >> 32)),
      step = (I16)(c >> 48);
  F64 angle = gxAngle(d), start = gxAngle(e), len = gxAngle(f);
  if (len < 0 || len > GX_TAU * 16 || step < -2048 || step > 2048)
    return 0;
  switch (id) {
  case GX_CIRCLE3:
    return GrCircle3(dc, x, y, z, rx, step, start, len);
  case GX_ELLIPSE3:
    return GrEllipse3(dc, x, y, z, rx, ry, angle, step, start, len);
  default:
    return GrRegPoly3(dc, x, y, z, rx, ry, sides, angle, gxStep(step), start, len);
  }
}
// GrSpritePlot offsets each vertex before Gr3Mesh. For shiftable meshes the
// separate translation happens after transformation, in device coordinates.
static int gxSpriteMesh(CDC *dc, I64 x, I64 y, I64 z, U8 *p, int tag) {
  // The validated caller may have installed a temporary matrix on its stack.
  int shift = tag == SPT_SHIFTABLE_MESH;
  U8 *data = p + (shift ? 21 : 9);
  int n = gxRead32(data - 8), count = gxRead32(data - 4);
  GXFace *tris = (GXFace *)(data + 12 * n);
  if (!(tris = gxMeshIndices(tris, n, count)))
    return 0;
  GXDevice *m = gxMeta(dc);
  I64 sx = m->x, sy = m->y, sz = m->z;
  if (shift) {
    if (dc->flags & DCF_TRANSFORMATION) {
      m->x += gxRead32(p + 1);
      m->y += gxRead32(p + 5);
      m->z += gxRead32(p + 9);
    } else {
      x += gxRead32(p + 1);
      y += gxRead32(p + 5);
      z += gxRead32(p + 9);
    }
  }
  memcpy(gxMeshLocal, data, 12 * n);
  for (int i = 0; i < n; i++) {
    gxMeshLocal[i].x += x;
    gxMeshLocal[i].y += y;
    gxMeshLocal[i].z += z;
  }
  gxDrawFaces(dc, n, gxMeshLocal, count, tris);
  m->x = sx;
  m->y = sy;
  m->z = sz;
  return 1;
}
static I64 gxSpaceService(I64 id, I64 a, I64 b, I64 c, I64 d, I64 e, I64 f) {
  CDC *dc = NULL;
  if (id >= 1354) {
    dc = id >= 1360 ? gxTarget(a) : gxLookup(a);
    // The caller may have freed the previous rotation matrix just before
    // installing its replacement, as documented by DCMat4x4Set.
    if (!dc || (id != 1354 && !gxReady(dc)))
      return 0;
  }
  switch (id) {
  case 1364: {
    if (b < 1 || b > GX_VERTICES || d < 1 || d > GX_FACES)
      return 0;
    GXPoint *v = (GXPoint *)checked(c, 12 * b, 0);
    GXFace *faces = (GXFace *)checked(e, 16 * d, 0);
    if (!v || !faces || !(faces = gxMeshIndices(faces, b, d)))
      return 0;
    memcpy(gxMeshLocal, v, b * sizeof(GXPoint));
    return gxDrawFaces(dc, b, gxMeshLocal, d, faces);
  }
  case 1365: {
    GXPoint *p = (GXPoint *)checked(b, 12, 0), *q = (GXPoint *)checked(c, 12, 0),
            *r = (GXPoint *)checked(d, 12, 0);
    if (p && q && r && gxTriValid(p, q, r))
      DCLighting(dc, p, q, r, e);
    return 0;
  }
  case 1350:
    return (U32)Mat4x4IdentEqu((I64 *)checked(a, 128, 1));
  case 1351: {
    CTask *t = a ? gxTaskByPtr(a) : Fs;
    return t ? (U32)Mat4x4IdentNew(t) : 0;
  }
  case 1352:
  case 1355:
  case 1357: {
    U8 *p = checked(b, 8, 1), *q = checked(c, 8, 1), *r = checked(d, 8, 1);
    if (!p || !q || !r)
      return 0;
    I64 x = (I32)gxRead64(p), y = (I32)gxRead64(q), z = (I32)gxRead64(r);
    if (id == 1352) {
      I64 *m = (I64 *)checked(a, 128, 0);
      if (!m)
        return 0;
      Mat4x4MulXYZ(m, &x, &y, &z);
    } else if (id == 1355) {
      if (!gxMatrix(dc))
        return 0;
      DCTransform(dc, &x, &y, &z);
    } else
      DCReflect(dc, &x, &y, &z);
    memcpy(p, &x, 8);
    memcpy(q, &y, 8);
    memcpy(r, &z, 8);
    return 0;
  }
  case 1353: {
    I64 *r = (I64 *)checked(a, 128, 0);
    return r ? Mat4x4NormSqr65536(r) : 0;
  }
  case 1354: {
    I64 *r = (I64 *)checked(b, 128, 0);
    if (r) {
      GXDevice *m = gxMeta(dc);
      if (m->ownR && !MSize((U8*)m->ownR)) m->ownR = NULL;
      if (!m->ownR && MSize((U8*)r) == 128) m->ownR = r;
      DCMat4x4Set(dc, r);
    }
    return 0;
  }
  case 1356:
    return DCSymmetrySet(dc, graphicCoord(b), graphicCoord(c), graphicCoord(d),
                         graphicCoord(e));
  case 1358:
    return (U32)DCDepthBufAlloc(dc);
  case 1359:
    return (U32)DCDepthBufRst(dc);
  case 1360: {
    if (b < 3 || b > GX_POINTS)
      return 0;
    // Coordinates before a transform can be far outside the screen (the
    // middle of the Talons map is 76800, 76800). GrFillTri0 checks each
    // triangle for safe signed 32.32 depth differences after projection.
    GXPoint *p = (GXPoint *)checked(c, b * sizeof(GXPoint), 0);
    if (!p)
      return 0;
    for (int i = 0; i < b; i++)
      if (!(dc->flags & DCF_TRANSFORMATION) && !gxTriPoint(p+i))
        return 0;
    return gxPerspective(dc) ? gxProjectedPoly(dc,b,p) : GrFillPoly3(dc,b,p);
  }
  case 1361:
    return GrRect3(dc, graphicCoord(b), graphicCoord(c), (I32)d, graphicCoord(e),
                   graphicCoord(f));
  case 1362:
    return GrPlot3B(dc, graphicCoord(b), graphicCoord(c), (I32)d);
  case 1363: {
    GXPoint *p = (GXPoint *)checked(b, 12, 0), *q = (GXPoint *)checked(c, 12, 0),
            *r = (GXPoint *)checked(d, 12, 0);
    if (!p || !q || !r)
      return 0;
    return GrFillTri0(dc, p, q, r);
  }
  }
  return 0;
}
