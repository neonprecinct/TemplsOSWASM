// A finite for loop with one terminal frame yield followed by PressAKey.
// The existing Wasm procedure prologue runs only on the first invocation.
// On re-entry, frame variables remain live, as in the ScanChar loop path.
// 0 = initialize, 1 = complete the increment, 2 = resume after PressAKey.
enum { GX_FRAME_SLEEP = 629, GX_FRAME_READY = 630, GX_DRAW_TASK = 1430 };
// Refresh or Sleep in the middle of a frame must suspend before clearing
// that frame. On re-entry execute its suffix once, then retest the loop.
// The existing browser boundary reports PutExcept-style failures. Other
// catch bodies and nested suspension still require a general unwinder.
static int graphicsRefreshLoop() {
  if (!J.included || !J.suspend || !J.prologue || J.ask || J.brk || J.keywait)
    return 0;
  int p = J.i, guarded = 0;
  if (is("try") && p + 1 < J.nt && J.t[p + 1].k == '{') {
    p += 2;
    guarded = 1;
  }
  if (p + 1 >= J.nt || !equal(J.t[p].s, "while") || J.t[p + 1].k != '(')
    return 0;
  int test = p + 2, depth = 1, frame = -1;
  p = test;
  while (p < J.nt && depth) {
    if (J.t[p].k == '(')
      depth++;
    if (J.t[p++].k == ')')
      depth--;
  }
  if (p >= J.nt || J.t[p++].k != '{')
    return 0;
  int start = p, after = 0, delay = 0;
  depth = 1;
  while (p < J.nt && depth) {
    if (J.t[p].k == '{')
      depth++;
    if (J.t[p].k == '}')
      depth--;
    if (J.t[p].k == TK_NAME) {
      char *s = J.t[p].s;
      if (equal(s, "Yield") || equal(s, "break") || equal(s, "continue"))
        return 0;
      if (equal(s, "Refresh") || equal(s, "Sleep")) {
        if (depth != 1 || frame >= 0)
          return 0;
        frame = p;
        delay = equal(s, "Sleep");
        after = p + 1;
        if (after < J.nt && J.t[after].k == '(') {
          int nesting = 1;
          after++;
          while (after < J.nt && nesting) {
            if (J.t[after].k == '(')
              nesting++;
            if (J.t[after++].k == ')')
              nesting--;
          }
        }
        if (after >= J.nt || J.t[after].k != ';')
          return 0;
        after++;
      }
    }
    p++;
  }
  if (frame < 0 || depth || (!guarded && !delay && after + 1 == p))
    return 0;
  int end = p - 1;
  if (guarded) {
    if (p + 3 >= J.nt || J.t[p].k != '}' || !equal(J.t[p + 1].s, "catch") ||
        !equal(J.t[p + 2].s, "PutExcept") || J.t[p + 3].k != ';')
      return 0;
    p += 4;
  }
  // Existing prologue opened if (first frame). Its else branch resumes.
  emit(5);
  integer(GX_FRAME_READY);
  service(0);
  emit(80);
  emit(4);
  emit(64);
  integer(0);
  emit(15);
  emit(11);
  J.prologue = 0;
  J.i = after;
  while (!J.err && J.i < end)
    statement();
  if (J.i != end)
    bad();
  emit(11);
  guard();
  J.i = test;
  expression(255);
  need(')');
  need('{');
  if (J.i != start)
    bad();
  condition();
  while (!J.err && J.i < frame)
    statement();
  if (J.i != frame)
    bad();
  integer(GX_FRAME_SLEEP);
  if (delay) {
    J.i++;
    if (arguments() != 1)
      bad();
    need(';');
  } else
    integer(33);
  service(1);
  emit(15);
  emit(11);
  J.i = p;
  return 1;
}

