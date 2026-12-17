// MemPhysical.HC's downward stack, in 64 KiB Wasm pages. No memory
// translation is needed. The four shared pages sit at the start of the
// Mem32 arena, subject to Mem32's per-allocation checks. The remaining
// 32 pages are independent and private to their allocating guest tasks.
enum { MEM64_SHARED = 4 };
typedef struct {
  CTask *owner;
  U64 serial;
  U32 base, pages;
} DevSpan;
static DevSpan devSpans[MEM64_PAGES];
static int devDepth;
static Bool devShared;
static CTask *mem64Owner(void) { return Fs == &program ? sys_focus_task : Fs; }
static U32 mem64Cursor(void) {
  if (!devShared) return (U32)mem32Pool + MEM64_SHARED * DEV_PAGE;
  return devDepth ? devSpans[devDepth-1].base : (U32)mem32Pool;
}
static void mem64Publish(void) {
  U64 p=mem64Cursor(), alias=devShared ? (U32)mem32Pool : 0;
  memcpy(guestMap.mem64_ptr,&p,8);
  memcpy(guestMap.uncached_alias,&alias,8);
}
static I64 mem64Inspect(U32 addr) {
  CTask *owner=mem64Owner();
  for (int i=devDepth-1; i>=0; --i) {
    DevSpan *s=devSpans+i;
    U32 len=s->pages*DEV_PAGE;
    if (addr-s->base<len) {
      if (owner && owner==s->owner && owner->task_num==s->serial)
        return len-(addr-s->base);
      break;
    }
  }
  return -1;
}
// A dead task loses access immediately, even below another live span.
// Recover holes in stack order and clear contents before address reuse.
static void mem64Retire(DevSpan *s) {
  memset((void *)s->base,0,s->pages*DEV_PAGE);
  s->owner=NULL;
}
static void mem64Trim(void) {
  while (devDepth && !devSpans[devDepth-1].owner)
    devDepth--;
  mem64Publish();
}
static void mem64Release(CTask *t) {
  if (!t || !devDepth) return;
  for (int i=0;i<devDepth;++i)
    if (devSpans[i].owner==t)
      mem64Retire(devSpans+i);
  mem64Trim();
}
static U32 heapCaller(int depth);
static Bool mem64Caller(int depth, char *name) {
  U32 id=heapCaller(depth);
  return id && id<=ITEMS(nativeDecls) && equal(nativeDecls[id-1].name,name);
}
static Bool mem64Fits(I64 n) {
  if (!devShared)
    return n==MEM64_SHARED && mem64Caller(1,"UncachedAliasAlloc");
  return n>0 && n<=(mem64Cursor()-(U32)devMemory.lower)/DEV_PAGE;
}
static I64 mem64Service(I64 op,I64 a,I64 b,I64 c) {
  CTask *t=mem64Owner();
  if (!t || t->closed) return 0;
  switch (op) {
  case 0: // SysGlblsInit sets up the descending cursor.
    if (!mem64Caller(0,"SysGlblsInit")) return 0;
    mem64Publish();
    return 1;
  case 1: { // Check the entire I64 before the original HolyC dereference.
    I64 count;
    if (!mem64Caller(0,"Mem64DevAlloc") || available(a,0)<8) return 0;
    memcpy(&count,(void *)(U32)a,8);
    // Leave enough loop checks to release SEMA_DEV_MEM on every path.
    return fuel>MEM64_PAGES+8 && mem64Fits(count);
  }
  case 2: // Commit the computed cursor only at a valid task boundary.
    if (!mem64Caller(0,"Mem64DevAlloc") || !mem64Fits(b) ||
        a!=mem64Cursor()-b*DEV_PAGE) return 0;
    if (devShared) {
      if (devDepth==MEM64_PAGES) return 0;
      devSpans[devDepth++]=(DevSpan){t,t->task_num,a,b};
      mem64Publish();
    }
    return a;
  case 3: {
    if (!mem64Caller(0,"Mem64DevFree") || !devDepth) return 0;
    DevSpan *s=devSpans+devDepth-1;
    if (t!=s->owner || t->task_num!=s->serial || a!=s->base ||
        b!=s->pages || c!=s->base+s->pages*DEV_PAGE) return 0;
    mem64Retire(s);
    mem64Trim();
    return 1;
  }
  case 4: // Bind once to exactly the address computed by Mem64DevAlloc.
    if (devShared || !mem64Caller(0,"UncachedAliasAlloc") ||
        a!=(U32)mem32Pool || b!=MEM64_SHARED) return 0;
    devShared=TRUE;
    mem64Publish();
    return 1;
  }
  return 0;
}
