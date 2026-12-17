#include "peerreader.h"
// The foreground owns the suspended input chain, display hooks and task
// records. Give a peer private symbols and one existing nested JIT slot.
// Do not call syncWorld, switch heaps, or replace the foreground module.
static int peerBuiltin(int id) {
  switch (id) {
  case CLAMP: case SIGN: case ABS: case MINIMUM: case MAXIMUM: case CYCLES:
  case PRINT: case PRINTCHAR: case STRLEN: case OCCURS: case COMPARE:
  case LIST: case CD: case TYPE: case CLEAR: case READ: case WRITE: case IS_DIR:
    return 1;
  }
  // Scalar math intrinsics. Rand uses the task RNG, R2P/P2R store through
  // user pointers, and complex/vector operations also write to memory.
  return (id >= 800 && id <= 822) || (id >= 824 && id <= 828) ||
         (id >= 831 && id <= 835);
}
static int peerString(I64 a) {
  if ((U64)a - (U32)J.str < (U64)J.sl) return 1;
  if ((U64)a > 0xffffffffU) return 0;
  CMemUsed *owner = heapLookup((U8 *)(U32)a);
  return owner && owner->hc == taskHeap(Fs);
}
// Check the actual service import too. In particular, indirect calls,
// mapped record writes, and addresses hidden in casts cannot bypass the
// token pass. A failure after execution starts must never be retried.
static int peerService(I64 id, I64 a, I64 b, I64 c) {
  if (peerExecuting==2) {
    // A peer can invoke the linked GetKey with no output pointer. Nested
    // imports belong to that AOT routine, never the top-level peer code.
    if (reentry || (id>=NATIVE_ID && id<NATIVE_ID+ITEMS(nativeDecls) &&
        equal(nativeDecls[id-NATIVE_ID].name,"GetKey") && !a)) return 1;
    if (id==INPUT_PC || id==1386 || (id>=INPUT_BEGIN && id<=INPUT_SAVE))return 1;
  }
  if (id == GET || id == SET)
    return (U64)a - 256 < (U64)env->count || (U64)a - 2048 < 512;
  // The compiler emits a callback prelude in every procedure module.
  // Its entry selector must see no active callback in an ordinary command.
  if (id == CB_ARGUMENT) return !activeCallback && a == 6 && !c;
  if (id == STOP || id == EXCEPT_PENDING) return 1;
  if (!peerBuiltin(id)) return 0;
  switch (id) {
  case CD: case LIST: return a <= 0 || peerString(a);
  case READ: return !b && !c && peerString(a);
  case WRITE: case COMPARE: return peerString(a) && peerString(b);
  case TYPE: case PRINT: case STRLEN: case OCCURS: case IS_DIR:
    return peerString(a);
  }
  return 1;
}
// Classification only: use the actual lexer and compiler symbol tables.
// Defer the entire command before code generation if it mentions a prior
// packed binding, interactive routine, mapped record, or unbounded loop.
static int peerSynchronous(int *wait) {
  for (int i = 0; i < J.nt; i++) {
    int k = J.t[i].k;
    if (k == TK_ARROW || k == '.' || k == '[' || k == '&' || k == '#') return 0;
    if (k != TK_NAME) continue;
    char *s = J.t[i].s;
    if (equal(s,"while") || equal(s,"for") || equal(s,"do") || equal(s,"goto") ||
        equal(s,"try") || equal(s,"throw") || equal(s,"class") || equal(s,"extern") ||
        equal(s,"static") || equal(s,"Fs") || equal(s,"Gs") || equal(s,"cpu_structs") ||
        equal(s,"adam_task") || equal(s,"sys_focus_task") || equal(s,"sys_winmgr_task") ||
        pfNamed(s) || pfVariable(s) || findGuestRecord(s) >= 0) return 0;
    if (equal(s,"GetKey")) {
      if(liveReader())return 0;
      *wait=1;
      continue;
    }
    int j = 0;
    while (built[j].name && !equal(s,built[j].name)) j++;
    if (built[j].name ? !peerBuiltin(built[j].id) : findNative(s) >= 0) return 0;
  }
  return 1;
}
static int peerCompile(char *src) {
  // Do not reorder stateful commands across an already deferred command.
  for (unsigned i = received; i != sent; i++)
    if (pending[i % ITEMS(pending)].target == Fs) return 0;
  Environment *live = &envs[Fs - tasks - 2];
  int old = StrLen(live->definitions), len = old + StrLen(src);
  // Allocator tracing calls the linked HeapLog bodies. Defer watched
  // peers to the regular command path with their own full service set.
  if (heaplog_hc_watched && heaplog_hc_watched == taskHeap(Fs)) return 0;
  if (jitDepth || activeCallback || trap || memoryFault || exceptionPending || reentry ||
      live == activeCommand.live || at(src,"#") || at(live->definitions,"#") ||
      len >= sizeof live->definitions - 2) return 0;
  Environment *caller = env;
  int savedFile = compilingFile, savedPos = pos, savedFuel = fuel;
  F64 start = now();
  // A sleeping TSFileChar may still own its compiled frame and the
  // attachments in slot one. Let a focused terminal compile in the next
  // slot, leaving the graphics peer's locals and module untouched.
  jitDepth=jitFrames[1].peerLength || scriptInput.target ? 2 : 1;
  managerCompiling++;
  env = &beforeCompile[jitDepth];
  *env = *live;
  compilingFile = 0;
  nestedArgs[jitDepth] = -1;
  memcpy(sourceText, live->definitions, old);
  StrCpy(sourceText + old, src);
  beginProgram(sourceText);
  int wait=0;
  int allowed=!J.err && peerSynchronous(&wait);
  if (allowed && wait) compilingPeerInput=J.mainWait=J.ask=1;
  int size=allowed?finishProgram():0;
  compilingPeerInput=0;
  int run=size && !J.afterDefines && !memoryFault && (!J.mainWait || wait) && !J.trackStack;
  if (run && wait) {
    Fs->new_answer=0;
    startReader(size,start);
  } else if (run) {
    // Explicit iteration was deferred above. Bound remaining recursion
    // through the same STOP import used by ordinary compiled procedures.
    fuel = 128;
    peerExecuting = 1;
    I64 value = execute(code,size);
    peerExecuting = 0;
    Fs->new_answer = 0;
    if (trap || exceptionPending || memoryFault) {
      message(memoryFault ? "Unsupported peer access" : "Peer execution trapped");
    } else {
      if (J.definitionsOnly && at(src,"{")) {
        StrCpy(env->definitions, sourceText);
        StrCpy(env->definitions + len, "\n");
      }
      *live = *env;
      Fs->answer = value;
      Fs->answer_type = J.result;
      Fs->answer_time = now() - start;
      Fs->new_answer = 1;
    }
  }
  memoryFault = trap = exceptionPending = 0;
  fuel = savedFuel;
  pos = savedPos;
  compilingFile = savedFile;
  env = caller;
  managerCompiling--;
  jitDepth=0;
  return run;
}
