#include "program.h"
static int continuingInput;
// svc permits a call when the previous depth is at most 256. Indirect
// calls also share this counter and impose a lower limit.
enum { MAX_NATIVE_FRAMES = 257 };
typedef struct {
  int statement;
  U8 filled[INPUT_SITES];
  I64 result[INPUT_SITES];
} Checkpoint;
// Each local procedure has its own cursor. The static chain uses a different
// continuation slot for each active Wasm-to-Wasm service call depth.
// Self-recursive prompt calls must retain distinct storage at each
// depth even though they share a function number. Keep the common
// non-recursive case in the direct procedure slots.
enum { SELF_FRAMES = 48 };
// Callback handles index the module which issued Spawn. A newly compiled
// command can reuse the same number for an unrelated signature.
typedef struct {
  char name[sizeof J.functions[0].name];
  int type;
  U16 realMask;
  U8 waits, event;
} WorkerProcedure;
// A worker owns its continuation storage for its entire lifetime.
// Nested compiler activations still use their own foreground JIT frame.
typedef struct {
  I64 framevars[512], locals[JIT_SLOTS][120];
  int cursor[JIT_SLOTS];
  WorkerProcedure procedures[JIT_SLOTS];
} WorkerRows;
typedef struct {
  WorkerRows *rows;
  int workerDepth, parentDepth;
  int top, slot[JIT_SLOTS], parent[SELF_FRAMES];
  int slices, polls;
  double boundary;
  Checkpoint checkpoints[JIT_SLOTS+MAX_NATIVE_FRAMES+SELF_FRAMES];
  int pc[MAX_NATIVE_FRAMES+SELF_FRAMES];
  I64 locals[MAX_NATIVE_FRAMES+SELF_FRAMES][120];
} PausedChain;
static PausedChain foregroundChain, *chain=&foregroundChain;
#define staticPC (chain->pc)
#define staticLocals (chain->locals)
#define checkpoints (chain->checkpoints)
static int resumeLevel(int i) {
  return reentry!=chain->parentDepth ? reentry-chain->parentDepth : chain->slot[i];
}
static int pauseSlot(int i) {
  int n = resumeLevel(i);
  return n ? JIT_SLOTS-1+n : i;
}
static WorkerRows *activeRows(void) {
  return jitDepth == chain->workerDepth ? chain->rows : NULL;
}
// Callers validate the handle against the installed module's J.nfunc.
static int runtimeWait(int id) {
  WorkerRows *r = activeRows();
  return r ? r->procedures[id].waits : J.waits[id];
}
static int runtimeType(int id) {
  WorkerRows *r = activeRows();
  return r ? r->procedures[id].type : J.functions[id-1].type;
}
static const char *runtimeName(int id) {
  WorkerRows *r = activeRows();
  return r ? r->procedures[id].name : J.functions[id-1].name;
}
static int runtimeReal(int id, int arg) {
  WorkerRows *r = activeRows();
  return r ? !!(r->procedures[id].realMask & (1U<<arg)) : J.paramType[id][arg] == REAL_T;
}
static int runtimeEvent(int id) {
  WorkerRows *r = activeRows();
  if (r) return r->procedures[id].event;
  int type = J.functions[id-1].type;
  return !J.waits[id] && !J.keyWaits[id] && J.returnType[id]==1 && J.length[id] &&
         !needsVector(type) && !(type & ARG_COUNT_MASK);
}
static I64 *frameVariables(void) {
  WorkerRows *r = activeRows();
  return r ? r->framevars : J.framevars;
}
static int *pausedCursor(void) {
  WorkerRows *r = activeRows();
  return r ? r->cursor : J.cursor;
}
static int *pausePC(int i) {
  int n = resumeLevel(i);
  return n ? &staticPC[n-1] : &pausedCursor()[i];
}
static I64 *pauseVar(I64 v) {
  int row=(v-8192)/120, col=(v-8192)%120;
  int n = resumeLevel(row);
  if (n) return &staticLocals[n-1][col];
  WorkerRows *r = activeRows();
  return r ? &r->locals[row][col] : &J.pausedLocals[row][col];
}
static int fuel, question, answered, reply, mx, my, mouseDown;
// Stack slots remain live while the Wasm invocation unwinds. Save the
// depth before INPUT_POP, and restrict inspection to this recursion chain.
static struct {
  int id,pc,depth,count;
} debugFrame;
API int debugArm(int on) {
  if (question < 0) return 0;
  debugArmed=!!on;
  debugStepping=0;
  return 1;
}
API int debugDepth(void) {return question==DEBUG_STOP ? debugFrame.depth : -1;}
API int debugPC(void) {return question==DEBUG_STOP ? debugFrame.pc : -1;}
API int debugFunction(void) {return question==DEBUG_STOP ? debugFrame.id : -1;}
API int debugLocals(void) {return question==DEBUG_STOP ? debugFrame.count : 0;}
API I64 debugLocal(int frame,int slot) {
  if (question!=DEBUG_STOP || (U32)frame>debugFrame.depth || (U32)slot>=debugFrame.count)
    return 0;
  // Seven argument temporaries precede the declaration slots. Formal
  // parameters, unlike local declarations, occupy 0 through argc-1.
  if(slot >= (J.functions[debugFrame.id-1].type & ARG_COUNT_MASK)) slot+=7;
  if(slot>=120) return 0;
  return frame ? foregroundChain.locals[MAX_NATIVE_FRAMES+frame-1][slot]
               : J.pausedLocals[debugFrame.id][slot];
}
// Latch a complete short click between frame polls until the application
// samples the press. A held button continues to report its current level.
static int mouseRight, pressPending;
static int releasePending, releaseX[2], releaseY[2], sampleButton;
typedef struct {
  I64 deadline, savedIdle;
  int ready, interrupted;
} TaskClock;
static TaskClock taskClock;
#include "graphicsbin.h"
static void retile(void);
static int acEnabled = 1, horizontal;
static CTask *maximized;
static I64 commandWindow(int id, I64 addr, I64 value);
#include "memory.h"
#include "terrain.inc"
#include "radix.inc"
#include "pdsearch.inc"
#include "fixedsample.inc"
#include "series.h"
static void initSpriteHash(void);
// Slots contain linked HolyC procedure handles, never code addresses.
// IntInit1 and IntInit2 are the only writers during kernel start.
enum { KERNEL_DIVIDE=0, KERNEL_TIMER=32, KERNEL_DEBUG=50, KERNEL_RESERVED=64 };
static U32 kernelEvents[KERNEL_RESERVED];
static Bool timerActive, timerPending;
static void deliverKernelTick(void);
static I64 bindKernelEvent(I64 irq,I64 fp);
I64 svc(I64, I64, I64, I64, I64, I64, I64);
#include "guest.h"
static U64 screenGlyph(int ch){
  I64 ptr=getWorld(world.text[0]+OFF_text_font,8);
  if(available(ptr,0)<(int)sizeof sys_font_std)return sys_font_std[ch];
  return getWorld((U8*)(U32)ptr+8*ch,8);
}
static int graphicActive, screenUpdating, desktopControlGeometry;
static U0 DCFill(CDC *,I64);
// Terminal snapshots, bitmaps and sprite attachments use the same
// retained slots. Preserve the pool header to reuse or resize slots
// after Clear or a long scroll without overwriting adjacent pictures.
static Picture *terminalPicture(CDoc *d, I64 size) {
  if (size <= 0 || size > (4 << 20)) return NULL;
  int index = d->np == VIEW_PICTURES ? 0 : d->np;
  Picture *slot = &d->images[index];
  CMemBlk *block = slot->body ? (CMemBlk *)slot->body - 1 : NULL;
  I64 pages = (size + sizeof(CMemBlk) + MEM_PAG_SIZE - 1) >> MEM_PAG_BITS;
  if (!block || pages > block->pags) {
    CMemBlk *replacement = (CMemBlk *)MemPagAlloc(pages, &pool);
    if (!replacement) return NULL;
    if (block) MemPagFree(block, &pool);
    block = replacement;
  }
  if (d->np == VIEW_PICTURES) {
    for (int j = 1; j < VIEW_PICTURES; j++)
      d->images[j-1] = d->images[j];
    d->np--;
  }
  slot = &d->images[d->np++];
  *slot = (Picture){.body = (U8 *)(block + 1), .offset = d->n};
  return slot;
}
// A document retains its own snapshots. Measure extents from the drawing
// surface so the same code also supports user sprites of other sizes.
static int keepPicture(U8 *pixels) {
  CDoc *d = Fs->put_doc;
  int h = 0, w = 0;
  for (int y = 0; y < 480; y++)
    for (int x = 639; x >= 0; x--)
      if (pixels[y * 640 + x] != PICTURE_TRANSPARENT) {
        if (x >= w)
          w = x + 1;
        h = y + 1;
        break;
      }
  if (!h)
    return 0;
  Picture *dst = terminalPicture(d, w*h);
  if (!dst)
    return 0;
  dst->w = w;
  dst->h = h;
  for (int row = 0; row < h; row++)
    memcpy(dst->body + w * row, pixels + 640 * row, w);
  return (h + 7) / 8;
}
static void graphicStart() {
  if (!graphicActive) {
    // GrInit2 starts gr.dc with DCFill's transparent default. Keep the
    // full byte in the drawing until the terminal or child composites it.
    DCFill(&demo, PICTURE_TRANSPARENT);
    demo.color = 1;
    graphicActive = 1;
  }
}
static int limited(I64 n) { return n < 0 ? 0 : n > 639 ? 639 : n; }
#include "plot.inc"
#include "graphicsdraw.h"
#include "meshids.inc"
#include "meshloops.h"
#include "stringlib.h"
#include "containers.h"
// GrInitB populates the sprite parser's table from GrInit1's code list.
static void initSpriteHash(void) {
  CTask *saved = Fs;
  Fs = adam_task;
  // Publish both V5.03 sprite name lists where all terminals can find
  // them. The first syncWorld can now happen in Adam before any User.
  // Separate user tables still take precedence over the shared defaults.
  compilerDefinitions=compiledSymbols();
  if (!compilerDefinitions) { Fs=saved; memoryFault=1; return; }
  isoRoutine("GrInit1", 0, 0, 0, 0, 0, 0);
  compilerDefinitions=NULL;
  isoRoutine("GrInit2", 0, 0, 0, 0, 0, 0);
  isoRoutine("GrSetUpTables", 0, 0, 0, 0, 0, 0);
  Fs = saved;
}
static int desktopTextHide(int axis) {
  return !J.drawOwner && world.graphics_coords[axis ? OFF_gr_hide_row : OFF_gr_hide_col];
}
// The screen layer retains pixels between refreshes. Snapshot the current
// guest tables once per frame and invalidate unchanged glyphs on edits.
// A stale guest pointer cannot escape the live allocation or select an
// index beyond the canvas's sixteen colors.
static void refreshRasterTables(void) {
  U64 b = getWorld(world.graphics_coords + OFF_gr_to_8_bits, 8);
  U64 c = getWorld(world.graphics_coords + OFF_gr_to_8_colors, 8);
  if (b > 0xffffffffU || c > 0xffffffffU ||
      MSize((U8 *)(U32)b) != sizeof screenBits ||
      MSize((U8 *)(U32)c) != sizeof screenColors) return;
  for (int i=0; i<256; ++i) {
    U64 mask = ((U64 *)(U32)b)[i];
    U64 color = ((U64 *)(U32)c)[i] & 0x0f0f0f0f0f0f0f0fULL;
    if (screenBits[i] != mask || screenColors[i] != color) {
      screenBits[i] = mask;
      screenColors[i] = color;
      fullPaint = 1;
    }
  }
}
static void guestPrint(U8 *fmt, I64 argc, I64 *argv);
#include "formatlib.h"
#include "formmetadata.inc"
#include "packedglobals.h"
#include "docguest.h"
static void terminalDocCopy(GDoc *, char *);
// DocMenu(DocPut) needs the actual button entries, even for print
// statements written directly in the active terminal.
static void guestPrint(U8 *fmt, I64 argc, I64 *argv) {
  GDoc *doc = dgAppendTarget(0);
  if (doc && (doc->flags & DOCF_FORM))
    GDocPrint(doc, fmt, argc, argv);
  else
    Print(fmt, argc, argv);
}
#include "guestdrive.h"
#include "guestfind.h"
#include "guestfile.h"
#include "archive.h"
#include "graphicscodec.inc"
#include "copytree.h"

