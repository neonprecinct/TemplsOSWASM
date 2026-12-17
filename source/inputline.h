// The foreground call owns a temporary guest document. Input, editing
// and line extraction are performed by the ISO DolDoc code. Only this
// document reference and its displayed extent must survive a yield.
static GDoc *lineDoc;
static int lineOffset, editCount;
static I64 rawIndex;
static void discardLine(void) {
  rawIndex = 0;
  memset(world.raw_input, 0, sizeof world.raw_input);
  if (lineDoc) {
    GDocDel(lineDoc);
    lineDoc = NULL;
  }
}
static I64 editLine(I64 op) {
  CDoc *terminal = Fs->put_doc;
  // Signal suspension here, before unwinding through typed HolyC
  // returns. A Bool result, for example, cannot carry the -1 sentinel.
  if (op == 5 || op == 6) {
    question = op == 5 ? -1 : -2;
    return 0;
  }
  if (op < 0) {
    rawIndex = -1 - op;
    return 0;
  }
  if (op == 11) return (U32)world.raw_input;
  if (op == 7) {
    I64 index = rawIndex;
    rawIndex = 0;
    return index;
  }
  if (op == 8 && !guestSilent() && terminal->n) {
    terminal->n--;
    return 0;
  }
  if (op == 9 || op == 10) {
    // PopUpGetStr2 prints its header and scans a multiline guest document.
    // Keep that input visible above a persistent graphics window.
    if (op == 9) {
      J.modalOwner = taskPtr(Fs);
      J.modalStart = terminal->n + 1;
    } else if (J.modalOwner == taskPtr(Fs) && J.modalStart) {
      if (J.modalStart <= terminal->n + 1) terminal->n = J.modalStart - 1;
      J.modalStart = J.modalOwner = 0;
    }
    return 0;
  }
  if (op == 4)
    return jitDepth + 1 >= COMPILER_LEVELS || jitFrames[jitDepth + 1].err;
  if (op == 1 && !lineDoc) {
    lineDoc = GDocNew(NULL, (U32)guestTask());
    editCount = 0;
    lineOffset = terminal->n;
    if (lineDoc)
      lineDoc->flags |= DOCF_PLAIN_TEXT;
  } else if (op == 2 && lineDoc && !guestSilent()) {
    // Even a line consisting entirely of expanded tabs must fit
    // within one half-history. Navigation and deletion can shrink it.
    if (++editCount >= DOC_SIZE / 8 || !dgCheck((U32)lineDoc, 0)) {
      memoryFault = 1;
      return 0;
    }
    terminal->n = lineOffset;
    GDocDump(lineDoc);
    // RawPutChar compacts the history in half-buffer increments.
    if (terminal->n < lineOffset)
      lineOffset = lineOffset >= DOC_SIZE / 2 ? lineOffset - DOC_SIZE / 2 : 0;
  } else if (op == 3 && lineDoc) {
    discardLine();
    if (!guestSilent())
      RawPutChar(10);
  }
  return (U32)lineDoc;
}
