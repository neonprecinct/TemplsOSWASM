// Retain only the rows written by Adam/WallPaper.HC. The terminal's
// 80-column system report stays left aligned on wider screens. Its key
// field is anchored separately, at the right edge.
enum { WALL_LINES = TASK_SLOTS + 4, WALL_COLUMNS = 80 };
static struct {
  U32 top[WALL_COLUMNS], bottom[WALL_LINES][WALL_COLUMNS], key[18];
  int dirty, sampled, cols, rows, fps;
  U32 tasks;
  U64 progress[4], proc;
  U8 record, *button;
  U32 draw, click;
  int width, height;
} paper;

static void prepareWallpaper(void) {
  // StartOS creates the manager before the user tasks. Initialize its
  // control queue now, leaving user hash tables to the usual syncWorld.
  U8 *p = (U8 *)taskPtr(sys_winmgr_task);
  putWorld(p + OFF_tasks_addr, (U32)p, 8);
  putWorld(p + OFF_tasks_task_signature, GUEST_TASK_SIGNATURE, 4);
  putWorld(p + OFF_tasks_next_ctrl, (U32)(p + OFF_tasks_next_ctrl), 8);
  putWorld(p + OFF_tasks_last_ctrl, (U32)(p + OFF_tasks_next_ctrl), 8);
  syncWindowFields(sys_winmgr_task, 1);
  putWorld(world.wall, (U32)world.wallData, 8);
  memcpy(world.pageTerm, termButton, sizeof termButton);
}
static void collectWallpaper(void) {
  paper.proc = getWorld(world.graphics_coords + OFF_gr_fp_wall_paper, 8);
  U8 *c = (U8 *)(U32)getWorld((U8 *)taskPtr(sys_winmgr_task) + OFF_tasks_next_ctrl, 8);
  if (MSize(c) == GX_CTRL_SIZE) {
    paper.button = c;
    paper.draw = getWorld(c + GX_CTRL_draw_it, 8);
    paper.click = getWorld(c + GX_CTRL_left_click, 8);
    paper.width = getWorld(c + GX_CTRL_right, 8) - getWorld(c + GX_CTRL_left, 8) + 1;
    paper.height = getWorld(c + GX_CTRL_bottom, 8) - getWorld(c + GX_CTRL_top, 8) + 1;
  }
  paper.dirty = 1;
}

static void initWallpaper(void) {
  prepareWallpaper();
  isoRoutine("WallPaperInit",0,0,0,0,0,0);
  collectWallpaper();
}

// Keep the browser's local time and frame rate in one sample. Reading
// Date.now from each repaint could advance the seconds between fields.
API void stats(int m, int d, int wk, int min, int sec, int fps) {
  U8 *ds = world.pageClock[0];
  ds[OFF_pageClock_mon] = m;
  ds[OFF_pageClock_day_of_mon] = d;
  ds[OFF_pageClock_day_of_week] = wk;
  ds[OFF_pageClock_hour] = min / 60;
  ds[OFF_pageClock_min] = min % 60;
  ds[OFF_pageClock_sec] = sec;
  // A new browser has no timing interval yet. Keep zero out of the
  // frame-rate divisor used by the ODE solver.
  paper.fps = fps;
  if (fps > 0)
    putWorld(world.winmgr[0] + OFF_winmgr_fps, realBits(fps), 8);
  putWorld(world.pageFree, pool.alloced_u8s - pool.used_u8s, 8);
  paper.dirty = paper.sampled = 1;
}

static I64 wallString(I64 x, I64 y, I64 n, I64 attr, I64 address) {
  if ((U64)y >= text.rows || (U64)x >= text.cols || n <= 0)
    return 0;
  U32 *row;
  int width = WALL_COLUMNS;
  if (!y && x == text.cols - 18) {
    row = paper.key;
    width = 18;
    x = 0;
  } else if (!y)
    row = paper.top;
  else if (text.rows - 1 - y < WALL_LINES)
    row = paper.bottom[text.rows - 1 - y];
  else
    return 0;
  if (x >= width) return 0;
  if (n > width - x) n = width - x;
  U8 *s = checked(address, n, 0);
  if (!s) return 0;
  for (int i = 0; i < n; i++)
    row[x + i] = (attr & 0xff00) | (s[i] == 31 ? ' ' : s[i]);
  return 1;
}

