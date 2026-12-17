// A browser event can carry a Unicode character independent of its
// US physical position. Preserve it for unmodified 8-bit text input.
static int browserCharacter = -1, inShortcut, hookCalled;
// A numeric JIT address belongs to its particular command. A function
// declared at the prompt also has a retained name. Resolve it again in
// that terminal when the shortcut fires, after KbdHndlr has returned.
typedef struct {
  CTask *owner;
  U64 serial, address;
  char name[48];
} PromptHook;
static PromptHook promptHooks[26];
static char keyCommand[80];
// A keyboard callback can itself suspend in a HolyC menu. Keep the user's
// half-typed line and answer out of the modal display, then restore both.
static struct {
  CTask *owner;
  int used, caret, chosen, type;
  I64 answer;
  char line[512];
} shortcutInput;
static int resumeShortcut(void) {
  if (!shortcutInput.owner || Fs != shortcutInput.owner)
    return 0;
  Fs->used = shortcutInput.used;
  Fs->caret = shortcutInput.caret;
  StrCpy(Fs->line, shortcutInput.line);
  Fs->answer = shortcutInput.answer;
  Fs->answer_type = shortcutInput.type;
  shortcutInput.owner = NULL;
  if (shortcutInput.chosen)
    insert(shortcutInput.chosen);
  return 1;
}
static void deferKey(char *name, I64 sc) {
  StrCpy(keyCommand, name);
  char *arg = keyCommand + StrLen(keyCommand);
  StrCpy(arg, "(0x");
  digits(arg + 3, sc, 16, 16);
  StrCpy(arg + 19, ");");
}

static I64 rememberHook(int letter, I64 addr) {
  // Validate first. A guest catch handler can continue to use the old
  // shortcut after a failed replacement, including a named prompt hook.
  PromptHook replacement = {0};
  if (!addr || (U64)addr - NATIVE_ID < ITEMS(nativeDecls)) {
    if (addr) {
      int index = addr - NATIVE_ID;
      const NativeDecl *d = nativeDecls + index;
      if (!tableSlot(index) || d->params != 1 || d->variadic)
        return 0;
    }
    promptHooks[letter] = replacement;
    return addr;
  }
  if (Fs < tasks + 2 || Fs >= tasks + 2 + MAX_USERS || activeWorker || J.included || jitDepth)
    return 0;
  if (addr > 0 && addr <= J.nfunc) {
    Sym *f = &J.functions[addr - 1];
    if ((f->type & (ARG_COUNT_MASK | ARG_VARIADIC)) != 1)
      return 0;
    StrCpy(replacement.name, f->name);
  } else if ((U64)addr - CB_PACKED < ITEMS(guestExpressions)) {
    PackedSignature *sig = packedSignatures + (addr - CB_PACKED);
    if (sig->argc != 1 || pfLookup(sig->record) != sig)
      return 0;
  } else
    return 0;
  replacement.owner = Fs;
  replacement.serial = Fs->task_num;
  replacement.address = addr;
  promptHooks[letter] = replacement;
  return addr;
}

