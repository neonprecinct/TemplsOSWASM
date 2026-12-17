#include "graphicsdc.inc"
static CDC *gxWallTarget;
#include "graphicstext.h"
I64 svc(I64, I64, I64, I64, I64, I64, I64);
// GrUpdateTaskWin passes the window task to its draw callback. Publish
// coordinates relative to its graphics surface for just this invocation,
// restoring the terminal's geometry before normal task processing resumes.
static const U32 gxWindowFields[] = {OFF_tasks_pix_left, OFF_tasks_pix_right, OFF_tasks_pix_width,
                        OFF_tasks_pix_top, OFF_tasks_pix_bottom, OFF_tasks_pix_height,
                        OFF_tasks_win_left, OFF_tasks_win_right, OFF_tasks_win_width,
                        OFF_tasks_win_top, OFF_tasks_win_bottom, OFF_tasks_win_height};
enum { GX_PIXELS = 6, GX_GEOMETRY = ITEMS(gxWindowFields) };
static void gxWindowEnter(U8 *p, CDC *dc, U64 *saved, int n) {
  const I64 local[] = {0, dc->width - 1, dc->width, 0, dc->height - 1, dc->height,
                       0,dc->width/8-1,dc->width/8,0,dc->height/8-1,dc->height/8};
  for (int i = 0; i < n; i++) {
    saved[i] = getWorld(p + gxWindowFields[i], 8);
    putWorld(p + gxWindowFields[i], local[i], 8);
  }
}
static void gxWindowLeave(U8 *p, U64 *saved, int n) {
  for (int i = 0; i < n; i++)
    putWorld(p + gxWindowFields[i], saved[i], 8);
}

