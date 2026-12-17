// Calls return their normal i64 ABI value plus a pending exception bit in
// the shared instance. A br_if abandons any temporary operands at the
// protected block boundary. Calls without a local handler unwind to caller.
enum { EXCEPT_RAISE = 1382, EXCEPT_PENDING, EXCEPT_ENTER, EXCEPT_LEAVE, EXCEPT_DIVIDE=3786 };
#define DIVZERO_CH 0x6f72655a766944LL // 'DivZero'
static int exceptionPending;
static void propagateException(void) {
  integer(EXCEPT_PENDING);
  service(0);
  emit(0xa7); // i32.wrap_i64
  if (J.handlerDepth) {
    int depth = J.labelDepth - J.handlerDepth + J.expressionBlocks;
    branch(13, depth);
  } else {
    emit(4);
    emit(64);
    integer(0);
    releaseLocals();
    emit(15);
    emit(11);
  }
}

// KExcept's TestExcept dispatches to the active try's catch, TakeExcept
// resumes beyond the current catch. Branch to the compiler's own labels.
// A writable CExcept never supplies an executable address. The emitter
// has already unlinked the protected frame when its catch starts.
static int transferException(int take) {
  int target=take ? J.catching : J.handlerDepth;
  if (!target || (take && J.handlerDepth>target)) return 0;
  if (accept('(')) need(')');
  integer(take ? EXCEPT_LEAVE : EXCEPT_RAISE);
  integer(1);
  rawService(1);
  drop();
  branch(12,J.labelDepth-target+J.expressionBlocks);
  integer(0);
  J.kind=0;
  return 1;
}

// V5.03 SysTry and SysUntry maintain the observable per-task list. Wasm
// branches implement the actual control transfer. A protected statement's
// source token and depth stand in for pointers to machine instructions.
enum { EXCEPT_UNWIND = 3851 };
static void pushHandler(void) {
  if (J.handlerCount >= ITEMS(J.handlerLevels)) { bad(); return; }
  J.handlerLevels[J.handlerCount++] = J.labelDepth;
  integer(NATIVE_ID + findNative("SysTry"));
  integer(J.statementStart + 1);
  integer(J.labelDepth);
  rawService(2);
  drop();
}
static void leaveHandlers(int targetDepth) {
  int n=0;
  for (int i=J.handlerCount; i && J.handlerLevels[i-1]>targetDepth; --i)
    ++n;
  if (n) {
    integer(EXCEPT_UNWIND);
    integer(n);
    rawService(1);
    drop();
  }
}
