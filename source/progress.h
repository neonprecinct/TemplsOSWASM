// Invoke the linked Adam/Win.HC routine on an independent graphics surface.
// Do not let the display pass overwrite a program's DC or reserve a handle
// while the user is running other commands.
static void drawProgress(void) {
  int active = 0;
  if (trap || memoryFault || exceptionPending || reentry)
    return;
  for (int i = 0; i < ITEMS(world.sys_progresses); i++) {
    U8 *p = world.sys_progresses[i];
    if (getWorld(p + OFF_sys_progresses_max, 8)) {
      int j = OFF_sys_progresses_desc;
      while (j < sizeof world.sys_progresses[i] && p[j])
        j++;
      if (j == sizeof world.sys_progresses[i])
        return;
      active++;
    }
  }
  ScreenHooks hooks = screenHooks();
  int local = hooksLive && graphicActive && (question < 0 || anim);
  int cursor = localCursor();
  if (!hooks.final || hooks.final >= CB_CALL)
    return;
  if (!active && !cursor && hooks.final == defaultHooks.final &&
      !world.ms_grid[0][OFF_ms_grid_show] && !world.ms_grid[0][OFF_ms_grid_coord])
    return;
  // The live FileMgr drag label is a desktop overlay. Its packed
  // coordinates can be outside the centered 640x480 application surface.
  int desktop = !local && fmOwner && getWorld(world.fm_ms_str, 8);
  CDC *dc = gxReserve();
  if (!dc)
    return;
  static U8 pixels[640 * 480];
  dc->width = dc->width_internal = desktop ? frame.width_internal : 640;
  dc->height = desktop ? frame.height : 480;
  dc->body = desktop ? frame.body : pixels;
  DCRst(dc);
  gxMeta(dc)->alias = 1;
  if (!desktop)
    DCFill(dc, 255);
  int savedFuel = fuel, thick = gxThick, alt = gxAlt;
  fuel = 2000000;
  U8 *ms = world.ms[0];
  U8 show = ms[OFF_ms_show];
  if (!cursor)
    ms[OFF_ms_show] = 0;
  CTask *saved = Fs;
  if (hooksLive && TaskValidate(activeCommand.owner))
    Fs = activeCommand.owner;
  U32 handle = gxHandle(dc);
  svc(CB_CALL + hooks.final, handle, 0, 0, 0, 0, 0);
  Fs = saved;
  if (!cursor)
    ms[OFF_ms_show] = show;
  fuel = savedFuel;
  gxThick = thick;
  gxAlt = alt;
  if (gxHandle(dc) == handle)
    DCDel(dc);
  int w = frame.width_internal, h = frame.height, left = (w - 640) / 2, top = (h - 480) / 2;
  if (desktop) {
    if (active || world.ms_grid[0][OFF_ms_grid_show] || world.ms_grid[0][OFF_ms_grid_coord] ||
        getWorld(world.fp_old_final_scrn_update, 8) != defaultHooks.final)
      overlay(0, 0, w, h);
    else
      overlay(getWorld(ms + OFF_ms_pos, 8), getWorld(ms + OFF_ms_pos + 8, 8), w, 8);
    return;
  }
  if (local) {
    left = drawingWin.x;
    top = drawingWin.y;
  }
  for (int y = 0; y < 480; y++) {
    if (top + y < 0 || top + y >= h)
      continue;
    int lx = 640, rx = -1;
    for (int x = 0; x < 640; x++) {
      U8 color = pixels[640 * y + x];
      if (color == 255 || x + left < 0 || x + left >= w)
        continue;
      frame.body[(top + y) * w + left + x] = color & 15;
      if (x < lx)
        lx = x;
      rx = x;
    }
    if (rx >= lx)
      overlay(left + lx, top + y, rx - lx + 1, 1);
  }
}
