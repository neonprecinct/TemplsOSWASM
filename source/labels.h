// Source-level goto. Each statement list containing labels becomes a small
// Wasm loop with one br_table and nested blocks. A transfer selects its target
// block and branches to the loop header. Fallthrough follows ordinary Wasm
// control flow. Lists without labels never emit a dispatcher. Local 125 can be
// shared with switch selectors because it is only live across a single branch.
static void labelDepth(int delta) {
  J.labelDepth += delta;
  if (J.brk)
    J.brk += delta;
  if (J.cont)
    J.cont += delta;
}
// HolyC permits a goto to enter a loop body, a switch arm or the opposite
// arm of an if. These transfers cannot be direct Wasm branches. For such
// routines, reuse the statement offsets that already select the exact
// lexical path on input resume. Keep direct labels for simple outer jumps.
static int cutLabel(int j) {
  if (j <= 0 || j + 1 >= J.nt || J.t[j].k != TK_NAME || J.t[j + 1].k != ':')
    return 0;
  int prev = J.t[j - 1].k;
  return prev == '{' || prev == '}' || prev == ';' || prev == ':';
}
static void beginRoutes(void) {
  if (J.suspend || K != '{')
    return;
  int depth = 0, routes = 0, jumps = 0, end = J.i;
  for (; end < J.nt; end++) {
    int k = J.t[end].k;
    if (k == '{') depth++;
    if (k == '}' && !--depth) break;
    if (k == TK_NAME && equal(J.t[end].s, "goto"))
      jumps = 1;
    if (depth > 1 && cutLabel(end))
      routes = 1;
  }
  if (!jumps || (!routes && !J.ask))
    return;
  J.route = 1;
  for (int j = J.i; j < end && !J.err; j++) {
    if (!cutLabel(j)) continue;
    char *name = J.t[j].s;
    if (equal(name, "default")) continue;
    if (equal(name, "start") || equal(name, "end")) {
      int target = 0;
      for (int k = J.i; k < end; k++)
        if (J.t[k].k == TK_NAME && equal(J.t[k].s, "goto") &&
            equal(J.t[k + 1].s, name))
          target = 1;
      if (!target) continue;
    }
    for (int k = 0; k < J.labelCount; k++)
      if (equal(name, J.t[J.labels[k].token].s))
        bad();
    if (J.labelCount == ITEMS(J.labels)) {
      bad();
      return;
    }
    J.labels[J.labelCount].depth = J.labels[J.labelCount].index = 0;
    J.labels[J.labelCount++].token = j;
  }
  if (!J.ask) {
    integer(-1);
    setlocal(122);
  }
  emit(3);
  emit(64);
  labelDepth(1);
  guard();
}
static void endRoutes(void) {
  if (!J.route) return;
  emit(11);
  labelDepth(-1);
  for (int j = 0; j < J.labelCount; j++)
    if (J.labels[j].index && !J.labels[j].depth)
      bad();
  J.labelCount = J.route = 0;
}
static void routedStatements(int end) {
  while (!J.err && J.i < end && K && K != '}') {
    if (!cutLabel(J.i)) {
      statement();
      continue;
    }
    if (J.catching) {
      bad();
      return;
    }
    for (int j = 0; j < J.labelCount; j++)
      if (J.labels[j].token == J.i)
        J.labels[j].depth = J.labelDepth;
    // A resumed statement may still be farther down the same arm.
    // Only the exact jump destination consumes the cursor.
    local(122);
    integer(J.i);
    emit(81);
    emit(4);
    emit(64);
    integer(-1);
    setlocal(122);
    emit(11);
    J.i += 2;
  }
}
static void goToLabel() {
  if (K != TK_NAME) {
    bad();
    return;
  }
  for (int j = J.labelCount - 1; j >= 0; j--) {
    if (equal(TOK.s, J.t[J.labels[j].token].s)) {
      J.i++;
      need(';');
      if (J.route) {
        if (J.catching) {
          bad();
          return;
        }
        J.labels[j].index = 1;
        integer(J.labels[j].token);
        setlocal(122);
        branch(12, J.labelDepth - 1);
        return;
      }
      integer(J.labels[j].index);
      setlocal(125);
      leaveHandlers(J.labels[j].depth);
      branch(12, J.labelDepth - J.labels[j].depth - 1);
      return;
    }
  }
  // Reject transfers into another lexical scope or an unknown label.
  bad();
}
static void statements(int end) {
  if (J.route) {
    routedStatements(end);
    return;
  }
  int base = J.labelCount, level = 0;
  for (int j = J.i; j < end && !J.err; j++) {
    if (J.t[j].k == '}') {
      if (!level)
        break;
      level--;
    } else if (J.t[j].k == '{')
      level++;
    else if (!level && J.t[j].k == TK_NAME && J.t[j + 1].k == ':') {
      if (J.ask || J.suspend || !J.scope || J.labelCount >= ITEMS(J.labels)) {
        bad();
        return;
      }
      for (int i = 0; i < J.labelCount; i++)
        if (equal(J.t[j].s, J.t[J.labels[i].token].s)) {
          bad();
          return;
        }
      J.labels[J.labelCount].token = j;
      J.labels[J.labelCount].depth = J.labelDepth;
      J.labels[J.labelCount].index = J.labelCount - base + 1;
      J.labelCount++;
    }
  }
  int count = J.labelCount - base, next = base;
  if (count) {
    integer(0);
    setlocal(125);
    emit(3); // loop
    emit(64);
    guard();
    for (int i = 0; i <= count; i++) {
      emit(2);
      emit(64);
    }
    local(125);
    emit(0xa7); // i32.wrap_i64
    emit(0x0e); // br_table
    emit(count + 1);
    for (int i = 0; i <= count; i++)
      emit(i);
    emit(0);
    emit(11);
    labelDepth(count + 1);
  }
  while (!J.err && J.i < end && K && K != '}') {
    if (next < J.labelCount && J.i == J.labels[next].token) {
      emit(11);
      labelDepth(-1);
      J.i += 2;
      next++;
    } else
      statement();
  }
  if (count) {
    if (next != J.labelCount)
      bad();
    emit(11);
    labelDepth(-1);
    J.labelCount = base;
  }
}
static void block() {
  need('{');
  statements(J.nt);
  need('}');
}
