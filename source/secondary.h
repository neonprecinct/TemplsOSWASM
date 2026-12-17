// A CPU1 task may offer a self-contained numeric partition to a browser
// worker. Its record stays on the real Seth task ring. The submitting
// session owns every pointer, completion flag, document and result.
enum { SECONDARY_SUM=1, SECONDARY_SORT=2 };
API int secondaryActive(void) { return secondarySeth && sethCount==2; }
static int offering;
static I32 processorBuffer[1000000];
static int sortSpan(I64 p,I64 count) {
  return (U64)p<=0xffffffffU && !(p&3) && count>0 && count<=ITEMS(processorBuffer) &&
         (U32)p-(U32)region.arena<sizeof region.arena &&
         heapRemaining((U8 *)(U32)p)>=count*(I64)sizeof(I32);
}
API U32 secondaryBuffer(void) { return (U32)processorBuffer; }
// This entry point also runs in a separate execution agent using the
// same downloaded Wasm module. Only bounds and copied values cross over.
// No guest is booted in that worker and it receives no guest addresses.
API I64 secondaryCompute(int kind,int lo,int n) {
  if (kind==SECONDARY_SUM && lo>=0 && lo<=n && n<=1000000)
    return rangeSum(lo,n);
  if (kind==SECONDARY_SORT && n>0 && n<=ITEMS(processorBuffer)) {
    I64 budget=96LL*n;
    if (radixSpecial(processorBuffer,n,&budget)) return n;
  }
  return -1;
}
static I64 secondaryService(I64 op,I64 a,I64 b) {
  if (!activeWorker) return 0;
  Worker *w=workers+activeWorker-1;
  if (!op || op==3)
    return w->remote==REMOTE_DONE && w->from==a && w->until==b ?
           (op ? w->answer : 1) : 0;
  if (offering!=activeWorker || w->remote!=LOCAL_WORK) return 0;
  if (op==SECONDARY_SORT ? !sortSpan(a,b) :
      op!=SECONDARY_SUM || a<0 || a>b || b>1000000) return 0;
  w->kind=op;
  w->from=a;
  w->until=b;
  w->remote=REMOTE_WAIT;
  taskClock=(TaskClock){.savedIdle=-1};
  question=-3;
  return 1;
}
// Stage only the two linked entries whose source yields before any
// observable effect. They are re-entered at the same call after completion.
// Ordinary workers continue to execute with full access to their session.
API int secondaryOffer(void) {
  if (!secondaryActive() || activeWorker || offering) return 0;
  for (int i=0;i<BACKGROUND_TASKS;i++) {
    Worker *w=workers+i;
    CTask *t=tasks+WORKER_BASE+i;
    if (!w->live || w->remote!=LOCAL_WORK || cpuFor(t)!=1 || w->ending ||
        (U64)w->fp-NATIVE_ID>=ITEMS(nativeDecls) || !workerReady(i)) continue;
    const NativeDecl *f=nativeDecls+w->fp-NATIVE_ID;
    if (!((equal(f->file,"Demo/Templates/MultiCore1.HC") && equal(f->name,"MPRoutine")) ||
          (equal(f->file,"Demo/MultiCore/MPRadix.HC") && equal(f->name,"MPSort")))) continue;
    offering=i+1;
    stepWorker(i,0);
    offering=0;
    if (w->live && w->remote==REMOTE_WAIT) return i+1;
  }
  return 0;
}
static Worker *pendingWork(int slot) {
  if ((U32)slot-1>=BACKGROUND_TASKS) return NULL;
  Worker *w=workers+slot-1;
  return w->live && w->remote==REMOTE_WAIT ? w : NULL;
}
API I64 secondaryField(int slot,int index) {
  Worker *w=pendingWork(slot);
  if (!w) return 0;
  switch (index) {
    case 0:return tasks[WORKER_BASE+slot-1].task_num;
    case 1:return w->kind;
    case 2:return w->from;
    case 3:return w->until;
  }
  return 0;
}
API int secondaryComplete(int slot,U64 serial,I64 result) {
  Worker *w=pendingWork(slot);
  if (!w || tasks[WORKER_BASE+slot-1].task_num!=serial) return 0;
  w->remote=REMOTE_RETRY;
  if (result<0) return 1;
  if (w->kind==SECONDARY_SORT) {
    if (result!=w->until || !sortSpan(w->from,w->until)) return 1;
    memcpy((void *)(U32)w->from,processorBuffer,w->until*sizeof(I32));
  }
  w->answer=result;
  w->remote=REMOTE_DONE;
  return 1;
}
