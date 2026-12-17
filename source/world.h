// These records live in linear memory with the packed offsets of the source
// classes. Never expose a host C structure as a HolyC object.
#include "world.inc"
enum { GLOBAL_SELF = 3000, GLOBAL_ADAM, GLOBAL_FOCUS, GLOBAL_WINMGR, GLOBAL_CPU, GLOBAL_START,
       GLOBAL_CPUS=GLOBAL_START+ITEMS(guestRecords), GLOBAL_COUNT };
static const U8 *screenGrid(int id) {
  if ((U32)(id - GLOBAL_START) >= ITEMS(guestRecords))
    return NULL;
  const U8 *grid = guestRecords[id - GLOBAL_START].grid;
  return grid[0] ? grid : NULL;
}
static int findGuestRecord(char *name) {
  if (aotActive) {
    const U32 *range = appRanges[nativeDecls[aotSymbol].scope];
    for (int i = range[0]; i < range[1]; i++)
      if ((!guestRecords[i].owner || guestRecords[i].owner == aotSymbol + 1) &&
          equal(name, guestRecords[i].name))
        return i;
  }
  // The startup RegExe runs in the caller's compiler environment.
  // Copy its scalar into the verified library without exporting all
  // of that application's globals or shadowing the live declaration.
  if (!aotActive && J.included && J.libraryUnits && match(name, "__reg_"))
    for (int i=0; i<ITEMS(appRegistry); ++i)
      if (equal(name, appRegistry[i].name) && loadedScope(appRegistry[i].scope))
        return appRegistry[i].id;
  if (!aotActive && J.libraryUnits)
    for (int k = ITEMS(libraries) - 1; k >= 0; --k)
      if (loadedStandalone(k)) {
        const U32 *range = appRanges[libraries[k].scope];
        for (int i = range[0]; i < range[1]; ++i)
          if (!guestRecords[i].owner && equal(name, guestRecords[i].name))
            return i;
      }
  for (int i = 0; i < CORE_RECORDS; i++)
    if (equal(name, guestRecords[i].name) &&
        (!guestRecords[i].file ||
         (aotActive && equal(nativeDecls[aotSymbol].file, guestRecords[i].file))))
      return i;
  return -1;
}
static int globalRef(char *name, int addr, int deref, int pre) {
  // Only storage backed by actual guest memory is exposed from dev.
  if (equal(name,"dev") && K=='.' && J.i+1<J.nt && J.t[J.i+1].k==TK_NAME) {
    char *member=J.t[J.i+1].s;
    if (equal(member,"mem32_head")) name="port_mem32_head";
    else if (equal(member,"pci_head")) name="port_pci_head";
    else if (equal(member,"mem64_ptr")) name="port_mem64_ptr";
    else if (equal(member,"uncached_alias")) name="port_uncached_alias";
    else return 0;
    J.i+=2;
  }
  int id = equal(name, "Fs")                ? GLOBAL_SELF
           : equal(name, "adam_task")       ? GLOBAL_ADAM
           : equal(name, "sys_focus_task")  ? GLOBAL_FOCUS
           : equal(name, "sys_winmgr_task") ? GLOBAL_WINMGR
                                            : 0;
  // Gs belongs to the task doing the work. cpu_structs is the array base.
  if (equal(name,"Gs")) id = GLOBAL_CPU;
  if (equal(name,"cpu_structs")) id = GLOBAL_CPUS;
  Sym value = {.type = (id == GLOBAL_CPU || id == GLOBAL_CPUS) ? nativeType("CCPU")+PTR : TASK_POINTER, .id = id};
  if (!id) {
    int i = findGuestRecord(name);
    if (i < 0)
      return 0;
    value.id = GLOBAL_START + i;
    value.type = guestRecords[i].type;
    value.count = guestRecords[i].count;
    value.shape = guestRecords[i].shape;
    value.boxed = !value.count && !nativeRecord(value.type);
  } else {
    if (accept('('))
      need(')');
    if (K == '=' || K == TK_INC || K == TK_DEC) {
      bad();
      return 1;
    }
  }
  reference(&value, addr, deref, pre);
  return 1;
}

static int textPan(int axis) {
  U8 *field = world.graphics_coords + (axis ? OFF_gr_pan_text_y : OFF_gr_pan_text_x);
  I64 n;
  memcpy(&n, field, sizeof n);
  if (n < -7 || n > 7) {
    n = n < 0 ? -7 : 7;
    memcpy(field, &n, sizeof n);
  }
  return n;
}

static int desktopTextPan(int axis) {
  // The foreground application pans its own grid within its drawing window.
  return J.drawOwner ? 0 : textPan(axis);
}
