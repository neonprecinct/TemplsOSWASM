// Run HolySpirit.HC's top-level initializer once after the terminal is ready.
static void initGodWords(void) {
  static Bool done;
  if (done)
    return;
  done = TRUE;
  int idx = findNative("GodInit");
  if (idx < 0)
    return;
  const NativeDecl *f = nativeDecls + idx;
  if (!(f->textMask & 1))
    return;
  U8 *mask = AStrNew((U8 *)nativeDefaultText[f->value[0]]);
  if (!mask)
    return;
  fuel = 2000000;
  isoRoutine("GodInit", (U32)mask, 0, 0, 0, 0, 0);
  Free(mask);
}
// DocPutKey's SC_F7 path. The browser event latches the page clock.
// GodWordStr lets the command line retain its editable text and caret.
static void godKey(Bool shift) {
  int target = findNative(shift ? "GodBiblePassage" : "GodWordStr");
  if (target < 0)
    return;
  I64 count = nativeDecls[target].value[0];
  fuel = 2000000;
  syncWorld();
  GFifo *fifo = fifoChecked(getWorld(world.god[0] + OFF_god_fifo, 8), 1);
  if (!fifo)
    return;
  FifoU8Flush(fifo);
  I64 sample = isoRoutine("KbdMsEvtTime", 0, 0, 0, 0, 0, 0);
  isoRoutine("GodBitsIns", GUEST_GOD_GOOD_BITS, sample >> GUEST_GOD_BAD_BITS, 0, 0, 0, 0);
  if (shift) {
    RawPutChar(10);
    isoRoutine("GodBiblePassage", count, 0, 0, 0, 0, 0);
    CmdLinePmt();
  } else {
    I64 p = isoRoutine("GodWordStr", count, 0, 0, 0, 0, 0);
    if (p) {
      char *word = literal(p);
      while (*word)
        insert((U8)*word++);
      insert(' ');
    }
  }
}
