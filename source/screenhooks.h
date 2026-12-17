// Each foreground module has its own JIT function numbers. Snapshot the
// callback slots at entry and restore them before discarding the module.
// The members may not be adjacent in another version of CGrGlbls.
typedef struct {
  U64 final, mouse, grab;
} ScreenHooks;
static ScreenHooks defaultHooks, savedHooks;
static int hooksLive, localPointer, desktopPointer;
static ScreenHooks screenHooks(void) {
  U8 *p = world.graphics_coords;
  return (ScreenHooks){getWorld(p + OFF_gr_fp_final_scrn_update, 8),
                       getWorld(p + OFF_gr_fp_draw_ms, 8),
                       getWorld(p + OFF_gr_fp_draw_grab_ms, 8)};
}
static void installHooks(ScreenHooks hooks) {
  U8 *p = world.graphics_coords;
  putWorld(p + OFF_gr_fp_final_scrn_update, hooks.final, 8);
  putWorld(p + OFF_gr_fp_draw_ms, hooks.mouse, 8);
  putWorld(p + OFF_gr_fp_draw_grab_ms, hooks.grab, 8);
}
static void initScreenHooks(void) {
  // GrUpdateTasks can run before the first browser paint.
  putWorld(world.graphics_coords + OFF_gr_win_uncovered_bitmap, (U32)&windowUncovered, 8);
  int final = findNative("WinFinalUpdate"), mouse = findNative("DrawStdMs");
  int grab = findNative("DrawGrabMs");
  memcpy(world.grabImage1, grabImage1, sizeof grabImage1);
  memcpy(world.grabImage2, grabImage2, sizeof grabImage2);
  memcpy(world.grabImage3, grabImage3, sizeof grabImage3);
  putWorld(world.graphics_coords + OFF_gr_empty_sprite, (U32)world.grabImage1, 8);
  // The initial off-screen sample in Adam/Win.HC makes the first
  // browser event a move even at logical coordinates (0,0).
  U8 *old = world.old_ms[0];
  const int points[] = {OFF_old_ms_pos, OFF_old_ms_pos_text, OFF_old_ms_presnap};
  for (int i=0;i<3;i++) {
    putWorld(old + points[i], -1000, 8);
    putWorld(old + points[i] + 8, -1000, 8);
    putWorld(old + OFF_old_ms_scale + 8*i, realBits(1.0), 8);
  }
  putWorld(old + OFF_old_ms_timestamp, GetTSC, 8);
  putWorld(old + OFF_old_ms_dbl_time, realBits(0.350), 8);
  old[OFF_old_ms_show] = 1;
  defaultHooks =
      (ScreenHooks){final < 0 ? 0 : NATIVE_ID + final, mouse < 0 ? 0 : NATIVE_ID + mouse,
                    grab < 0 ? 0 : NATIVE_ID + grab};
  installHooks(defaultHooks);
}
static void leaveScreenHooks(void) {
  if (hooksLive) {
    // On exit from a polling loop the matching pointer-up can arrive
    // at the shell. Do not carry that press into the next application.
    if ((localPointer || desktopPointer) && (mouseDown || mouseRight)) {
      U8 *scan = world.kbd[0] + OFF_kbd_scan_code;
      putWorld(scan, getWorld(scan, 8) & ~(3ULL << 16), 8);
      world.ms_hard[0][OFF_ms_hard_bttns] = world.ms_hard[0][OFF_ms_hard_bttns + 1] = 0;
      world.ms[0][OFF_ms_lb] = world.ms[0][OFF_ms_rb] = 0;
    }
    installHooks(savedHooks);
    // Detach only window controls created by this application surface.
    for (int k = 0; k < 2; k++) {
      U8 *c = (U8 *)gxBars.created[k];
      if (!c || MSize(c) != GX_CTRL_SIZE) continue;
      U8 *s = gxBars.owner + gxScrollOffset[k];
      if (getWorld(c + GX_CTRL_type,8) != gxScrollType[k] ||
          getWorld(c + GX_CTRL_state,8) != (U32)s) continue;
      if (queueNeighbors((U32)c)) {
        queueRem(c);
        Free(c);
      }
      memcpy(s,gxBars.previous[k],GX_SCROLL_SIZE);
    }
    gxEndGrab();
    memset(&gxBars,0,sizeof gxBars);
    gxBorderVisible = 0;
    // A trap can abort FileMgr before it detaches the CDocEntry tag.
    if (fmOwner) {
      fmOwner = NULL;
      putWorld(world.fm_ms_str, 0, 8);
      putWorld(world.fp_old_final_scrn_update, 0, 8);
    }
    hooksLive = localPointer = desktopPointer = 0;
  }
}
static void enterScreenHooks(void) {
  leaveScreenHooks();
  savedHooks = screenHooks();
  hooksLive = 1;
}
// Link the native pointer to the normal desktop and the guest pointer to
// its 640x480 graphics window. Leave window borders available for dragging.
API int localCursor(void) {
  return hooksLive && localPointer && graphicActive && question < 0 && !trap && !memoryFault;
}
