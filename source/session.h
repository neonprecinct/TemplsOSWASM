#include "acpacked.h"
static char standby[2048], menu[8192];
static void insert(int c);
// Mirror ACPutChoices source links from the ISO declaration index.
// A source-only definition is browsable without any callable entry.
static char *acSourceLink(char *word) {
  for (int i=0; i<ITEMS(nativeDecls); ++i)
    if (nativeDecls[i].core && equal(nativeDecls[i].name,word) &&
        match((char *)sourceLinks[i],"FL:"))
      return (char *)sourceLinks[i];
  return NULL;
}
static I64 acService(I64 action, I64 arg) {
  CTask *target = sys_focus_task;
  switch (action) {
  case 0:
    if (!target || taskPtr(target) != arg)
      return 0;
    StrCpy((char *)world.ac_line, target==previewOwner ? previewText : target->line);
    return (U32)world.ac_line;
  case 1:
    acEnabled = 1;
    return taskPtr(popup);
  case 2:
    acEnabled = 0;
    break;
  case 3:
    return target && taskPtr(target) == arg ?
        (target==previewOwner ? StrLen(previewText) : target->caret) : 0;
  case 4: {
    // Input from ACFillIn goes into the current terminal at the caret.
    if (Fs != target || !target || !acEnabled)
      break;
    char *s = literal(arg);
    if (target==previewOwner) {
      int k=StrLen(previewText);
      if (!memoryFault && k+StrLen(s)<sizeof previewText) {
        StrCpy(previewText+k,s);
        printColor(2,previewText);
        RawPutChar(10);
      }
      break;
    }
    while (!memoryFault && *s && target->used < 500)
      insert(*s++);
    break;
  }
  case 5:
    return (U32)world.ac_token;
  case 6:
    if (Fs == popup)
      acMatch(world.ac_token);
    break;
  case 7: {
    U8 *buf=(U8 *)literal(arg);
    if (!memoryFault && arg==(U32)buf && MSize(buf) && liveAC.hash_table)
      ACSingleFileAdd(buf);
    break;
  }
  case 8:
  case 9: {
    char *value=literal(arg);
    char *link=action==8 ? acSourceLink(value) : value;
    if (Fs==target && target>=tasks+2 && target<tasks+2+MAX_USERS &&
        !memoryFault && !docViewing(target) && link)
      return ddLoad(docViewer(target),link,0);
    break;
  }
  case 10: {
    if (Fs!=target || target<tasks+2 || target>=tasks+2+MAX_USERS ||
        question || docViewing(target)) break;
    U8 *body=GuestDocSave(arg,NULL);
    if (!body) break;
    DdView *v=docViewer(target);
    v->page.n=v->page.np=0;
    v->depth=1;
    v->choices=v->selected[0]=0;
    v->scroll[0]=0;
    v->history[0][0]=v->source[0][0]=0;
    v->seek=-1;
    v->definition=1;
    StrCpy(v->title,"Dictionary");
    ddRender(&v->page,(char *)body,0,1,0,NULL,0,NULL);
    Free(body);
    Fs->display_doc=&v->page;
    return 1;
  }
  }
  return 0;
}
static void setCompletion(int enabled) {
  acEnabled = enabled;
  liveAC.task = enabled ? taskPtr(popup) : 0;
}
static void acDispatch(char *name, I64 arg) {
  int originalFuel = fuel, oldFault = memoryFault, oldTrap = trap,
      oldException = exceptionPending;
  fuel = 2000000;
  memoryFault = trap = exceptionPending = 0;
  isoRoutine(name, arg, 0, 0, 0, 0, 0);
  if (memoryFault || trap || exceptionPending)
    liveAC.num_fillins = 0;
  memoryFault = oldFault;
  trap = oldTrap;
  exceptionPending = oldException;
  fuel = originalFuel;
}
#include "pathac.h"
static int dictRows;
static void updateAC() {
  CTask *target = sys_focus_task;
  if (!target || !popup->put_doc)
    return;
  CTask *save = Fs;
  Fs = popup;
  clear();
  liveAC.num_fillins = 0;
  world.ac_token[0] = 0;
  pathAC.active = 0;
  dictRows=0;
  int preview=target==previewOwner && question<0;
  if (acEnabled && !docViewing(target) && (!question || preview)) {
    Fs = target;
    pathAC.active = !preview && pathMatches(target);
    Fs = popup;
    if (pathAC.active)
      liveAC.partial_len = 0;
    else
      acDispatch("ACTask", 0);
  }
  U8 *word = world.ac_token;
  int w = 28, h = 18;
  if (pathAC.active) {
    printColor(5, pathAC.count ? "Files:" : "No matching files");
    h = 1 + ClampI64(pathAC.count, 0, AC_FILLINS_NUM);
    for (int j = 0; j < h - 1; j++) {
      char f[] = "\nF00 ";
      digits(f + 2, j + 1, 2, 10);
      printColor(2, j == 6 ? "\nCtrl-F7 " : f);
      puts1(pathAC.item[j]);
      w = ClampI64(StrLen(pathAC.item[j]) + (j == 6 ? 9 : 5), w, 48);
    }
  } else if (*word) {
    printColor(5, "Word:");
    printColor(5, (char *)word);
    h = 1 + liveAC.num_fillins;
    for (int j = 0; j < liveAC.num_fillins; j++) {
      char f[] = "\nF00 ";
      digits(f + 2, j + 1, 2, 10);
      printColor(2, j == 6 ? "\nCtrl-F7 " : f);
      CHashAC *match = acEntry(liveAC.fillin_matches[j]);
      if (match) {
        char *name=literal(match->str), *link=acSourceLink(name);
        if (link) {
          U32 attr=appendLink(Fs->put_doc,link,0)|UNDERLINE|0x7400;
          for (char *p=name; *p; ++p) ddCell(Fs->put_doc,(U8)*p,attr,0);
        } else puts1(name);
      }
    }
    // ACTask.HC ACPutChoices appends numbered dictionary rows below
    // the F-key matches. ACDWordPtAt uses the sorted ISO word list.
    if (world.acd[0][OFF_acd_has_words]) {
      RawPutChar(10);
      putWorld(world.acd[0]+OFF_acd_num_fillins,0,8);
      acDispatch("ACDDictWordsAdd",(U32)word);
      dictRows=ClampI64(getWorld(world.acd[0]+OFF_acd_num_fillins,8),0,10);
      h+=dictRows;
    }
  } else
    dol(standby);
  int left = ClampI64(51, 1, text.cols - w - 1);
  WinHorz(left, left + w - 1, Fs);
  WinVert(13, 12 + h, Fs);
  popup->closed = !acEnabled || docViewing(target) || (question < 0 && !preview);
  WinZBufUpdate();
  Fs = save;
}
static void ACInit(char *mask) {
  if (!liveAC.hash_table)
    return;

  U8 *s = fileIO("::/Misc/Bible.TXT", NULL);
  if (s && at(mask, "Bible.TXT")) {
    ACSingleFileAdd(s);
  }
  s = fileIO("::/Doc/StandBy.DD", NULL);
  if (s && StrLen(s) < sizeof standby)
    StrCpy(standby, (char *)s);
  popup->put_doc = popup->display_doc = &docs[TASK_SLOTS - 1];
  popup->win_inhibit = 1;
  popup->display_flags = 17;
  popup->text_attr = 0x71;
  popup->border_attr = 0x70;
  StrCpy(popup->task_title, "AutoComplete");
  TaskQueIns(popup, sys_winmgr_task);
  setCompletion(1);
}
enum {
  BLACK,
  BLUE,
  C_GREEN,
  CYAN,
  RED,
  PURPLE,
  BROWN,
  LTGRAY,
  DKGRAY,
  LTBLUE,
  LTGREEN,
  LTCYAN,
  LTRED,
  LTPURPLE,
  YELLOW,
  WHITE
};
#define BDT_TYPES_NUM 6
#define BDS_CONST 0
#define TTS_CONST 0
#include "attrs.inc"
static CDoc *DocNew() {
  CDoc *d = &docs[Fs - tasks];
  d->np = 0;
  return d;
}
static CDoc borders[TASK_SLOTS];
static CDoc *DocBorderNew(CDoc *d, int link) {
  // The desktop retains the text raster. Publish DocTermNew's settings
  // in the same packed document that DocPut and guest procedures use.
  GDoc *doc = GDocPut(0);
  if (doc) {
    doc->max_entries = d->max_entries;
    doc->desc = d->desc;
    if (link >= 0 && tableSlot(link))
      doc->right_click_link = CB_DOC_NATIVE + link;
    // DocDataFmt reads the title now, before the first syncWorld pass.
    memcpy(guestTask() + OFF_tasks_task_title, Fs->task_title, sizeof Fs->task_title);
    I64 border = isoRoutine("DocBorderNew", (U32)doc, 0, 0, 0, 0, 0);
    if (dgCheck(border, 0))
      putWorld(guestTask() + OFF_tasks_border_doc, border, 8);
  }
  return &borders[Fs - tasks];
}
static char *MenuFile(char *file) {
  if (!*menu) {
    char *s = (char *)fileIO(file, NULL);
    if (s && StrLen(s) < sizeof menu)
      StrCpy(menu, s);
  }
  return menu;
}
static void failBoot() { __builtin_trap(); }
static double bootTime;
static void Silent(int m) { muted = m; }
static int users;
static U64 serial = TASK_SLOTS;
static CTask *Spawn(void (*start)(I64)) {
  if (users >= MAX_USERS)
    return NULL;
  CTask *save = Fs, *t = tasks + 2;
  while (t < tasks + MAX_USERS + 2 && TaskValidate(t))
    t++;
  if (t == tasks + MAX_USERS + 2)
    return NULL;
  users++;
  t->task_num = t->closed ? serial++ : (U64)(t - tasks);
  t->closed = 0;
  TaskQueIns(t, sys_winmgr_task);
  Fs = t;
  InitTaskWindow(t);
  StrCpy(t->dir, "T:/Home");
  StrCpy(t->task_title, "Unnamed Task");
  start(0);
  CmdLinePmt();
  Fs = save;
  return t;
}
static void finish();
static void XTalk(CTask *t, char *cmd) {
  CTask *save = Fs;
  Fs = t;
  printColor(2, cmd);
  Fs->started = now();
  // Feed each startup statement to the terminal just like keyboard input.
  while (*cmd) {
    int quote = 0, n = 0;
    while (*cmd == ' ' || *cmd == '\n')
      cmd++;
    if (!*cmd)
      break;
    while (*cmd && n < 500) {
      char c = *cmd++;
      t->line[n++] = c;
      if (c == '"')
        quote = !quote;
      if (!quote && c == ';')
        break;
    }
    t->line[n] = 0;
    run();
    t->line[0] = 0;
    if (question || anim || editing)
      break;
  }
  if (!question && !anim && !editing)
    finish();
  Fs = save;
}
void UserStartUp(void);
#include "home.inc"
static int openTaskHeaps(void) {
  _Static_assert(sizeof(CBlkPool)==sizeof world.pool_view[0],"CBlkPool layout");
  _Static_assert(__builtin_offsetof(CBlkPool,mem_free_lst)==OFF_pool_view_mem_free_lst,"free list");
  _Static_assert(__builtin_offsetof(CBlkPool,free_pag_hash2)==OFF_pool_view_free_pag_hash2,"large page hash");
  _Static_assert(sizeof(CMemBlk)==24,"CMemBlk layout");
  if (openingPool || pool.alloced_u8s) return 0;
  openingPool=1;
  isoRoutine("BlkPoolsInit",0,0,0,0,0,0);
  openingPool=0;
  CMemBlk *first=(CMemBlk *)(region.arena+FIRST_BLOCK);
  if (memoryFault || trap || exceptionPending || fuel<=0 ||
      pool.locked_flags || pool.used_u8s || pool.alloced_u8s!=sizeof region.arena ||
      pool.mem_free_lst!=first || first->next ||
      first->pags!=(sizeof region.arena-FIRST_BLOCK)>>MEM_PAG_BITS ||
      first->mb_signature!=MBS_UNUSED_SIGNATURE_VAL) return 0;
  heapInit();
  frame.body = MemPagAlloc(32768, &pool);
  demo.body = MemPagAlloc(600, &pool);
  return frame.body && demo.body;
}
static void bindVolume() {
  if (!RedSeaInit(&drive) || drive.size != sizeof volume/BLK_SIZE ||
      drive.root_clus != drive.data_area+1 || drive.root_clus<=1 ||
      drive.root_clus>=drive.size || !directory("/Home"))
    failBoot();
  StrCpy(Fs->dir, "T:/");
}
#include "bootservice.h"
static CTask *SpawnMgr() {
  CTask *t = &tasks[1];
  StrCpy(t->task_title, "Window Mgr"); // StartOS.HC
  StrCpy(t->task_name, t->task_title);
  TaskQueIns(t, adam_task);
  t->win_right = text.cols - 1;
  t->win_bottom = text.rows - 1;
  t->win_inhibit = 1;
  t->display_flags = 9;
  t->text_attr = 0x1f;
  WinDerivedValsUpdate(t);
  return t;
}
static void WallPaperInit(void) { initWallpaper(); }
void StartOS(void);
static void ExeFile(char *s) {
  if (equal(s, "StartOS"))
    StartOS();
  else
    failBoot();
}
#include "startup.inc"
// Window commands use the calling task for NULL, even if a previous
// command in the same HolyC statement changed keyboard focus. Reject
// retired targets before a failed lookup can turn into that default.
static I64 commandWindow(int id, I64 addr, I64 value) {
  CTask *t = commandTarget(addr);
  if (!TaskValidate(t) || t->closed || t->servant)
    return 0;
  int cols=J.layerCols, rows=J.layerRows, managing=desktopControlGeometry;
  I64 result=0;
  publishScreenRing();
  if (t!=Fs) desktopControlGeometry=1;
  if (id==MAX_WIN) {
    // Use the desktop grid, independent of a drawing application's
    // frozen TEXT_COLS. WinMax itself never tiles unrelated windows.
    J.layerCols=J.layerRows=0;
    isoRoutine("WinMax",taskPtr(t),0,0,0,0,0);
    if (!memoryFault && !exceptionPending && fuel>0) maximized=t;
  } else if (id==1105) {
    result=isoRoutine("WinFocus",taskPtr(t),0,0,0,0,0);
  } else {
    result=isoRoutine("WinBorder",value,taskPtr(t),0,0,0,0);
    int mask=1<<DISPLAYf_NO_BORDER;
    U8 flags=world.tasks[t-tasks][OFF_tasks_display_flags];
    t->display_flags=(t->display_flags & ~mask) | (flags & mask);
  }
  J.layerCols=cols;
  J.layerRows=rows;
  desktopControlGeometry=managing;
  WinZBufUpdate();
  return result;
}
// The linked WinTile routines walk last_task on the packed V5.03 ring.
// A resize can occur between commands or during GetKey, GetMsg or Sleep.
// Publish only window state. Never reset a waiting task's heap or input.
static int retileDesktop(void) {
  if (!started || J.inDraw || peerExecuting || tilingWindows) return 0;
  int budget=fuel, fault=memoryFault, exception=exceptionPending;
  int cols=J.layerCols, rows=J.layerRows, managing=desktopControlGeometry;
  fuel=2000000;
  memoryFault=exceptionPending=0;
  tilingWindows=desktopControlGeometry=1;
  // The application may have frozen TEXT_COLS for an array allocated on
  // its first frame. WinMgr always uses the desktop grid instead.
  J.layerCols=J.layerRows=0;
  putWorld(world.text[0]+OFF_text_cols,text.cols,8);
  putWorld(world.text[0]+OFF_text_rows,text.rows,8);
  publishScreenRing();
  U8 *localControls=NULL;
  U64 first=0;
  for (int i=0;i<TASK_SLOTS;++i) {
    CTask *t=tasks+i;
    if (!TaskValidate(t)) continue;
    U8 *p=world.tasks[i];
    // Spawn and close can retile before syncWorld initializes the slot.
    // The suspended owner can also have changed its own focus mask.
    if (!hooksLive || t!=activeCommand.owner) {
      U8 mask=1<<WIf_SELF_FOCUS;
      p[OFF_tasks_win_inhibit]=(p[OFF_tasks_win_inhibit]&~mask)|(t->win_inhibit&mask);
    }
    syncWindowFields(t,1);
    if (hooksLive && graphicActive && (U32)p==J.drawOwner) {
      // A drawing child owns its control positions in local pixels.
      // Its next draw passes the full list to CtrlsUpdate at 640 x 480.
      localControls=p+OFF_tasks_next_ctrl;
      first=getWorld(localControls,8);
      putWorld(localControls,(U32)localControls,8);
    }
  }
  isoRoutine("TaskDerivedValsUpdate",taskPtr(sys_winmgr_task),0,0,0,0,0);
  isoRoutine(horizontal ? "WinTileHorz" : "WinTileVert",0,0,0,0,0,0);
  if (maximized) isoRoutine("WinMax",taskPtr(maximized),0,0,0,0,0);
  if (localControls) putWorld(localControls,first,8);
  int done=!memoryFault && !exceptionPending && fuel>0;
  tilingWindows=0;
  desktopControlGeometry=managing;
  J.layerCols=cols;
  J.layerRows=rows;
  fuel=budget;
  memoryFault=fault;
  exceptionPending=exception;
  return done;
}
static void retile(void) {
  CTask *t = sys_winmgr_task;
  t->win_right = text.cols - 1;
  t->win_bottom = text.rows - 1;
  WinDerivedValsUpdate(t);
  CTask *prev = Fs;
  Fs = sys_focus_task;
  if (!retileDesktop()) {
    // Startup precedes the packed ring. Keep the source-lowered path for
    // that interval and for a callback borrowing its local window fields.
    if (horizontal) WinTileHorz();
    else WinTileVert();
    if (maximized) WinMax(maximized);
    for (int i=0;i<TASK_SLOTS;++i)
      if (TaskValidate(tasks+i) && !(J.inDraw && taskPtr(tasks+i)==J.drawOwner))
        syncWindowFields(tasks+i,1);
  }
  // A resize restores the maximized target. Keep the keyboard with
  // whichever terminal the user has brought forward since then.
  if (maximized && Fs!=sys_focus_task && TaskValidate(Fs)) {
    WinFocus(Fs);
    publishScreenRing();
  }
  WinZBufUpdate();
  Fs = prev;
}
static CTask *newTerminal(void) {
  CTask *owner = sys_focus_task;
  CTask *t = User(NULL);
  if (!t)
    return NULL;
  WinFocus(owner);
  maximized = 0;
  retile();
  syncWorld();
  return t;
}
#include "srvstart.inc"
static CTask *spawnServant(CTask *parent) {
  CTask *focus = sys_focus_task;
  commitWorld();
  CTask *t = Spawn(SrvCmdLine);
  if (!t)
    return NULL;
  t->servant = 1;
  t->win_inhibit |= 1 << WIf_SELF_FOCUS;
  t->display_flags &= ~(1 << DISPLAYf_SHOW);
  StrCpy(t->dir, Fs->dir);
  StrCpy(t->task_name, "Servant");
  WinFocus(focus);
  syncWorld();
  putWorld((U8 *)taskPtr(t) + OFF_tasks_parent_task, taskPtr(parent), 8);
  return t;
}
#include "terminal.h"
API int peerTyping(void);
static CTask *drag;
static int menuOpen, waitingCaption;
enum { WIN_HELD_DRAG = WIN_HIT_CLOSE - 1 };
static void beginWindowDrag(CTask *t, int mode, int x, int y);
static void dragSample(int x,int y,int release);
static Bool startupQuestions;
static void revokeCaption(void) {
  // Consume an eventual release without sending it to a different wait.
  if (waitingCaption==WIN_HELD_DRAG) drag=NULL;
  if (waitingCaption) waitingCaption=WIN_HIT_NONE;
}
API int adamBootFunctions(void) { return adamFunctions; }
static void mountAdam(void) {
  prepareManager();
  prepareWallpaper();
  syncWorld();
  executeSource("#include \"::/StartOS\";",1);
  U32 level=getWorld(world.sys_run_level,4);
  U32 required=(1<<GUEST_RLf_DOC)|(1<<GUEST_RLf_REGISTRY)|(1<<GUEST_RLf_HOME);
  if (trap || memoryFault || exceptionPending || question || anim ||
      Fs!=adam_task || users || J.warnings || (level & required)!=required ||
      !adamFunctions || fuel<=0)
    failBoot();
  collectWallpaper();
  StartUpTasks();
}
API void resize(int w, int h) {
  drag=NULL;
  revokeCaption();
  menuOpen=0;
  invalidate();
  frame.width_internal = w;
  frame.height = h;
  text.cols = w / 8;
  text.rows = h / 8;
  if (!started) {
    startKernel();
    if (mountStartup || warmStart)
      mountAdam();
    else
      ExeFile("StartOS");
    bootComplete();
    startupQuestions = question > 0;
    started = 1;
    Fs = WinRefocus(NULL);
  } else if (peerTyping()) {
    // WinMax belongs to the waiting application's terminal. Resize it
    // first, then put the peer back on top without maximizing it too.
    CTask *peer = sys_focus_task;
    WinFocus(activeCommand.owner);
    retile();
    WinFocus(peer);
  } else
    retile();
  if (anim || (question < 0 && graphicActive)) {
    // The browser retains pointer capture across a viewport resize.
    // Keep the original title-bar grab while a frame still fits.
    positionDrawing(drawingWin.x, drawingWin.y, drawingWin.moved);
    if (!drawingWin.framed) drawingWin.held = 0;
  }
  updateAC();
}
static void finish() {
  leaveScreenHooks();
  if (retireTask(Fs)) return;
  Fs->new_answer = 1;
  Fs->answer_time = now() - Fs->started;
  CmdLinePmt();
}
static void insert(int c) {
  if (Fs->used >= 500)
    return;
  for (int j = Fs->used; j >= Fs->caret; j--)
    Fs->line[j + 1] = Fs->line[j];
  Fs->line[Fs->caret++] = c;
  Fs->used++;
}
#include "personal.h"
static void choose(int j) {
  if (pathAC.active) {
    choosePath(j);
    return;
  }
  if (j < 0 || j >= liveAC.num_fillins)
    return;
  acDispatch("ACFillIn",j+1);
}
// DocPutKey.HC SC_F1...SC_F10. The first Ctrl-Fn turns completion
// on if needed. Add Shift to open the matching source in the viewer.
static void acShortcut(int slot,int source) {
  if (!acEnabled) {
    setCompletion(1);
    return;
  }
  if (slot<0 || slot>=AC_FILLINS_NUM || docViewing(Fs)) return;
  if (!source) choose(slot);
  else if (!pathAC.active && slot<liveAC.num_fillins)
    acDispatch("ACMan",slot+1);
}
// DocPutKey.HC Ctrl+digit and Ctrl+Shift+digit use independent
// dictionary results. Leave the terminal draft intact during lookup.
static void acDictionary(int slot,int definition) {
  if (!acEnabled) {
    setCompletion(1);
    return;
  }
  if (slot<0 || slot>=dictRows || docViewing(Fs) || question) return;
  acDispatch(definition ? "ACDDef" : "ACDFillin",slot);
}
static void deliverMessages() {
  for (int budget = 32; received != sent && !question && !anim && !editing && budget-- > 0;) {
    // Leave paused tasks queued in order, and dispatch the first runnable
    // command. No polling or spinning while all recipients are suspended.
    unsigned slot = received;
    while (slot != sent) {
      PendingText *item = &pending[slot % 32];
      // During a tour a child may submit an InStr continuation (e.g.
      // the selected JukeBox song). Keep the host and other tasks queued.
      if ((!play.active || (play.child && item->target==play.child &&
           TaskValidate(play.child) && play.child->task_num==play.childId)) &&
          !pendingBlocked(item)) break;
      slot++;
    }
    if (slot == sent)
      break;
    PendingText job = pending[slot % 32];
    while (slot != received) {
      pending[slot % 32] = pending[(slot - 1) % 32];
      slot--;
    }
    received++;
    CTask *save = Fs;
    Fs = job.target;
    if (!TaskValidate(Fs)) {
      Fs = TaskValidate(save) ? save : sys_focus_task;
      continue;
    }
    if (job.code == 3) {
      Fs = save;
      fuel = 2000000;
      trap = memoryFault = 0;
      drainJobs(job.target, 1);
      continue;
    }
    if (job.code == 2) {
      Fs = save;
      fuel = 2000000;
      trap = memoryFault = 0;
      runServant(job.target, job.command);
      closeTerminal(job.target);
      continue;
    }
    if (job.code) {
      Fs->started = now();
      Fs->answer_type = 0;
      int include = match(job.command, "#include");
      if (include) {
        printColor(2, job.command);
        RawPutChar(10);
      }
      int prior=continuingInput;
      continuingInput=job.code==4;
      executeSource(job.command, include);
      continuingInput=prior;
      if (!anim && !editing && !question)
        finish();
      else
        WinFocus(Fs);
      Fs = TaskValidate(save) ? save : sys_focus_task;
      continue;
    }
    for (char *s = job.command; *s && !anim && !editing && !question; s++) {
      if (*s == '\n') {
        printColor(2, Fs->line);
        RawPutChar(10);
        Fs->started = now();
        Fs->answer_type = 0;
        if (Fs->used)
          run();
        Fs->line[0] = 0;
        Fs->caret = Fs->used = 0;
        if (!anim && !editing && !question)
          finish();
        else
          WinFocus(Fs);
        if (Fs != job.target) break;
      } else if (*s != '\r')
        insert((U8)*s);
    }
    Fs = TaskValidate(save) ? save : sys_focus_task;
  }
}
#include "zoom.h"
static void editPrompt(int ch, int completion) {
  if ((ch == 8 && Fs->caret) || (ch == 127 && Fs->caret < Fs->used)) {
    if (ch == 8)
      Fs->caret--;
    for (int j = Fs->caret; j < Fs->used; j++)
      Fs->line[j] = Fs->line[j + 1];
    Fs->used--;
  } else if (ch == 294) {
    StrCpy(Fs->line, Fs->previous);
    Fs->caret = Fs->used = StrLen(Fs->line);
  } else if (ch == 293 && Fs->caret)
    Fs->caret--;
  else if (ch == 295 && Fs->caret < Fs->used)
    Fs->caret++;
  else if (ch == 292)
    Fs->caret = 0;
  else if (ch == 291)
    Fs->caret = Fs->used;
  else if (completion && ch >= 301 && ch <= 310)
    choose(ch - 301);
  else if (completion && ch == 9 && Fs->used) {
    if (pathAC.active)
      choosePath(-1);
    else if (at(Fs->line, " "))
      complete(Fs->line);
    else
      choose(0);
  } else if (ch >= 32 && ch < 127)
    insert(ch);
}
static void clearPeer(void);
static int waitingMenuOpen(void);
static void closePull(void);
#include "input.h"
#include "tourstep.h"
#include "tourcancel.h"
#include "peerterminal.h"
#include "godkeys.h"
static void runDocCommand(char *, int);
// A suspended GetKey can scroll a guest preview via svc(3859), but
// cannot launch another document command while the caller is paused.
static int docMenuInput(void) { return !question && !anim && !editing && !jitDepth; }
API void key(int ch) {
  if(playExternal()){
    if(ch==27 || ch==CH_SHIFT_ESC)tourCancel();
    return;
  }
  if (readerWaiting()) {
    readerKey(ch,0);
    return;
  }
  if (ch == 331 && !docViewing(sys_focus_task)) ch = 9;
  if (peerTyping()) {
    peerKey(ch);
    return;
  }
  if (question < 0) {
    keyEvent(ch, 0, 0, 0);
    return;
  }
  // The command line bypasses the raw key queue. Publish the same
  // timestamp fields used by keyEvent when GetKey is pending.
  I64 stamp = (I64)(clockms() * 1000000);
  putWorld(world.kbd[0] + OFF_kbd_timestamp, stamp, 8);
  putWorld(world.kbd[0] + OFF_kbd_new_key_timestamp, stamp, 8);
  if (editing) {
    editKey(ch);
    updateAC();
    return;
  }
  Fs = sys_focus_task;
  if (question) {
    reply = YorN(upper(ch));
    if (reply < 0)
      return;
    answered = question;
    question = 0;
    fuel = 2000000;
    sourceDone(resume());
    if (!question) {
      finish();
      if (startupQuestions) {
        startupQuestions = FALSE;
        initGodWords();
        // Cold restores replace the disk after StartOS launches Once.HC.
        // Reuse OnceExe's Adam cache on warm starts and open it here on
        // cold starts. Never run restored scripts just to open the cache.
        fuel = 2000000;
        U32 flags = (1 << GUEST_RLf_ONCE_USER) | (1 << GUEST_RLf_ONCE_ADAM);
        if (bootService(9)) flags |= 1 << GUEST_RLf_REGISTRY;
        putWorld(world.sys_run_level,getWorld(world.sys_run_level,4) | flags,4);
      }
      // Once.HC posts InFile actions during the startup continuation.
      // Drain after it returns, exactly as for an ordinary prompt command.
      if (received!=sent) deliverMessages();
    }
    updateAC();
    return;
  }
  if (anim) {
    drawingWin.held = 0;
    scanned = mouseDown = 1;
    fuel = 2000000;
    gxResumeWait = gxWaiting = 0;
    gxKeyActive = anim == 2;
    resume();
    gxKeyActive = 0;
    if (gxResumeWait && !trap && !memoryFault)
      return;
    anim = 0;
    finish();
    if (received!=sent) deliverMessages();
    updateAC();
    return;
  }
  if (menuOpen) {
    menuOpen=0;
    if (ch==27) return;
  }
  // DocPutKey.HC CH_CTRLM distinguishes Shift for the notes editor.
  if (ch == 332) {
    runDocCommand(PERSONAL_NOTES_COMMAND, 0);
    updateAC();
    return;
  }
  if (docKey(ch)) {
    updateAC();
    return;
  }
  if (ch == 13)
    StrCpy(lastKey, "ENTER");
  else if (ch > 31 && ch < 127) {
    lastKey[0] = upper(ch);
    lastKey[1] = 0;
  } else
    lastKey[0] = 0;
  if (ch == 27) {
    Fs->page = 0;
    Fs->used = Fs->caret = 0;
    Fs->line[0] = 0;
    updateAC();
    return;
  }
  if (ch == 329) {
    Fs->started = now();
    Fs->answer_type = 0;
    RawPutChar(10);
    executeSource("CtrlAltB(0);", 0);
    if (!question) finish();
    updateAC();
    return;
  }
  // DocPutKey.HC SC_F6. Let the guest commands own their forms and waits.
  if (ch == 306 || ch == 334) {
    runDocCommand(ch == 334 ? "GodDoodle;" : "GodSong;", 0);
    updateAC();
    return;
  }
  if (ch == 307 || ch == 327 || ch == 328) {
    if (ch == 328)
      choose(6);
    else
      godKey(ch == 327);
    updateAC();
    return;
  }
  if (ch >= 360 && ch < 380) {
    acDictionary((ch-360)%10,ch>=370);
    updateAC();
    return;
  }
  if (ch >= 340 && ch < 360) {
    acShortcut((ch-340)%10,ch>=350);
    updateAC();
    return;
  }
  if (ch == 323) {
    setCompletion(!acEnabled);
    updateAC();
    return;
  }
  if (ch == 324) {
    maximized = maximized==Fs ? NULL : Fs;
    retile();
    return;
  }
  if (ch == 325) {
    horizontal = !horizontal;
    maximized = 0;
    retile();
    return;
  }
  if (ch == 326) {
    Fs = WinFocus(nextTerminal(Fs));
    updateAC();
    return;
  }

  Fs->page = 0;
  if (ch == 13) {
    printColor(2, Fs->line);
    RawPutChar(10);
    StrCpy(Fs->previous, Fs->line);
    Fs->started = now();
    Fs->answer_type = 0;
    if (Fs->used)
      run();
    Fs->used = Fs->caret = 0;
    Fs->line[0] = 0;
    if (!anim && !editing && !question)
      finish();
    deliverMessages();
  } else
    editPrompt(ch, 1);
  updateAC();
}
API void wheel(int delta) {
  if(playExternal())return;
  if (!delta) return;
  // Browser positive deltaY scrolls down. Doc scrolling uses the
  // reverse sign and five lines per click. Keep the axis in detents.
  if (peerTyping()) {
    CTask *t = sys_focus_task;
    t->page = ClampI64(t->page + delta, 0, t->put_doc->n);
    return;
  }
  if (question < 0) {
    U64 oldZ=getWorld(world.ms[0]+OFF_ms_pos+16,8);
    guestMouseSample(mx, my, delta < 0 ? 1 : -1);
    if (graphicActive) {
      gxControlWheel(oldZ);
      return;
    }
  }
  if (anim)
    return;
  Fs = sys_focus_task;
  if (docWheel(delta))
    return;
  Fs->page += delta;
  if (Fs->page < 0)
    Fs->page = 0;
}
static int dragx, dragy, dragMode, lastDragCol, lastDragRow;
static U64 dragTaskNum;
static void beginWindowDrag(CTask *t, int mode, int x, int y) {
  dragMode = mode;
  drag = t;
  dragTaskNum = t->task_num;
  lastDragCol = x;
  lastDragRow = y;
  dragx = x - t->win_left;
  dragy = y - t->win_top;
}
// Keep the child surface in its private coordinate space. A desktop
// terminal uses linked WinHorz/WinVert, including TaskDerivedValsUpdate,
// CtrlsUpdate and the projection of the resulting packed task geometry.
static void WinDragAxis(Bool vertical,I64 first,I64 last,CTask *t) {
  if (isDrawingChild(t)) {
    if (vertical) WinVert(first,last,t);
    else WinHorz(first,last,t);
    return;
  }
  U32 task=taskPtr(t);
  if (!task) return;
  syncWindowFields(t,1);
  putWorld(world.text[0]+OFF_text_cols,text.cols,8);
  putWorld(world.text[0]+OFF_text_rows,text.rows,8);
  int budget=fuel, fault=memoryFault, exception=exceptionPending;
  fuel=200000;
  memoryFault=exceptionPending=0;
  desktopControlGeometry=1;
  isoRoutine(vertical ? "WinVert" : "WinHorz",first,last,task,0,0,0);
  desktopControlGeometry=0;
  if (memoryFault || exceptionPending)
    syncWindowFields(t,1);
  fuel=budget;
  memoryFault=fault;
  exceptionPending=exception;
}
// Let the linked TaskMsg and ScanMsg own the CJob, flags and input
// filtering. The retained prompt consumes only its own caption event.
// Other jobs may already be waiting for GetKey in the next command.
static void captionAction(CTask *t,int mode) {
  Fs=t;
  int budget=fuel, fault=memoryFault, exception=exceptionPending;
  fuel=2000000;
  memoryFault=exceptionPending=0;
  U32 target=taskPtr(t);
  GQueue *head=(GQueue *)(target+OFF_tasks_srv_ctrl);
  U8 *args=CAlloc(16,t);
  I64 code=0, ch=0, sc=0;
  if (args && target && queueNeighbors((U32)head)) {
    I64 addr=WinCaptionPost(target,mode);
    GQueue *job=addr && !memoryFault ? queueNeighbors(addr) : NULL;
    // TaskMsg appends to the recipient queue or forwards to an input
    // filter. Never dequeue a filtered key from a different task.
    if (job && job->next==(U32)head) {
      if (head->next!=addr) {
        queueRem(job);
        queueIns(job,head);
      }
      code=isoRoutine("ScanMsg",(U32)args,(U32)(args+8),1<<MSG_KEY_DOWN,target,0,0);
      ch=getWorld(args,8);
      sc=getWorld(args+8,8);
    }
  }
  Free(args);
  if (code==MSG_KEY_DOWN && !memoryFault && !exceptionPending) {
    if (ch==CH_SHIFT_ESC && !docViewing(t)) {
      if (closeTerminal(t) && received!=sent) deliverMessages();
    }
    else svc(3859,ch,sc,0,0,0,0); // PortViewerKey
  }
  updateAC();
  fuel=budget;
  memoryFault=fault;
  exceptionPending=exception;
}
static void dragSample(int x,int y,int release) {
  CTask *t=drag;
  if (release) drag=NULL;
  if (!TaskValidate(t) || t->closed || t->task_num!=dragTaskNum) {
    drag=NULL;
    return;
  }
  if (dragMode<0) {
    // As in WinMgrTask, title buttons take effect on release. Pointer
    // cancellation or a release outside the button leaves the task open.
    if (release && t==sys_focus_task && windowHit(t,x,y) &&
        WinBorderHit(t,x,y)==dragMode) {
      captionAction(t,dragMode);
    }
    return;
  }
  if (x==lastDragCol && y==lastDragRow) return;
  lastDragCol=x;
  lastDragRow=y;
  // Keep the title reachable and reserve room for menu and close fields.
  if (dragMode < 2) {
    x = ClampI64(x, dragx + 1, dragx + text.cols - t->win_width - 1);
    y = ClampI64(y, dragy + 2, dragy + text.rows - t->win_height - 1);
  } else {
    x = ClampI64(x, t->win_left + 20, text.cols - 1);
    y = ClampI64(y, t->win_top + 5, text.rows - 1);
  }
  WinDragStep(t,dragMode,x,y,dragx,dragy);
}
// A browser can revoke pointer capture without sending a release.
// End grabs and return both buttons to rest, without invoking any
// click action in the window underneath the cancellation.
API void cancelPointer(void) {
  if (waitingMenuOpen()) closePull();
  drag = NULL;
  revokeCaption();
  wallCapture = NULL;
  drawingWin.held = 0;
  J.capturedCtrl = J.pendingMove = 0;
  pressPending = releasePending = sampleButton = 0;
  gxEndGrab();
  if (mouseDown || mouseRight) {
    mouseDown = mouseRight = 0;
    if (question < 0 && activeCommand.owner && !peerTyping()) {
      U8 *pos = world.ms_hard[0] + OFF_ms_hard_pos;
      guestMouseSample(getWorld(pos, 8), getWorld(pos + 8, 8), 0);
    }
  }
}
static void focus(CTask *t) {
  Fs = WinFocus(t);
  updateAC();
}
static void logicalMotion(int x, int y) {
  if (drawingWin.held)
    return;
  int left = anim ? drawingWin.x : (frame.width_internal - 640) / 2;
  int top = anim ? drawingWin.y : (frame.height - 480) / 2;
  if (anim && ((unsigned)(x - left) >= 640 || (unsigned)(y - top) >= 480))
    return;
  mx = ClampI64(x - left, 0, 639);
  my = ClampI64(y - top, 0, 479);
}
API void motion(int x,int y){
  if(playExternal())return;
  screenPoint(&x,&y);
  logicalMotion(x,y);
}
// A terminal callback re-enters the owning HolyC module. Unlike a new
// prompt command it must leave the user's line, history and ans intact.
static void clickCallback(U32 entry) {
  if (question || anim || editing || activeCommand.owner != Fs || trap ||
      memoryFault || exceptionPending || !entry || docAction.fp)
    return;
  GDoc *doc = dgCheck(getWorld(guestTask() + OFF_tasks_put_doc, 8), entry);
  if (!doc || entry == (U32)doc)
    return;
  GDocEntry *e = ((GDocEntry *)entry);
  I64 fp = e->attr; // left_cb in CDocEntry's attr union
  if (!(e->de_flags & DOCEF_LEFT_CB) || fp <= 0) return;
  int waiting=waitIndex(fp,CB_DOC_WAIT,CB_DOC_MORE);
  if (waiting>0 && waiting<=J.nfunc) fp=waiting;
  if ((U64)fp-CB_DOC_NATIVE<ITEMS(nativeDecls)) {
    int idx=fp-CB_DOC_NATIVE;
    if (!nativeDocAction(idx) || !suspends(idx)) return;
    fp=NATIVE_ID+idx;
  }
  if (!validWorkerFunction(fp, 1)) return;
  docAction.fp = fp;
  docAction.doc = (U32)doc;
  docAction.entry = entry;
  fuel = 2000000;
  syncWorld();
  resumeForeground();
}
// Select the underlying CDocEntry and let the existing HolyC DocEd loop
// run the same button, checkbox and list paths as a Space key.
static void formClick(int pointX, int pointY, Bool right) {
  int x = pointX, y = pointY;
  if (question != -1 || !formButtons.doc || !activeCommand.owner || x < 0 || y < 0)
    return;
  x /= 8;
  y /= 8;
  if (x >= text.cols || y >= text.rows || !windowHit(activeCommand.owner, x, y))
    return;
  U32 value = cells[y * text.cols + x];
  U32 id = (value >> DD_LINK) & (DD_LIMIT-1);
  U32 entry = (value & DD_EFFECT_MASK) == DD_FORM && id < formButtons.count
                  ? formButtons.entry[id] : 0;
  // A sprite can extend beyond its label. Test only the visible pixels
  // of the current form, in reverse drawing order after the last layout.
  CTask *t = activeCommand.owner;
  if (queuedPictures(t) && t->display_doc == t->put_doc) {
    CDoc *d = t->put_doc;
    for (int i = d->np - 1; i >= 0; i--) {
      if (!formButtons.sprite[i]) continue;
      Picture *p = d->images + i;
      int px = pointX - t->pix_left - p->x * 8 - p->left;
      int py = pointY - t->pix_top - p->y * 8 - p->top;
      if ((unsigned)px < (unsigned)p->w && (unsigned)py < (unsigned)p->h &&
          p->body[py*p->w + px] != PICTURE_TRANSPARENT) {
        entry = formButtons.sprite[i];
        break;
      }
    }
  }
  if (!entry && !right && t->display_doc == t->put_doc) {
    GDoc *prompt = dgCheck(formButtons.doc, 0);
    // TourType has a single OKAY button. Dismiss it only after a real
    // popup slot has been selected and its command has been queued.
    if (prompt && prompt->desc == 0x6570795472756f54ULL &&
        (prompt->flags & DOCF_FORM) && docClick(pointX, pointY, t)) {
      keyEvent(32, 57, 0, 0);
      if (question < 0) keyEvent(32, 57, 0, 1);
      else releaseKeys();
    }
    return;
  }
  if (!entry) return;
  GDoc *doc = dgCheck(formButtons.doc, entry);
  if (!doc || entry == formButtons.doc)
    return;
  if (!(doc->flags & DOCF_FORM)) {
    GDocEntry *e = (GDocEntry *)entry;
    if (doc->flags & DOCF_IN_DOLLAR)
      return;
    // The lesson's directory sends Enter to TermRightClickLink.
    Bool link = (!right || doc->desc == 0x72694472756f54ULL) && (e->de_flags & DOCEF_LINK);
    Bool macro = editorMacro(e) &&
                 (right ? e->right_macro : e->left_macro);
    if (getWorld(world.macro_editor_doc, 8) != (U32)doc || !(link || macro || editorToggle(e)))
      return;
  } else if (right)
    return;
  Fs = activeCommand.owner;
  doc->cur_entry = entry;
  doc->cur_col = ((GDocEntry *)entry)->min_col;
  if (((GDocEntry *)entry)->type_u8 == DOCT_DATA)
    formPaint(doc, formButtons.origin, FALSE);
  else {
    int ch = right ? 10 : 32, scan = right ? 28 : 57;
    keyEvent(ch, scan, 0, 0);
    if (question < 0) keyEvent(ch, scan, 0, 1);
    else releaseKeys();
  }
}
// Right-click MENU keeps the port's window controls available. This
// overlay sits above pictures and follows the visible desktop bounds.
static const char windowActions[][18] = {
  " Maximize / tile ", " Flip tiling     ", " Switch task     ",
  " AutoComplete    ", " New terminal    ", " Personal Menu   ", " Dismiss         "
};
enum { ACTION_COLS=sizeof windowActions[0]-1, ACTION_ROWS=ITEMS(windowActions) };
static int actionLeft, actionTop;
static void openWindowActions(CTask *t) {
  if (text.cols<ACTION_COLS || text.rows<ACTION_ROWS) return;
  focus(t);
  actionLeft=ClampI64(t->win_left,0,text.cols-ACTION_COLS);
  actionTop=ClampI64(t->win_top,0,text.rows-ACTION_ROWS);
  menuOpen=1;
}
static void paintWindowActions(void) {
  int stride=frame.width_internal;
  overlay(actionLeft*8,actionTop*8,ACTION_COLS*8,ACTION_ROWS*8);
  for (int j=0;j<ACTION_ROWS;j++) {
    U8 *dst=frame.body+8*((actionTop+j)*stride+actionLeft);
    for (int i=0;i<ACTION_COLS;i++)
      screenCell(0x7000|windowActions[j][i],dst+i*8,stride);
  }
}
#include "termfile.h"
// Use the same include, JIT and continuation path as the terminal's
// Include action. Keep the user's unfinished prompt line and its caret.
static void runViewedSource(void) {
  if (!viewerSource(Fs))
    return;
  DdView *v = docViewer(Fs);
  char command[DD_PATH + 16];
  putInclude(command, v->source[v->depth - 1]);
  runDocCommand(command, 1);
}
static void runDocCommand(char *command, int include) {
  if (!docMenuInput() || menuOpen || docAction.fp) return;
  if (docViewing(Fs)) docKey(27);
  Fs->started = now();
  Fs->page = Fs->answer_type = 0;
  printColor(2, command);
  RawPutChar(10);
  executeSource(command, include);
  if (!question && !anim && !editing) {
    finish();
    deliverMessages();
  }
}
API void mouse(int x, int y, int action) {
  if(playExternal())return;
  screenPoint(&x,&y);
  if (action>=0 && action<=2 && waitCaptionPointer(x,y,6-action)) return;
  if (editing || question) {
    if ((action == 1 || action == 4) && question == -1)
      formClick(x, y, action == 4);
    return;
  }
  if (anim && (graphicActive || anim == 1)) {
    if (action == 0) {
      if (drawingWin.held && (x-drawingWin.grabX!=drawingWin.x ||
                              y-drawingWin.grabY!=drawingWin.y))
        positionDrawing(x-drawingWin.grabX,y-drawingWin.grabY,1);
      drawingWin.held = 0;
      return;
    }
    if (action == 2 && drawingWin.held) {
      positionDrawing(x - drawingWin.grabX, y - drawingWin.grabY, 1);
      return;
    }
    int u = x - drawingWin.x, v = y - drawingWin.y;
    if (action == 1 && drawingWin.framed && v >= -8 && v < 0 && u >= -8 && u < 648) {
      if (u >= 616 && u < 640) {
        key(anim == 2 ? 32 : 27);
        return;
      }
      drawingWin.held = 1;
      drawingWin.grabX = u;
      drawingWin.grabY = v;
      return;
    }
    if ((unsigned)u < 640 && (unsigned)v < 480) {
      logicalMotion(x, y);
      if (action == 1)
        key(32);
    }
    return;
  }
  logicalMotion(x, y);
  if (!menuOpen && wallPointer(x,y,action)) return;
  if (action == 1 && !menuOpen && clickTermButton(x, y)) {
    updateAC();
    return;
  }
  int pointX = x, pointY = y;
  x /= 8;
  y /= 8;
  if (anim) {
    if (action == 1)
      key(32);
    return;
  }
  if (action == 0 || action == 2) {
    // A final pointer sample can arrive only on release.
    if (drag) dragSample(x,y,action==0);
    return;
  }
  if (menuOpen) {
    int z = y - actionTop;
    menuOpen = 0;
    if (x < actionLeft || x >= actionLeft + ACTION_COLS)
      return;
    if (z == 5) { key(330); return; }
    if (z == 4) {
      CTask *t = newTerminal();
      if (t)
        focus(t);
      return;
    }
    if (z >= 0 && z < 4) {
      key((int[]){324, 325, 326, 323}[z]);
    }
    return;
  }
  if (action == 1 && docClick(pointX, pointY, NULL)) {
    updateAC();
    return;
  }
  for (CTask *t = sys_winmgr_task->last_task; t != sys_winmgr_task; t = t->last_task) {
    if (!windowHit(t, x, y))
      continue;
    if (t == popup) {
      if (y < t->win_top) {
        setCompletion(0);
        updateAC();
      } else {
        int slot=y-t->win_top-1;
        // Browsers may reserve digit shortcuts. Click the row number
        // for the definition or the word itself to complete the line.
        if (dictRows && slot>=liveAC.num_fillins)
          acDictionary(slot-liveAC.num_fillins,x<t->win_left+3);
        else
          choose(slot);
        updateAC();
      }
      return;
    }
    int mode = WinBorderHit(t,x,y);
    focus(t);
    if (action == 3 && mode == 0) {
      key(324);
      return;
    }
    if (action != 1 || mode == WIN_HIT_NONE)
      return;
    beginWindowDrag(t,mode,x,y);
    return;
  }
}
#include "progress.h"
#include "pulldown.h"
static int waitingMenuOpen(void) { return pull.open; }
// A task blocked in GetMsg may have a live draw callback, just as with
// GetKey. Keep mouse delivery through the regular message queue.
API int drawingMessages(void) {
  return question==-2 && J.drawOwner && !trap && !memoryFault;
}
static int oldLeft,oldTop,oldRight,oldBottom;
// The ISO foreground pass has drawn shifted glyphs at their final
// positions. Invalidate covered neighbors for the next frame so a
// moved superscript can never leave old pixels in an unchanged cell.
static void retainShiftDamage(void) {
  if (!ddShiftPresent) return;
  ddShiftPresent=0;
  for (int i=0; i<text.cols*text.rows; ++i) {
    int dy=ddShift(cells[i]);
    if (dy)
      overlay(i%text.cols*8+panTextX, i/text.cols*8+panTextY+dy, 8, 8);
  }
}
// Invalidate visible runs in the retained text cache. Fully covered
// pictures do not spend time rotating a mesh or redrawing hidden pixels.
static int pictureDamage(U16 z, int left, int top, int right, int bottom) {
  int visible=0;
  for (int y=top; y<bottom;) {
    int endY=ClampI64((y/FONT_HEIGHT+1)*FONT_HEIGHT,y+1,bottom);
    U16 *owners=windowOwners+(y/FONT_HEIGHT)*TEXT_COLS;
    for (int x=left; x<right;) {
      int first=x;
      while (x<right && owners[x/FONT_WIDTH]<=z)
        x=(x/FONT_WIDTH+1)*FONT_WIDTH;
      if (x>first) {
        overlay(first,y,(x<right?x:right)-first,endY-y);
        visible=1;
      }
      x=(x/FONT_WIDTH+1)*FONT_WIDTH;
    }
    y=endY;
  }
  return visible;
}
#include "terminalblot.inc"
static int foregroundLayers(void) {
  visibleMenuMesh=0;
  Fs = sys_focus_task;
  if (paintRawConsole()) return 1;
  int w = frame.width_internal, h = frame.height;
  if (editing)
    editorDraw();
  beginFrame();
  // A shifted or dismissed window can expose the partial cells at the
  // bottom and right edges. Those pixels have no entry in the glyph cache.
  if (!fullPaint && oldRight && ((w | h) & 7))
    includePixels(oldLeft, oldTop, oldRight, oldBottom);
  oldRight = 0;
  paintTextPlanes(frame.body, w, text.cols, text.rows, 1);
  retainShiftDamage();
  paintTermButton();
  fullPaint = 0;
  for (int j = 0; j < h; j++)
    if (w % 8)
      memset(frame.body + j * w + w / 8 * 8, 15, w % 8);
  if (h % 8)
    memset(frame.body + h / 8 * 8 * w, 15, (h % 8) * w);
  if (!editing)
    for (int i=0; i<pictureCount; ++i) {
      CTask *t=pictureQueue[i].task;
      CDoc *d=pictureQueue[i].doc;
      if (!TaskValidate(t) || t->closed || t->display_doc!=d)
        continue;
      for (int k=0; k<d->np; ++k)
        if (d->images[k].offset>=0)
          terminalBlot(t, d->images+k);
    }
  return 0;
}
// Browser time outside the guest belongs to the single task scheduler's
// idle counter. WinCalcIdles owns the quarter-second moving sample and
// the original V5.03 clamp. Never enter a waiting task to take a sample.
API void sampleIdle(double elapsed) {
  static double last;
  if (!(elapsed>=0 && elapsed<1e15) || !sys_winmgr_task || reentry ||
      getWorld(world.winmgr[0]+OFF_winmgr_t,8)!=(U32)world.wm_timing) return;
  double now=clockms();
  if (now-last<=250) return;
  last=now;
  U8 *cpu=world.cpus[0];
  putWorld(cpu+OFF_cpus_idle_pt_hits,(I64)(elapsed>now?now:elapsed),8);
  CTask *owner=Fs;
  int oldFuel=fuel;
  Fs=sys_winmgr_task;
  fuel=200000;
  isoRoutine("WinCalcIdles",0,0,0,0,0,0);
  Fs=owner;
  fuel=oldFuel;
}
// Resolve the border document's screen-relative CM and color entries at
// the live window size. Do not assume the display is 80 by 60.
static void positionDocTag(LiveDocTag *tag, GDoc *doc) {
  int x = 0, y = 0;
  DdSettings state = {.cur_text_attr=Fs->text_attr, .dft_text_attr=Fs->text_attr};
  for (GDocEntry *e = (GDocEntry *)(U32)doc->head.next;
       e != (GDocEntry *)doc && (U32)e != tag->entry; e = (GDocEntry *)(U32)e->next) {
    if (e->type_u8 >= DOCT_FOREGROUND && e->type_u8 <= DOCT_DFT_BACKGROUND) {
      DdEntry entry = {.type=e->type, .attr=e->attr};
      DocRecalc(&dd, &entry, &state);
    } else if (e->type_u8 == DOCT_CURSOR_MOVEMENT) {
      x = ClampI64((I64)ddCursorX(x, Fs->win_width, e->de_flags) + (I32)e->attr, -DOC_SIZE, DOC_SIZE);
      y = ClampI64((I64)ddCursorY(y, Fs->win_height, e->de_flags) + (I32)e->cursor_y_offset, -DOC_SIZE, DOC_SIZE);
    } else if (e->type_u8 == DOCT_NEW_LINE) {
      x = 0;
      y++;
    } else if (e->de_flags & DOCEF_TAG)
      x += ClampI64(e->max_col, 0, Fs->win_width);
  }
  tag->x = x;
  tag->y = y;
  tag->attr = state.cur_text_attr;
}
// As in DocRecalc, a +TC callback owns the replacement tag in its
// document's task heap. Only invoke non-suspending functions of the
// installed foreground module, never an address loaded from a file.
static void refreshOutputTags(void) {
  if (!outputTagCount || question || editing || anim || activeWorker ||
      docAction.fp || trap || memoryFault || exceptionPending || reentry || jitDepth)
    return;
  double stamp = clockms();
  if (outputTagTime >= 0 && stamp >= outputTagTime && stamp - outputTagTime < 32) return;
  outputTagTime = stamp;
  CTask *saved = Fs;
  int oldFuel = fuel;
  fuel = 2000000;
  int count = outputTagCount;
  for (int i = 0; i < count; i++) {
    LiveDocTag *tag = outputTags + i;
    if (!tag->entry || tag->owner != activeCommand.owner ||
        !TaskValidate(tag->owner) || tag->owner->closed)
      continue;
    Fs = tag->owner;
    int offset = tag->border ? OFF_tasks_border_doc : OFF_tasks_put_doc;
    GDoc *doc = dgCheck(tag->doc, tag->entry);
    if (!doc || tag->doc == tag->entry || getWorld(guestTask()+offset,8) != tag->doc) {
      tag->entry = 0;
      continue;
    }
    if (doc->locked_flags & 1) continue;
    GDocEntry *e = (GDocEntry *)tag->entry;
    I64 fp = e->tag_cb;
    if (e->type_u8 != DOCT_TEXT || !(e->de_flags & DOCEF_TAG_CB) ||
        fp <= 0 || fp > J.nfunc || !validWorkerFunction(fp, 0)) continue;
    I64 oldTag = e->tag;
    I64 label = svc(CB_CALL + fp, tag->doc, tag->entry, doc->mem_task, 0, 0, 0);
    if (memoryFault || trap || exceptionPending || question) {
      tag->entry = 0;
      memoryFault = trap = exceptionPending = question = 0;
      message("Document tag callback failed");
      break;
    }
    if (!dgCheck(tag->doc, tag->entry) || e->tag != oldTag || e->tag_cb != fp ||
        (U64)label > 0xffffffffU || !label || label == tag->doc || label == tag->entry) {
      tag->entry = 0;
      continue;
    }
    U8 *value = (U8 *)(U32)label;
    int max = MSize(value), n = 0;
    while (n < max && value[n]) n++;
    if (n >= max) {
      tag->entry = 0;
      continue;
    }
    if (oldTag != label && oldTag && (U64)oldTag <= 0xffffffffU && MSize((U8 *)(U32)oldTag))
      dgFree(oldTag);
    e->tag = label;
    e->max_col = n;
    if (n >= DD_PATH) n = DD_PATH - 1;
    memcpy(tag->value, value, n);
    tag->value[n] = 0;
    if (tag->border) {
      positionDocTag(tag, doc);
    } else {
      DdLinks *links = linksFor(Fs->put_doc);
      for (U32 id = 1; id <= links->count; id++)
        if (links->directory[id] == DD_FIELD_SLOT && links->generation[id] == ddGeneration &&
            links->entry[id] == tag->entry)
          StrCpy(links->slot[id], tag->value);
    }
  }
  Fs = saved;
  fuel = oldFuel;
}
API U8 *paint(int steps) {
  refreshOutputTags();
  Fs = sys_winmgr_task;
  composeTasks((anim == 2 && steps > 0) || question == -1 || drawingMessages());
  Fs=sys_focus_task;
  if (screenRaw) return screenPixels();
  if (anim == 1 || (graphicActive && (anim || question < 0))) {
    CTask *save = Fs;
    Fs = &program;
    while (anim == 1 && steps-- > 0 && !trap) {
      fuel = 2000000;
      resume();
    }
    Fs = save;
    drawWithPeer();
    int border = drawingWin.framed ? 8 : 0;
    oldLeft = drawingWin.x - border;
    oldTop = drawingWin.y - border;
    oldRight = drawingWin.x + 640 + border;
    oldBottom = drawingWin.y + 480 + border;
  }
  if (!editing) drawProgress();
  if (pull.open) renderPull(0);
  if (menuOpen) paintWindowActions();
  if (peerTyping()) Fs = activeCommand.owner;
  return screenPixels();
}
API int running() { return anim; }
