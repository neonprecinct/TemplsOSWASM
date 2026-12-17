// Lower the V5.03 HeapLog queue and reports for a single browser thread.
// Temporary report objects use a separate, unexposed ISO heap controller.
#include "heaptraceconst.inc"
static U8 *heaplog_head;
static int logDropped;
// Caller PCs have no meaning in this port. Record actual active linked
// HolyC function IDs and resolve them to their source names for output.
static U32 logCallers[MAX_NATIVE_FRAMES];
static U32 heapCaller(int depth) {
  return depth < reentry ? logCallers[reentry - depth - 1] : 0;
}
static void printHeapCaller(U32 id) {
  if (id && id <= ITEMS(nativeDecls)) {
    RawPutChar(32);
    puts1(nativeDecls[id - 1].name);
  }
}
#include "heaptrace.inc"
static void setLogActive(int flag) {
  putWorld(world.extern_slots[SYS_EXT_HEAPLOG_MALLOC],flag?LOG_HeapLogMAlloc:0,8);
  putWorld(world.extern_slots[SYS_EXT_HEAPLOG_FREE],flag?LOG_HeapLogFree:0,8);
  world.semas[GUEST_HEAPLOG_ACTIVE][OFF_semas_val] = flag;
}
static void stopHeapLog(void) {
  setLogActive(0);
  heaplog_hc_watched = NULL;
  HeapCtrlDel(&loggingHeap);
  heaplog_hc = NULL;
  heaplog_head = NULL;
}

// Wasm routines retain the queue and grouping loops. The allocator
// grants synchronous access to its private heap only for these calls.
static I64 runHeapLog(int id,I64 a,I64 b) {
  if (id == LOG_HeapLog && a && b && !heaplog_head && !guestHeap(b) && !gdTask(b))
    return FALSE;
  // Metadata updates must also finish when the interrupted HolyC task
  // is at its last loop check. Do not let a partial hash survive a fault.
  int pause=logPause, savedFuel=fuel;
  logPause=1;
  fuel=2000000;
  I64 result=svc(id,a,b,0,0,0,0);
  if (heaplog_hc && (!heaplog_head || fuel <= 0 || memoryFault || trap || exceptionPending))
    stopHeapLog();
  fuel=savedFuel;
  logPause=pause;
  return result;
}
static void HeapLogMAlloc(U8 *addr) {
  if(heaplog_head)runHeapLog(LOG_HeapLogMAlloc,(U32)addr,0);
}
static void HeapLogFree(U8 *addr) {
  if(heaplog_head)runHeapLog(LOG_HeapLogFree,(U32)addr,0);
}
static I64 heapLogService(I64 op,I64 arg) {
  if(!logPause)return 0;
  switch(op) {
    case 0:return (U32)heaplog_head;
    case 1:return heaplog_hc_watched?(U32)world.heap_views[heaplog_hc_watched-taskHeaps]:0;
    case 2: {
      if(!heaplog_hc || (arg!=LOG_SIZE_CHeapLog && arg!=LOG_SIZE_CHeapLogHash*HL_HASH_SIZE))return 0;
      U8 *p=MAlloc(arg,(CTask *)heaplog_hc);
      if(!p)logDropped++;
      return (U32)p;
    }
    case 3:return (U64)arg<HL_CALLER_DEPTH?heapCaller(arg+1):0;
    case 4:
      if(heaplog_hc || !(heaplog_hc_watched=guestHeap(arg)))return 0;
      heaplog_hc=HeapCtrlInit(&loggingHeap,NULL,&pool);
      logDropped=0;
      return heaplog_hc!=NULL;
    case 5: {
      CHeapCtrl *hc=taskHeap(Fs);
      return hc?(U32)world.heap_views[hc-taskHeaps]:0;
    }
    case 6:
      if(heaplog_hc)stopHeapLog();
      return 0;
    case 7:
      if(heaplog_hc && !heaplog_head && (U64)arg<=0xffffffffU &&
         MHeapCtrl((U8 *)(U32)arg)==heaplog_hc &&
         MSize((U8 *)(U32)arg)==LOG_SIZE_CHeapLogHash*HL_HASH_SIZE) {
        heaplog_head=(U8 *)(U32)arg;
        setLogActive(1);
      }
      return 0;
    case 8:printHeapCaller(arg);return 0;
    case 9:return logDropped;
  }
  return 0;
}