static int graphicsFrameLoop(void) {
  if (graphicsRefreshLoop())
    return 1;
  if (!J.suspend || !J.keywait || !J.prologue || J.ask || J.brk || !is("for"))
    return 0;
  int level = 0, p = J.i + 1;
  if (p >= J.nt || J.t[p].k != '(')
    return 0;
  do {
    if (J.t[p].k == '(')
      level++;
    if (J.t[p++].k == ')')
      level--;
  } while (p < J.nt && level);
  if (p >= J.nt || J.t[p++].k != '{')
    return 0;
  int leadingRefresh = p + 1 < J.nt && J.t[p].k == TK_NAME && equal(J.t[p].s, "Refresh") &&
                       J.t[p + 1].k == ';';
  if (leadingRefresh)
    p += 2;
  int frame = -1;
  for (; p < J.nt && J.t[p].k != '}'; p++) {
    if (J.t[p].k == '{')
      return 0;
    if (J.t[p].k == TK_NAME && (equal(J.t[p].s, "Sleep") || equal(J.t[p].s, "Yield") ||
                                equal(J.t[p].s, "Refresh"))) {
      frame = p;
      break;
    }
  }
  if (frame < 0)
    return 0;
  J.i++;
  need('(');
  if (K != ';') {
    expression(255);
    drop();
  }
  need(';');
  int test = J.i;
  while (K && K != ';')
    J.i++;
  need(';');
  // The else arm belongs to the procedure's existing initialization guard.
  emit(5);
  // paint(steps) consumes the elapsed milliseconds from the browser clock.
  // Leave the induction variable untouched while Sleep still has ticks left.
  integer(GX_FRAME_READY);
  service(0);
  emit(80);
  emit(4);
  emit(64);
  integer(0);
  emit(15);
  emit(11);
  integer(CONTINUE_FRAME);
  service(0);
  integer(1);
  emit(81);
  emit(4);
  emit(64);
  if (K != ')') {
    expression(255);
    drop();
  }
  need(')');
  emit(11);
  emit(11);
  integer(CONTINUE_FRAME);
  service(0);
  integer(2);
  emit(82);
  emit(4);
  emit(64);
  guard();
  need('{');
  if (leadingRefresh)
    J.i += 2;
  int bodyStart = J.i;
  // Resume after an early key at the cleanup following the loop.
  integer(SCAN);
  service(0);
  emit(80);
  emit(4);
  emit(126);
  J.i = test;
  if (K != ';')
    expression(255);
  else
    integer(1);
  need(';');
  emit(5);
  integer(0);
  emit(11);
  condition();
  J.i = bodyStart;
  while (!J.err && J.i < frame)
    statement();
  if (J.i != frame) {
    bad();
    return 1;
  }
  int delayed = is("Sleep");
  J.i++;
  integer(delayed ? GX_FRAME_SLEEP : SUSPEND);
  int args = arguments();
  if (delayed && leadingRefresh && args == 1) {
    integer(33);
    args++;
  }

  need(';');
  need('}');
  service(args);
  emit(15);
  emit(11);
  // PressAKey closes the outer guard. Procedures with additional yields
  // between this loop and that point are rejected by statement().
  return 1;
}

// In HolyC a standalone quoted character constant prints each packed byte.
// Keep character values in subexpressions as integers.
static int graphicsCharStatement(void) {
  if (K != TK_I64 || J.i + 1 >= J.nt || J.t[J.i + 1].k != ';' ||
      (unsigned)TOK.start >= J.sourceEnd || J.source[TOK.start] != '\'')
    return 0;
  U64 packed = TOK.v;
  J.i += 2;
  while (packed) {
    integer(PRINTCHAR);
    integer(packed & 255);
    service(1);
    drop();
    packed >>= 8;
  }
  return 1;
}