// DocTermNew initializes these controls on desktop tasks. A temporary
// graphics window needs its own pair when a user program supplies scroll
// ranges. Keep any controls already installed by the caller.
static struct {
  U8 *owner;
  U32 created[2];
  U8 previous[2][GX_SCROLL_SIZE];
  int initialized, grabActive, grabbing;
  I64 originX, originY;
  U64 originZ;
} gxBars;
#include "graphicsgrab.inc"
static void gxEndGrab(void) {
  if (!gxBars.grabActive) return;
  gxBars.grabActive = gxBars.grabbing = 0;
  world.winmgr[0][OFF_winmgr_grab_scroll_closed] = 0;
  world.winmgr[0][OFF_winmgr_grab_scroll] = 0;
}
static int gxGrabEvent(int type,int x,int y) {
  U8 *p = gxBars.owner;
  if (!p || J.drawOwner != (U32)p || J.modalStart || J.capturedCtrl ||
      !(getWorld(world.kbd[0] + OFF_kbd_scan_code,8) & GX_SCF_CTRL) ||
      (getWorld(p+OFF_tasks_win_inhibit,4) &
       (GX_WIF_SELF_GRAB_SCROLL | GX_WIF_FOCUS_TASK_GRAB_SCROLL))) {
    gxEndGrab();
    return 0;
  }
  gxBars.grabActive = 1;
  world.winmgr[0][OFF_winmgr_grab_scroll] = 1;
  if (type == 5) {
    gxBars.grabbing = 1;
    gxBars.originZ = getWorld(world.ms[0]+OFF_ms_pos+16,8)-getWorld(p+OFF_tasks_scroll_z,8);
    gxBars.originX = gxGrabStart(x,getWorld(p+OFF_tasks_scroll_x,8));
    gxBars.originY = gxGrabStart(y,getWorld(p+OFF_tasks_scroll_y,8));
  } else if (type == 9) {
    gxBars.grabbing = 0;
    putWorld(p+OFF_tasks_scroll_x,0,8);
    putWorld(p+OFF_tasks_scroll_y,0,8);
    putWorld(p+OFF_tasks_scroll_z,0,8);
  }
  if (gxBars.grabbing) {
    putWorld(p+OFF_tasks_scroll_x,gxGrabMove(x,gxBars.originX),8);
    putWorld(p+OFF_tasks_scroll_y,gxGrabMove(y,gxBars.originY),8);
    if (type == 6) gxBars.grabbing = 0;
  }
  world.winmgr[0][OFF_winmgr_grab_scroll_closed] = gxBars.grabbing;
  return 1;
}
static const U32 gxScrollOffset[] = {OFF_tasks_horz_scroll, OFF_tasks_vert_scroll};
static const int gxScrollType[] = {GX_CTRLT_WIN_HSCROLL, GX_CTRLT_WIN_VSCROLL};
static void gxInitScroll(U8 *p) {
  if (gxBars.initialized || p != gxBars.owner || !drawingWin.framed ||
      p[OFF_tasks_display_flags] & (1 << GX_DISPLAYf_NO_BORDER) ||
      getWorld(p + OFF_tasks_win_inhibit,4) & GX_WIF_SELF_GRAB_SCROLL)
    return;
  int active = 0;
  for (int k = 0; k < 2; k++) {
    U8 *s = p + gxScrollOffset[k];
    if ((I64)getWorld(s+GX_SCROLL_max,8) > (I64)getWorld(s+GX_SCROLL_min,8))
      active = 1;
  }
  if (!active) return;
  gxBars.initialized = 1;
  U32 before[2];
  for (int k = 0; k < 2; k++)
    before[k] = isoRoutine("CtrlFindUnique",(U32)p,gxScrollType[k],0,0,0,0);
  isoRoutine("WinScrollsInit",(U32)p,0,0,0,0,0);
  for (int k = 0; k < 2; k++)
    if (!before[k])
      gxBars.created[k] = isoRoutine("CtrlFindUnique",(U32)p,gxScrollType[k],0,0,0,0);
}
static void gxDrawDocument(CDC *dc,U8 *owner);
static void gxDrawWindow(CTask *task, CDC *dc, U64 fp) {
  U8 *p = (U8 *)taskPtr(task);
  U64 saved[GX_GEOMETRY];
  gxWindowEnter(p, dc, saved, GX_GEOMETRY);
  gxBorderVisible = 0;
  if (!gxBars.owner) {
    gxBars.owner = p;
    for (int k = 0; k < 2; k++)
      memcpy(gxBars.previous[k],p+gxScrollOffset[k],GX_SCROLL_SIZE);
  }
  gxTextActive=0;
  memset(gxTextBase,0,gxRows()*gxCols()*sizeof(U32));
  memset(gxTextDirty,0,gxRows()*gxCols());
  // Keep controls on the same local surface as the task. GrUpdateTaskWin
  // draws them after draw_it with the window scroll offsets removed.
  U8 *head = p + OFF_tasks_next_ctrl;
  I64 first = getWorld(head, 8);
  int controls = first && first != (U32)head;
  if (controls)
    isoRoutine("CtrlsUpdate", taskPtr(task), 0, 0, 0, 0, 0);
  U64 previous = getWorld(world.sys_task_being_scrn_updated, 8);
  putWorld(world.sys_task_being_scrn_updated, (U32)p, 8);
  // DCAlias(gr.dc2,task) binds this context to the drawn task. A job
  // submitted during draw_it may be executing under a different Fs.
  gxMeta(dc)->owner = task;
  gxMeta(dc)->window = p;
  // The application may be asleep inside a different call to
  // the same Line routine. A synchronous draw visitor must not read
  // its PC, write its locals, or interpret that wait as a suspension.
  static PausedChain drawChain;
  PausedChain *caller=chain;
  int waiting=question;
  chain=&drawChain;
  memset(staticPC,255,sizeof staticPC);
  question=0;
  // Keep document layout and draw_it in the same coordinate system.
  // DocRecalc uses native continuation slots even for synchronous
  // normal layout. Isolate those slots from the caller's pending sleep.
  gxDrawDocument(dc,p);
  if (!question && !memoryFault && !trap)
    svc(CB_CALL + fp, taskPtr(task), gxHandle(dc), 0, 0, 0, 0);
  if (question) memoryFault=1;
  question=waiting;
  chain=caller;
  gxMeta(dc)->window = NULL;
  if (TaskValidate(task) && !memoryFault && !trap) gxInitScroll(p);
  if ((controls || gxBars.initialized) && TaskValidate(task)) {
    isoRoutine("WinScrollNull", (U32)p, (U32)world.saved_scroll, 0, 0, 0, 0);
    isoRoutine("DrawCtrls", (U32)p, 0, 0, 0, 0, 0);
    isoRoutine("WinScrollRestore", (U32)p, (U32)world.saved_scroll, 0, 0, 0, 0);
  }
  putWorld(world.sys_task_being_scrn_updated, previous, 8);
  // GrUpdateTasks steps the owner after drawing. No other task may
  // borrow the active prompt's table of JIT derivative functions.
  U8 *odes = p + OFF_tasks_next_ode;
  if (!screenUpdating && TaskValidate(task) && getWorld(odes, 8) != (U32)odes) {
    U8 *mgr = world.winmgr[0];
    putWorld(mgr + OFF_winmgr_ode_time, 0, 8);
    isoRoutine("GrUpdateTaskODEs", taskPtr(task), 0, 0, 0, 0, 0);
    putWorld(mgr + OFF_winmgr_last_ode_time, getWorld(mgr + OFF_winmgr_ode_time, 8), 8);
  }
  gxWindowLeave(p, saved, GX_GEOMETRY);
}

