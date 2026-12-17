// Opaque context handles distinguish offscreen buffers from HolyC user
// pointers. Every surface has its own pen, extent record and row stride.
typedef union {
  U32 raw;
  struct { struct { U8 color, rop; } c0,c1; };
} GXPen;
typedef struct {
  CDC dc;
  U32 handle, ink;
  U32 lighting, transform;
  int transformHeap, lightingHeap;
  GXPoint ls;
  int lsReady;
  int sharedDepth;
  CTask *owner;
  U8 *window;
  U16 probability;
  U32 bkcolor;
  U64 collision_cnt;
  I32 cur_x, cur_y, cur_z;
  I64 nearest_dist;
  I64 *r, *ownR;
  I64 x, y, z, r_norm, db_z;
  I32 x0, y0;
  I64 cdt;
  U64 palette[16];
  struct {
    I64 sx, sy, sz, snx, sny, snz;
  } sym;
  int alias, primary, thick;
  I64 min_x, max_x, min_y, max_y, brush;
} GXDevice;
static GXDevice gxScreen = {.thick = 1}, gxMeasure = {.thick = 1}, gxDevices[32];
// The four GrSetUpTables brush banks live for the desktop's lifetime.
// Keep them separate from the recyclable slots for application surfaces.
enum { GX_PEN_BASE = 0x50000000 };
static GXDevice gxBrushes[4 * GX_PEN_COUNT];
static int gxPenHandle(I64 handle) {
  return (U64)handle - GX_PEN_BASE < ITEMS(gxBrushes);
}
static CDC *gxDCInit(CDC *res,I64 width,I64 height,CTask *task);
// Function indices are local to a compiled module. Its scratch heap is
// retained by all workers sharing it. Drop callbacks when the last owner
// releases that heap, even if an offscreen DC remains in the shell.
static void gxReleaseTransforms(int heap) {
  for (int i = -1; i < (int)(ITEMS(gxDevices)+ITEMS(gxBrushes)); i++) {
    GXDevice *m = i < 0 ? &gxScreen : i < ITEMS(gxDevices) ? gxDevices + i
                                            : gxBrushes + (i - ITEMS(gxDevices));
    if (m->transformHeap == heap) m->transform = 0;
    if (m->lightingHeap == heap) m->lighting = 0;
  }
}
// CDC handles stay opaque. A borrowed CD3I32 pointer can reach exactly
// the live light vector, without exposing any neighboring device fields.
static I64 gxLightRemaining(U32 address) {
  GXDevice *m = &gxScreen;
  U32 offset = address - (U32)gxDevices;
  if (offset < sizeof gxDevices) {
    m = gxDevices + offset / sizeof(GXDevice);
    if (!m->handle) return -1;
  }
  offset = address - (U32)gxBrushes;
  if (offset < sizeof gxBrushes) {
    m = gxBrushes + offset / sizeof(GXDevice);
    if (!m->handle) return -1;
  }
  offset = address - (U32)&m->ls;
  if (offset >= sizeof m->ls || !m->lsReady) return -1;
  return sizeof m->ls - offset;
}
static U32 gxGeneration;
static GXDevice *gxMeta(CDC *dc) {
  if (dc == &demo)
    return &gxScreen;
  return (GXDevice *)dc;
}
static CDC *gxReserve() {
  for (int i = 0; i < 32; i++)
    if (!gxDevices[i].handle) {
      GXDevice *m = gxDevices + i;
      m->handle = 0x60000000 | ((++gxGeneration & 0xffffff) << 5) | i;
      m->thick = 1;
      return &m->dc;
    }
  return NULL;
}
static I64 gxHandle(CDC *dc) { return dc ? gxMeta(dc)->handle : 0; }
// GrUpdateScrn draws the task into gr.dc2, then overlays gr.dc. Keep
// drawing commands issued between callbacks on a transparent layer. A
// DC alias can outlive an individual frame and own a private depth buffer.
static U8 gxBackdrop[640*480], gxOverlay[640*480];
static int gxOverlayUsed;
static void gxBeginLayers(void) {
  if (J.hasBackdrop) return;
  if (graphicActive) {
    memcpy(gxBackdrop,demo.body,sizeof gxBackdrop);
    J.hasBackdrop = 1;
  } else {
    graphicStart();
    J.hasBackdrop = 2;
  }
  gxOverlayUsed = 0;
  memset(gxOverlay,255,sizeof gxOverlay);
  gxScreen.dc = demo;
  gxScreen.dc.body = gxOverlay;
}
static int gxLayered(void) {
  if (!J.drawOwner || !getWorld((U8*)J.drawOwner+OFF_tasks_draw_it,8)) return 0;
  gxBeginLayers();
  return 1;
}
static U32 heapCaller(int depth);
enum { GX_MEASURE_HANDLE = 0x40000000 };
static CDC *gxLookup(I64 handle) {
  // Only the linked extents procedure may select the metadata-only DC.
  // Arbitrary drawing commands cannot use it as an allocated image.
  if (handle==GX_MEASURE_HANDLE) {
    U32 active=heapCaller(0);
    if (active && active<=ITEMS(nativeDecls) &&
        equal(nativeDecls[active-1].file,"Adam/Gr/GrSpritePlot.HC") &&
        equal(nativeDecls[active-1].name,"SpriteExtents"))
      return &gxMeasure.dc;
  }
  if (handle == 0 || handle == 1)
    return !handle && !J.inDraw && gxLayered() ? &gxScreen.dc : &demo;
  GXDevice *g = gxPenHandle(handle) ? gxBrushes + (handle - GX_PEN_BASE)
                                    : gxDevices + (handle & 31);
  if (handle != g->handle || !g->dc.body ||
      (gxPenHandle(handle) && heapRemaining(g->dc.body) <
                              g->dc.width_internal * g->dc.height)) {
    memoryFault = 1;
    return NULL;
  }
  // Only DCAlias(gr.dc) follows the persistent surface. The gr.dc2
  // aliases used by render workers bind to the fresh frame instead.
  if (g->primary) g->dc.body = gxLayered() ? gxOverlay : demo.body;
  return &g->dc;
}
static int gxProjecting;
static CDC *gxTarget(I64 handle) {
  if (gxProjecting) {
    // A projection callback borrows the current renderer and mesh data.
    // Only matrix operations and device reads are safe until it returns.
    memoryFault = 1;
    return NULL;
  }
  CDC *dc = gxLookup(handle);
  if (!dc)
    return NULL;
  if (dc->body == demo.body)
    graphicStart();
  if (dc->body == gxOverlay)
    gxOverlayUsed = 1;
  gxThick = gxMeta(dc)->thick;
  gxAlt = -1;
  return dc;
}
static int gxRecord(CDC *dc, I64 x, I64 y, I64 w, I64 h) {
  GXDevice *m = gxMeta(dc);
  if (!(dc->flags & DCF_RECORD_EXTENTS))
    return 0;
  if (w > 0 && h > 0) {
    if (x < m->min_x)
      m->min_x = x;
    if (y < m->min_y)
      m->min_y = y;
    if (x + w - 1 > m->max_x)
      m->max_x = x + w - 1;
    if (y + h - 1 > m->max_y)
      m->max_y = y + h - 1;
  }
  return m == &gxMeasure;
}
