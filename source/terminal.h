// A terminal keeps a stable address during its lifetime. The guest task_num
// changes on reuse so that a caller can distinguish successive occupants.
static CTask *nextTerminal(CTask *t) {
  int i = t - tasks - 2;
  for (int j = 1; j <= MAX_USERS; j++) {
    CTask *other = tasks + 2 + (i + j) % MAX_USERS;
    if (!other->servant && TaskValidate(other))
      return other;
  }
  return t;
}
#include "taskend.inc"
static int closeTerminal(CTask *t) {
  if (users <= 1 || t < tasks + 2 || t >= tasks + 2 + MAX_USERS || !TaskValidate(t))
    return 0;
  CTask *save = Fs, *next = nextTerminal(t);
  int i = t - tasks;
  int servant = t->servant;
  CTask *returnTo = releaseChild(t);
  // Retire this recipient before a subsequent User can reuse its slot.
  unsigned end = received;
  for (unsigned j = received; j != sent; j++)
    if (pending[j % 32].target != t)
      pending[end++ % 32] = pending[j % 32];
  sent = end;
  for (int j = 0; j < ITEMS(openFiles); j++)
    if (openFiles[j].token && openFiles[j].owner == t)
      FClose(openFiles[j].token);
  Fs = t;
  releaseChildren(t);
  visitTaskEnd(END_RELEASE);
  detachTerminal(t);
  for (int j = 0; j < ITEMS(lexSessions); j++)
    if (lexSessions[j].owner == t)
      lexSessions[j].view = NULL;
  for (int j = 0; j < ITEMS(guestExpressions); j++)
    if (guestExpressions[j].owner == t)
      guestExpressions[j].guest = NULL;
  if(t==suiteUser){suiteUser=NULL;suiteId=0;memset(suiteData,0,sizeof suiteData);}
  heapReset(t);
  taskTables[i] = NULL;
  // Keep the bounded pool of inline pixel buffers allocated to this slot.
  // Their page headers are owned by the raster after the first write.
  docs[i].n = docs[i].np = 0;
  ddLinks[i].count = ddLinks[TASK_SLOTS + i - 2].count = 0;
  memset(&ddViews[i - 2], 0, sizeof(*ddViews));
  memset(&envs[i - 2], 0, sizeof(*envs));
  memset(debugCalls+i-2, 0, sizeof(DebugCall));
  memset(world.tasks[i], 0, sizeof world.tasks[i]);
  memset(t, 0, sizeof *t);
  t->closed = 1;
  users--;
  Fs = save == t ? next : save;
  if (returnTo) WinFocus(returnTo);
  else if (!sys_focus_task)
    WinFocus(next);
  if (!servant) {
    maximized = 0;
    retile();
  } else
    WinZBufUpdate();
  syncWorld();
  return 1;
}