static void paintWallpaper(CTask *task) {
  if (task != sys_winmgr_task || !paper.proc ||
      getWorld(world.graphics_coords + OFF_gr_fp_wall_paper, 8) != paper.proc)
    return;
  U32 live = 0;
  for (int i = 0; i < TASK_SLOTS; i++)
    if (TaskValidate(tasks + i))
      live |= 1U << i;
  for (int i = 0; i < 4; i++) {
    U64 value = getWorld(world.sys_progresses[i] + OFF_sys_progresses_val, 8);
    if (paper.progress[i] != value) paper.dirty = 1;
    paper.progress[i] = value;
  }
  U8 record = world.scrncast[0][OFF_scrncast_record];
  if (paper.dirty || paper.tasks != live || paper.cols != text.cols ||
      paper.rows != text.rows || paper.record != record || !equal((char *)world.pageKey, lastKey)) {
    paper.dirty = 0;
    paper.tasks = live;
    paper.cols = text.cols;
    paper.rows = text.rows;
    paper.record = record;
    memset(paper.top, 0, sizeof paper.top);
    memset(paper.bottom, 0, sizeof paper.bottom);
    memset(paper.key, 0, sizeof paper.key);
    memcpy(world.pageKey, lastKey, sizeof world.pageKey);
    putWorld(world.text[0] + OFF_text_rows, text.rows, 8);
    putWorld(world.text[0] + OFF_text_cols, text.cols, 8);
    if (!paper.sampled)
      putWorld(world.pageFree, pool.alloced_u8s - pool.used_u8s, 8);
    U8 *rate = world.winmgr[0] + OFF_winmgr_fps;
    U64 oldRate = getWorld(rate, 8);
    putWorld(rate, realBits(paper.fps), 8);
    wallSampling = 1;
    svc(paper.proc, taskPtr(task), 0, 0, 0, 0, 0);
    wallSampling = 0;
    putWorld(rate, oldRate, 8);
  }
  int w = text.cols < WALL_COLUMNS ? text.cols : WALL_COLUMNS;
  for (int x = 0; x < w; x++)
    if (paper.top[x]) cells[x] = paper.top[x];
  if (text.cols >= 18)
    for (int x = 0; x < 18; x++)
      if (paper.key[x]) cells[text.cols - 18 + x] = paper.key[x];
  for (int y = 0; y < WALL_LINES && y < text.rows - 1; y++) {
    U32 *row = cells + (text.rows - 1 - y) * text.cols;
    for (int x = 0; x < w; x++)
      if (paper.bottom[y][x]) row[x] = paper.bottom[y][x];
  }
}

