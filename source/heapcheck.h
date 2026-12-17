// Only included by ./heaptest. Keep test entry points out of the browser build.
static CTask *heapTestOwner(unsigned i) {
  if (i > HEAP_TASKS)
    __builtin_trap();
  return i == HEAP_TASKS ? &program : &tasks[i];
}
API int prepareHeap(void) {
  adam_task = Fs = tasks;
  env=&trial;
  fuel=2000000;
  if (!openTaskHeaps()) __builtin_trap();
  return HEAP_TASKS + 1;
}
API U8 *hmalloc(int size, int owner) {
  Fs = heapTestOwner(owner);
  return MAlloc(size, NULL);
}
API U8 *hcalloc(int size, int owner) { return CAlloc(size, heapTestOwner(owner)); }
API U8 *haligned(int size, int owner, int align, int mis, int zero) {
  CTask *t = heapTestOwner(owner);
  return zero ? CAllocAligned(size, align, t, mis) : MAllocAligned(size, align, t, mis);
}
API U8 *hadam(int size, int zero) { return zero ? ACAlloc(size) : AMAlloc(size); }
API U8 *hfromctrl(U8 *other, int size) {
  CHeapCtrl *hc = MHeapCtrl(other);
  return hc ? MAlloc(size, (CTask *)hc) : NULL;
}
API void hfree(U8 *p) { Free(p); }
API void hreset(int owner) { heapReset(heapTestOwner(owner)); }
API int hsize(U8 *p) { return MSize(p); }
API int hsize2(U8 *p) { return MSize2(p); }
API int hremain(U8 *p) { return heapRemaining(p); }
API U8 *hdup(U8 *p) { return AMAllocIdent(p); }
API U8 *hstr(U8 *p) { return AStrNew(p); }
API int howner(U8 *p) {
  CHeapCtrl *hc = MHeapCtrl(p);
  return hc ? hc - taskHeaps : -1;
}
API int hused(int owner) { return taskHeap(heapTestOwner(owner))->used_u8s; }
API int hbpused(void) { return pool.used_u8s; }
