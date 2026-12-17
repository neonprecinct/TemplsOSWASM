// The two-level menu and its selection are the guest's CMenu and
// CMenuEntry. Hold only screen coordinates between browser events.
// No CMenuEntry pointer is carried across a return to a running program.
static struct {
  int open, held, x, y;
  U32 menu;
  CTask *owner;
} pull;

static void closePull(void) {
  memset(&pull, 0, sizeof pull);
  putWorld(world.sys_cur_submenu_entry, 0, 8);
  world.winmgr[0][OFF_winmgr_show_menu] = 0;
}
static int menuEntriesOK(U64 addr, int top, int *limit) {
  // A program may have freed or changed these links while waiting.
  while (addr) {
    U8 *entry = (U8 *)(U32)addr;
    if (addr > 0xffffffffU || --*limit < 0 || MSize(entry) != PM_SIZE_CMenuEntry ||
        entry[PM_CMenuEntry_name+31]) return 0;
    if (top && !menuEntriesOK(getWorld(entry + PM_CMenuEntry_sub, 8), 0, limit))
      return 0;
    addr = getWorld(entry + PM_CMenuEntry_next, 8);
  }
  return 1;
}
static U32 pullOwnerMenu(int create) {
  if (question >= 0 || trap || memoryFault || exceptionPending || reentry ||
      !sys_focus_task || sys_focus_task != activeCommand.owner ||
      !TaskValidate(sys_focus_task)) return 0;
  U8 *task = (U8 *)taskPtr(sys_focus_task);
  if (getWorld(task + OFF_tasks_win_inhibit, 4) & 0x20000) return 0;
  U64 menu = getWorld(task + OFF_tasks_cur_menu, 8);
  // FileMgr deliberately detaches the caller's menu during GetMsg.
  // A missing or malformed manager menu must not expose editor actions.
  if (!menu && fmOwner && question == -2) return 0;
  if (create && !menu && macroEditor()) {
    // The host terminal has a retained document. Materialize the original
    // DocTermNew menu only when an editor needs the packed representation.
    // An edited or missing menu must not throw into a suspended Ed.
    // Preserve the interrupted task's exception record and compiler cursor.
    U8 record[OFF_tasks_catch_except + 1 - OFF_tasks_except_rbp];
    memcpy(record, task + OFF_tasks_except_rbp, sizeof record);
    int savedPos = pos;
    U8 *path = StrNew((U8 *)"::/Doc/EdPullDown.DD", Fs);
    if (path) {
      managerCompiling++;
      menu = isoRoutine("MenuFile", (U32)path, 0, taskPtr(Fs), 0, 0, 0);
      managerCompiling--;
      Free(path);
    }
    pos = savedPos;
    memcpy(task + OFF_tasks_except_rbp, record, sizeof record);
    if (memoryFault || trap || exceptionPending) {
      memoryFault = trap = exceptionPending = 0;
      return 0;
    }
    if (!menu || menu > 0xffffffffU || MSize((U8 *)(U32)menu) != PM_SIZE_CMenu) return 0;
    if (!getWorld((U8 *)(U32)menu + PM_CMenu_sub, 8)) {
      isoRoutine("MenuDel", menu, 0, 0, 0, 0, 0);
      return 0;
    }
    putWorld(task + OFF_tasks_cur_menu, menu, 8);
  }
  // DrawMenu and WinKeyNavMenu use MenuTask, which can walk up to a
  // parent's menu. Validate that same path before either guest call.
  // The focused child still receives TaskMsg on selection.
  for (int hops = 0; !menu; ++hops) {
    U64 parent = getWorld(task + OFF_tasks_parent_task, 8);
    if (!parent || hops >= TASK_SLOTS || !gdTask(parent)) return 0;
    task = (U8 *)(U32)parent;
    menu = getWorld(task + OFF_tasks_cur_menu, 8);
  }
  if (menu > 0xffffffffU || MSize((U8 *)(U32)menu) != PM_SIZE_CMenu) return 0;
  U64 first = getWorld((U8 *)(U32)menu + PM_CMenu_sub, 8);
  int limit = 512;
  return first && menuEntriesOK(first, 1, &limit) ? menu : 0;
}
static int openPull(int x) {
  CTask *saved = Fs;
  int budget = fuel;
  fuel = 2000000;
  Fs = sys_focus_task;
  U32 menu = pullOwnerMenu(1);
  Fs = saved;
  fuel = budget;
  if (!menu) return 0;
  pull.owner = sys_focus_task;
  pull.menu = menu;
  pull.x = x;
  pull.y = 0;
  pull.open = 1;
  world.winmgr[0][OFF_winmgr_show_menu] = 1;
  return 1;
}
static U8 *renderPull(int scan) {
  if (!pull.open) return NULL;
  if (pull.owner != sys_focus_task || pullOwnerMenu(0) != pull.menu) {
    closePull();
    return NULL;
  }
  CDC *dc = gxReserve();
  if (!dc) {closePull();return NULL;}
  dc->width = dc->width_internal = frame.width_internal;
  dc->height = frame.height;
  dc->body = frame.body;
  DCRst(dc);
  gxMeta(dc)->alias = 1;
  CTask *saved = Fs;
  int remaining = fuel, thick = gxThick, alt = gxAlt;
  fuel = 2000000;
  Fs = sys_focus_task;
  U8 *pos = world.ms[0] + OFF_ms_pos;
  U64 x = getWorld(pos, 8), y = getWorld(pos+8, 8);
  putWorld(pos, pull.x, 8);
  putWorld(pos+8, pull.y, 8);
  if (scan) {
    // One invocation handles the current key. A real wait inside the
    // original repeat loop would prevent the next browser key event.
    U8 *map = world.kbd[0] + OFF_kbd_down_bitmap;
    U8 down[32];
    memcpy(down, map, sizeof down);
    memset(map, 0, sizeof down);
    map[scan>>3] = 1u << (scan & 7);
    isoRoutine("WinKeyNavMenu",0,0,0,0,0,0);
    memcpy(map, down, sizeof down);
    pull.x = getWorld(pos, 8);
    pull.y = getWorld(pos+8, 8);
  }
  putWorld(world.sys_cur_submenu_entry, 0, 8);
  isoRoutine("DrawMenu", gxHandle(dc), 0, 0, 0, 0, 0);
  U32 selected = getWorld(world.sys_cur_submenu_entry, 8);
  if (scan && !selected) pull.y = 0;
  putWorld(pos, x, 8);
  putWorld(pos+8, y, 8);
  Fs = saved;
  fuel = remaining;
  gxThick = thick;
  gxAlt = alt;
  DCDel(dc);
  overlay(0, 0, frame.width_internal, frame.height);
  return selected && MSize((U8 *)selected) == PM_SIZE_CMenuEntry ? (U8 *)selected : NULL;
}
static void releasePull(void) {
  U8 *item = renderPull(0);
  closePull();
  if (!item) return;
  I64 code = getWorld(item + PM_CMenuEntry_msg_code, 8);
  I64 a = getWorld(item + PM_CMenuEntry_arg1, 8);
  I64 b = getWorld(item + PM_CMenuEntry_arg2, 8);
  // A blocked GetKey consumes the key-down half. GetMsg can request
  // both halves, so leave its MSG_KEY_DOWN_UP pair intact for TaskMsg.
  sendInput(question == -1 && code == -2 ? 2 : code, a, b);
}
API int menuKey(int sc) {
  if(playExternal())return 0;
  if (waitingCaption<WIN_HIT_NONE && sc==68) return 1;
  if (!pull.open) return sc == 68 && openPull(0);
  if (sc == 1 || sc == 68) closePull();
  else if (sc == 28) releasePull();
  else if (sc == 72 || sc == 75 || sc == 77 || sc == 80) renderPull(sc);
  else return 0;
  return 1;
}
API int menuPointer(int x, int y, int action) {
  if(playExternal())return 0;
  screenPoint(&x, &y);
  if (action < 0) {
    int was = pull.open;
    closePull();
    return was;
  }
  if (waitingCaption<WIN_HIT_NONE) return 0;
  if (!pull.open && (action == 0 || (unsigned)y >= 8 || !openPull(x))) return 0;
  if (action == 1) pull.held = 1;
  if (action == 2 && y >= 8 && !pull.held) {
    closePull();
    return 1;
  }
  pull.x = x;
  pull.y = y;
  if (action == 0 && pull.held) releasePull();
  return 1;
}