#include "lexerapi.h"
#include "statementapi.h"
#include "filemodule.h"
#include "wasmlisting.h"
#include "miniemit.h"
#include "jobs.h"
#include "tourplay.h"
#include "nested.h"
#include "suiteio.h"
#include "macroinput.h"
#include "menurun.h"
#include "codetools.h"
#include "stream.h"
#include "latedefines.h"
#include "inputline.h"
#include "dispatch.h"
#include "pagestate.h"
#include "vectorport.h"
#include "windowdrive.h"
#include "rawdisplay.h"
static I64 *activeCallback;
static I64 bootService(I64);
static I64 inputService(int op,I64 data);
static I64 acService(I64,I64);
static void acShortcut(int slot,int source);
// Temporary .IN text stays outside the command buffer. It is never
// compiled, submitted to a peer or retained in the terminal history.
static CTask *previewOwner;
static char previewText[501];
static I64 commandTask(I64,I64,I64);
static I64 keyService(I64,I64,I64);
#include "screenhooks.h"
#include "workers.h"
#include "secondary.h"
#include "loaded.h"
#include "screenport.h"
#include "heaptrace.h"
#include "profile.h"
// V5.03 DocPutS allocates and inserts each run separately. It has already
// checked the destination on entry. At the sentinel these two operations
// only touch the head and tail. Recheck both links on every append, as
// DocPrint does. A cursor inside the document still checks the full ring.
// A null address cannot implicitly select the current task's document.
static GDoc *dgInsertionTarget(I64 addr) {
  U32 caller=!activeCallback && (U32)reentry<=MAX_NATIVE_FRAMES ? heapCaller(0) : 0;
  if (addr && caller && caller<=ITEMS(nativeDecls) &&
      equal(nativeDecls[caller-1].name,"DocPutS"))
    return dgAppendTarget(addr);
  return dgCheck(addr,0);
}
static I64 screenRowService(I64,I64,I64,I64,I64,I64);
static int requestDebugStep(I64);
static I64 dispatchService(I64, I64, I64, I64, I64, I64, I64);
static int peerExecuting;
static int peerService(I64 id, I64 a, I64 b, I64 c);
#include "guestcalls.h"
API I64 svc(I64 id, I64 a, I64 b, I64 c, I64 d, I64 e, I64 f) {
  if (peerExecuting && !peerService(id,a,b,c)) {
    memoryFault = 1;
    return 0;
  }
  // The loop guard and array and class accesses dominate numerical
  // code. Complete them before building the general service frame.
  if (id == PACKED_STORAGE) return packedStorage(a,b,c,d);
  if (memoryFault)
    return 0;
  // The two ISO text passes use a row-bounded dirty-span read and
  // checked indexed stores. Keep these out of the general call frame.
  if (id == PORT_SCREEN && a>=20) return screenRowService(a,b,c,d,e,f);
  if (id == PORT_SCREEN && a>=12)
    return a<16 ? textRasterService(a,b,c,d,e,f) : rawRasterService(a,b,c);
  if (id == STOP) {
    if (profileRunning) pollProfile();
    // Direct calls into a saved Wasm compiler do not enter through
    // dispatchService's outer CmpBuf charge. Give its active object
    // the same bounded project rate, never an unmetered refill.
    static U32 savedChecks;
    if (!reentry && unit.cc && savedUnit.address==unit.cc && savedUnit.session.owner==Fs &&
        ++savedChecks%6) return fuel>0;
    return --fuel > 0;
  }
  // Saved loop variables occupy per-task continuation slots. Keep the
  // same checked slot mapping without building the general call frame
  // for each counter increment, limit test or indexed lookup.
  if (id == GET) {
    if ((U64)a - 8192 < JIT_SLOTS * 120) return *pauseVar(a);
    if ((U64)a - 256 < 255) return env->v[a - 256];
  }
  if (id == SET && (U64)a - 8192 < JIT_SLOTS * 120)
    return *pauseVar(a) = b;
  if (id < MEM_READ || id > MEM_INDEX)
    return dispatchService(id, a, b, c, d, e, f);
  if (id == MEM_INDEX)
    return f ? memoryOffset(a,b,c,d,e,f) : memoryIndex(a, b, c, d);
  // An eight-byte heap scalar (pointer, I64 or F64) has no sign extension,
  // read hook or mapped write side effect. Check the full address and the
  // live allocation on every access, including unaligned packed fields.
  if (b == 8 && (U64)a - (U32)region.arena < sizeof region.arena &&
      (id == MEM_READ || (!e && (d == '=' || d == '=' + 1024)))) {
    U8 *p = (U8 *)(U32)a;
    if (heapRemaining(p) < 8) {
      memoryFault = 1;
      return 0;
    }
    if (id == MEM_READ)
      memcpy(&c, p, 8);
    else
      memcpy(p, &c, 8);
    return c;
  }
  return memoryAccess(id, a, b, c, d, e);
}
static I64 dispatchService(I64 id, I64 a, I64 b, I64 c, I64 d, I64 e, I64 f) {
  I64 args[] = {b, c, d, e, f};
  if(id==INCLUDE_PROBE_ID)return 0;
  if (jitDepth==1 && J.peerLength) {
    switch (id) {
    case CONTINUE_FRAME:return J.peerPhase;
    case SCAN:return J.peerKey;
    case GX_FRAME_READY:return 1;
    case GX_WAIT_PC:return J.peerPC;
    case GX_WAIT_KEY:
      J.peerPC=a;
      J.peerDelay=-1;
      if (J.drawOwner) {
        svc(GX_DRAW_TASK,0,0,0,0,0,0);
        // Composite the guest's text layer before restoring the parent.
        // Its next canvas paint runs with a different draw owner.
        refreshRasterTables();
        gxTextBlit(&demo,demo.body,demo.width_internal);
      }
      return 0;
    case GX_FRAME_SLEEP:
    case SUSPEND:
      J.peerDelay=id==GX_FRAME_SLEEP ? ClampI64(a>b?a:b,1,1000) : 33;
      if (J.drawOwner) svc(GX_DRAW_TASK,0,0,0,0,0,0);
      return 0;
    }
  }
  // Resolve a named frame pointer in its owning task's hash table.
  if(id>=997 && id<=1000){
    I64 target=(id==997 || id==1000)?b:c;
    if(target){
      CTask *other=gdTask(target), *saved=Fs;
      if(!other || !TaskValidate(other))return 0;
      Fs=other;
      I64 r=svc(id,a,id==997||id==1000?0:b,0,0,0,0);
      Fs=saved;
      return r;
    }
  }
  if (id >= 1310 && id <= 1321) {
    // ExePrint in a worker's JobRunOne enters the submitted command at
    // its top level. The callback selector belongs to the suspended
    // worker module. Reusing that slot could call an unrelated function.
    I64 *selector=activeCallback;
    if (activeWorker) activeCallback=NULL;
    I64 value=nestedService(id, a, b, c, d, e, f, args);
    activeCallback=selector;
    return value;
  }
  if (id==1462) return guestDirect(a,NULL,0);
  if (id>=GUEST_INDIRECT && id<=GUEST_BY_NUMBER) {
    I64 words[]={a,b,c,d,e};
    return (U64)f<=4 ? guestCallWords(id,(U8*)words,f) : 0;
  }
  if (id==GUEST_VECTOR)
    return c>=GUEST_INDIRECT && c<=GUEST_BY_NUMBER ? guestCallVector(c,a,b) : 0;
#include "callbackcalls.h"
  if (id >= 1101 && id <= 1108)
    return jobService(id, a, b, c, args);
  if (id >= NATIVE_ID && id < NATIVE_ID + ITEMS(nativeDecls)) {
    // A direct call by linked procedure identity must use the same
    // protected heap scope as a call from the prompt.
    if (!logPause && (id == LOG_HeapLog || id == LOG_HeapLogAddrRep || id == LOG_HeapLogSizeRep))
      return runHeapLog(id,a,b);
    // ScanMsg can request pointer jobs between timed waits in both
    // bitmap programs and text terminals. A drain with the default mask
    // must not subscribe an idle text task to all future mouse traffic.
    if (!activeWorker && equal(nativeDecls[id - NATIVE_ID].name, "ScanMsg")) {
      if (J.drawOwner || graphicActive) J.scanMask = c;
      else if (!d || d==taskPtr(Fs)) J.scanMask = (c==~1LL) ? 0 : c;
    }
    // A stopped message/key reader resumes its call to GetKey/GetMsg.
    // Raise the actual V5.03 Break inside that reader's catch chain.
    if (taskClock.interrupted && !taskClock.ready &&
        (equal(nativeDecls[id - NATIVE_ID].name,"GetKey") ||
         equal(nativeDecls[id - NATIVE_ID].name,"GetMsg"))) {
      taskClock.interrupted = 0;
      isoRoutine("Snd", 0, 0, 0, 0, 0, 0);
      isoRoutine("Break", 0, 0, 0, 0, 0, 0);
      return 0;
    }
    if (taskClock.ready && timerFunction(nativeDecls[id - NATIVE_ID].name)) {
      taskClock.ready = 0;
      if (taskClock.interrupted) {
        taskClock.interrupted = 0;
        isoRoutine("Snd", 0, 0, 0, 0, 0, 0);
        isoRoutine("Break", 0, 0, 0, 0, 0, 0);
      }
      return 0;
    }
    // The original body follows pointers until it reaches the sentinel.
    // Validate the guest queue before entering, including recursive calls.
    const char *op = nativeDecls[id - NATIVE_ID].name;
    // DocLoad passes the whole file to DocPutS. On a new plain document
    // parse large heap strings a batch of complete lines at a time, as in
    // GDocRead. The original caller still handles lock, bins, and layout.
    // Plain text creates no dollar entry, so its DocPutS result is NULL.
    if (equal(op, "DocPutS") && a && b) {
      // Reject a malformed destination before the source starts allocating
      // entries or writing to them. Only traverse once for the entire text.
      GDoc *doc=dgCheck(a,0);
      if (!doc) return 0;
      if (dgSize(b)>=(I64)sizeof ddBuffer && doc->head.next==a && !dgOutput(doc) &&
          (doc->flags&(DOCF_PLAIN_TEXT|DOCF_PLAIN_TEXT_TABS)) &&
          (doc->flags&DOCF_NO_CURSOR) &&
          (!(doc->locked_flags&(1LL<<DOClf_LOCKED)) || doc->owning_task==(U32)guestTask())) {
        U8 *src=(U8 *)literal(b);
        I64 n=StrLen((char *)src);
        if (n>=(I64)sizeof ddBuffer) {
          if (!dgReadPlain(doc,src,n)) memoryFault=1;
          return 0;
        }
      }
    }
    if (equal(op, "DocRecalc") || equal(op, "DocTop") || equal(op, "DocBottom")) {
      GDoc *doc = (a || equal(op, "DocRecalc")) ? dgCheck(a, 0) : GDocPut(0);
      // DocLock returns false both for a nested lock and for contention.
      // Never let the latter case enter a synchronous layout visitor.
      if (!doc || !dgTask(doc->win_task) ||
          ((doc->locked_flags & (1LL << DOClf_LOCKED)) && doc->owning_task != (U32)guestTask()))
        return 0;
      // The same forward reference may reach the linked DocRecalc from
      // DocCenter before the local definition in DocRecalc.HC is seen.
      if (equal(op,"DocRecalc") && (U64)b<2 && dgBulkLayout(doc,b+1))
        return TRUE;
      a = (U32)doc;
      if (equal(op, "DocBottom") && dgOutput(doc))
        Fs->page = 0;
    }
    U32 slot = tableSlot(id - NATIVE_ID);
    if (!slot || reentry >= MAX_NATIVE_FRAMES) {
      memoryFault = 1;
      return 0;
    }
    if ((id==ID_SPRITE_BLEND || id==ID_SPRITE_ROTATE) && !profileRunning) {
      I64 fast;
      if (tryMeshLoop(id,a,b,c,&fast)) return fast;
    }
    if (profileRunning && reentry) pollProfile();
    logCallers[reentry]=id-NATIVE_ID+1;
    reentry++;
    I64 res;
    if (equal(nativeDecls[id - NATIVE_ID].name, "CopyTree"))
      res = guardCopyTree((StaticCall)slot, a, b, c, id - NATIVE_ID);
    else {
      // A full saved source project can cross hundreds of procedures
      // during one call. Meter the outer compilation at a fixed rate,
      // including failed builds, and debit its caller on return. Nested
      // compiler calls never multiply the budget a second time.
      int project = reentry==1 && fuel>0 && fuel<=2000000 &&
                    (equal(op,"Cmp") || equal(op,"CmpBuf"));
      if (project) fuel *= 6;
      res = ((StaticCall)slot)(a, b, c, d, e, f, 0);
      if (project && fuel>0) fuel /= 6;
      linkedReturns[id - NATIVE_ID] = 1;
    }
    reentry--;
    return res;
  }
  if (id >= NEW_OBJECT && id <= STRCAT && id != ELEM_TYPE)
    return memService(id, a, b, c, d, e);
  if (id == POINT || id == BOX || id == READPIX || id == FILL || id == CIRCLE || id == LINE ||
      id == FLOOD || id == DC)
    return graphicsBase(id, a, b, c, d, e, f);
  switch (id) {
  case STACK_PUSH:
    if (J.callDepth + reentry >= MAX_NATIVE_FRAMES)
      exceptionPending = 1;
    else
      J.callerIds[J.callDepth++] = a;
    return 0;
  case STACK_POP:
    if (J.callDepth > 0)
      --J.callDepth;
    return 0;
  case STACK_FREE: {
    // The guest task has a bounded call stack. Its ABI fixes the number
    // of i64 locals per activation, including suspended native calls.
    if (a && a != (U32)guestTask())
      return 0;
    int n = MAX_NATIVE_FRAMES - (reentry > 0 ? reentry - 1 : 0) - J.callDepth;
    return n > 0 ? n * sizeof chain->locals[0] : 0;
  }
  case 3923: {
    // The saved lexer reads the guest file itself. Authorize an
    // adaptation only for an exact ISO path and identical contents.
    if (!savedProjectSession(a,2) || d<=0 || d>1048576 ||
        available(c,0)<d || c!=(U32)c) return 0;
    char *path=literal(b);
    if (memoryFault) return 0;
    char *target=criticalSource(path,(char *)(U32)c,d,NULL);
    return target ? (U32)StrNew((U8 *)target,Fs) : 0;
  }
  case 3922: {
    // The saved lexer's private declarations and locals take precedence.
    // Share immutable ISO constants, never task-local guest definitions.
    char *name=literal(a);
    I64 value;
    if (memoryFault || !checked(b,8,1)) return 0;
    int token=headerConstant(name,&value) ? LX_TK_I64 :
              realConstant(name,&value) ? LX_TK_F64 : 0;
    if (!token) {
      // Return the source spelling as a normal owned macro buffer.
      // Let the saved lexer evaluate escaped and combined literals.
      for (int i=0;i<ITEMS(lexHeaderStrings);i++) {
        if (equal(name,lexHeaderStrings[i].name)) {
          U8 *text=StrNew((U8 *)lexHeaderStrings[i].data,NULL);
          if (!text) return 0;
          putWorld((U8 *)(U32)b,(U32)text,8);
          return LX_TK_STR;
        }
      }
    }
    if (token) putWorld((U8 *)(U32)b,value,8);
    return token;
  }
  case 3921: {
    // Lex.HC has already searched its own task and compiler tables.
    // Resolve checked function imports and leave shadowing intact.
    char *name=literal(a);
    if (memoryFault) return 0;
    if (c) {
      GHash *entry=checkedHash(c,HASH_BASE);
      if (!entry || !(entry->type & b)) return 0;
      return entry->type&HTT_FUN ? compilerHeader((U32)c,name) : c;
    }
    U32 meta=guestIdentLookup(name);
    return meta && (getWorld((U8 *)meta+OFF_meta_cc_type,4)&b) ? meta : 0;
  }
  case 3879:
    // A CHashOpcode owns its name. Copy the backend spelling into the
    // guest heap, with the same lifetime as an identifier from Lex.
    if ((U64)a>=ITEMS(wasmNames) || !wasmNames[a]) return 0;
    return (U32)StrNew((U8 *)wasmNames[a],NULL);
  case 3878: return seriesSlice(a,b);
  case 3876: return fixedSample(a,b,c,d,e,f);
  case 3872: return pdNormalize(a,b,c);
  case 3873: return pdCenters(a,b,c,d);
  case 3849: return runInChild(a);
  // A linked editor may need to yield its enclosing modal command so
  // the terminal can run a file. Keep this opt-in state in the current
  // activation. Requeue only that command, after the source and editors.
  case 3867:
    if (jitDepth) return 0;
    if (a==1) J.modalRun=1;
    if (a==2 && J.modalRun) J.modalRun=2;
    if (a==4 && J.modalRun==2) {
      J.modalRun=0;
      submitProgram(Fs,sourceText+J.commandOffset,0);
    }
    return J.modalRun==2;
  case 3843: return radixSort(a,b,c);
  case 3844: return secondaryService(a,b,c);
  case 3840: return wasmLine(a,b,c);
  case 3829: { // ChkOnStk
    if (b != (U32)guestTask() || (U64)a > 0xffffffffU) return 0;
    U32 ptr = a;
    if (ptr - (U32)J.traceFrames < J.frameCount * 16)
      return b == J.frameOwner;
    if (ptr - (U32)automaticSlots < sizeof automaticSlots ||
        ptr - (U32)packedBytes < sizeof packedBytes)
      return available(a, 0) > 0;
    return 0;
  }
  case 3833:
    profileRunning=!!a;
    if (a) {
      if (!getWorld(world.pf_buf_in_ptr,8)) sampleNamesUsed=0;
      lastProfileTick=(I64)clockms();
    }
    return 0;
  case 3834:
    return (U64)a<sampleCount ? sampleFrames[a] : 0;
  case 3832: // Names of prompt procedures belong to the current program.
    if ((U64)a-PROFILE_NAME_BASE<sampleNamesUsed)
      return (U32)StrNew((U8 *)sampleNames[a-PROFILE_NAME_BASE],Fs);
    if (a <= 0 || a > J.nfunc || !runtimeName(a)[0]) return 0;
    return (U32)StrNew((U8 *)runtimeName(a), Fs);
  case 3831: { // CallerRep and StkRep resolve a live procedure handle.
    const char *name = "?";
    if (a > 0 && a <= J.nfunc)
      name = runtimeName(a);
    else if (a >= NATIVE_ID && a < NATIVE_ID + ITEMS(nativeDecls))
      name = nativeDecls[a - NATIVE_ID].name;
    return (U32)StrNew((U8 *)name, Fs);
  }
  case 3830: { // Read-only list of current HolyC call sites.
    if (a != (U32)guestTask()) return 0;
    J.frameOwner = a;
    U32 n = 0;
    for (int i = reentry - 2; i >= 0 && n < ITEMS(J.traceFrames); --i)
      J.traceFrames[n++][1] = NATIVE_ID + logCallers[i] - 1;
    for (int i = J.callDepth - 1; i >= 0 && n < ITEMS(J.traceFrames); --i)
      J.traceFrames[n++][1] = J.callerIds[i];
    for (U32 i = 0; i < n; ++i)
      J.traceFrames[i][0] = i + 1 == n ? 0 : (U32)J.traceFrames[i+1];
    J.frameCount = n;
    return n ? (U32)J.traceFrames : 0;
  }
  case PORT_PLOT: {
    // U0 visitors have no "abort segment" value. Treat a successful
    // invocation as continue. Bool visitors retain their early-stop result.
    if (a <= 0 || a >= CB_CALL) { memoryFault=1; return 0; }
    I64 result = svc(CB_CALL + a,b,c,d,e,0,0);
    if (memoryFault || trap || exceptionPending) return 0;
    if (a <= J.nfunc && (runtimeType(a) & ARG_VOID)) return 1;
    if ((U64)a-NATIVE_ID < ITEMS(nativeDecls) && !nativeDecls[a-NATIVE_ID].kind)
      return 1;
    if ((U64)a-CB_PACKED < ITEMS(packedSignatures) && packedSignatures[a-CB_PACKED].result==1)
      return 1;
    return result;
  }
  case 3770: {
    CHeapCtrl *hc=(U64)a<=0xffffffffU ? MHeapCtrl((U8*)(U32)a) : NULL;
    return hc && hc!=heaplog_hc ? (U32)world.heap_views[hc-taskHeaps] : 0;
  }
  case 3906: // Mounted hash edits invalidate the private completion index.
    if (!a || a==getWorld(world.ac[0]+OFF_ac_hash_table,8)) acReindex=1;
    return 0;
  case PORT_HEAP_LOG:return heapLogService(a,b);
  case 3767:return runHeapLog(LOG_HeapLog,a,b);
  case 3768:return runHeapLog(LOG_HeapLogAddrRep,a,0);
  case 3769:return runHeapLog(LOG_HeapLogSizeRep,a,0);
  // Validate the full interval without dirtying the screen or writing
  // any data. Each subsequent guest access still uses checked().
  case 3864:return a && b>0 && (c==0 || c==1) && available(a,c)>=b;
  // One indexed canvas entry, in the ISO's six-bit channel precision.
  // No separate display registers or device state.
  case 3865:
    if ((U64)b>=ITEMS(gxColors)) return 0;
    canvasPalette();
    if (!a) return gxColors[b].v;
    if (a==1) {
      if ((U64)c>63 || (U64)d>63 || (U64)e>63) return 0;
      gxColors[b]=(gxBGR){.r=c,.g=d,.b=e};
    } else if (a!=2) return 0;
    gxPaletteIndex(b);
    return 1;
  case 3866:
    if (a==0) return frame.width_internal;
    if (a==1) return frame.height;
    if (a==5) return gxSpriteSize(b);
    if (a==6 || a==7) {
      CTask *owner=Fs==&program ? sys_focus_task : Fs;
      if (!owner || !owner->put_doc) return 0;
      int rows=0;
      CTask *save=Fs;
      Fs=owner;
      if (a==7) {
        I64 size=gxSpriteSize(b);
        if(size>0)rows=terminalBitmap((U8 *)(U32)b,size);
      } else if ((U64)c<=0xffffffffU && (c>>16)<=16384 && (U16)c<=16384 &&
                 available(b,0)>=640*480 && MSize((U8 *)(U32)b)==640*480) {
        U8 *pixels=checked(b,640*480,0);
        if (pixels && (rows=keepPicture(pixels))) {
          Picture *p=&Fs->put_doc->images[Fs->put_doc->np-1];
          p->left=-(I64)(U16)c;
          p->top=-(c>>16);
        }
      }
      Fs=save;
      return rows;
    }
    if (a==4) return screenRowService(29,0,b,c,0,0);
    if (a==2 || a==3) return screenRowService(28,a==3,b,c,0,0);
    return 0;
  case 3774:
    if(b==2) {
      int kind=!a || available(a,0)<0 ? 0 : available(a,1)<0 ? 1 : 2;
      return (U32)(spanRights+kind);
    }
    if(!b)return available(a,0)>=0;
    if((U64)a-NATIVE_ID<ITEMS(nativeDecls))return tableSlot(a-NATIVE_ID)!=0;
    if((U64)a-CB_PACKED<ITEMS(guestExpressions)){
      PackedSignature *sig=packedSignatures+(a-CB_PACKED);
      return sig->record && pfLookup(sig->record)==sig;
    }
    if((U64)a-CB_BUILTIN<CB_BUILTIN){
      for(int i=0;built[i].name;i++)
        if(built[i].id==a-CB_BUILTIN && built[i].id!=UNAVAILABLE)return 1;
      return 0;
    }
    return (a>0 && a<=J.nfunc) || expressionAt(a)!=NULL;
  // Keep native free lists private. Explicitly created guest controllers
  // have the ISO's packed pointer widths and can be walked by HolyC.
  case 3771:
    if (guestHeap(a)) return heapIntegrity(guestHeap(a));
    return isoRoutine("HeapCtrlWalk", a, 0, 0, 0, 0, 0);
  case 3772:
    if ((U64)a > 0xffffffffU) return 0;
    if (guestHeap(b)) return heapContains((U8*)(U32)a,guestHeap(b));
    return isoRoutine("IsInHeapCtrl", a, b, c, 0, 0, 0);
  case 3773:return heapFreeBytes(guestHeap(a),b);
  case PORT_SCREEN:
    if(a==6)return frame.width_internal;
    if(a==7)return frame.height;
    if(a==8)return fmOwner && !graphicActive;
    if(a==10){gxPens();return 0;}
    if(a==11){gxPaletteIndex(b);return 0;}
    screenTask(a,b);return 0;
  case PORT_PIXEL: return gxSample(a,b,c,d,e);
  case PORT_WINDOW_STACK: return syncWindowStack(a,b);
  case PORT_WINDOW_SYNC:
    if (c) gxSyncBorder(a,c);
    else syncWindowGeometry(a,b);
    return 0;
  case PORT_TASK_RESERVE: return reserveWorker(a,b,c);
  case PORT_TASK_HASH: return workerTable(a);
  case PORT_TASK_START: return launchWorker(a,b,c,d);
  case PORT_JOB_CALL: {
    // A synchronous callback borrows the Seth task only for this
    // dispatch. TaskEndNow must unwind that callback, then let the real
    // JobRunOne finish the ticket and CoreAPSethInit restore its stack.
    CTask *previous=endingTask;
    I64 result=workerCallback(a,b);
    if (coreSubmitter && endingTask==Fs && (Fs==adam_task || Fs==secondarySeth)) {
      endingTask=previous;
      return 0;
    }
    return result;
  }
  case PORT_PARSE_STMT:return parseStatement(a,b,c);
  case PORT_KEY_HOOK:case PORT_KEY_CHAR: return keyService(id,a,b);
  case PORT_COMMAND_TASK:return commandTask(a,b,c);
  case PORT_INPUT:return inputService(a,b);
  case 3858:return mem32Service(a,b);
  case 3882: {
    // Resolve the file/line link displayed at a local pointer coordinate.
    // The foreground HolyC code chooses when to open it with Ed.
    if (!Fs || Fs!=sys_focus_task || !Fs->display_doc || Fs->display_doc!=Fs->put_doc ||
        a<0 || a>=Fs->pix_width || b<0 || b>=Fs->pix_height)return 0;
    int x=(Fs->pix_left+a)/8,y=(Fs->pix_top+b)/8;
    if ((unsigned)x>=text.cols || (unsigned)y>=text.rows || !windowHit(Fs,x,y))return 0;
    U32 cell=cells[y*text.cols+x],id=(cell>>DD_LINK)&(DD_LIMIT-1);
    DdLinks *links=linksFor(Fs->display_doc);
    if (!id || id>links->count || links->directory[id] ||
        (cell&DD_EFFECT_MASK)==DD_FORM || !match(links->slot[id],"FL:"))return 0;
    return (U32)StrNew((U8*)links->slot[id],Fs);
  }
  case 3881: return maximized ? 2 : !!horizontal;
  case 3880: return menuRun(a,b);
  case 3888: {
    if (jitDepth || Fs!=sys_focus_task || Fs<tasks+2 || Fs>=tasks+2+MAX_USERS)
      return 0;
    char *text=literal(a);
    if (!a || !*text) {
      if (previewOwner==Fs) previewOwner=NULL;
      return 1;
    }
    if (memoryFault || StrLen(text)>=sizeof previewText) return 0;
    StrCpy(previewText,text);
    previewOwner=Fs;
    printColor(2,previewText);
    RawPutChar(10);
    return 1;
  }
  case 3859: {
    // Forward a queued V5.03 key to the same read-only document viewer
    // as F1 and Ctrl+M at the prompt. Never start a command from here.
    if (!Fs || Fs<tasks+2 || Fs>=tasks+2+MAX_USERS || jitDepth) return 0;
    int scan=b&255, key=0;
    if (a==CH_CTRLM && (b&0x400)) key=330;
    else if (!docViewing(Fs)) {
      if ((b&0x400) && scan>=0x3b && scan<=0x44 && previewOwner==Fs) {
        acShortcut(scan-0x3b,b&0x200);
        return docViewing(Fs);
      }
      if (scan==0x3b) key=301;
      else return 0;
    } else if (a==27 || a==28 || scan==1) key=27;
    else switch (scan) {
      case 0x48:key=294;break;
      case 0x50:key=296;break;
      case 0x49:key=297;break;
      case 0x51:key=298;break;
      case 0x47:key=292;break;
      case 0x4f:key=291;break;
      case 0x39:key=32;break;
    }
    if(key)docKey(key);
    return docViewing(Fs);
  }
  case 3870:return mem64Service(a,b,c,d);
  case 3919:return bootService(10);
  case 3920:return bootService(11);
  case PORT_BOOT:return bootService(a);
  case PORT_FUN_HEADER:
    if (c) return laObjectIntrinsic(a,literal(b));
    return compilerHeader(a,literal(b));
  case 3860:return pfActiveGroup(a,b);
  case PORT_EMIT_IC:return emitPackedIC(a,b,c);
  case PORT_STREAM:return streamService(a,b);
  case PORT_WASM_SCALAR:return scalarEmit(a,b,c);
  case 3862:return requestDebugStep(a);
  case 3877:return bindKernelEvent(a,b);
  case PORT_DOC_RESET_ENTRY: {
    // DocRst drains its own ring from the front. Unlike DocEntryDel
    // on an arbitrary item this needs only the two neighboring links
    // and permits the just-retired document without a live signature.
    GDoc *doc=(GDoc *)(U32)a;
    GDocEntry *entry=dgEntry(b);
    if (!entry || (U64)a>0xffffffffU || MSize((U8 *)doc)!=sizeof(GDoc) ||
        !dgOwner(doc) || (doc->doc_signature && doc->doc_signature!=DOC_SIGNATURE_VAL) ||
        b==a || doc->head.next!=b || entry->last!=a ||
        (entry->next==a ? doc->head.last!=b :
         (!dgEntry(entry->next) || dgEntry(entry->next)->last!=b))) {
      memoryFault=1;
      return 0;
    }
    GDocEntryDel(doc,entry);
    return 0;
  }
  case PORT_DOC_RESET_TOP: {
    GDoc *doc=(GDoc *)(U32)a;
    if ((U64)a>0xffffffffU || MSize((U8 *)doc)!=sizeof(GDoc) || !dgOwner(doc) ||
        doc->head.next!=a || doc->head.last!=a || doc->head.type_u8!=DOCT_ERROR ||
        doc->bin_head.next!=(U32)&doc->bin_head || doc->bin_head.last!=(U32)&doc->bin_head ||
        doc->undo_head.next!=(U32)&doc->undo_head || doc->undo_head.last!=(U32)&doc->undo_head ||
        (doc->doc_signature && doc->doc_signature!=DOC_SIGNATURE_VAL)) {
      memoryFault=1;
      return 0;
    }
    if (!doc->doc_signature) dgForget(doc);
    GDocTop(doc);
    return 0;
  }
  case 3893: {
    if ((a!=KERNEL_DEBUG && (a<=0 || a>=KERNEL_TIMER)) || !kernelEvents[a])return 0;
    // Preserve the original task-local diagnostic state. No guest CPU
    // register frame exists. Fault2 receives only the number and data.
    putWorld(guestTask()+OFF_tasks_fault_num,a,8);
    putWorld(guestTask()+OFF_tasks_fault_err_code,b,8);
    return svc(kernelEvents[a],a,b,0,0,0,0);
  }
  case 3857:return softwareEvent(a,b,c);
  case 3856:return bootExport(a,b);
  case 3855:return projectImage(a,b,c,d,e);
  case PORT_WASM_JOIN:return wasmJoin(a,b,c,d);
  case PORT_STMT_CALL:return statementCall(a,b);
  case PACKED_OBJECT:return objectStorage(a,b,c);
  case PACKED_ADAM_READY: {
    // A synchronous packed activation cannot retain its caller's
    // arguments across a task switch. AdamErr either prints directly
    // or hands a string to Adam. Require the latter to be ready for
    // TaskWait and immediate JOBf_WAKE_MASTER delivery on this turn.
    // The linked AdamErr, Adam, TaskWait and job routines still run.
    if (Fs==adam_task || isoRoutine("IsSingleUser",0,0,0,0,0,0)) return 1;
    U8 *t=(U8 *)taskPtr(adam_task),*sender=guestTask();
    if (t && sender && TaskValidate(adam_task) && !suspended(adam_task) && jobWake((U32)t,-1)) {
      U8 *ctrl=t+OFF_tasks_srv_ctrl;
      U64 filter=getWorld(t+OFF_tasks_last_input_filter_task,8);
      if ((!filter || filter==(U32)t || filter==(U32)sender) &&
          !getWorld(t+OFF_tasks_popup_task,8) &&
          getWorld(ctrl,8)==(U32)ctrl &&
          !(getWorld(ctrl+OFF_job_ctrl_flags,8)&JOB_BUSY_MASK) &&
          !(getWorld(sender+OFF_tasks_srv_ctrl+OFF_job_ctrl_flags,8)&JOB_BUSY_MASK))
        return 1;
    }
    isoRoutine("throw",0x79737542626F4ALL,1,0,0,0,0); // 'JobBusy'
    return 0;
  }
  case PACKED_SHARED: {
    U32 off=(U32)a-(U32)literalBytes;
    if ((U64)a<=0xffffffffU && off<sizeof literalBytes) {
      int n=literalAvailable(off);
      if (n>1 && n<=48 && StrLen((char *)a)==n-1) {
        Sym v;
        U32 ptr=packedGlobal((char *)a,&v);
        if (ptr && v.type==2 && !v.shape.rank) return ptr;
      }
    }
    memoryFault=1;
    return 0;
  }
  case PACKED_STRING:return packedString(a,b,c,d,e,f);
  case 3778: return packedLastFun(a,b);
  case PACKED_OFFSET: return packedOffset(a,b,c,d,e);
  case PACKED_QUEUE_CHECK:
    // Validate every link before the generated Wasm can write any of
    // them. The original queue operations execute without yielding.
    if (a==IC_QUE_INIT) return queueNode(b)!=NULL;
    if (a==IC_QUE_REM) return queueNeighbors(b)!=NULL;
    if (a==IC_QUE_INS || a==IC_QUE_INS_REV)
      return queueInsertionPoint(b,c,a==IC_QUE_INS_REV)!=NULL;
    memoryFault=1;
    return 0;
  case PACKED_BIT_READ: {
    // bitSpan also recognizes the read-only V5.03 character maps. Return
    // the validated byte and its address together. Stores use MEM_UPDATE.
    U8 *p=bitSpan(a,b,1,c!=0);
    return p ? ((U64)(U32)p<<8)|*p : 0;
  }
  case PACKED_WRITE_PAIR:
    // ModU64 needs one writable span. Swap validates both before either
    // destination is changed, including for unaligned and aliased operands.
    if ((c!=1 && c!=2 && c!=4 && c!=8) || available(a,1)<c || (a!=b && available(b,1)<c))
      memoryFault=1;
    return 0;
  case PACKED_OUT: return packedOut(a,b,c);
  case PACKED_INVOKE: return invokePackedFunction(a, args);
  case PORT_RAW_CELL:
    rawCell(a,b);
    return 0;
  case PORT_RELEASE_RECORD:
    return releaseRecord(a,b,c,d,e);
  case PORT_JOB_WAKE:
    return jobWake(a,b);
  case PORT_TASK_END:
    if ((Fs >= tasks + 2 && Fs < tasks + TASK_SLOTS-1) ||
        (Fs==adam_task && coreSubmitter))
      endingTask = Fs;
    return 0;
  case EXCEPT_DIVIDE:
    if(!kernelEvents[KERNEL_DIVIDE]){memoryFault=1;return 0;}
    return svc(kernelEvents[KERNEL_DIVIDE],0,0,0,0,0,0);
  case EXCEPT_UNWIND: {
    if ((U64)a > ITEMS(J.handlerLevels)) { memoryFault = 1; return 0; }
    int pending = exceptionPending;
    exceptionPending = 0;
    for (I64 n=0; n<a && !exceptionPending && !memoryFault; ++n)
      isoRoutine("SysUntry",0,0,0,0,0,0);
    exceptionPending |= pending;
    return 0;
  }
  case 3911: { // SaveExceptRegs
    // CExcept has a seven-word header followed by eight saved words.
    // Preserve logical caller handles there. Wasm locals and the operand
    // stack never leave the instance or pass through the mutable record.
    enum { offset=7*8, limit=(OFF_tasks_catch_except-OFF_tasks_except_callers)/8 };
    _Static_assert(limit==8,"V5.03 exception caller capacity");
    U8 *p=(U8 *)(U32)a, *task=guestTask();
    if (!task || (U64)a>0xffffffffU || MSize(p)!=offset+limit*8 ||
        MHeapCtrl(p)!=taskHeap(Fs)) {
      if (task) {
        putWorld(task+OFF_tasks_except_ch,0x656d617246646142ULL,8); // 'BadFrame'
        task[OFF_tasks_catch_except]=0;
      }
      exceptionPending=1;
      return 0;
    }
    int n=0;
    for (int i=reentry-1;i>=0 && n<limit;--i) {
      U32 id=logCallers[i]-1;
      if (id>=ITEMS(nativeDecls) || (!n && equal(nativeDecls[id].name,"SysTry")))continue;
      putWorld(p+offset+n++*8,NATIVE_ID+id,8);
    }
    for (int i=J.callDepth-1;i>=0 && n<limit;--i) {
      U32 id=J.callerIds[i];
      if (!id || id>J.nfunc || (!n && equal(runtimeName(id),"SysTry")))continue;
      putWorld(p+offset+n++*8,id,8);
    }
    while (n<limit) putWorld(p+offset+n++*8,0,8);
    return 0;
  }
  case EXCEPT_RAISE:
    if (a && guestTask()) guestTask()[OFF_tasks_catch_except]=0;
    exceptionPending = 1;
    break;
  case EXCEPT_PENDING:
    return exceptionPending || (endingTask && endingTask == Fs);
  case EXCEPT_ENTER:
    if (endingTask && endingTask == Fs) return 1;
    exceptionPending = 0;
    return 0;
  case EXCEPT_LEAVE:
    if (a && guestTask()) guestTask()[OFF_tasks_catch_except]=1;
    exceptionPending = !guestTask() || !guestTask()[OFF_tasks_catch_except];
    break;
  case 1380: {
    U8 *p = checked(a, 8, 1);
    if (!p || !b) {
      memoryFault = 1;
      return 0;
    }
    U64 n = getWorld(p, 8);
    putWorld(p, n / (U64)b, 8);
    return n % (U64)b;
  }
  case 1381:
    return fileNow(); // One atomic browser clock sample in CDate units.
  case IS_DIR:
    return IsDir(literal(a));
  case FILE_COPY:
    return Copy(literal(a), b ? literal(b) : ".");
  case FILE_MOVE:
    return Move(literal(a), literal(b));
  case FILE_COPY_SINGLE:
    return CopySingle(literal(a), literal(b));
  case FILE_OPEN: {
    char path[512];
    if (!fileNameAbs(literal(a), path))
      return 0;
    return FOpen(path, literal(b), c);
  }
  case FILE_ABS:
  case DIR_ABS: {
    char path[512];
    char *in = literal(a);
    if (StrLen(in) > 510)
      return 0;
    if (!(id == FILE_ABS ? fileNameAbs(in, path) : dirNameAbs(in, path)))
      return 0;
    // DskStrA.HC FileNameAbs resolves an optional file-find mask after
    // normalizing the path. Return the owned full_name, or the original
    // normalized spelling when the file has no record yet.
    if (id == FILE_ABS && b) {
      GfEntry *de = (GfEntry *)CAlloc(sizeof(GfEntry), NULL);
      if (!de)
        return 0;
      Bool found = gfFileFind(path, (U32)de, b | FUF_JUST_FILES);
      U8 *full_name = de->full_name;
      Free((U8 *)de);
      if (found)
        return (U32)full_name;
    }
    return (U32)StrNew((U8 *)path, NULL);
  }
  case EXT_Z:
    return IsDotZ(literal(a));
  case EXT_C:
    return IsDotC(literal(a));
  case FILE_CLOSE:
    return FClose(a);
  case FILE_SIZE:
    return FSize(a);
  case BLOCK_READ:
  case BLOCK_WRITE: {
    if (d < 0 || d > FH_BLOCK_LIMIT)
      return 0;
    U8 *p = checked(b, d * BLK_SIZE, id == BLOCK_READ);
    if (!p)
      return 0;
    return id == BLOCK_READ ? FBlkRead(a, p, c, d) : FBlkWrite(a, p, c, d);
  }
  case PUTHEX:
    if (b >= 0)
      PutHex(a, b);
    break;
  case OCCURS:
    return StrOcc(literal(a), b);
  case MATCH_WILD:
    return WildMatch((U8 *)literal(a), (U8 *)literal(b));
  case COMPARE:
    return StrCmp((U8 *)literal(a), (U8 *)literal(b));
  case PORT_TONE:
    toneHz = realValue(a);
    return 0;
  case PORT_DISPATCH:
    return pumpTerminal(a);
  case PORT_BODY_SIZE:
    return guestBodySize(a);
  case PORT_HELP_LINE:
    return guestHelpLine(a);
  case PORT_SYMBOL:
    return symbolFor(a);
  case 3924:return playStart();
  case 3930: {
    // Keep the continuation on the actual posted include. An edited
    // script, lost task or cancelled job cannot leave a stale flag.
    if (!a) return continuingInput;
    unsigned before=sent;
    nestedService(1317,a,0,0,0,0,0,args);
    if(sent!=before)pending[before%32].code=4;
    return sent!=before;
  }
  case 3916:return stepFramePeer(a,b,c);
  case 3927:return finishScriptPeer(commandTarget(a));
  case 3928:return suiteFile(commandTarget(a));
  case 3854: {
    // Verify the same expanded file the include lexer will open. Input
    // and attached DolDoc records are both significant. These references
    // are generated from the suite's actual TSFile and TSFileChar commands.
    static const struct { const char *name,*source; int size,frames; } refs[]={
#include "ostests.inc"
    };
    char *name=literal(a),path[512];
    if (memoryFault) return 0;
    for (int i=0;i<ITEMS(refs);i++)
      if (equal(name,refs[i].name)) {
        ExtDft(path,name,"HC.Z");
        U8 *src=fileIO(path,NULL);
        if (!src || readSize!=refs[i].size || MemCmp(src,(U8*)refs[i].source,readSize))return 0;
        if (b && refs[i].frames==3927) return startScriptPeer(commandTarget(b),refs[i].name);
        if (b && refs[i].frames<0) {
          if(equal(name,"::/Demo/Graphics/ScrnCapture")){
            if(!isoCaller(0,"TSFileChar") || !beginSuiteHome(commandTarget(b)))return 0;
            suiteRequest=refs[i].name;
            return startFramePeer(commandTarget(b),name,1);
          }
          if(!isoCaller(0,"TSFile") || !beginSuiteHome(commandTarget(b)))return 0;
          suiteRequest=refs[i].name;
          return 1;
        }
        if (b && refs[i].frames) return startFramePeer(commandTarget(b),refs[i].name,refs[i].frames);
        return 1;
      }
    return 0;
  }
  case INPUT_LINE:
    return editLine(a);
  case PORT_TERRAIN_STRIP: return terrainStrip(a,b,c,d,e,f);
  case PORT_ELEVATE: case PORT_NORMALS: case PORT_SLOPE:
    return terrainService(id,a,b,c,d,e);
  case LOOP_SLICE: {
    // Each worker owns this counter along with its saved loop state.
    // Leave the ordinary function and loop fuel guards in place and
    // cap the total number of cooperative breaks as a second bound.
    if ((U64)a >= JIT_SLOTS || !a || !chain || memoryFault || trap) return 0;
    if (c >= 0) {
      if (b == c) taskClock.ready = 0;
      return 0;
    }
    if (fuel > 1900000 && (++chain->polls & 255)) return 0;
    double stamp = clockms();
    if (!chain->boundary) chain->boundary = stamp + 12;
    if (fuel > 1900000 && stamp < chain->boundary) return 0;
    if (++chain->slices > 4096 || taskClock.interrupted) {
      fuel = 0;
      return 0;
    }
    chain->boundary = 0;
    *pausePC(a) = b;
    taskClock.deadline = stamp + 1;
    taskClock.savedIdle = -1;
    question = -3;
    return 1;
  }
  case CLOCK_PAUSE:
    // An explicit guest wait starts a new synchronous interval.
    chain->slices = 0;
    chain->boundary = 0;
    taskClock.deadline = a;
    taskClock.savedIdle = b;
    question = -3;
    if (J.drawOwner && !activeWorker) svc(GX_DRAW_TASK, 0, 0, 0, 0, 0, 0);
    return 0;
  case DEBUG_POINT:
    // c is the last saved statement PC. On replay, skip both that
    // statement and its already active enclosing control structures.
    if (!debugStepping || !debugArmed || b<=c || reentry || activeWorker ||
        chain!=&foregroundChain || jitDepth || !J.loadedFrom ||
        a<J.loadedFrom || a>J.nfunc || (U64)d>120 || question) return 0;
    debugFrame.id=a;
    debugFrame.pc=b;
    debugFrame.count=d;
    debugFrame.depth=chain->top;
    *pausePC(a)=b;
    question=DEBUG_STOP;
    return 1;
  case INPUT_PUSH:
    if ((U64)a >= JIT_SLOTS || !a || chain->top >= SELF_FRAMES || reentry) {
      exceptionPending = 1;
      return 0;
    }
    chain->parent[chain->top++] = chain->slot[a];
    chain->slot[a] = MAX_NATIVE_FRAMES + chain->top;
    return 1;
  case INPUT_POP:
    if ((U64)a >= JIT_SLOTS || !chain->top || chain->slot[a] != MAX_NATIVE_FRAMES + chain->top)
      exceptionPending = 1;
    else
      chain->slot[a] = chain->parent[--chain->top];
    return 0;
  case INPUT_BEGIN:
    if ((U64)a >= JIT_SLOTS) return 0;
    a=pauseSlot(a);
    if (b != c || checkpoints[a].statement != b) {
      checkpoints[a].statement = b;
      memset(checkpoints[a].filled, 0, INPUT_SITES);
    }
    return 0;
  case INPUT_HAS:
  case INPUT_LOAD:
  case INPUT_SAVE:
    if ((U64)a >= JIT_SLOTS || (U64)b >= INPUT_SITES) return 0;
    a=pauseSlot(a);
    if (id == INPUT_HAS) return checkpoints[a].filled[b];
    if (id == INPUT_LOAD) return checkpoints[a].result[b];
    if (!question && !trap && !exceptionPending) {
      checkpoints[a].result[b] = c;
      checkpoints[a].filled[b] = 1;
    }
    return c;
  case INPUT_PC: {
    if ((U64)a >= JIT_SLOTS)
      return 0;
    int pc = *pausePC(a);
    *pausePC(a) = -1;
    return pc;
  }
  case 1387:
    // A file can invoke multiple interactive procedures. Finish the current
    // one before starting the next and retain the main statement cursor.
    if (gxWaiting) {
      pausedCursor()[0] = a;
      return 1;
    }
    if (anim == 2)
      anim = 0;
    return 0;
  case 1386:
    if (question && (U64)a < JIT_SLOTS)
      *pausePC(a) = b;
    return !!question;
  case ASK:
    if (a == answered) {
      answered = 0;
      return reply;
    }
    if ((U64)b >= JIT_SLOTS)
      return 0;
    *pausePC(b) = c;
    question = a;
    puts1("(y or n)? ");
    return -1;
  case FIND:
    return gfFileFind(literal(a), b, c);
  case BOTTOM:
    Fs->page = 0;
    break;
  case UNAVAILABLE:
    message("Script service not implemented in this build.");
    break;
  case CD:
    if (!changeDirectory(a <= 0 ? NULL : literal(a), b)) {
      if (guestSilent())
        return 0;
      message("Directory not found");
      return 0;
    }
    publishGuestDirectory();
    return 1;
  case CLEAR:
    if (J.outputDoc) clearDocOutput((GDoc *)J.outputDoc);
    else clear();
    break;
  case HELP:
    if (Fs >= tasks + 2 && Fs < tasks + MAX_USERS + 2 && TaskValidate(Fs))
      return ddLoad(docViewer(Fs), literal(a), 0);
    return 0;
  case EDIT:
    if (!anim && StrLen(literal(a)) < 500)
      EdLite(literal(a), b ? b : 1);
    break;
  case TYPE: {
    char *path = literal(a);
    if ((U64)b > DOC_SIZE) return 0;
    int isGR=WildMatch((U8 *)path,(U8 *)"*.GR") || WildMatch((U8 *)path,(U8 *)"*.GR.Z");
    int isDD=WildMatch((U8 *)path,(U8 *)"*.DD") || WildMatch((U8 *)path,(U8 *)"*.DD.Z");
    if (!peerExecuting && (isDD || isGR)) {
      if (!fileIO(path,NULL)) { message("File not found"); return 0; }
      if (isDD)
        return isoRoutine("Type",a,b,0,0,0,0);
      // DocGR adds the actual DC2Sprite bitmap to the output document.
      // Paint that new record in its own resolution, including the
      // original row stride. Keep the insertion point below the picture.
      GDoc *doc=dgAppendTarget(0);
      if (!doc) return 0;
      I64 last=doc->bin_head.last;
      if (!isoRoutine("Type",a,0,0,0,0,0) || memoryFault ||
          !dgBinCheck(doc) || doc->bin_head.last==last) return 0;
      GDocBin *bin=(GDocBin *)(U32)doc->bin_head.last;
      int rows=terminalBitmap((U8 *)(U32)bin->data,bin->size);
      if (!rows) return 0;
      for (int i=0;i<rows;i++) RawPutChar(10);
    } else {
      char *text=(char *)fileIO(path,NULL);
      if (!text) { message("File not found"); return 0; }
      if (isDD) dol(text); else puts1(text);
    }
    for (int i=0;i<b;i++) RawPutChar(10);
    return 1;
  }
  case LIST:
    dirMask = a >= 0 ? (U8 *)literal(a) : NULL;
    dirFull = !!b;
    Dir();
    dirFull = 0;
    dirMask = NULL;
    break;
  case READ: {
    if (!fileIO(literal(a), NULL)) {
      if (!guestSilent())
        message("File not found");
      return 0;
    }
    if (b)
      memoryAccess(MEM_UPDATE, b, 8, readSize, '=', 0);
    if (c)
      memoryAccess(MEM_UPDATE, c, 8, readAttr, '=', 0);
    U8 *copy = MAlloc(readSize + 1, NULL);
    if (!copy) {
      memoryFault = 1;
      return 0;
    }
    memcpy(copy, readbuf, readSize + 1);
    return (U32)copy;
  }
  case WRITE: {
    if (c < 0)
      c = StrLen(literal(b));
    U8 *data = c ? checked(b, c, 0) : (U8 *)"";
    if (!data || !accessMetadata(literal(a), (char *)data, 0, c, d, e)) {
      message("Write failed");
      return 0;
    }
    return writeCluster;
  }
  case MAKE_DIR:
    return accessSized(literal(a), NULL, 2, b) != NULL;
  case PORT_AC:
    return acService(a,b);
  case MAX_WIN:
    return commandWindow(id,a,0);
  case TILE_V:
  case TILE_H:
    maximized = NULL;
    horizontal = id == TILE_H;
    retile();
    break;
  case GET:
    if (a >= GLOBAL_SELF)
      return globalGet(a);
    if (a == 511)
      return demo.color;
    if (a >= 2048 && a < 2560)
      return frameVariables()[a - 2048];
    break;
  case SET:
    if (a == 511) {
      graphicStart();
      demo.color = (U8)b;
    } else if (a >= 256 && a < 511) {
      if (env->vars[a - 256].type >= PTR && ((U64)b - (U32)J.str) < (U64)J.sl)
        b = persistLiteral(b);
      env->v[a - 256] = b;
    } else if (a >= 2048 && a < 2560)
      frameVariables()[a - 2048] = b;
    break;
  case SETZERO: {
    return typedFill(a,b,c,1);
  }
  case PRINT: {
    if (guestSilent())
      break;
    CTask *saved = Fs;
    if (Fs == &program)
      Fs = sys_focus_task;
    guestPrint((U8 *)literal(a), 5, args);
    Fs = saved;
    break;
  }
  case PRINTCHAR:
    if (guestSilent())
      break;
    if (J.outputDoc) {
      U8 st[9] = {0};
      memcpy(st, &a, 8);
      outputString(st);
    } else
      for (U64 chars = a; chars; chars >>= 8) RawPutChar(chars & 255);
    break;
  case STRLEN:
    return StrLen(literal(a));
  case DRAW: {
    if (!gxSpriteSize(a)) return 0;
    // Preserve the editable DocBin and caller-supplied DolDoc format,
    // then paint the sprite into the terminal's retained picture.
    I64 entry = isoRoutine("Sprite", a, b, 0, 0, 0, 0);
    drawDocumentSprite(a);
    return entry;
  }
  case MS_MOUSE:
    if (a == 0 || a == 3) {
      int mask = a == 0 ? 1 : 2;
      int held = anim ? (a == 0 ? mouseDown : mouseRight)
                      : world.ms[0][a == 0 ? OFF_ms_lb : OFF_ms_rb];
      int pending = pressPending & mask;
      pressPending &= ~mask;
      if (!held && !pending && (releasePending & mask)) {
        // A pointer move following a mouseup may arrive before the next
        // guest frame. Keep the position paired with the observed release.
        releasePending &= ~mask;
        sampleButton = mask;
      }
      return held || pending;
    }
    if (sampleButton)
      return a == 1 ? releaseX[sampleButton - 1] : releaseY[sampleButton - 1];
    if (anim)
      return a == 1 ? mx : my;
    return getWorld(world.ms[0] + OFF_ms_pos + (a == 1 ? 0 : 8), 8);
  case SCAN:
    return scanned;
  case CONTINUE_FRAME:
    return anim;
  case SUSPEND:
    anim = a == -1 ? 2 : 1;
    if (J.drawOwner)
      svc(GX_DRAW_TASK, 0, 0, 0, 0, 0, 0);
    return 0;
  case CLAMP:
    // KUtils applies the lower bound first, then the upper bound.
    if (a < b) a = b;
    return a > c ? c : a;
  case ABS:
    return a < 0 ? 0ULL - a : a;
  case SIGN:
    return (a > 0) - (a < 0);
  case MAXIMUM:
    return a > b ? a : b;
  case MINIMUM:
    return a < b ? a : b;
  case RANDOM:
    return RandI16();
  case CYCLES:
    return clockms() * 1000000;
  case SEED:
    return b && !gdTask(b) ? 0 : Seed(a,gdTask(b));
  case RAND32:
    return RandU32();
  case RAND64:
    return RandU64();
  case RANDOM32:
    return RandI32();
  case RANDOM64:
    return RandI64();
  case RAND16:
    return RandU16();
  case 1100:
    fuel = 0;
    trap = 1;
    return 0;
#include "realcalls.inc"
#include "stringlibcalls.inc"
#include "containerscalls.inc"
#include "formatlibcalls.inc"
#include "graphicscalls.inc"
#include "docguestcalls.inc"
#include "guestdrivecalls.inc"
#include "guestfindcalls.inc"
#include "archivecalls.inc"

#include "lexerapicalls.inc"
#include "calls.inc"
#include "mathmorecalls.inc"
  }
  return 0;
}
// Finish a command once, after its final input suspension. Locals, result
// type and global writes belong to the original terminal while it waits.
static struct {
  Environment *live;
  CTask *owner;
  int include, keep, end, directEditor;
} activeCommand;
// Only a stand-alone Ed with a literal path can borrow a second foreground
// slot. Both instances still compile and run through executeSource. Keep
// compound statements, arbitrary calls and macro input on their usual queue.
static int directEditorCommand(char *s) {
  while (*s == ' ' || *s == '\t') s++;
  if (s[0]!='E' || s[1]!='d') return 0;
  s+=2;
  while (*s == ' ' || *s == '\t') s++;
  if (*s++!='(') return 0;
  while (*s == ' ' || *s == '\t') s++;
  if (*s++!='"') return 0;
  while (*s && *s!='"') {
    if (*s=='\\' && s[1]) s++;
    s++;
  }
  if (*s++!='"') return 0;
  while (*s == ' ' || *s == '\t') s++;
  if (*s++!=')') return 0;
  while (*s == ' ' || *s == '\t') s++;
  if (*s++!=';') return 0;
  while (*s == ' ' || *s == '\t') s++;
  return !*s;
}
#include "loadpublic.h"
static void sourceDiagnostic(int include);
// Published only by a completed, nonsuspended Adam include. The last
// successful compiler window is not proof that the command returned.
static U32 adamFunctions;
static void sourceDone(I64 v) {
  // All synchronous guest calls have returned, suspended, or trapped.
  // No automatic slot may persist into a new foreground command.
  automaticTop = 0;
  if (!question || trap || memoryFault || endingTask == Fs) {
    if (previewOwner == Fs) previewOwner=NULL;
    // A command-local task end procedure cannot survive its Wasm table.
    U8 *end = guestTask() + OFF_tasks_task_end_cb;
    if (getWorld(end,8) - (U64)CB_END_WAIT < JIT_SLOTS || endProcedure(getWorld(end,8))) putWorld(end,0,8);
    // A failed editor activation must not retain its capture or its
    // document pointer into the next program.
    if (getWorld(world.macro_editor_doc, 8)) {
      world.semas[GUEST_RECORD_MACRO][0] &= ~1;
      putWorld(world.macro_editor_doc, 0, 8);
    }
    putWorld(world.macro_limit, 0, 8);
    putWorld(world.sys_macro_task, 0, 8);
  }
  if (endingTask && endingTask == Fs) {
    leaveScreenHooks();
    question = anim = 0;
    discardLine();
    return;
  }
  while (!question && !anim && !trap && !memoryFault && !exceptionPending && J.afterDefines) {
    int size=compileAfterDefines();
    if (!size) {
      leaveScreenHooks();
      sourceDiagnostic(activeCommand.include);
      return;
    }
    reentry=chain->top=0;
    memset(chain->slot,0,sizeof chain->slot);
    memset(staticPC,255,sizeof staticPC);
    foregroundCodeSize=size;
    if (J.nfunc) memcpy(foregroundModule,code,size);
    v=execute(code,size);
    automaticTop=0;
  }
  refreshDataFields(Fs, ddGeneration);
  if (question && !trap && !memoryFault)
    return;
  if (!anim) leaveScreenHooks();
  question = 0;
  discardLine();
  int include = activeCommand.include, keep = activeCommand.keep;
  Environment *live = activeCommand.live;
  if (!trap && !memoryFault)
    commitWorld();
  if (memoryFault) {
    message("Invalid memory access or allocation");
    return;
  }
  if (trap) {
    message(fuel <= 0 || J.drawingJob < 0 ? "Execution budget exhausted" : "Wasm arithmetic or stack trap");
    return;
  }
  if (exceptionPending) {
    exceptionPending = 0;
    message("Unhandled HolyC exception");
    return;
  }
  if (!include) {
    if (keep && J.definitionsOnly) {
      StrCpy(trial.definitions, sourceText);
      StrCpy(trial.definitions + activeCommand.end, "\n");
    }
    *live = trial;
  } else {
    // Commit the original terminal's slots only after the include returns
    // successfully. File declarations and statics stay in the child scope.
    for (int i = 0; i < J.fileBase && i < live->count; i++)
      if (live->vars[i].type == trial.vars[i].type && equal(live->vars[i].name, trial.vars[i].name))
        live->v[i] = trial.v[i];
    if (Fs==adam_task && activeCommand.owner==Fs) adamFunctions=J.nfunc;
    retainPublicUnits(live);
  }
  if (graphicActive && !anim)
    for (int rows = keepPicture(demo.body); rows-- > 0;)
      RawPutChar(10);
  if (J.result == 3) {
    if (v) {
      puts1(literal(v));
      RawPutChar(10);
    }
    J.result = 0;
  }
  Fs->answer = v;
  Fs->answer_type = J.result;
}
// Unit survey instrumentation. An include may compile executable #exe
// blocks before parsing the rest. Only the outer include proves the whole
// file emitted a valid Wasm module.
API int isIncludeModule(U32 ptr) {
  return !streamReady && !jitDepth && J.included && !J.afterDefines && ptr == (U32)code;
}
static void reportSourceLine(int from) {
  for (int i = 0; i < errorSourceCount; i++) {
    if (from < errorSources[i].first || from >= errorSources[i].end)
      continue;
    int line = 1;
    for (int j = errorSources[i].first; j < from; j++)
      line += sourceText[j] == '\n';
    U8 *file = StrNew((U8 *)errorSources[i].name, Fs);
    if (!file)
      return;
    fuel = 2000000;
    isoRoutine("FixSet", (U32)file, line, 0, 0, 0, 0);
    Free(file);
    puts1("FL:");
    puts1(errorSources[i].name);
    RawPutChar(',');
    number(line);
    puts1("  Fix;");
    RawPutChar(10);
    return;
  }
}
static void sourceDiagnostic(int include) {
  ink = 4;
  puts1("Compiler error near ");
  int from = J.err > 0 && J.err <= ITEMS(J.t) ? J.t[J.err - 1].start : -1;
  if (from < 0 || from >= J.sourceEnd || !sourceText[from])
    puts1("end of input");
  else
    for (int j = 0; j < 28 && sourceText[from + j] && sourceText[from + j] != 10; j++)
      RawPutChar(sourceText[from + j]);
  RawPutChar(10);
  if (include && from >= 0)
    reportSourceLine(from);
  ink = 1;
}
static void executeSource(char *src, int include) {
  // Adam is not a user slot. Keep its compiler state separate from
  // terminal zero, including across nested #exe calls during startup.
  static Environment bootEnv;
  Environment *live = Fs == adam_task ? &bootEnv : &envs[Fs - tasks - 2];
  int keep = !include && (at(src, "{") || at(src, "#define"));
  int old = include ? 0 : StrLen(live->definitions), n = StrLen(src);
  if (old + n >= sizeof sourceText - 2) {
    message("Source limit exceeded");
    return;
  }
  if (old)
    memcpy(sourceText, live->definitions, old);
  StrCpy(sourceText + old, src);
  trial = *live;
  env = &trial;
  compilingFile = include;
  ddGeneration++;
  outputTagCount = 0;
  outputTagTime = -1;
  memoryFault = trap = exceptionPending = 0;
  fuel = 2000000;
  int size = compileWithStreams(include);
  if (!size) {
    sourceDiagnostic(include);
    return;
  }
  // A brace or #define in a string literal (FileWrite, for example)
  // consumes only temporary command space. Check the smaller retained
  // source arena only when the parser actually found definitions.
  if (keep && J.definitionsOnly && old+n >= sizeof live->definitions-2) {
    message("Source limit exceeded");
    return;
  }
  if (J.warnings)
    message("Warning: Assert Failed");
  reentry = 0;
  chain->slices = chain->polls = chain->top = 0;
  chain->boundary = 0;
  memset(chain->slot,0,sizeof chain->slot);
  memset(staticPC,255,sizeof staticPC);
  exceptionPending = 0;
  nextProgramHeap();
  memoryFault = 0;
  trap = 0;
  scanned = mouseDown = mouseRight = pressPending = releasePending = sampleButton = 0;
  taskClock.interrupted = 0;
  gxWaiting = gxResumeWait = 0;
  question = answered = taskClock.ready = 0;
  fuel = 2000000;
  graphicActive = 0;
  // The next surface starts in BLUE. Do not retain an earlier frame's
  // two-color raster operation when an application has left the page.
  gxScreen.ink = 1;
  newDrawingWindow(J.displayFile);
  syncWorld();
  enterScreenHooks();
  activeCommand.owner = Fs;
  // Nested source compilation may overwrite code before Spawn executes.
  foregroundCodeSize=size;
  activeCommand.directEditor = !include && directEditorCommand(src);
  if(J.nfunc || activeCommand.directEditor) memcpy(foregroundModule,code,size);
  activeCommand.live = live;
  activeCommand.include = include;
  activeCommand.keep = keep;
  activeCommand.end = old + n;
  J.commandOffset = old;
  J.modalRun = 0;
  I64 v = execute(code, size);
  sourceDone(v);
}

static I64 isoRoutine(char *name, I64 a, I64 b, I64 c, I64 d, I64 e, I64 f) {
  int i = findNative(name);
  if (i < 0) {
    memoryFault = 1;
    return 0;
  }
  return svc(NATIVE_ID + i, a, b, c, d, e, f);
}
static void initGuestJobs(U8 *ctrl) {
  isoRoutine("JobCtrlInit", (U32)ctrl, 0, 0, 0, 0, 0);
}