// A top-level script has no procedure declaration to own the frame guard.
// Detect the same finite animation shape while skipping function bodies.
static void graphicsTopLevel(void) {
  if (!J.included)
    return;
  // A reader of the compositor's flat cell arrays walks the desktop
  // stride, including after a resize. Its output window may be smaller.
  // Inspect the full source before selecting the local text layout.
  int desktopGrid=0;
  for (int i=2;i<J.nt;i++) {
    if (J.t[i-2].k==TK_NAME && equal(J.t[i-2].s,"gr") &&
        J.t[i-1].k=='.' && J.t[i].k==TK_NAME &&
        (equal(J.t[i].s,"win_z_buf") || equal(J.t[i].s,"text_base"))) {
      desktopGrid=1;
      break;
    }
  }
  int depth = 0, seenLoop = 0, yield = 0;
  for (int p = 0; p < J.nt; p++) {
    if (J.t[p].k == '{')
      depth++;
    if (J.t[p].k == '}')
      depth--;
    if (J.t[p].k != TK_NAME)
      continue;
    // A graphics include can compute its scenery in Init, before assigning
    // Fs->draw_it or taking a screen alias. Seed its text dimensions from
    // the same local surface used by the callback. A declared TEXT_ROWS
    // or TEXT_COLS array still pins both dimensions in extentExpr.
    if (!desktopGrid && equal(J.t[p].s, "Fs") && p + 4 < J.nt && J.t[p+1].k == TK_ARROW &&
        J.t[p+2].k == TK_NAME && equal(J.t[p+2].s, "draw_it") &&
        J.t[p+3].k == '=' && J.t[p+4].k == '&' && !J.layerCols && !J.layerRows) {
      J.layerCols = demo.width / FONT_WIDTH;
      J.layerRows = demo.height / FONT_HEIGHT;
    }
    if (depth == 0 && equal(J.t[p].s, "for"))
      seenLoop = 1;
    if (seenLoop && depth == 1 && (equal(J.t[p].s, "Sleep") || equal(J.t[p].s, "Refresh")))
      yield = 1;
    if (!depth && yield && equal(J.t[p].s, "PressAKey")) {
      J.suspend = J.keywait = J.prologue = 1;
      integer(CONTINUE_FRAME);
      service(0);
      emit(80);
      emit(4);
      emit(64);
      return;
    }
  }
}

// Directly consecutive PressAKey sections share the existing frame-local store.
// Emit a continuation for each subsequent section, preserving the token offset
// at which evaluation suspended. The last section falls through to cleanup.
enum { GX_WAIT_KEY = 650, GX_WAIT_PC = 651 };
static void graphicsWaitKey(void) {
  if (accept('('))
    need(')');
  need(';');
  if (!J.suspend || !J.prologue || J.brk) {
    bad();
    return;
  }
  int more = 0, depth = 0;
  for (int k = J.i; k < J.nt; k++) {
    if (J.t[k].k == '{')
      depth++;
    if (J.t[k].k == '}' && --depth < 0)
      break;
    if (!depth && J.t[k].k == TK_NAME && equal(J.t[k].s, "PressAKey")) {
      more = 1;
      break;
    }
  }
  integer(GX_WAIT_KEY);
  integer(J.i);
  service(1);
  emit(15);
  emit(11);
  if (more) {
    integer(GX_WAIT_PC);
    service(0);
    integer(J.i);
    emit(81);
    emit(4);
    emit(64);
  } else
    J.prologue = 0;
}

static int onlyDrawTarget(char *name, int start);
// A void drawing helper can itself guard a shared queue with LBts/Yield.
// WinMgr cannot wait while painting. On contention skip that layer for the
// frame only if every use is a direct call from a dedicated draw callback.
// Reject addresses, recursive calls, mixed callers and unrelated workers.
static int graphicsDrawHelper(char *name) {
  int depth = 0, body = -1, found = 0;
  for (int j = J.i; j < J.nt; ++j) {
    if (J.t[j].k == '{') {
      if (!depth) body = j;
      depth++;
    }
    if (J.t[j].k == '}' && --depth == 0) body = -1;
    if (J.t[j].k != TK_NAME || !equal(J.t[j].s, name)) continue;
    if (body <= J.i || j+1 >= J.nt || J.t[j+1].k != '(' ||
        J.t[j-1].k == '&' || J.t[body-1].k != ')') return 0;
    int k = body-1, parens = 1;
    while (k > J.i && parens) {
      k--;
      parens += (J.t[k].k == ')') - (J.t[k].k == '(');
    }
    k--; // enclosing procedure name
    if (k <= J.i || parens || J.t[k].k != TK_NAME ||
        J.t[k-1].k != TK_NAME || !equal(J.t[k-1].s,"U0") ||
        !onlyDrawTarget(J.t[k].s, body)) return 0;
    // A forward-declared caller may have non-drawing uses before its body.
    for (int i = 0; i < k; i++)
      if (J.t[i].k == TK_NAME && equal(J.t[i].s,J.t[k].s))
        return 0;
    found = 1;
  }
  return found;
}
