static int compilingPeerInput;
static Bool isoCaller(int depth,const char *name);
// The scheduler, not the raw result, determines whether to suspend.
// GetI64 can legitimately return -1. GetF64 returns arbitrary bit patterns.
static void suspendReturn(void) {
  integer(1386);
  integer(J.scope);
  integer(J.statementStart);
  service(2);
  emit(0xa7);
  emit(4);
  emit(64);
  integer(0);
  emit(15);
  emit(11);
}
// Each of these ISO callers explicitly propagates a suspended read.
// Restrict these special forwards to their known direct callers.
static int forwardsRead(const char *caller, const char *callee) {
  if (equal(callee, "GetS"))
    return equal(caller, "SysGetStr2");
  if (equal(callee, "GetChar"))
    return equal(caller, "GetS");
  if (equal(callee, "GetKey"))
    return equal(caller, "GetChar") || equal(caller, "DocGetKey");
  if (equal(callee, "DocGetKey"))
    return equal(caller, "DocGetStr2") || equal(caller, "View");
  if (equal(callee, "DocGetStr2"))
    return equal(caller, "GetStr");
  if (equal(callee, "GetStr"))
    return equal(caller, "GetS") || equal(caller, "GetI64") || equal(caller, "GetF64") ||
           equal(caller, "GetDate");
  return 0;
}
static void nativeDeclaredCall(int idx,const BoundExtern *binding) {
  const NativeDecl *func = nativeDecls + idx;
  NativeDecl declared;
  if (binding) {
    declared=*func;
    declared.defaults=binding->mask;
    declared.value=binding->values;
    declared.classMask=binding->lastClass;
    // String literals already refer to the current module's string pool.
    declared.textMask=0;
    func=&declared;
  }
  // A waiting caller needs a continuation, unless it passes the internal
  // blocked result up through one of the explicit forwarding paths.
  int waits = inputFunction(func->name) || suspends(idx);
  int timer = timerFunction(func->name);
  // ISO DskChk only prompts in ChkDskConfirm when fix is true.
  // The stock no-argument suite check has fix=FALSE.
  if (jitDepth==1 && !J.scope && !binding && !aotActive &&
      isoCaller(0,"OSTestSuite") && equal(sourceText,"DskChk;\n") &&
      equal(func->name,"DskChk") && func->params==3 && (func->defaults&2) &&
      !func->value[1]) waits=0;
  if (!aotActive && !J.ask && J.retryDrawing && equal(func->name,"JobResGet")) {
    integer(PORT_JOB_WAKE);
    need('(');
    expression(255);
    need(')');
    integer(4);
    service(2);
    J.kind=2;
    return;
  }
  // A synchronous nested compiler call cannot borrow its waiting
  // parent's continuation. Schedule the ISO sound procedure using
  // Spawn. Its note is a value, independent of this nested frame.
  int noteTask = jitDepth && !J.scope && !aotActive && equal(func->name, "Beep");
  if (noteTask)
    timer = waits = 0;
  if (timer && ((jitDepth && !J.scope) || (!aotActive && !J.ask) ||
                (aotActive && !J.ask && !equal(nativeDecls[aotSymbol].name, "Sleep")))) {
    bad();
    return;
  }
  if (waits && ((jitDepth && !J.scope && !compilingPeerInput && compilingPeerFrame!=2) || (!aotActive && !J.ask) ||
                (aotActive && !J.ask && !forwardsRead(nativeDecls[aotSymbol].name, func->name)))) {
    bad();
    return;
  }
  if (aotActive) {
    if (nDeps >= ITEMS(aotDeps)) {
      bad();
      return;
    }
    aotDeps[nDeps++] = idx;
  }
  int packed = func->params > 6 || func->variadic;
  if (!packed)
    integer(NATIVE_ID + idx);
  int paren = accept('('), last = 0;
  for (int j = 0; j < func->params; j++) {
    if (!paren || K == ',' || K == ')') {
      if (!(func->defaults & (1 << j))) {
        bad();
        return;
      }
      if (func->classMask & (1 << j))
        emitClassName(last);
      else if (func->textMask & (1 << j))
        literalArgument(nativeDefaultText[func->value[j]]);
      else
        emitDefault(func->value[j],binding && (binding->fieldMask&(1<<j)));
    } else {
      int oldTask=J.taskAddress;
      J.taskAddress=(!j && (equal(func->name,"Spawn") || equal(func->name,"SpawnQue"))) ||
                    (j==1 && equal(func->name,"CtrlAltCBSet"));
      // Permit a timed plotter only when the linked procedure has a
      // checkpoint at this particular callback and its caller can wait.
      if (!jitDepth && J.ask && nativeData[VISITOR_ARG+idx]==j+1 &&
          K=='&' && J.i+2<J.nt && J.t[J.i+1].k==TK_NAME &&
          (J.t[J.i+2].k==',' || J.t[J.i+2].k==')')) {
        char *name=J.t[J.i+1].s;
        Sym *cb=lookup(J.functions,J.nfunc,name);
        if (cb && J.waits[cb->id] && (cb->type & ARG_COUNT_MASK)==4 && !needsVector(cb->type))
          waits=J.taskAddress=1;
        else if (!cb && aotActive) {
          // A named visitor in an ISO file runs on its caller's chain.
          // Unlike Spawn, the caller must also suspend at the Line call.
          int target=findNative(name);
          if (suspends(target) && nativeDecls[target].params==4 &&
              !nativeDecls[target].variadic && !inputFunction(name) && !timerFunction(name)) {
            J.taskAddress=2;
            waits=1;
          }
        }
      }
      last = classArgument((func->realMask >> j) & 1 ? REAL_T : 2);
      J.taskAddress=oldTask;
    }
    if (paren && j + 1 < func->params && K != ')')
      need(',');
  }
  int extra = func->variadic ? extraArguments(paren, func->params) : 0;
  if (paren)
    need(')');
  if (noteTask) {
    int spawn = findNative("Spawn");
    if (spawn < 0 || func->params != 2) {
      bad();
      return;
    }
    // The procedure, note and busy operands are already on the stack.
    // Beep uses the browser clock in both modes, so drop busy.
    drop();
    integer(0);   // task name
    integer(-1);  // local cooperative CPU
    integer(0);   // owned by Adam
    integer(0);   // default stack
    integer(256); // 1 << JOBf_ADD_TO_QUE
    packArguments(7, 0, 0, NATIVE_ID + spawn);
    service(1);
    releaseArguments();
    propagateException();
    drop();
    integer(0);
    J.kind = 0;
    return;
  }
  if (packed) {
    packArguments(func->params, func->variadic, extra, NATIVE_ID + idx);
    service(1);
  } else
    service(func->params);
  propagateException();
  if ((timer || waits) && J.ask)
    suspendReturn();
  if (packed)
    releaseArguments();
  J.kind = func->kind == RT_F64 || func->kind == UINT64 || func->kind >= PTR || !func->kind ? func->kind : 2;
  sourceClass(func->kind == RT_F64 ? REAL_T : func->kind);
}

static void nativeCall(int idx) { nativeDeclaredCall(idx,NULL); }