static I64 gxField(I64 handle, I64 which, I64 value, int writing) {
  CDC *dc = writing ? gxTarget(handle) : gxLookup(handle);
  if (!dc)
    return 0;
  GXDevice *m = gxMeta(dc);
  if ((U64)which >= 256) {
    int shift = (which >> 8) & 255;
    int bits = (U64)which >> 16;
    which &= 255;
    if ((which != GX_COLOR && which != GX_BACKGROUND && which != GX_COLOR2) ||
        (bits != 8 && bits != 16) || shift > 32 - bits || shift % bits)
      return 0;
    U32 mask = (1U << bits) - 1;
    U32 pen = which == GX_COLOR ? m->ink : which == GX_COLOR2 ? (U32)dc->color2 : m->bkcolor;
    if (writing) {
      pen = (pen & ~(mask << shift)) | (((U32)value & mask) << shift);
      if (which == GX_COLOR) {
        m->ink = pen;
        dc->color = (U8)pen;
      } else if (which == GX_COLOR2)
        dc->color2 = pen;
      else
        m->bkcolor = pen;
    }
    return (pen >> shift) & mask;
  }
  if (writing) {
    switch (which) {
    case GX_CUR_X: return m->cur_x = (I32)value;
    case GX_CUR_Y: return m->cur_y = (I32)value;
    case GX_CUR_Z: return m->cur_z = (I32)value;
    case GX_NEAREST: return m->nearest_dist = value;
    case GX_MINX: return m->min_x = value;
    case GX_MINY: return m->min_y = value;
    case GX_MAXX: return m->max_x = value;
    case GX_MAXY: return m->max_y = value;
    case GX_LS_X: return gxLight(dc)->x = (I32)value;
    case GX_LS_Y: return gxLight(dc)->y = (I32)value;
    case GX_LS_Z: return gxLight(dc)->z = (I32)value;
    case GX_TRANSFORM:
      if (value == CB_BUILTIN + 1355) value = 0;
      if (value && !gxValidCallback(value, programHeap, 4)) {
        memoryFault = 1;
        return 0;
      }
      m->transformHeap = programHeap;
      m->transform = value;
      break;
    case GX_LIGHTING:
      if (value == CB_BUILTIN + 1365) value = 0;
      if (value && !gxValidCallback(value, programHeap, 5)) {
        memoryFault = 1;
        return 0;
      }
      m->lightingHeap = programHeap;
      m->lighting = value;
      break;
    case GX_DEPTH:
      if (value != (U32)dc->depth_buf) {
        I32 *p = value ? (I32 *)checked(value, 4LL * dc->width_internal * dc->height, 1) : NULL;
        if (value && !p) return 0;
        dc->depth_buf = p;
        m->sharedDepth = p != NULL;
      }
      break;
    case GX_BACKGROUND:
      m->bkcolor = value;
      break;
    case GX_HITS:
      m->collision_cnt = value;
      break;
    case GX_PROBABILITY:
      m->probability = value;
      break;
    case GX_SX: m->sym.sx=(I32)value; break;
    case GX_SY: m->sym.sy=(I32)value; break;
    case GX_SZ: m->sym.sz=(I32)value; break;
    case GX_SNX: m->sym.snx=value; break;
    case GX_SNY: m->sym.sny=value; break;
    case GX_SNZ: m->sym.snz=value; break;
    case GX_NORM:
      m->r_norm = value;
      break;
    case GX_X0:
      m->x0 = value;
      break;
    case GX_Y0:
      m->y0 = value;
      break;
    case GX_CDT:
      m->cdt = value;
      break;
    case GX_DBZ:
      m->db_z = value;
      break;
    case GX_FLAGS:
      dc->flags = (U32)value;
      break;
    case GX_X:
      m->x = (I32)value;
      break;
    case GX_Y:
      m->y = (I32)value;
      break;
    case GX_Z:
      m->z = (I32)value;
      break;
    case GX_R:
      if (value) {
        I64 *p = (I64 *)checked(value, 128, 0);
        if (p)
          m->r = p;
      } else
        m->r = NULL;
      break;
    case GX_COLOR2: return dc->color2 = (U32)value;
    case GX_COLOR:
      m->ink = value;
      dc->color = (U8)value;
      break;
    case GX_THICK:
      m->thick = ClampI64(value, 1, 63);
      break;
    case GX_BRUSH:
      m->brush = value;
      break;
    default:
      memoryFault = 1;
      return 0;
    }
  }
  switch (which) {
  case GX_BODY:
    if (dc->body == demo.body || !checked((U32)dc->body, dc->width_internal * dc->height, 1)) {
      memoryFault = 1;
      return 0;
    }
    return (U32)dc->body;
  case GX_MEM_TASK:
  case GX_WIN_TASK: return taskPtr(gxOwner(dc));
  case GX_SX: return m->sym.sx;
  case GX_SY: return m->sym.sy;
  case GX_SZ: return m->sym.sz;
  case GX_SNX: return m->sym.snx;
  case GX_SNY: return m->sym.sny;
  case GX_SNZ: return m->sym.snz;
  case GX_CUR_X: return m->cur_x;
  case GX_CUR_Y: return m->cur_y;
  case GX_CUR_Z: return m->cur_z;
  case GX_NEAREST: return m->nearest_dist;
  case GX_LS_PTR: return (U32)gxLight(dc);
  case GX_LS_X: return gxLight(dc)->x;
  case GX_LS_Y: return gxLight(dc)->y;
  case GX_LS_Z: return gxLight(dc)->z;
  case GX_TRANSFORM:
    if (!m->transform) return CB_BUILTIN + 1355;
    if (gxValidCallback(m->transform,m->transformHeap,4)) return m->transform;
    memoryFault = 1;
    return 0;
  case GX_LIGHTING:
    if (!m->lighting) return CB_BUILTIN + 1365;
    if (gxValidCallback(m->lighting,m->lightingHeap,5)) return m->lighting;
    memoryFault = 1;
    return 0;
  case GX_BACKGROUND:
    return m->bkcolor;
  case GX_HITS:
    return m->collision_cnt;
  case GX_PROBABILITY:
    return m->probability;
  case GX_X0:
    return m->x0;
  case GX_Y0:
    return m->y0;
  case GX_CDT:
    return m->cdt;
  case GX_DBZ:
    return m->db_z;
  case GX_X:
    return m->x;
  case GX_Y:
    return m->y;
  case GX_Z:
    return m->z;
  case GX_R:
    return (U32)gxMatrix(dc);
  case GX_NORM:
    return m->r_norm;
  case GX_DEPTH:
    return (U32)dc->depth_buf;
  case GX_COLOR2: return (U32)dc->color2;
  case GX_COLOR:
    return (m->ink & ~15U) ? m->ink : dc->color;
  case GX_THICK:
    return m->thick;
  case GX_BRUSH:
    return m->brush;
  case GX_FLAGS:
    return dc->flags;
  case GX_MINX:
    return m->min_x;
  case GX_MINY:
    return m->min_y;
  case GX_MAXX:
    return m->max_x;
  case GX_MAXY:
    return m->max_y;
  case GX_WIDTH:
    return dc->width;
  case GX_HEIGHT:
    return dc->height;
  case GX_STRIDE:
    return dc->width_internal;
  }
  return 0;
}
static int gxExtents(I64 sprite, I64 a, I64 b, I64 c, I64 d) {
  I64 x1, x2, y1, y2;
  if (!SpriteExtents(sprite, &x1, &x2, &y1, &y2))
    return 0;
  I64 p[] = {a, b, c, d}, values[] = {x1, x2, y1, y2};
  for (int i = 0; i < 4; i++)
    if (p[i]) {
      U8 *out = checked(p[i], 8, 1);
      if (!out)
        return 0;
      memcpy(out, values + i, 8);
    }
  return 1;
}
static I64 gxBlot(I64 handle, I64 x, I64 y, I64 img) {
  CDC *dc = gxTarget(handle), *src = gxLookup(img);
  return dc && src ? GrBlot(dc, graphicCoord(x), graphicCoord(y), src) : 0;
}
static Bool gxBrushPlot(U8 *data, I64 x, I64 y, I64 z) {
  CDC *dc = (CDC *)data;
  CDC *brush = gxLookup(gxMeta(dc)->brush);
  if (!brush || brush == dc)
    return FALSE;
  for (int v = 0; v < brush->height; v++)
    if ((U64)(v + y) < dc->height)
      for (int u = 0; u < brush->width; u++)
        if ((U64)(u + x) < dc->width && brush->body[v * brush->width_internal + u])
          GrPlot0(dc, u + x, v + y);
  return TRUE;
}
static I64 graphicsBase(I64 id, I64 a, I64 b, I64 c, I64 d, I64 e, I64 f) {
  if (id == DC) {
    CDC *src = gxLookup(a);
    CTask *task = b ? gxTaskByPtr(b) : (Fs == &program ? sys_focus_task : Fs);
    if ((a==0 || a==1) && gxWallTarget && task == sys_winmgr_task)
      src = gxWallTarget;
    CDC *copy = src && task ? DCAlias(src) : NULL;
    if (copy) {
      gxMeta(copy)->owner = task;
      // GrDC.HC DCAlias copies the underlying surface's depth buffer
      // along with its pixels. The owner alone frees the borrowed buffer.
      if (src->depth_buf && checked((U32)src->depth_buf,
                                    4LL * src->width_internal * src->height, 1)) {
        copy->depth_buf = src->depth_buf;
        gxMeta(copy)->sharedDepth = 1;
      }
      gxMeta(copy)->primary = (!a && (src == &demo || src == &gxScreen.dc)) ||
                              (a > 1 && gxMeta(src)->primary);
      // An included application taking a screen alias addresses the local
      // graphics window. Preserve an explicitly sized text layer, if any.
      if (J.included && (src == &demo || src == &gxScreen.dc) && !J.layerCols && !J.layerRows) {
        J.layerCols = src->width / FONT_WIDTH;
        J.layerRows = src->height / FONT_HEIGHT;
      }
    }
    return gxHandle(copy);
  }
  if (id == CIRCLE) {
    CDC *dc = gxTarget((U32)a);
    I64 x = graphicCoord((I32)(a >> 32)), y = graphicCoord((I32)b);
    I64 radius = gxRad((I16)c), step = (I16)(c >> 48);
    F64 start = gxAngle(e), length = gxAngle(f);
    if (!dc || length < 0 || length > GX_TAU*16 || step < -2048 || step > 2048)
      return 0;
    if (gxMeta(dc)->brush)
      return Circle((U8 *)dc, x, y, 0, radius, gxBrushPlot, step, start, length);
    return GrCircle(dc, x, y, radius, step, start, length);
  }
  CDC *dc = id == READPIX ? gxLookup(a) : gxTarget(a);
  if (!dc)
    return 0;
  b = graphicCoord(b);
  c = graphicCoord(c);
  d = graphicCoord(d);
  if(id!=FLOOD)e = graphicCoord(e);
  switch (id) {
  case READPIX:
    gxWindowPan(dc, &b, &c);
    return GrPeek(dc, b, c);
  case POINT:
    gxWindowPan(dc, &b, &c);
    gxRecord(dc, b, c, 1, 1);
    return GrPlot(dc, b, c);
  case LINE:
    gxWindowPan(dc, &b, &c);
    gxWindowPan(dc, &d, &e);
    if (dc->flags & DCF_RECORD_EXTENTS) {
      gxRecord(dc, b, c, 1, 1);
      gxRecord(dc, d, e, 1, 1);
    }
    return GrLine(dc, b, c, d, e, gxStep(f), 0);
  case BOX:
    gxWindowPan(dc, &b, &c);
    gxRecord(dc, b, c, d, e);
    return gxFlatRect(dc,b,c,d,e);
  case FLOOD: {
    I32 *db=f?(I32 *)checked(f,4LL*dc->width_internal*dc->height,1):NULL;
    if(f && !db)return 0;
    return GrFloodFill(dc, b, c, d, e, db);
  }
  case FILL:
    DCFill(dc, c ? (U8)b : PICTURE_TRANSPARENT);
    return 0;
  }
  return 0;
}
