// The desktop uses the actual V5.03 task ring. Only the retained text
// cells, document objects and foreground callback table are private.
static int screenDraw, screenRaw;
static int foregroundLayers(void);

#include "wallpaper.h"

static void screenTask(int op, I64 addr) {
  if (op == 5) {
    if (screenUpdating) {
      CTask *save = Fs;
      screenRaw = foregroundLayers();
      Fs = save;
    }
    return;
  }
  if (!addr)
    return;
  CTask *t = gxTaskByPtr(addr);
  if (!TaskValidate(t) || t->closed)
    return;
  switch (op) {
  case 9:
    sys_focus_task = t;
    break;
  case 0:
    TextBorder(sys_winmgr_task, t->win_left, t->win_right, t->win_top, t->win_bottom,
               t->border_attr, t == sys_focus_task);
    break;
  case 1: {
    // During a wait the guest owns its task colors until commitWorld.
    // Only the terminal displaying this output document inherits them.
    U8 *p = (U8 *)addr;
    U8 attr = question < 0 && J.outputDoc &&
              J.outputDoc == getWorld(p+OFF_tasks_display_doc,8)
                  ? p[OFF_tasks_text_attr] : t->text_attr;
    TextRect(t->win_left, t->win_right, t->win_top, t->win_bottom, attr << 8);
    break;
  }
  case 2:
    if (screenUpdating) paintWallpaper(t);
    break;
  case 3:
    DocUpdateTaskDocs(t);
    if (screenUpdating && t->display_doc && t->display_doc->np &&
        pictureCount < TASK_SLOTS && !queuedPictures(t))
      pictureQueue[pictureCount++] = (ScreenPictures){t, t->display_doc};
    break;
  case 4:
    if (screenUpdating && screenDraw && J.drawOwner == addr) {
      CTask *saved = Fs;
      Fs = t;
      svc(GX_DRAW_TASK, 0, 0, 0, 0, 0, 0);
      Fs = saved;
    }
    break;
  }
}
static void publishScreenRing(void) {
  // Only synchronize the links and display bits managed by the window
  // queue. The paused guest owns its other fields until it returns.
  for (int i = 0; i < TASK_SLOTS; i++) {
    CTask *t = tasks + i;
    if (!TaskValidate(t))
      continue;
    U8 *p = world.tasks[i];
    putWorld(p + OFF_tasks_addr, (U32)p, 8);
    putWorld(p + OFF_tasks_task_signature, GUEST_TASK_SIGNATURE, 4);
    putWorld(p + OFF_tasks_next_task, taskPtr(t->next_task), 8);
    putWorld(p + OFF_tasks_last_task, taskPtr(t->last_task), 8);
    putWorld(p + OFF_tasks_win_z_num, windowRank[i], 2);
    int mask = (1 << DISPLAYf_SHOW) | (1 << DISPLAYf_NO_BORDER);
    p[OFF_tasks_display_flags] =
        (p[OFF_tasks_display_flags] & ~mask) | (t->closed ? 0 : t->display_flags & mask);
  }
}
static void composeTasks(int draw) {
  publishScreenRing();
  putWorld(world.graphics_coords + OFF_gr_win_uncovered_bitmap, (U32)&windowUncovered, 8);
  int remaining = fuel, fault = memoryFault, exception = exceptionPending;
  fuel = 2000000;
  memoryFault = exceptionPending = 0;
  screenDraw = draw && !trap && !fault;
  pictureCount = 0;
  screenUpdating = 1;
  screenRaw = 0;
  isoRoutine("GrUpdateScrn", 0, 0, 0, 0, 0, 0);
  screenUpdating = 0;
  putWorld(world.sys_task_being_scrn_updated, 0, 8);
  fuel = remaining;
  memoryFault |= fault;
  exceptionPending |= exception;
}
