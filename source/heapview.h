// Public CHeapCtrl records describe native controllers. No guest-writable
// link is used by MAlloc, Free or a walk of native free lists.
#include "heapwalk.inc"
static CHeapCtrl *guestHeap(I64 p) {
  U64 delta = (U64)p - (U32)world.heap_views;
  U32 n = sizeof world.heap_views[0];
  if (delta >= sizeof world.heap_views || delta % n)
    return NULL;
  CHeapCtrl *hc = &taskHeaps[delta / n];
  return hc->hc_signature == HEAP_CTRL_SIGNATURE_VAL ? hc : NULL;
}
static void heapField(int index, U32 offset, U64 value, int bytes) {
  memcpy(world.heap_views[index] + offset, &value, bytes);
}
static void syncHeapPointers(void) {
  U64 addr = (U32)world.pool_view;
  memcpy(world.sys_code_bp, &addr, 8);
  for (int i = 0; i < HEAP_SLOTS; i++) {
    U64 owner = (U32)world.tasks[i >= TASK_SLOTS && sys_focus_task >= tasks &&
                                         sys_focus_task < tasks + TASK_SLOTS
                                     ? sys_focus_task - tasks
                                     : i % TASK_SLOTS];
    heapField(i, OFF_heap_views_mem_task, owner, 8);
    heapField(i, OFF_heap_views_hc_signature, taskHeaps[i].hc_signature, 4);
    heapField(i, OFF_heap_views_bp, addr, 8);
    if (i >= TASK_SLOTS)
      continue;
    U64 p = (U32)world.heap_views[i];
    memcpy(world.tasks[i] + OFF_tasks_code_heap, &p, 8);
    memcpy(world.tasks[i] + OFF_tasks_data_heap, &p, 8);
  }
}
static void updateHeapView(U64 address) {
  U64 delta = address - (U32)world.heap_views;
  if (delta < sizeof world.heap_views) {
    int i = delta / sizeof world.heap_views[0];
    heapField(i, OFF_heap_views_used_u8s, taskHeaps[i].used_u8s, 8);
    heapField(i, OFF_heap_views_alloced_u8s, taskHeaps[i].alloced_u8s, 8);
  } else if (address - (U32)world.pool_view < sizeof world.pool_view) {
    memcpy(world.pool_view[0] + OFF_pool_view_used_u8s, &pool.used_u8s, 8);
    memcpy(world.pool_view[0] + OFF_pool_view_alloced_u8s, &pool.alloced_u8s, 8);
  }
}
static I64 heapFreeBytes(CHeapCtrl *hc, I64 i) {
  if (!hc || i < -1 || i >= (I64)ITEMS(hc->heap_hash))
    return 0;
  CMemUnused *p = i < 0 ? hc->malloc_free_lst : hc->heap_hash[i];
  I64 bytes = 0;
  while (p) {
    if (!heapContains((U8 *)p, hc) || p->size < sizeof *p ||
        p->size > hc->alloced_u8s - bytes)
      return 0;
    bytes += p->size;
    p = p->next;
  }
  return bytes;
}
