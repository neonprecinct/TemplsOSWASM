// KMain is a linked HolyC function. The host owns the linear-memory heap,
// viewport, RedSea backing store and the transition to the desktop event loop.
static int bootStage, bootPending, warmStart, mountStartup;
// Request the long Adam path only on the initial supplied live volume.
// Restores start before the saved disk is exchanged. A warm restart
// recompiles StartOS from the running drive and honors its Once queue.
API int startFromSource(void) {
  if (started || bootStage || warmStart || mountStartup) return 0;
  return mountStartup = 1;
}
static U64 initializedEvents, routedEvents;
static U32 defaultEvent, timerAcknowledged;
// Every browser tick is consumed once. A late tab can account for many
// elapsed jiffies in one callback. Avoid redispatch while the callback
// itself reads cnts. IntNop acknowledges early, unclaimed notifications.
static void deliverKernelTick(void) {
  if(!timerActive || timerPending ||
     (I64)clockms()==getWorld(world.cnts[0]+OFF_cnts_jiffies,8)) return;
  timerPending=TRUE;
  U32 handler=kernelEvents[KERNEL_TIMER];
  svc(handler,handler==defaultEvent?0:(U32)guestTask(),0,0,0,0,0);
  timerPending=FALSE;
}
API int kernelEarlyTicks(void){return timerAcknowledged;}
static I64 bindKernelEvent(I64 irq,I64 fp) {
  if(started || Fs!=tasks)return 0;
  if(irq==-1 && !fp && timerPending && kernelEvents[KERNEL_TIMER]==defaultEvent){
    timerPending=FALSE;
    timerAcknowledged++;
    return 1;
  }
  if((U64)irq>=KERNEL_RESERVED)return 0;
  if(bootStage==2) {
    if(!fp) {
      if(irq!=KERNEL_TIMER || timerActive || initializedEvents!=~0ULL)return 0;
      timerActive=TRUE;
      deliverKernelTick();
      return 1;
    }
    if(timerActive || (U64)fp-NATIVE_ID>=ITEMS(nativeDecls))return 0;
    int idx=fp-NATIVE_ID;
    const NativeDecl *decl=nativeDecls+idx;
    if(!tableSlot(idx) || decl->params || decl->kind || decl->variadic ||
       suspends(idx) || !equal(decl->name,"IntNop"))return 0;
    defaultEvent=kernelEvents[irq]=fp;
    initializedEvents|=1ULL<<irq;
    return 1;
  }
  if(bootStage!=3 || !timerActive || initializedEvents!=~0ULL)return 0;
  // Accept only the matching, freshly allocated guest record. Copy its
  // procedure handle into the sealed dispatcher at boot, so later writes
  // to the public diagnostic table cannot redirect a kernel fault.
  Bool fault=(irq>0 && irq<KERNEL_TIMER) || irq==KERNEL_DEBUG;
  if(fault) {
    U64 base=getWorld(world.dbg[0]+OFF_dbg_int_fault_code,8);
    if(base>0xffffffffU || !base || MSize((U8*)(U32)base)!=256*8 ||
       fp!=base+8*irq || getWorld((U8*)(U32)fp,4)!=irq)return 0;
    fp=getWorld((U8*)(U32)fp+4,4);
  }
  if((U64)fp-NATIVE_ID>=ITEMS(nativeDecls))return 0;
  int idx=fp-NATIVE_ID;
  const NativeDecl *decl=nativeDecls+idx;
  if(!tableSlot(idx) || suspends(idx) || decl->kind || decl->variadic)return 0;
  if(irq==KERNEL_TIMER){
    if(decl->params!=1 || !equal(decl->name,"IntCore0TimerHndlr"))return 0;
  } else if(irq==KERNEL_DIVIDE){
    if(decl->params || !equal(decl->name,"IntDivZero"))return 0;
  } else if(fault) {
    if(decl->params!=2 || !equal(decl->name,"Fault2"))return 0;
  } else return 0;
  kernelEvents[irq]=fp;
  routedEvents|=1ULL<<irq;
  return 1;
}
// Called only on an explicit in-session reboot of the running drive.
// Mounting a browser backup does not enable startup script execution.
API int startWarm(void) {
  if (bootStage || started || mountStartup) return 0;
  return warmStart = 1;
}
// The browser delivers one complete event at a time. A read consumes
// only the pending event. Ctrl-Alt shortcuts use this same route.
static I64 pendingScan = -1;
// The browser delivers callbacks synchronously. A single live pointer
// sample suffices. The FIFO holds its nonzero token, never device bytes.
// The final field read invalidates that token before another event runs.
static struct {
  int x, y, wheel, buttons;
  U8 token, pending;
} pointerSample;
static int lockLights, typeRate = -1;
// Query replies belong to the initiating task. Key and pointer events
// have independent delivery paths and cannot consume these replies.
typedef struct { U64 generation; I64 value; Bool ready; } InputReply;
static InputReply inputReplies[TASK_SLOTS+1];
static InputReply *taskInputReply(void) {
  if (!Fs) return NULL;
  int slot=TASK_SLOTS;
  if (Fs!=&program) {
    U32 off=(U32)Fs-(U32)tasks;
    if (off>=sizeof tasks || off%sizeof(CTask))return NULL;
    slot=off/sizeof(CTask);
  }
  InputReply *r=inputReplies+slot;
  if (r->generation!=Fs->task_num) *r=(InputReply){.generation=Fs->task_num};
  return r;
}
API int keyboardLights(void) { return lockLights; }
API int keyboardRate(void) { return typeRate; }
static I64 inputService(int op, I64 data) {
  switch (op) {
  case 0: {
    I64 sample = pendingScan;
    pendingScan = -1;
    return sample;
  }
  case 1: {
    pendingScan = -1;
    InputReply *r=taskInputReply();
    if (r) r->ready=FALSE;
    break;
  }
  case 2: lockLights = data & 7; break;
  case 3: typeRate = data & 127; break;
  case 4: return 1; // Canvas accepts wheel events.
  case 10: { // Pointer capability or a snapshot of current buttons.
    InputReply *r=taskInputReply();
    if(!r || (data!=0 && data!=1))return 0;
    r->value=data ? pointerSample.buttons : inputService(4,0);
    r->ready=TRUE;
    return 1;
  }
  case 11: {
    InputReply *r=taskInputReply();
    if(!r || !r->ready)return -1;
    if (data) r->ready=FALSE;
    return r->value;
  }
  case 5: return pointerSample.pending ? pointerSample.token : 0;
  case 6:
  case 7:
  case 8:
  case 9:
    if (!pointerSample.pending || data != pointerSample.token) return -1;
    if (op == 6) return pointerSample.buttons;
    if (op == 7) return pointerSample.x;
    if (op == 8) return pointerSample.y;
    pointerSample.pending = 0;
    return pointerSample.wheel;
  }
  return 0;
}
static void keyboardSample(U32 scan) {
  pendingScan = scan;
  isoRoutine("KbdMsHndlr", 1, 0, 0, 0, 0, 0);
  pendingScan = -1;
}
API int rebootPending(void) {
  int pending = bootPending;
  bootPending = 0;
  return pending;
}
static I64 keyHook;
API int kernelBootStage(void) { return bootStage; }
#include "kernelproject.h"
static I64 bootService(I64 action) {
  if(action==10 || action==11)return requestProjectBuild(action==11);
  if (action == 9) {
    if (!started && !warmStart)
      return 0;
    if (!getWorld(world.sys_registry_doc, 8)) {
      CTask *owner = Fs;
      Fs = adam_task;
      isoRoutine("RegCache", 0, 0, 0, 0, 0, 0);
      Fs = owner;
    }
    return !!getWorld(world.sys_registry_doc, 8);
  }
  if (action == 8)
    return bootStage == 3 && !started && Fs == tasks ? GD_BD : 0;
  if (action == 7) {
    bootPending = 1;
    return 1;
  }
  if (action == 4) {
    putWorld(world.text[0] + OFF_text_cols, text.cols, 8);
    putWorld(world.text[0] + OFF_text_rows, text.rows, 8);
    return 1;
  }
  if (action == 5) {
    invalidate();
    return 1;
  }
  if (action == 6)
    return keyHook;
  if (action != bootStage || started || Fs != tasks)
    return 0;
  switch (action) {
  case 0:
    adam_task = sys_focus_task = Fs;
    if (!openTaskHeaps()) return 0;
    Fs->next_task = Fs->last_task = Fs;
    Fs->text_attr = 0xf1;
    Fs->border_attr = 0x90;
    putWorld(world.rev_bits_table, (U32)world.reverse_bits, 8);
    putWorld(world.set_bits_table, (U32)world.popcounts, 8);
    memcpy(world.array_data, sourceArrayData, sizeof sourceArrayData);
    break;
  case 1: {
    U8 *p = guestTask();
    StrCpy(Fs->task_name, (char *)p + OFF_tasks_task_name);
    StrCpy(Fs->task_title, (char *)p + OFF_tasks_task_title);
    Fs->title_src = p[OFF_tasks_title_src];
    Fs->win_top = getWorld(p + OFF_tasks_win_top, 8);
    Fs->win_right = getWorld(p + OFF_tasks_win_right, 8);
    memcpy(text.border_chars, world.text[0] + OFF_text_border_chars,
           sizeof text.border_chars);
    WinDerivedValsUpdate(&program);
    TaskDerivedValsUpdate(Fs);
    break;
  }
  case 2:
    putWorld(world.graphics_coords+OFF_gr_scrn_zoom,1,8);
    initScreenHooks();
    Seed(0, Fs);
    demo.width = demo.width_internal = 640;
    demo.height = 480;
    DCFill(&demo, PICTURE_TRANSPARENT);
    bindVolume();
    bindGuestTables();
    syncGuestDrive();
    break;
  case 3:
    for (int fault=0;fault<=KERNEL_TIMER;fault++)
      if(!(routedEvents&(1ULL<<fault)))return 0;
    if(!(routedEvents&(1ULL<<KERNEL_DEBUG)))return 0;
    if (!gdLet2Drv('T', 0) || !(GD_READ_BD(flags, 4) & GD_BDF_INITIALIZED) ||
        GD_READ_DV(root_clus, 8) != drive.root_clus || !GD_READ_DV(cur_fat_blk, 8))
      return 0;
    lastKey[0] = 0;
    initScalarTypes();
    initGuestCompiler();
    compilerDefinitions=compiledSymbols();
    if (!compilerDefinitions) return 0;
    isoRoutine("CInit",0,0,0,0,0,0);
    compilerDefinitions=NULL;
    if (memoryFault || exceptionPending || !attachCompilerTables()) return 0;
    break;
  default:
    return 0;
  }
  bootStage++;
  return 1;
}
#include "kstart.inc"
static void startKernel(void) {
  env = &trial;
  fuel = 2000000;
  // Both the first load and a page restart use the mounted live CD.
  putWorld(world.sys_boot_src,BOOT_SRC_DVD,4);
  putWorld(world.sys_cache_line_width,GUEST_DFT_CACHE_LINE_WIDTH,8);
  isoRoutine(KSTART_ENTRY, 0, 0, 0, 0, 0, 0);
  if (bootStage != 4 || memoryFault || trap || exceptionPending)
    failBoot();
}
static void bootComplete(void) {
  U32 level = getWorld(world.sys_run_level, 4);
  level |= (1 << GUEST_RLf_DOC) | (1 << GUEST_RLf_WINMGR) | (1 << GUEST_RLf_HOME) |
           (1 << GUEST_RLf_ADAM_SERVER) | (1 << GUEST_RLf_AUTO_COMPLETE);
  putWorld(world.sys_run_level, level, 4);
  bootStage++;
}
static I64 commandTask(I64 mode, I64 parent, I64 name) {
  CTask *p = gdTask(parent);
  if (!p || !TaskValidate(p) || Fs == &program)
    return 0;
  if (mode == 2) {
    p->waiting = 1;
    return taskPtr(p);
  }
  if ((U64)mode > 1)
    return 0;
  char taskName[32];
  if (name) {
    char *s = literal(name);
    if (memoryFault)
      return 0;
    int i = 0;
    while (i < 31 && s[i]) {
      taskName[i] = s[i];
      i++;
    }
    taskName[i] = 0;
  }
  CTask *t = mode ? newTerminal() : spawnServant(p);
  if (!t)
    return 0;
  if (name && !equal(taskName, "Unnamed Task")) {
    StrCpy(t->task_name, taskName);
    StrCpy(t->task_title, taskName);
  }
  putWorld((U8 *)taskPtr(t) + OFF_tasks_parent_task, taskPtr(p), 8);
  syncWorld();
  return taskPtr(t);
}