// Re-anchor the original control using the bounds measured by
// TermBttnNew's SpriteExtents call. CtrlsUpdate supplies hit coordinates.
static U8 *termButtonControl(void) {
  U8 *c = paper.button;
  if (!c || panTextX || panTextY || MSize(c) != GX_CTRL_SIZE ||
      getWorld(c + GX_CTRL_draw_it, 8) != paper.draw ||
      getWorld(c + GX_CTRL_left_click, 8) != paper.click ||
      !(getWorld(c + GX_CTRL_flags, 8) & 1) ||
      (unsigned)(paper.width - 1) >= 64 || (unsigned)(paper.height - 1) >= 64)
    return NULL;
  int right = text.cols * 8 - 1, bottom = text.rows * 8 - 1;
  if (right < paper.width || bottom < paper.height)
    return NULL;
  if (getWorld(c + GX_CTRL_right, 8) != right ||
      getWorld(c + GX_CTRL_bottom, 8) != bottom) {
    putWorld(c + GX_CTRL_left, right - paper.width + 1, 8);
    putWorld(c + GX_CTRL_right, right, 8);
    putWorld(c + GX_CTRL_top, bottom - paper.height + 1, 8);
    putWorld(c + GX_CTRL_bottom, bottom, 8);
    isoRoutine("CtrlsUpdate", taskPtr(sys_winmgr_task), 0, 0, 0, 0, 0);
  }
  return c;
}
static int clickTermButton(int x, int y) {
  if ((unsigned)x >= text.cols*8 || (unsigned)y >= text.rows*8 ||
      !windowHit(sys_winmgr_task,x/8,y/8))
    return 0;
  int saved = fuel;
  fuel = 2000000;
  U8 *c = termButtonControl();
  int hit = c && isoRoutine("CtrlInside", (U32)c, x, y, 0, 0, 0);
  if (hit)
    svc(paper.click, (U32)c, x, y, TRUE, 0, 0);
  fuel = saved;
  return hit;
}
// Private command functions lose their slots when the next prompt
// compiles. The persistent background admits only linked, non-suspending
// callbacks installed by a source unit with retained images and globals.
static const struct { U32 wallpaper, draw, update, left; } wallHooks[] = {
#include "wallhooks.inc"
};
static int wallLinked(U32 id) {
  return (U32)(id-NATIVE_ID) < ITEMS(nativeDecls) &&
         tableSlot(id-NATIVE_ID) && !suspends(id-NATIVE_ID);
}
enum { WALL_CTRLS = 32 };
static U8 *wallCapture;
// Check the current CCtrl queue on every invocation. Removing a control
// or closing a source task must not leave a stale capture pointer.
static int wallControls(U8 **list) {
  U32 task = taskPtr(sys_winmgr_task), head = task + OFF_tasks_next_ctrl;
  U64 addr = getWorld((U8*)head,8);
  int count = 0;
  for (int n=0; addr!=head; n++) {
    if (n > WALL_CTRLS || addr > 0xffffffffU || available(addr,0) < GX_CTRL_SIZE ||
        MSize((U8*)(U32)addr) != GX_CTRL_SIZE) return 0;
    U8 *c = (U8*)(U32)addr;
    addr = getWorld(c+GX_CTRL_next,8);
    if (c == paper.button) continue;
    if (getWorld(c+GX_CTRL_win_task,8) != task) return 0;
    int known = 0;
    for (int i=0; i<ITEMS(wallHooks); i++) {
      if (!wallHooks[i].draw || getWorld(c+GX_CTRL_draw_it,8) != wallHooks[i].draw ||
          getWorld(c+GX_CTRL_update_derived_vals,8) != wallHooks[i].update ||
          getWorld(c+GX_CTRL_left_click,8) != wallHooks[i].left) continue;
      known = wallLinked(wallHooks[i].draw) && wallLinked(wallHooks[i].update) &&
              wallLinked(wallHooks[i].left);
    }
    if (!known || count >= WALL_CTRLS) return 0;
    if (getWorld(c+GX_CTRL_flags,8)&GX_CTRLF_SHOW) list[count++] = c;
  }
  return count;
}
static int wallPointer(int x,int y,int action) {
  if (action!=1 && !wallCapture) return 0;
  if (action==1 && !windowHit(sys_winmgr_task,x/8,y/8)) return 0;
  U8 *list[WALL_CTRLS];
  int count = wallControls(list);
  int saved = fuel, hit = 0;
  fuel = 2000000;
  for (int i=0; i<count; i++) {
    U8 *c = list[i];
    if (action==1 ? !isoRoutine("CtrlInside",(U32)c,x,y,0,0,0) : c!=wallCapture)
      continue;
    wallCapture = (getWorld(c+GX_CTRL_flags,8)&GX_CTRLF_CAPTURE_LEFT_MS) ? c : NULL;
    svc(getWorld(c+GX_CTRL_left_click,8),(U32)c,x,y,action!=0,0,0);
    hit = 1;
    break;
  }
  if (!action || !hit) wallCapture = NULL;
  fuel = saved;
  return hit;
}
// The idle browser only needs a wakeup when an installed source is
// animating. Mouse drags and changes to a window still redraw immediately.
static I64 wallDeadline = -1;
API int wallpaperDue(void) {
  return wallDeadline >= 0 && clockms() >= wallDeadline;
}
static void paintImageWallpaper(void) {
  wallDeadline = -1;
  static CDC layer;
  U64 fp = getWorld(world.graphics_coords + OFF_gr_fp_wall_paper,8);
  int registered = 0;
  for (int i=0; i<ITEMS(wallHooks); i++)
    if (fp == wallHooks[i].wallpaper && wallLinked(fp)) registered = 1;
  U8 *list[WALL_CTRLS];
  int count = wallControls(list), active = registered || count;
  int w = text.cols*8, h = text.rows*8;
  if (layer.body && (!active || layer.width != w || layer.height != h)) {
    Free(layer.body);
    layer.body = NULL;
    paper.dirty = 1;
  }
  if (!active || w <= 0 || h <= 0 || (U64)w*h > (1<<24)) return;
  if (!layer.body) {
    layer.body = MAlloc(w*h,sys_winmgr_task);
    if (!layer.body) return;
    layer.width = layer.width_internal = w;
    layer.height = h;
  }
  memset(layer.body,255,w*h);
  int thick = gxThick, alt = gxAlt;
  if (registered) {
    wallDeadline = (I64)clockms() + 33;
    gxWallTarget = &layer;
    svc(fp,taskPtr(sys_winmgr_task),0,0,0,0,0);
    gxWallTarget = NULL;
  }
  if (count && !trap && !memoryFault) {
    // A browser resize can happen between two commands. Publish its
    // current geometry before invoking the control's guest layout routine.
    syncWindowFields(sys_winmgr_task,1);
    isoRoutine("CtrlsUpdate",taskPtr(sys_winmgr_task),0,0,0,0,0);
    CDC *dc = DCAlias(&layer);
    if (dc) {
      gxMeta(dc)->owner = sys_winmgr_task;
      for (int i=0;i<count;i++)
        svc(getWorld(list[i]+GX_CTRL_draw_it,8),gxHandle(dc),(U32)list[i],0,0,0,0);
      DCDel(dc);
    }
  }
  gxThick = thick;
  gxAlt = alt;
  if (trap || memoryFault) return;
  U8 color = ((U8*)taskPtr(sys_winmgr_task))[OFF_tasks_text_attr] >> 4;
  for (int y=0; y<text.rows; y++)
    for (int x=0; x<text.cols; x++) {
      if (!windowHit(sys_winmgr_task,x,y)) continue;
      int changed = registered;
      for (int j=y*8; j<y*8+8; j++) {
        U8 *dst = frame.body+j*frame.width_internal+x*8;
        U8 *src = layer.body+j*w+x*8;
        for (int k=0;k<8;k++)
          if (src[k] < 16) {
            dst[k] = src[k];
            changed = 1;
          } else if (registered)
            dst[k] = color;
      }
      if (changed) overlay(x*8,y*8,8,8);
    }
}
// Composite the button only through uncovered desktop cells. Its small
// temporary DC keeps application graphics, attributes and handles intact.
static void paintTermButton(void) {
  paintImageWallpaper();
  U8 *c = termButtonControl();
  if (!c) return;
  int left = text.cols*8 - paper.width, top = text.rows*8 - paper.height;
  int visible = 0;
  for (int y = top / 8; !visible && y < text.rows; y++)
    for (int x = left / 8; x < text.cols; x++)
      if (windowHit(sys_winmgr_task, x, y)) visible = 1;
  if (!visible) return;
  CDC *dc = gxReserve();
  if (!dc) return;
  static U8 pixels[64*64];
  dc->width = dc->width_internal = dc->height = 64;
  dc->body = pixels;
  DCRst(dc);
  gxMeta(dc)->alias = 1;
  DCFill(dc, 255);
  int thick = gxThick, alt = gxAlt;
  putWorld(c + GX_CTRL_left, 0, 8);
  putWorld(c + GX_CTRL_top, 0, 8);
  svc(paper.draw, gxHandle(dc), (U32)c, 0, 0, 0, 0);
  putWorld(c + GX_CTRL_left, left, 8);
  putWorld(c + GX_CTRL_top, top, 8);
  gxThick = thick;
  gxAlt = alt;
  DCDel(dc);
  int painted = 0;
  for (int y = 0; y < paper.height; y++)
    for (int x = 0; x < paper.width; x++) {
      U8 color = pixels[y*64+x];
      if (color < 16 && windowHit(sys_winmgr_task, (left+x)/8, (top+y)/8)) {
        frame.body[(top+y)*frame.width_internal+left+x] = color;
        painted = 1;
      }
    }
  if (painted) overlay(left, top, paper.width, paper.height);
}
