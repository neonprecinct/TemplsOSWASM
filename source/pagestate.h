static double toneHz;
API double soundHz(void) { return toneHz; }
static void initPageState(void) {
  // Win.HC installs these once. Published extern slots must outlive
  // the temporary module that includes Adam at startup.
  int top=findNative("WinToTop"),focus=findNative("WinFocus");
  if (top>=0) putWorld(world.extern_slots[SYS_EXT_WIN_TO_TOP],NATIVE_ID+top,8);
  if (focus>=0) putWorld(world.extern_slots[SYS_EXT_WIN_FOCUS],NATIVE_ID+focus,8);
  putWorld(world.text[0] + OFF_text_raw_flags, 8, 8); // RWF_SCROLL
  putWorld(world.sys_num_spawned_tasks, TASK_SLOTS,8);
  StrCpy((char *)world.captured_macro_name, "Test");
  putWorld(world.sys_macro_repeat_n, 1, 8);
  putWorld(world.sys_os_version, realBits(5.03), 8);
  putWorld(world.sys_compile_time, GUEST_BUILD_CDATE, 8);
  putWorld(world.god[0] + OFF_god_fifo, (U32)FifoU8New(16384, adam_task), 8);
  putWorld(world.god[0] + OFF_god_doodle_fifo, (U32)FifoU8New(16384, adam_task), 8);
  // One CFunSegCache per slot, using the packed V5.03 record size.
  putWorld(world.dbg[0] + OFF_dbg_fun_seg_cache, (U32)CAlloc(256 * 64, adam_task), 8);
  // DocInit builds the document command hash and defaults. Keep its
  // allocations on Adam's heap across user terminal closes.
  CTask *caller = Fs;
  Fs = adam_task;
  putWorld(guestTask() + OFF_tasks_hash_table, guestHashTable(), 8);
  isoRoutine("DocInit", 0, 0, 0, 0, 0, 0);
  // MakeAdam includes Adam/ADefine.HC once. Install those defaults in
  // the shared parent table, with Adam owning their heap storage. Later
  // DefinePrint calls can shadow them independently in each terminal.
  GTable **slot = taskTables + (taskHeap(Fs) - taskHeaps);
  GTable *privateTable = *slot;
  *slot = compiledSymbols();
  isoRoutine("LoadDocDefines", 0, 0, 0, 0, 0, 0);
  *slot = privateTable;
  Fs = caller;
  putWorld(world.sys_clip_doc, (U32)GDocNew(NULL, taskPtr(adam_task)), 8);
  putWorld(world.ac[0] + OFF_ac_hash_table, (U32)HashTableNew(16384, adam_task), 8);
  // ACInit.HC populates both the dictionary's word list and the word
  // hash table. The original Vocabulary app indexes these by num_words.
  if (fileIO("::/Adam/AutoComplete/ACWords.DATA", NULL)) {
    int savedFuel = fuel;
    fuel = 2000000;
    isoRoutine("ACDWordsLoad", 0, 0, 0, 0, 0, 0);
    fuel = savedFuel;
    world.acd[0][OFF_acd_has_words] = !!getWorld(world.acd[0] + OFF_acd_word_lst, 8);
  }
  world.acd[0][OFF_acd_has_defs] = !!fileIO("::/Adam/AutoComplete/ACDefs.DATA", NULL);
}
static const char *const sourceLinks[] = {
#include "sourcelinks.inc"
};
static const struct {
  const char *group, *line;
  U32 flags;
} sourceHelp[] = {
#include "syshelp.inc"
};
_Static_assert(ITEMS(sourceHelp)==ITEMS(nativeDecls), "symbol metadata alignment");
// Static procedure references are logical IDs in the new backend. Their
// metadata is allocated on demand with the V5.03 CHashFun layout.
static I64 symbolFor(I64 addr) {
  // Prompt procedures have task-owned records. Revalidate each handle
  // before exposing its symbol, since compiler slots can be reused.
  if ((U64)addr - CB_PACKED < ITEMS(guestExpressions)) {
    PackedSignature *sig = packedSignatures + (addr - CB_PACKED);
    return sig->record && pfLookup(sig->record) == sig ? sig->record : 0;
  }
  static U8 *symbols[ITEMS(nativeDecls)];
  if ((U64)addr - NATIVE_ID >= ITEMS(nativeDecls))
    return 0;
  int i = addr - NATIVE_ID;
  if (!tableSlot(i))
    return 0;
  if (!symbols[i]) {
    U8 *p = CAlloc(SYMBOL_SIZE, adam_task);
    if (!p)
      return 0;
    putWorld(p + SYMBOL_str, (U32)StrNew((U8 *)nativeDecls[i].name, adam_task), 8);
    putWorld(p + SYMBOL_src_link, (U32)StrNew((U8 *)sourceLinks[i], adam_task), 8);
    if (sourceHelp[i].group[0])
      putWorld(p + SYMBOL_idx, (U32)StrNew((U8 *)sourceHelp[i].group, adam_task), 8);
    putWorld(p + SYMBOL_type, SYMBOL_KIND | sourceHelp[i].flags, 4);
    putWorld(p + SYMBOL_exe_addr, addr, 8);
    symbols[i] = p;
  }
  return (U32)symbols[i];
}
#include "helphash.h"
// Cooperate with the peer terminal at a TaskWait or DeathWait boundary.
// Execute queued prompt lines under its globals, preserving the parent JIT.
static int pumpTerminal(I64 addr) {
  int worker=workerId(addr);
  if(worker>=0)return pumpWorker(worker);
  CTask *t = commandTarget(addr);
  if (!t || t == Fs)
    return 1;
  if (suspended(t))
    return 0;
  unsigned at = received;
  while (at != sent && pending[at % 32].target != t)
    at++;
  if (at == sent)
    return 1;
  if (pendingBlocked(&pending[at % 32]))return 0;
  PendingText job = pending[at % 32];
  while (at != received) {
    pending[at % 32] = pending[(at - 1) % 32];
    at--;
  }
  received++;
  if (job.code == 3) {
    drainJobs(t, 0);
  } else if (job.code) {
    submitProgram(t, job.command, 1);
    if (job.code == 2)
      closeTerminal(t);
  } else
    for (char *s = job.command; *s; s++) {
      if (*s == '\n') {
        char line[512];
        StrCpy(line, t->line);
        t->used = t->caret = t->line[0] = 0;
        if (*line)
          submitProgram(t, line, 1);
        if (!TaskValidate(t))
          return 1;
      } else if (*s != '\r' && t->used < 500) {
        t->line[t->used++] = *s;
        t->line[t->caret = t->used] = 0;
      }
    }
  return 0;
}
