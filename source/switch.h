static void insideStatement(void);
static void selection() {
  int labels[256], bodies[256], n = 0, other = -1, level = 0, outer = J.brk;
  // PrsStmt.HC KW_START/KW_END. Entries for the two boundaries are
  // real branch targets too. A break in the group reaches its postlude.
  int parent[256], finish[256], group = -1;
  U8 boundary[256] = {0};
  int square = accept('[');
  if (!square)
    need('(');
  if (J.ask || J.route) {
    // The selected case may have changed the selector before waiting.
    // Resume using the saved token, without evaluating the selector again.
    insideStatement();
    emit(69);
    emit(4);
    emit(64);
    J.expressionBlocks++;
  }
  expression(255);
  need(square ? ']' : ')');
  setlocal(125);
  if (J.ask || J.route) {
    J.expressionBlocks--;
    emit(11);
    J.recordCalls = 0;
  }
  need('{');
  while (!J.err && K) {
    if (!level && K == '}')
      break;
    // start/end only delimit a group when followed by a colon. They
    // can also be field names, e.g. offset(CSprite.start) in a case.
    int label = J.i + 1 < J.nt && J.t[J.i + 1].k == ':';
    int opening = label && is("start"), closing = label && is("end");
    if (!level && (is("case") || is("default") || opening || closing)) {
      if (n == ITEMS(labels)) {
        bad();
        return;
      }
      if (closing) {
        if (group < 0) {
          bad();
          return;
        }
        finish[group] = n;
        group = parent[group];
      }
      parent[n] = group;
      if (opening)
        group = n;
      if (opening || closing)
        boundary[n] = opening ? 1 : 2;
      if (is("default")) {
        if (other >= 0)
          bad();
        other = n;
      }
      labels[n] = ++J.i;
      if (boundary[n] && K != ':') {
        bad();
        return;
      }
      while (K && K != ':' && K != '}')
        J.i++;
      need(':');
      bodies[n++] = J.i;
      continue;
    }
    if (K == '{')
      level++;
    if (K == '}')
      level--;
    J.i++;
  }
  if (group != -1) {
    bad();
    return;
  }
  int end = J.i;
  need('}');
  for (int j = 0; j <= n; j++) {
    emit(2);
    emit(64);
  }
  J.labelDepth += n + 1;
  if (J.cont)
    J.cont += n + 1;
  if (J.ask || J.route) {
    for (int j = n - 1; j >= 0; j--) {
      local(122);
      integer(tokenPC(bodies[j]));
      emit(89); // i64.ge_s
      branch(13, j);
    }
  }
  I64 nextCase = 0;
  for (int scan = 0; scan <= n && !J.err; scan++) {
    int j = scan < n ? scan : other;
    if (j < 0 || boundary[j] || (scan < n && j == other))
      continue;
    if (j != other) {
      J.i = labels[j];
      local(125);
      if (K == ':')
        integer(nextCase++);
      else {
        if (K == TK_I64)
          nextCase = (U64)TOK.v + 1;
        expression(255);
      }
      if (accept(TK_RANGE)) {
        emit(89);
        local(125);
        if (K == TK_I64)
          nextCase = (U64)TOK.v + 1;
        expression(255);
        emit(87);
        emit(0x71);
      } else
        emit(81);
      need(':');
    }
    if (parent[j] < 0) {
      branch(j == other ? 12 : 13, j);
      continue;
    }
    // Direct dispatch runs the active group prefixes from outermost to
    // innermost. Fallthrough reaches the same source at its start marker.
    if (j != other) {
      emit(4);
      emit(64);
      labelDepth(1);
    }
    int chain[256], depth = 0;
    for (int k = parent[j]; k >= 0; k = parent[k])
      chain[depth++] = k;
    while (depth > 0 && !J.err) {
      int k = chain[--depth];
      J.i = bodies[k];
      J.brk = finish[k] + 1 + (j != other);
      statements(labels[k + 1] - 1);
      if (J.i != labels[k + 1] - 1)
        bad();
    }
    branch(12, j + (j != other));
    if (j != other) {
      labelDepth(-1);
      emit(11);
    }
  }
  J.labelDepth -= n + 1;
  if (J.cont)
    J.cont -= n + 1;
  if (other < 0)
    branch(12, n);
  for (int j = 0; j < n && !J.err; j++) {
    emit(11);
    int g = boundary[j] == 1 ? j : parent[j];
    J.brk = g < 0 ? n - j : finish[g] - j;
    if (J.cont)
      J.cont += n - j;
    J.i = bodies[j];
    int until = j + 1 < n ? labels[j + 1] - 1 : end;
    J.labelDepth += n - j;
    statements(until);
    J.labelDepth -= n - j;
    if (J.cont)
      J.cont -= n - j;
    if (J.i != until)
      bad();
  }
  emit(11);
  J.brk = outer;
  J.i = end + 1;
}
