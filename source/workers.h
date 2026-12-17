// V5.03 tasks are scheduled cooperatively. They share the disk and heap
// arena but have distinct task records, continuations and timer deadlines.
// The browser can sleep until the earliest outstanding alarm.
typedef struct {
  int nfunc, sl;
  char strings[sizeof J.str];
} SessionLiterals;
enum { LOCAL_WORK, REMOTE_WAIT, REMOTE_DONE, REMOTE_RETRY };
typedef struct {
  int live, runnable, registered, bytes, waiting, scratch, ending;
  int remote, kind;
  I64 from, until, answer;
  GDoc *inputDoc;
  I64 inputIndex;
  int inputOffset, inputCount;
  I64 fp, arg;
  U64 creatorSerial;
  U32 packedRecord, packedModule, documentGeneration;
  U32 savedSong, savedAnimation;
  CTask *creator, *parent;
  TaskClock timer;
  PausedChain frames;
  WorkerRows rows;
  // The procedure table belongs to the module that issued Spawn. Retain
  // those Wasm bytes and literals if the command was JIT compiled.
  U8 module[sizeof code];
  SessionLiterals state;
  Environment globals;
} Worker;
static Worker workers[BACKGROUND_TASKS];
// A command may finish while workers still hold pointers into its local
// arrays. Keep those pages until every worker sharing this heap exits.
// A second terminal's Ed can be waiting with its own scratch arrays.
static U32 parkedEditorHeap;
static U32 heldProgramHeaps(void) {
  U32 used = parkedEditorHeap;
  for (int i=0; i<BACKGROUND_TASKS; i++)
    if (workers[i].live) used |= 1U << workers[i].scratch;
  return used;
}
static void resetProgramHeap(int k) {
  gxReleaseTransforms(k);
  heapReset((CTask *)&taskHeaps[HEAP_TASKS+k]);
  taskTables[HEAP_TASKS+k] = NULL;
}
static void nextProgramHeap(void) {
  U32 held = heldProgramHeaps();
  int k = programHeap;
  if (held & (1U<<k)) {
    k = 0;
    while (held & (1U<<k)) k++;
  }
  // A worker can also be cancelled by its sibling, without stepWorker.
  for (int i=0; i<=BACKGROUND_TASKS; i++)
    if (i==k || (!(held & (1U<<i)) && taskHeaps[HEAP_TASKS+i].alloced_u8s))
      resetProgramHeap(i);
  programHeap = k;
}
static int activeWorker, foregroundCodeSize;
static U8 foregroundModule[sizeof code];
static int workerId(I64 addr) {
  for (int i = 0; i < BACKGROUND_TASKS; i++)
    if (workers[i].live && addr == (U32)world.tasks[WORKER_BASE + i])
      return i;
  return -1;
}
// Only a live, owned, input-blocked HolyC task has both a retained
// compile environment and a pending ScanMsg call.
static int acceptsWorkerJob(int i) {
  Worker *w=workers+i;
  CTask *t=tasks+WORKER_BASE+i;
  return !activeWorker && w->creator && w->creator->task_num==w->creatorSerial &&
         (Fs==w->creator || Fs==w->parent) && w->registered && w->runnable &&
         w->waiting && !w->ending && w->bytes && !suspended(t) && !jobBlocked(t,0);
}
// Spawn(...,flags=0) reserves a continuation without queueing it.
// A later TaskQueIns or TaskQueRem in the owner can change readiness.
// Accept precisely one completed splice between live scheduler neighbors.
// The guest supplies identities, never pointers into the host task array.
static int publishWorkerQueue(I64 addr, int insert) {
  int i=workerId(addr);
  if (i<0) return 0;
  Worker *w=workers+i;
  CTask *t=tasks+WORKER_BASE+i;
  if (!w->registered || w->runnable==insert || w->ending || activeWorker==i+1 ||
      !w->creator || w->creator->task_num!=w->creatorSerial ||
      (Fs!=w->creator && Fs!=w->parent)) return 0;
  U8 *r=world.tasks[WORKER_BASE+i];
  if (getWorld(r+OFF_tasks_addr,8)!=addr ||
      getWorld(r+OFF_tasks_task_num,8)!=t->task_num ||
      getWorld(r+OFF_tasks_task_signature,4)!=GUEST_TASK_SIGNATURE ||
      getWorld(r+OFF_tasks_parent_task,8)!=taskPtr(w->parent)) return 0;
  I64 a=getWorld(r+OFF_tasks_last_task,8), b=getWorld(r+OFF_tasks_next_task,8);
  CTask *last=a?gdTask(a):NULL, *next=b?gdTask(b):NULL;
  if (!last || !next || last==next || last==t || next==t) return 0;
  if (getWorld(world.tasks[last-tasks]+OFF_tasks_next_task,8)!=(insert?addr:b) ||
      getWorld(world.tasks[next-tasks]+OFF_tasks_last_task,8)!=(insert?addr:a))
    return 0;
  if (insert) {
    if (t->next_task!=t || t->last_task!=t || last->next_task!=next || next->last_task!=last)
      return 0;
    TaskQueIns(t,next);
  } else {
    if (t->next_task!=next || t->last_task!=last || last->next_task!=t || next->last_task!=t)
      return 0;
    TaskQueRem(t);
    t->next_task=t->last_task=t;
  }
  w->runnable=insert;
  return 1;
}
static int validWorkerFunction(I64 fp, int asleep) {
  if (fp > 0 && fp <= J.nfunc && fp < JIT_SLOTS)
    return asleep || !runtimeWait(fp);
  if (fp >= NATIVE_ID && fp < NATIVE_ID + ITEMS(nativeDecls)) {
    int k = fp - NATIVE_ID;
    return tableSlot(k) && nativeDecls[k].params <= 6 && !nativeDecls[k].variadic &&
           (asleep || !suspends(k));
  }
  return 0;
}
static I64 workerCallback(I64 fp, I64 arg) {
  // Both synchronous jobs and non-suspending packed workers resolve
  // their code and global cells through the original task. Never reuse
  // a module slot if its owner or symbol has changed in the meantime.
  if (fp >= CB_PACKED && fp < CB_PACKED + ITEMS(guestExpressions)) {
    CTask *receiver = Fs;
    Worker *worker=activeWorker ? &workers[activeWorker-1] : NULL;
    if (worker && Fs==tasks+WORKER_BASE+activeWorker-1) {
      if (!worker->creator || worker->creator->task_num!=worker->creatorSerial) return 0;
      Fs=worker->creator;
    } else if (coreSubmitter) Fs = coreSubmitter;
    I64 res = svc(CB_CALL + fp, arg, 0, 0, 0, 0, 0);
    Fs = receiver;
    return res;
  }
  if (trap || !validWorkerFunction(fp, 0)) return 0;
  // A drawing job receiving its owner's task pointer sees the same local
  // application surface as draw_it, regardless of the terminal's grid size.
  if (graphicActive && J.included && coreSubmitter && arg && arg == taskPtr(coreSubmitter)) {
    U64 saved[GX_PIXELS];
    gxWindowEnter((U8 *)(U32)arg, &demo, saved, GX_PIXELS);
    // A single image may take several 640x480 normalization passes.
    // Charge four per-pixel checks as one foreground guard, never reset
    // the caller's budget or compound the allowance in nested callbacks.
    // Leave the queue handler enough of the original budget to finish
    // its bookkeeping and restore Fs even if the callback traps.
    enum { RESERVE = 512 };
    int outer = !J.drawingJob && fuel > RESERVE && fuel <= 2000000;
    if (outer) {
      J.drawingJob = 1;
      fuel = (fuel - RESERVE) * 4;
    }
    I64 result = svc(CB_CALL + fp, arg, 0, 0, 0, 0, 0);
    if (outer) {
      J.drawingJob = fuel > 0 ? 0 : -1;
      fuel = RESERVE + (fuel > 0 ? fuel / 4 : 0);
    }
    gxWindowLeave((U8 *)(U32)arg, saved, GX_PIXELS);
    return result;
  }
  return svc(CB_CALL + fp, arg, 0, 0, 0, 0, 0);
}
// Literal addresses are embedded in the retained module. Put strings
// back at the original addresses, even after the foreground recompiled.
// Locals and cursors are addressed by slot and stay in the owning worker.
static void saveLiterals(SessionLiterals *s) {
  s->nfunc = J.nfunc;
  s->sl = J.sl;
  memcpy(s->strings, J.str, J.sl);
}
static void loadLiterals(SessionLiterals *s) {
  J.nfunc = s->nfunc;
  J.sl = s->sl;
  memcpy(J.str, s->strings, s->sl);
}
static I64 reserveWorker(I64 fp, I64 parent, I64 stk) {
  // MPHalt withdraws the secondary queue before TaskEnd callbacks.
  // A callback cannot add another worker to a disappearing task ring.
  if (cpuFor(Fs)>=sethCount) return 0;
  CTask *p = gdTask(parent);
  PackedSignature *sig=NULL;
  if ((U64)fp-CB_PACKED<ITEMS(guestExpressions)) {
    sig=packedSignatures+(fp-CB_PACKED);
    if (!sig->record || pfLookup(sig->record)!=sig || sig->argc>1)return 0;
  }
  // Worker modules normally depend on the current foreground compiler
  // frame. A linked Beep takes only an integer and never borrows it.
  if (jitDepth && (fp < NATIVE_ID || fp >= NATIVE_ID + ITEMS(nativeDecls) ||
                   !equal(nativeDecls[fp - NATIVE_ID].name, "Beep")))
    return 0;
  if (!p || !TaskValidate(p) || (!sig && !validWorkerFunction(fp, 1)) || stk < 0)
    return 0;
  if (fp < NATIVE_ID && (foregroundCodeSize <= 0 || foregroundCodeSize > sizeof code))
    return 0;
  for (int i = 0; i < BACKGROUND_TASKS; i++)
    if (!workers[i].live) {
      Worker *w = workers + i;
      CTask *t = tasks + WORKER_BASE + i;
      memset(t, 0, sizeof *t);
      t->servant = 1;
      t->next_task = t->last_task = t;
      t->put_doc = t->display_doc = docs + WORKER_BASE + i;
      t->put_doc->n = t->put_doc->np = 0;
      t->win_left = 1;
      t->win_right = text.cols - 2;
      t->win_top = 13;
      t->win_bottom = text.rows - 2;
      t->text_attr = 0xf1;
      t->border_attr = 0x90;
      WinDerivedValsUpdate(t);
      StrCpy(t->dir, "T:/Home");
      w->scratch = programHeap;
      w->live = 1;
      w->remote = LOCAL_WORK;
      w->ending = 0;
      w->registered = 0;
      w->savedSong = w->savedAnimation = 0;
      w->runnable = 0;
      w->parent = p;
      w->creator = coreSubmitter ? coreSubmitter : Fs == &program ? sys_focus_task : Fs;
      w->creatorSerial=w->creator->task_num;
      w->packedRecord=sig ? sig->record : 0;
      w->packedModule=sig ? sig->module : 0;
      w->waiting = 0;
      w->inputDoc = NULL;
      w->inputIndex = w->inputCount = w->inputOffset = 0;
      w->fp = fp;
      w->timer = (TaskClock){.savedIdle = -1};
      w->bytes = 0;
      memset(&w->frames, 0, sizeof w->frames);
      memset(w->frames.pc, 255, sizeof w->frames.pc);
      U8 *record = (U8 *)taskPtr(t);
      // A recycled task is visible to WallPaper before the next syncWorld.
      // Restore its combined heap as soon as the task slot is reserved.
      U64 heap = (U32)world.heap_views[WORKER_BASE + i];
      putWorld(record + OFF_tasks_code_heap, heap, 8);
      putWorld(record + OFF_tasks_data_heap, heap, 8);
      putWorld(record + OFF_tasks_addr, (U32)record, 8);
      int cpu=cpuFor(Fs);
      taskLane[t-tasks]=cpu;
      putWorld(record + OFF_tasks_gs, (U32)world.cpus[cpu], 8);
      putWorld(record + OFF_tasks_task_signature, GUEST_TASK_SIGNATURE, 4);
      putWorld(record + OFF_tasks_cur_dv, GD_DV, 8);
      putWorld(record + OFF_tasks_display_flags, 2, 4);
      return (U32)record;
    }
  return 0;
}
static I64 workerTable(I64 address) {
  int slot = workerId(address);
  if (slot < 0 || workers[slot].registered)
    return 0;
  CTask *save = Fs;
  Fs = tasks + WORKER_BASE + slot;
  I64 table = guestHashTable();
  Fs = save;
  return table;
}
static I64 launchWorker(I64 address, I64 fp, I64 arg, I64 flags) {
  int i = workerId(address);
  if (i < 0)
    return 0;
  Worker *w = workers + i;
  CTask *t = tasks + WORKER_BASE + i;
  if (w->registered || w->fp != fp)
    return 0;
  w->arg = arg;
  w->registered = 1;
  w->documentGeneration = activeWorker ? workers[activeWorker - 1].documentGeneration : ddGeneration;
  w->runnable = !!(flags & 256);
  if (fp < NATIVE_ID) {
    w->bytes = activeWorker ? workers[activeWorker - 1].bytes : foregroundCodeSize;
    memcpy(w->module, activeWorker ? workers[activeWorker - 1].module : foregroundModule,
           w->bytes);
    saveLiterals(&w->state);
    memcpy(w->rows.framevars, frameVariables(), sizeof w->rows.framevars);
    memset(w->rows.locals, 0, (w->state.nfunc+1)*sizeof w->rows.locals[0]);
    memset(w->rows.cursor, 255, (w->state.nfunc+1)*sizeof w->rows.cursor[0]);
    WorkerRows *parent = activeRows();
    if (parent)
      memcpy(w->rows.procedures, parent->procedures,
             (w->state.nfunc+1)*sizeof w->rows.procedures[0]);
    else for (int id=1; id<=w->state.nfunc; id++) {
      WorkerProcedure *d = w->rows.procedures + id;
      StrCpy(d->name,J.functions[id-1].name);
      d->type = J.functions[id-1].type;
      d->waits = !!J.waits[id];
      d->event = runtimeEvent(id);
      d->realMask = 0;
      for (int arg=0; arg<ITEMS(J.paramType[id]); arg++)
        if (J.paramType[id][arg] == REAL_T) d->realMask |= 1U<<arg;
    }
    w->frames.rows = &w->rows;
    w->globals = *env;
  }
  U8 *record = (U8 *)(U32)address;
  t->task_num = getWorld(record + OFF_tasks_task_num, 8);
  memcpy(t->task_name, record + OFF_tasks_task_name, 31);
  StrCpy(t->task_title, t->task_name);
  if (w->runnable) {
    TaskQueIns(t, Fs == &program ? sys_focus_task : Fs);
  }
  return 1;
}
// A worker executing a task-end callback must still have a valid hash
// table and heap. Clean up descendants before freeing their parent.
static void releaseChildren(CTask *t) {
  for (int i = 0; i < BACKGROUND_TASKS; i++)
    if (workers[i].live && (workers[i].parent == t || workers[i].creator == t))
      stopWorker(i);
}
static void workerJit(Worker *w, I64 fp, I64 arg) {
  if (fp <= 0 || fp > w->state.nfunc || !w->bytes)
    return;
  I64 values[] = {arg, 0, 0, 0, 0, 0, fp}, *old = activeCallback;
  activeCallback = values;
  execute(w->module, w->bytes);
  activeCallback = old;
}
static int workerReady(int i) {
  Worker *w = workers + i;
  if (!w->live || !w->runnable || w->remote==REMOTE_WAIT || suspended(tasks + WORKER_BASE + i))
    return 0;
  if (!w->waiting)
    return 1;
  U8 *head = world.tasks[WORKER_BASE + i] + OFF_tasks_srv_ctrl;
  return getWorld(head, 8) != (U32)head && !jobBlocked(tasks + WORKER_BASE + i, 0);
}
_Static_assert(CB_END_NATIVE+ITEMS(nativeDecls)<=CB_BUILTIN, "callback handle space");
static int endProcedure(I64 tag) {
  U64 k=(U64)tag-CB_END_NATIVE;
  if (k>=ITEMS(nativeDecls)) return 0;
  const NativeDecl *d=nativeDecls+k;
  if (d->params || d->kind || d->variadic || !tableSlot(k) || !suspends(k)) return 0;
  return NATIVE_ID+k;
}
static void disposeWorker(int i) {
  Worker *w = workers + i;
  int k = WORKER_BASE + i;
  CTask *t = tasks + k;
  U8 *p = world.tasks[k];
  w->runnable = 0;
  releaseChildren(t);
  I64 cb = getWorld(p + OFF_tasks_task_end_cb, 8);
  if (cb)
    cb=visitTaskEnd(END_REDIRECT)==taskPtr(t) ? getWorld(p+OFF_tasks_rip,8) : 0;
  if ((U64)cb - CB_END_WAIT < JIT_SLOTS && !w->ending)
    cb -= CB_END_WAIT;
  if (cb && cb < NATIVE_ID && w->bytes)
    workerJit(w, cb, 0);
  else if (cb)
    workerCallback(cb, 0);
  visitTaskEnd(END_RELEASE);
  // The head of the sibling queue is a CTask field, as in TaskQueInsChild.
  I64 a = getWorld(p + OFF_tasks_last_sibling_task, 8);
  I64 b = getWorld(p + OFF_tasks_next_sibling_task, 8);
  if (a && b && a == (U32)a && b == (U32)b) {
    U32 start = (U32)world.tasks;
    if ((U32)a - start < sizeof world.tasks - OFF_tasks_next_sibling_task - 8 &&
        (U32)b - start < sizeof world.tasks - OFF_tasks_last_sibling_task - 8) {
      putWorld((U8 *)(U32)a + OFF_tasks_next_sibling_task, b, 8);
      putWorld((U8 *)(U32)b + OFF_tasks_last_sibling_task, a, 8);
    }
  }
  if (t->next_task && t->last_task && t->next_task != t) {
    putWorld((U8 *)taskPtr(t->next_task) + OFF_tasks_last_task, taskPtr(t->last_task), 8);
    putWorld((U8 *)taskPtr(t->last_task) + OFF_tasks_next_task, taskPtr(t->next_task), 8);
  }
  TaskQueRem(t);
  for (int j = 0; j < ITEMS(openFiles); j++)
    if (openFiles[j].token && openFiles[j].owner == t)
      FClose(openFiles[j].token);
  heapReset(t);
  taskTables[k] = NULL;
  memset(t, 0, sizeof *t);
  t->closed = 1;
  memset(p, 0, sizeof world.tasks[k]);
  taskLane[k] = 0;
  w->live = 0;
}
// Slot identity and task_num distinguish successive occupants. The JS
// instance cache is used only for this task's original callback module.
// A window manager service can compile while the foreground is paused.
static int managerCompiling;
API int workerModule(U32 address) {
  // The bounded OSTestSuite frame table has its own cache slot. Its
  // module is compiled once even for a Sleep(1) loop such as Lines.
  if (!activeWorker && jitDepth==1 && J.peerLength && frameOwner(Fs) &&
      (address==(U32)code || address==(U32)J.main)) return BACKGROUND_TASKS+1;
  // A negative slot still requires preserving the foreground continuation.
  // The submitted module can differ between calls, so do not cache it.
  if (!activeWorker) return managerCompiling ? -1 : 0;
  return address == (U32)workers[activeWorker - 1].module ? activeWorker : -1;
}
API I64 workerIdentity(void) {
  if (!activeWorker && jitDepth==1 && J.peerLength && frameOwner(Fs))
    return framePeer.generation;
  return activeWorker ? tasks[WORKER_BASE + activeWorker - 1].task_num : 0;
}
// Remember which frame suspended a worker without changing the
// guest's CTask pointers. A new occupant starts with both records clear.
static void savedWorkerFrame(U32 frame, I64 child, int song) {
  int i=workerId(child);
  if (i<0) return;
  if (song) workers[i].savedSong=frame;
  else workers[i].savedAnimation=frame;
}
static I64 checkedWorkerFrame(U8 *p, int field, U32 frame, I64 saved) {
  // The source Kill must never target a terminal or a different parent's
  // child if the foreground application has overwritten its task fields.
  int i=workerId(getWorld(p+field,8));
  if (i<0 || workers[i].parent!=gdTask((U32)p))
    putWorld(p+field,0,8);
  i=workerId(saved);
  if (i<0) return 0;
  U32 *origin=field==OFF_tasks_song_task?&workers[i].savedSong:&workers[i].savedAnimation;
  if (*origin!=frame) return 0;
  *origin=0;
  return saved;
}
static int stepWorker(int i, int stop) {
  Worker *w = workers + i;
  if (!w->live || activeWorker)
    return 0;
  CTask *t = tasks + WORKER_BASE + i;
  if (!stop && (!workerReady(i) || w->timer.deadline > clockms()))
    return 0;
  CTask *caller = Fs, *oldEnd = endingTask;
  int oldFault = memoryFault, oldTrap = trap, oldException = exceptionPending,
      oldQuestion = question;
  int oldFuel = fuel, oldEntry = reentry;
  U32 draw = J.drawOwner;
  TaskClock clock = taskClock;
  PausedChain *oldChain = chain;
  Environment *oldEnv = env;
  int savedHeap = programHeap;
  programHeap = w->scratch;
  static Environment preserved;
  static SessionLiterals saved;
  ScreenHooks foregroundHooks = screenHooks();
  installHooks(defaultHooks);
  activeWorker = i + 1;
  Fs = t;
  endingTask = NULL;
  J.drawOwner = 0;
  memoryFault = trap = exceptionPending = question = reentry = 0;
  fuel = 2000000;
  GDoc *oldDoc = lineDoc;
  int oldOffset = lineOffset, oldCount = editCount;
  I64 oldIndex = rawIndex;
  lineDoc = w->inputDoc;
  lineOffset = w->inputOffset;
  editCount = w->inputCount;
  rawIndex = w->inputIndex;
  taskClock = w->timer;
  chain = &w->frames;
  chain->workerDepth = jitDepth;
  if (w->bytes) {
    saveLiterals(&saved);
    loadLiterals(&w->state);
    preserved = trial;
    trial = w->globals;
    env = &trial;
    if (w->creator >= tasks + 2 && w->creator < tasks + WORKER_BASE) {
      Environment *parent =
          caller == w->creator && oldEnv == &trial && (oldEntry || oldQuestion < 0)
              ? &preserved
              : &envs[w->creator - tasks - 2];
      for (int k = 0; k < trial.count && k < parent->count; k++)
        if (equal(trial.vars[k].name, parent->vars[k].name))
          trial.v[k] = parent->v[k];
    }
  }
  if (!stop) {
    if (taskClock.savedIdle >= 0) {
      U8 *flags = guestTask() + OFF_tasks_task_flags;
      *flags = (*flags & ~8) | (taskClock.savedIdle ? 8 : 0);
    }
    if (w->ending && w->fp>=NATIVE_ID) {
      svc(w->fp,0,0,0,0,0,0);
    } else if (w->bytes) {
      // Invoke the task entry point via the callback prelude, bypassing
      // the top-level statements in the originating command.
      // A task animating its parent's drawing surface must see the
      // same local pixels as draw_it and browser mouse delivery.
      U64 savedPixels[GX_PIXELS];
      // An animate_task can also obtain its owner via Fs->parent_task
      // when Spawn passed a zero argument (instead of the task pointer).
      int drawing = draw && graphicActive && draw == taskPtr(w->parent) &&
                    (w->arg == draw || getWorld((U8*)draw+OFF_tasks_animate_task,8)==taskPtr(t));
      if (drawing)
        gxWindowEnter((U8 *)draw, &demo, savedPixels, GX_PIXELS);
      workerJit(w, w->fp, w->arg);
      if (drawing)
        gxWindowLeave((U8 *)draw, savedPixels, GX_PIXELS);
    } else if(w->packedRecord) {
      PackedSignature *sig=packedSignatures+(w->fp-CB_PACKED);
      if(sig->record==w->packedRecord && sig->module==w->packedModule)
        workerCallback(w->fp,w->arg);
    } else
      svc(w->fp, w->arg, 0, 0, 0, 0, 0);
  }
  // KTask clears task_end_cb and redirects the dying task to its
  // callback. A timer wait there must resume the callback, not repeat
  // the original worker. Forced cancellation remains synchronous.
  if (!stop && !w->ending && !memoryFault && !trap && !exceptionPending &&
      (question >= 0 || endingTask == t)) {
    U8 *field = guestTask() + OFF_tasks_task_end_cb;
    I64 cb = getWorld(field, 8);
    int nativeEnd=endProcedure(cb);
    if ((nativeEnd || (w->bytes && (U64)cb - CB_END_WAIT < JIT_SLOTS && cb > CB_END_WAIT &&
         cb - CB_END_WAIT <= w->state.nfunc)) &&
        visitTaskEnd(END_REDIRECT)==taskPtr(t)) {
      cb=getWorld(guestTask()+OFF_tasks_rip,8);
      w->ending = 1;
      w->fp = nativeEnd ? nativeEnd : cb - CB_END_WAIT;
      w->arg = 0;
      question = 0;
      endingTask = NULL;
      if (nativeEnd) svc(nativeEnd,0,0,0,0,0,0);
      else workerJit(w, w->fp, 0);
    }
  }
  if (stop || question >= 0 || memoryFault || trap || exceptionPending || endingTask == t) {
    question = memoryFault = trap = exceptionPending = 0;
    fuel = 150000;
    endingTask = NULL;
    discardLine();
    disposeWorker(i);
  } else {
    w->inputDoc = lineDoc;
    w->inputIndex = rawIndex;
    w->inputOffset = lineOffset;
    w->inputCount = editCount;
    w->waiting = question == -1 || question == -2;
    w->timer = w->waiting ? (TaskClock){.savedIdle = -1} : taskClock;
    w->timer.ready = !w->waiting;
    // The worker's globals occupy the original Wasm addresses only
    // until the suspended caller's environment is restored below.
    if (w->bytes && w->creator &&
        w->creator->task_num == w->creatorSerial)
      refreshDataFields(w->creator, w->documentGeneration);
    commitWorld();
  }
  lineDoc = oldDoc;
  lineOffset = oldOffset;
  editCount = oldCount;
  rawIndex = oldIndex;
  if (w->bytes) {
    if (w->creator >= tasks + 2 && w->creator < tasks + WORKER_BASE) {
      Environment *parent =
          caller == w->creator && oldEnv == &trial && (oldEntry || oldQuestion < 0)
              ? &preserved
              : &envs[w->creator - tasks - 2];
      for (int k = 0; k < trial.count && k < parent->count; k++)
        if (equal(trial.vars[k].name, parent->vars[k].name))
          parent->v[k] = trial.v[k];
    }
    w->globals = trial;
    trial = preserved;
    saveLiterals(&w->state);
    loadLiterals(&saved);
  }
  activeWorker = 0;
  installHooks(foregroundHooks);
  env = oldEnv;
  fuel = oldFuel;
  programHeap = savedHeap;
  if (!w->live && w->scratch != savedHeap && !(heldProgramHeaps() & (1U<<w->scratch)))
    resetProgramHeap(w->scratch);
  reentry = oldEntry;
  question = oldQuestion;
  taskClock = clock;
  chain = oldChain;
  J.drawOwner = draw;
  memoryFault = oldFault;
  trap = oldTrap;
  exceptionPending = oldException;
  Fs = caller;
  endingTask = oldEnd;
  return 1;
}
static int stopWorker(int i) {
  if (activeWorker) {
    if (activeWorker == i + 1)
      return 0;
    CTask *parent = Fs;
    Fs = tasks + WORKER_BASE + i;
    disposeWorker(i);
    Fs = parent;
    return 1;
  }
  return stepWorker(i, 1);
}
// A Seth task uses the regular Spawn/TaskInit resources and owns a
// separate queue. It is entered synchronously by JobQue. Its children
// take normal turns in the browser's cooperative worker scheduler.
static I64 sethLifecycle(I64 addr, I64 mode) {
  if (activeWorker || coreSubmitter || jitDepth || cpuFor(Fs)) return 0;
  if (mode==12) return SETH_CPUS;
  if (mode==10) {
    int i=workerId(addr);
    if (i<0 || secondarySeth) return 0;
    Worker *w=workers+i;
    U8 *cpu=world.cpus[1];
    if (w->runnable || !w->registered || w->parent!=adam_task ||
        (U64)w->fp-NATIVE_ID>=ITEMS(nativeDecls) ||
        !equal(nativeDecls[w->fp-NATIVE_ID].name,"CoreAPSethInit") ||
        getWorld(cpu+OFF_cpus_seth_task,8)!=addr || getWorld(cpu+OFF_cpus_num,8)!=1)
      return 0;
    secondarySeth=tasks+WORKER_BASE+i;
    taskLane[WORKER_BASE+i]=1;
    putWorld(world.tasks[WORKER_BASE+i]+OFF_tasks_gs,(U32)cpu,8);
    w->creator=adam_task;
    w->creatorSerial=adam_task->task_num;
    sethCount=2;
    return 1;
  }
  // On a single browser thread the end of the current dispatch is
  // the synchronization boundary. Withdraw the queue before callbacks.
  sethCount=1;
  if (mode==13 || !secondarySeth) return 1;
  for (int i=0; i<BACKGROUND_TASKS; i++) {
    CTask *t=tasks+WORKER_BASE+i;
    if (t!=secondarySeth && workers[i].live && cpuFor(t))stopWorker(i);
  }
  stopWorker(secondarySeth-tasks-WORKER_BASE);
  secondarySeth=NULL;
  memset(world.cpus[1],0,sizeof world.cpus[1]);
  return 1;
}
static int pumpWorker(int i) {
  if (activeWorker)
    return 0;
  stepWorker(i, 0);
  return !workers[i].live || workers[i].waiting || !!workers[i].timer.ready;
}
API double workerDelay(void) {
  double delay = -1, now = clockms();
  for (int i = 0; i < BACKGROUND_TASKS; i++)
    if (workerReady(i)) {
      double left = workers[i].timer.deadline - now;
      if (left < 0)
        left = 0;
      if (delay < 0 || left < delay)
        delay = left;
    }
  return delay;
}
API int wakeWorkers(void) {
  // Visit a round of the same V5.03 task ring that the display uses.
  // A callback may retire a sibling and spawn another in its slot.
  // A new identity joins on the following turn.
  int slots[BACKGROUND_TASKS], n=0, count=0;
  U64 serial[BACKGROUND_TASKS];
  if (!adam_task || activeWorker) return 0;
  for (int cpu=0; cpu<sethCount; cpu++) {
    CTask *root=cpu ? secondarySeth : adam_task;
    for (CTask *t=root->next_task;t && t!=root;t=t->next_task) {
      int i=(int)(t-tasks)-WORKER_BASE;
      if ((U32)i>=BACKGROUND_TASKS || !workers[i].live || !workers[i].runnable)continue;
      if (n==BACKGROUND_TASKS) return 0;
      slots[n]=i;
      serial[n++]=t->task_num;
    }
  }
  for (int j=0;j<n;j++) {
    int i=slots[j];
    if (tasks[WORKER_BASE+i].task_num==serial[j]) count+=stepWorker(i,0);
  }
  return count;
}