static I64 keyService(I64 id, I64 a, I64 b) {
  if (id == PORT_KEY_CHAR) {
    if (question == -1 && (a & 256))
      return -1;
    return browserCharacter >= 0 && browserCharacter < 256 && !(a & 0x600) ? browserCharacter
                                                                           : b;
  }
  if (a == 52) {
    if (b >= 31 && b < 256 && b != 127) {
      if (shortcutInput.owner == Fs)
        shortcutInput.chosen = b;
      else if (Fs == sys_focus_task)
        insert(b);
    }
    return 0;
  }
  if (a >= 26 && a < 52)
    return rememberHook(a - 26, b);
  // A registered native ID must name a valid AOT slot. Do not reuse a
  // JIT table index from a different or already retired command module.
  if (!inShortcut || (U64)a >= 26)
    return 0;
  U8 *table = checked(getWorld(world.keydev[0] + OFF_keydev_fp_ctrl_alt_cbs, 8), 26 * 8, 0);
  if (!table)
    return 0;
  I64 addr = getWorld(table + a * 8, 8);
  PromptHook *h = promptHooks + a;
  if (addr && h->address == addr && h->owner == Fs && h->serial == Fs->task_num) {
    if (*h->name) {
      deferKey(h->name, b);
    } else {
      PackedSignature *sig = packedSignatures + (addr - CB_PACKED);
      if (pfLookup(sig->record) != sig)
        return 0;
      svc(CB_CALL + addr, b, 0, 0, 0, 0, 0);
    }
    hookCalled = 1;
    return 1;
  }
  if ((U64)addr - NATIVE_ID >= ITEMS(nativeDecls) || !tableSlot(addr - NATIVE_ID))
    return 0;
  if (suspends(addr - NATIVE_ID)) {
    const NativeDecl *d = nativeDecls + (addr - NATIVE_ID);
    if (d->params != 1 || d->variadic || StrLen(d->name) > 47)
      return 0;
    deferKey((char *)d->name, b);
    hookCalled = 1;
    return 1;
  }
  keyHook = addr;
  hookCalled = 1;
  svc(addr, b, 0, 0, 0, 0, 0);
  keyHook = 0;
  return 1;
}
API int shortcut(int letter, int shift) {
  if(playExternal())return (letter=='C'||letter=='X') && tourCancel();
  if (!started || question || editing || anim || inShortcut || letter < 'A' || letter > 'Z')
    return 0;
  // Leave unregistered chords to the browser without queuing a scan code.
  U8 *dev = world.keydev[0];
  int slot = letter - 'A';
  U8 *bindings = checked(getWorld(dev + OFF_keydev_fp_ctrl_alt_cbs, 8), 26 * 8, 0);
  U8 *labels = checked(getWorld(dev + (shift ? OFF_keydev_ctrl_alt_shift_descs
                                             : OFF_keydev_ctrl_alt_no_shift_descs),
                                8),
                       26 * 8, 0);
  if (!bindings || !labels || !getWorld(bindings + slot * 8, 8) ||
      !getWorld(labels + slot * 8, 8))
    return 0;
  Fs = sys_focus_task;
  fuel = 2000000;
  memoryFault = trap = exceptionPending = 0;
  syncWorld();
  I64 sc = isoRoutine("Char2ScanCode", letter + 32, 0, 0, 0, 0, 0);
  if (!sc)
    return 0;
  keyCommand[0] = 0;
  hookCalled = 0;
  inShortcut = 1;
  keyboardSample(sc | 0xc00 | (shift ? 0x200 : 0));
  inShortcut = 0;
  if (!hookCalled || memoryFault || exceptionPending)
    return 0;
  if (keyCommand[0]) {
    shortcutInput.owner = Fs;
    shortcutInput.answer = Fs->answer;
    shortcutInput.type = Fs->answer_type;
    shortcutInput.used = Fs->used;
    shortcutInput.caret = Fs->caret;
    shortcutInput.chosen = 0;
    StrCpy(shortcutInput.line, Fs->line);
    Fs->used = Fs->caret = Fs->line[0] = 0;
    Fs->started = now();
    executeSource(keyCommand, 0);
    if (!question)
      resumeShortcut();
  }
  U32 pendingFlags = getWorld(world.sys_ctrl_alt_flags, 4);
  putWorld(world.sys_ctrl_alt_flags,
           pendingFlags & ~((1 << GUEST_CTRL_ALT_TAB) | (1 << GUEST_CTRL_ALT_X) |
                            (1 << GUEST_CTRL_ALT_C)),
           4);
  if (pendingFlags & (1 << GUEST_CTRL_ALT_TAB)) {
    isoRoutine("TaskFocusNext", 0, 0, 0, 0, 0, 0);
    Fs = sys_focus_task;
  }
  if (pendingFlags & (1 << GUEST_CTRL_ALT_X)) {
    if (closeTerminal(Fs) && received!=sent) deliverMessages();
  }
  if (pendingFlags & (1 << GUEST_CTRL_ALT_C)) {
    Fs->line[0] = 0;
    Fs->used = Fs->caret = 0;
  }
  updateAC();
  invalidate();
  return 1;
}
