// Cross-task text stays queued until the current Wasm procedure returns.
// This keeps a command's literal pool and compile environment valid until
// the end of that command, even if a task starts another terminal.
typedef struct {
  CTask *target;
  int code;
  char command[512];
} PendingText;
static PendingText pending[32];
static unsigned sent, received;
static CTask *newTerminal(void);
static int workerId(I64 addr);
static int stopWorker(int i);
static int pumpWorker(int i);
static CTask *spawnServant(CTask *parent);
static int closeTerminal(CTask *task);
static CTask *endingTask;
static int retireTask(CTask *t) {
  if (endingTask != t || !t) return 0;
  endingTask = NULL;
  if (closeTerminal(t)) return 1;
  // The last interactive window remains available for another command.
  world.tasks[t - tasks][OFF_tasks_task_flags] &= ~2u;
  return 0;
}
static int suspended(CTask *task) {
  // Suspend and IsSuspended operate on this shared task record in ISO code.
  return task && (world.tasks[task - tasks][OFF_tasks_task_flags] & (1u << 2));
}
static CTask *commandTarget(I64 p) {
  if (!p)
    return Fs == &program ? sys_focus_task : Fs;
  for (int i = 2; i < 2 + MAX_USERS; i++)
    if (p == (U32)world.tasks[i] && TaskValidate(tasks + i))
      return tasks + i;
  return NULL;
}
static void queueInput(CTask *t, const U8 *s) {
  if (!t || !s || t < tasks + 2 || t >= tasks + 2 + MAX_USERS ||
      sent - received >= 32 || StrLen((U8 *)s) > 500) {
    memoryFault = 1;
    return;
  }
  if (!memoryFault) {
    PendingText *job = pending + (sent++ % 32);
    job->target = t;
    job->code = 0;
    StrCpy(job->command, (char *)s);
  }
}
static void queueText(CTask *t, U8 *fmt, I64 count, I64 *args) {
  if (!t || !fmt || sent - received >= 32) {
    memoryFault = 1;
    return;
  }
  U8 *s = StrPrintJoin(NULL, fmt, count, args);
  if (!s)
    return;
  queueInput(t, s);
  Free(s);
}
static I64 jobService(int id, I64 a, I64 b, I64 c, I64 *args) {
  if (id == 1108) {
    int slot=workerId(a);
    if(slot>=0)return tasks+WORKER_BASE+slot==secondarySeth ? 0 : stopWorker(slot);
    CTask *t = a ? commandTarget(a) : NULL;
    if (!t || t == Fs || Fs == &program || jitDepth)
      return 0;
    return closeTerminal(t);
  }
  if (id == 1101) {
    CTask *t = newTerminal();
    if (t && a)
      queueText(t, (U8 *)literal(a), 5, args);
    return taskPtr(t);
  }
  if (id == 1105)
    return commandWindow(id,a,0);
  if (id == 1107) {
    WinZBufUpdate();
    return 0;
  }

  return 0;
}
