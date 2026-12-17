// Only available while the source loader installs the shared kernel.
// IDs refer to linked Wasm functions. No PC code or addresses are loaded.
static U8 *bootExports;
static U32 bootInstalled;
static I64 bootExport(I64 id, I64 name) {
  if (!bootExports || Fs != adam_task) return 0;
  if (!name) return (U32)bootExports;
  U32 i = id - NATIVE_ID;
  if (i >= ITEMS(nativeDecls) || !nativeDecls[i].core ||
      !tableSlot(i) || !equal(literal(name), nativeDecls[i].name)) return 0;
  I64 h = symbolFor(id);
  if (h) ++bootInstalled;
  return h;
}
// The parent table is shared across tasks as the compiled core is shared.
// A task's definitions and user procedures remain ahead of it in lookup order.
static GTable *compiledSymbols(void) {
  static GTable *shared;
  if (shared)
    return shared;
  shared = HashTableNew(2048, adam_task);
  if (!shared)
    return NULL;
  // Supply the export subset of the original KLoad record format,
  // with a final zero type. The names are reused for the full session.
  U32 count = 0, bytes = 1;
  for (int i = 0; i < ITEMS(nativeDecls); ++i) {
    if (!nativeDecls[i].core || !tableSlot(i)) continue;
    bytes += 6 + StrLen((char*)nativeDecls[i].name);
    ++count;
  }
  U8 *out = CAlloc(bytes, adam_task);
  if (!out) { memoryFault = 1; return NULL; }
  bootExports = out;
  for (int i = 0; i < ITEMS(nativeDecls); ++i) {
    if (!nativeDecls[i].core || !tableSlot(i)) continue;
    *out++ = 0x11; // IET_IMM32_EXPORT
    putWorld(out, NATIVE_ID + i, 4);
    out += 4;
    U32 n = 1 + StrLen((char*)nativeDecls[i].name);
    memcpy(out, nativeDecls[i].name, n);
    out += n;
  }
  CTask *caller = Fs;
  Fs = adam_task;
  GTable **slot = taskTables + (taskHeap(Fs) - taskHeaps);
  GTable *saved = *slot;
  U8 *field = guestTask() + OFF_tasks_hash_table;
  I64 prev = getWorld(field, 8);
  *slot = shared;
  putWorld(field, (U32)shared, 8);
  int limit = fuel;
  fuel = 32 * (count + 1);
  isoRoutine("LoadKernel", 0, 0, 0, 0, 0, 0);
  fuel = limit;
  putWorld(field, prev, 8);
  *slot = saved;
  Fs = caller;
  Free(bootExports);
  bootExports = NULL;
  if (bootInstalled != count) memoryFault = 1;
  return shared;
}
static I64 guestBodySize(I64 h) {
  if (!h)
    return getWorld(nativeData + MODULE_LENGTH, 4);
  U8 *p = checked(h, SYMBOL_SIZE, 0);
  if (!p || !(getWorld(p + SYMBOL_type, 4) & SYMBOL_KIND))
    return -1;
  U64 fn = getWorld(p + SYMBOL_exe_addr, 8);
  if (fn - NATIVE_ID < ITEMS(nativeDecls) && symbolFor(fn) == h)
    return getWorld(nativeData + MODULE_LENGTH + 4 * (fn - NATIVE_ID + 1), 4);
  if (fn <= 0xffffffffU) {
    I64 n = MSize((U8 *)(U32)fn);
    if (n >= 8 && getWorld((U8 *)(U32)fn, 8) == 0x000000016D736100ULL)
      return n;
  }
  return -1;
}
static I64 guestHelpLine(I64 h) {
  if ((U64)h > 0xffffffffU || MSize((U8 *)(U32)h) < SYMBOL_SIZE)
    return 0;
  U64 fn = getWorld((U8 *)(U32)h + SYMBOL_exe_addr, 8);
  if (fn - NATIVE_ID >= ITEMS(nativeDecls) || symbolFor(fn) != h)
    return 0;
  return (U32)StrNew((U8 *)sourceHelp[fn - NATIVE_ID].line, NULL);
}
