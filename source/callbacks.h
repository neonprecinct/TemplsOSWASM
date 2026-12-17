// HolyC function pointer declarations have an 8-byte representation. Encode
// their calling convention in the symbol's type, keeping it intact across
// prompt compilations. Six i64 operands are always available at the boundary.
enum {
  CB_TYPE = 0x4000,
  // The six argument bits and result flags fit in the low twelve bits.
  // KGlbls declares trailing zero defaults on two public function pointers.
  // Keep that count with the type, including across terminal commands.
  CB_ZERO_STEP = 0x1000,
  CB_REAL = 0x0200,
  CB_VOID = 0x0400,
  CB_STRING = 0x0800,
  CB_ARGUMENT = 1300,
  CB_PACKED = 0x2000,
  // A timed document callback must never be invoked on a synchronous
  // service stack. Only the foreground mouse dispatcher resolves this tag.
  CB_DOC_WAIT = 0x3000,
  CB_DOC_NATIVE = 0x3100,
  CB_LOADED = 0x5000,
  CB_DOC_MORE = 0x2f00,
  CB_WAIT_MORE = 0x5700,
  CB_WAIT_PROC = 0x5800,
  CB_END_WAIT = 0x5900,
  CB_END_NATIVE = 0x6000,
  CB_BUILTIN = 0x8000,
  CB_CALL = 0x10000,
  CB_RESUMABLE_CALL = 0x20000
};
// Waiting callbacks are grouped into descending banks of 256. The
// first two retain the original document and procedure handle values.
_Static_assert(JIT_SLOTS%256==0 &&
               CB_DOC_MORE==CB_DOC_WAIT-256 && CB_WAIT_MORE==CB_WAIT_PROC-256 &&
               CB_PACKED+256<=CB_DOC_WAIT+256-JIT_SLOTS &&
               CB_DOC_WAIT+256<=CB_DOC_NATIVE &&
               CB_DOC_NATIVE+ITEMS(nativeDecls)<=CB_LOADED &&
               CB_LOADED+JIT_SLOTS<=CB_WAIT_PROC+256-JIT_SLOTS &&
               CB_WAIT_PROC+256<=CB_END_WAIT &&
               CB_END_WAIT+JIT_SLOTS<=CB_END_NATIVE,"local callback ID ranges");
static int waitHandle(int index,int base,int more) {
  if (index<256) return base+index;
  return more-((index-256)&~255)+(index&255);
}
static int waitIndex(U64 code,int base,int more) {
  if (code-base<256) return code-base;
  if (code>=base || code<base+256-JIT_SLOTS) return -1;
  return 256+(more-((int)code&~255))+(code&255);
}
static int callbackType(int t) { return t >= CB_TYPE && t < CB_TYPE + 7*CB_ZERO_STEP; }
static int defaultAddress(int type,I64 *value) {
  if (!callbackType(type) || aotActive || J.objectModule || K!=TK_NAME) return 0;
  Sym *s=lookup(J.functions,J.nfunc,TOK.s);
  if (!s || !J.length[s->id] || needsVector(s->type) ||
      (s->type & ARG_COUNT_MASK)!=(type & 7) || J.keyWaits[s->id]) return 0;
  for (int i=0;i<(type&7);i++)
    if (((type>>(i+3))&1)!=(J.paramType[s->id][i]==REAL_T)) return 0;
  *value=J.waits[s->id] ? waitHandle(s->id,CB_WAIT_PROC,CB_WAIT_MORE) : s->id;
  J.i++;
  return 1;
}
// A callback may arrive through another function's argument vector.
// Emit the normal continuation even when this formal has no default.
// Do not make the linked synchronous visitor ABI or saved objects wait.
static int suspendingFormal(int j) {
  if (!J.scope || aotActive || J.objectModule || jitDepth ||
      j+1>=J.nt || J.t[j+1].k!='(') return 0;
  int count=J.functions[J.scope-1].type & ARG_COUNT_MASK;
  for (int i=0;i<count && i<J.local;i++)
    if (callbackType(J.locals[i].type) && equal(J.locals[i].name,J.t[j].s)) {
      // Retain the ordinary synchronous path for graphs and visitors
      // with no timer-capable target of this signature in scope.
      int type=J.locals[i].type;
      for (int id=1;id<=J.nfunc;id++) {
        int proto=J.functions[id-1].type;
        if (J.waits[id] && !J.keyWaits[id] && !needsVector(proto) &&
            (proto&ARG_COUNT_MASK)==(type&7)) {
          int k=0;
          while (k<(type&7) && ((type>>(k+3))&1)==(J.paramType[id][k]==REAL_T)) k++;
          if (k==(type&7)) return 1;
        }
      }
    }
  return 0;
}
static int waitingDefault(char *name) {
  if (!J.scope || !J.defaultMask[J.scope]) return 0;
  for (int i=0;i<J.local && i<16;i++)
    if ((J.defaultMask[J.scope] & (1<<i)) && callbackType(J.locals[i].type) &&
        waitIndex(J.defaults[J.scope][i],CB_WAIT_PROC,CB_WAIT_MORE)>0 &&
        equal(J.locals[i].name,name)) return 1;
  return 0;
}
static int callbackResult(int type) {
  return type==REAL_T ? CB_REAL : type==1 ? CB_VOID : type==UINT8+PTR ? CB_STRING : 0;
}
static char *declarator(int *ty) {
  if (K != '(') {
    char *s = TOK.s;
    need(TK_NAME);
    return s;
  }
  need('(');
  need('*');
  // Each extra star indexes a table of typed callback addresses.
  int indirect=pointerType(0);
  char *name = TOK.s;
  need(TK_NAME);
  need(')');
  need('(');
  int n = 0, mask = 0, zeros = 0;
  if (K != ')')
    do {
      if (n >= 6 || J.err) {
        bad();
        return name;
      }
      int t = consumeType();
      if (t == REAL_T)
        mask |= 1 << n;
      if (K == TK_NAME)
        J.i++;
      if (accept('=')) {
        I64 value;
        int real;
        if (!numberExpr(255,&value,0,&real) || value || (real && t!=REAL_T)) {
          bad();
          return name;
        }
        zeros++;
      } else if (zeros) {
        bad();
        return name;
      }
      n++;
    } while (accept(','));
  need(')');
  *ty = indirect + CB_TYPE + n + (mask << 3) + callbackResult(*ty) + zeros*CB_ZERO_STEP;
  return name;
}
static int packedAddress(char *name);
// The two default DolDoc link callbacks can suspend in the editor or
// file action menu. The owning DocEd supplies the continuation.
static int editorCallback(int j) {
  if (j<5 || J.t[j-1].k!='&' || J.t[j-2].k!='=' ||
      J.t[j-3].k!=TK_NAME || J.t[j].k!=TK_NAME) return 0;
  return (equal(J.t[j-3].s,"left_click_link") && equal(J.t[j].s,"EdLeftClickLink")) ||
         (equal(J.t[j-3].s,"right_click_link") && equal(J.t[j].s,"TermRightClickLink"));
}
// A timed DolDoc left action runs on a separately resumed foreground
// command. Retain the linked identity without making it callable from
// a synchronous indirect call.
static int leftActionAddress(int j) {
  return aotActive && j>=4 && J.t[j-1].k=='&' && J.t[j-2].k=='=' &&
         J.t[j-3].k==TK_NAME && equal(J.t[j-3].s,"left_cb");
}
static int nativeDocAction(int idx) {
  if ((U32)idx>=ITEMS(nativeDecls)) return 0;
  const NativeDecl *f=nativeDecls+idx;
  return f->params==2 && !f->variadic && f->prototype && f->prototype[0]==2 &&
         f->prototype[1]==PTR+nativeType("CDoc") &&
         f->prototype[2]==PTR+nativeType("CDocEntry");
}
static int functionAddress(char *id) {
  // Fixed-arity procedures with more than six parameters use a private
  // vector ABI. Only CallInd knows how to build it from an address.
  int indirect=J.i>=4 && J.t[J.i-2].k=='&' && J.t[J.i-3].k=='(' &&
               J.t[J.i-4].k==TK_NAME && equal(J.t[J.i-4].s,"CallInd");
  if (!aotActive) {
    Sym *s = lookup(J.functions, J.nfunc, id);
    if (s) {
      if (needsVector(s->type) && (!indirect || (s->type&ARG_VARIADIC))) return 0;
      // Keep local calls local. Only address expressions in authenticated
      // installers can point at the permanent linked ISO implementation.
      if (J.i && J.t[J.i-1].literalLen<=-DOC_INSTALLER) {
        for (int k=0;k<ITEMS(startupHooks);k++)
          if (equal(id,startupHooks[k].name) &&
              J.t[J.i-1].literalLen==-startupHooks[k].installer) {
            // A private callback can have the same name in another
            // account. Bind the declaration of the verified unit only,
            // without exporting its private functions at the prompt.
            const char *file=startupHooks[k].file;
            int idx=file ? -1 : findNative(id);
            if (file)
              for(int j=0;j<ITEMS(nativeDecls);j++)
                if(equal(nativeDecls[j].file,file) && equal(nativeDecls[j].name,id)) {
                  idx=j;
                  break;
                }
            if (J.startupHookSlots[k]!=s->id || !J.length[s->id] || idx<0 ||
                !tableSlot(idx) || nativeDecls[idx].params!=(s->type&ARG_COUNT_MASK))
              return 0;
            surveyKinds|=1;
            integer(NATIVE_ID+idx);
            return 1;
          }
      }
      // A plain local control procedure expires on the next command.
      if (J.i>=4 && J.t[J.i-2].k=='&' && J.t[J.i-3].k=='=' &&
          J.t[J.i-4].k==TK_NAME && equal(J.t[J.i-4].s,"fp_update_ctrls")) {
        bad();
        return 1;
      }
      if (J.loadedFrom && s->id >= J.loadedFrom && !(s->type & ARG_COUNT_MASK)) {
        integer(CB_LOADED+s->id);
        J.loadedAddress=1;
      } else if (!J.taskAddress && J.waits[s->id]) {
        // TaskEndCB belongs to the exiting task, which has its own
        // continuation. Never expose it as a synchronous callable.
        if (J.i >= 6 && J.t[J.i-2].k == '&' && J.t[J.i-3].k == '=' &&
            J.t[J.i-4].k == TK_NAME && equal(J.t[J.i-4].s, "task_end_cb") &&
            (s->type & ARG_COUNT_MASK) == 0 && J.returnType[s->id] == 1 &&
            !J.keyWaits[s->id]) {
          integer(CB_END_WAIT + s->id);
          return 1;
        }
        if (J.i < 5 || J.t[J.i-2].k != '&' || J.t[J.i-3].k != '=' ||
            J.t[J.i-4].k != TK_NAME || !equal(J.t[J.i-4].s, "left_cb") ||
            (s->type & ARG_COUNT_MASK) != 2) {
          int ty=J.callbackFormal;
          if (J.i!=J.callbackAt || !callbackType(ty) || J.objectModule || jitDepth ||
              J.keyWaits[s->id] || needsVector(s->type) ||
              (s->type&ARG_COUNT_MASK)!=(ty&7) ||
              (ty&(CB_REAL|CB_VOID|CB_STRING))!=callbackResult(J.returnType[s->id]))
            return 0;
          for (int k=0;k<(ty&7);k++)
            if (((ty>>(k+3))&1)!=(J.paramType[s->id][k]==REAL_T)) return 0;
          integer(waitHandle(s->id,CB_WAIT_PROC,CB_WAIT_MORE));
          return 1;
        }
        integer(waitHandle(s->id,CB_DOC_WAIT,CB_DOC_MORE));
      } else
        integer(s->id);
      return 1;
    }
    BoundExtern *binding=boundExtern(id);
    if (binding) {
      int idx=binding->index;
      if (editorCallback(J.i-1)) { integer(CB_DOC_NATIVE+idx); return 1; }
      if ((!J.taskAddress && suspends(idx)) || inputFunction(id) || timerFunction(id) ||
          (nativeDecls[idx].params>6 && !indirect) || nativeDecls[idx].variadic) return 0;
      integer(NATIVE_ID+idx);
      return 1;
    }
    int packed = packedAddress(id);
    if (packed) {
      integer(packed);
      return 1;
    }
  }
  for (int i = 0; built[i].name; i++)
    if (equal(id, built[i].name)) {
      if ((built[i].id >= PORT_TASK_END && built[i].id <= PORT_WINDOW_STACK) ||
          (built[i].id >= PORT_ELEVATE && built[i].id <= PORT_SLOPE) || built[i].id == PORT_TERRAIN_STRIP || built[i].id == PORT_WASM_SCALAR || built[i].id == PORT_HEAP_LOG || built[i].id == PORT_SCREEN || built[i].id == PORT_AC || built[i].id == PORT_PLOT || (built[i].id >= CLOCK_PAUSE && built[i].id <= PORT_TONE)) return 0;
      if (built[i].id == UNAVAILABLE)
        return 0;
      // Addresses of these routines must name the same linked ISO
      // procedures as ordinary calls and imported declarations.
      if (built[i].id == 3792 || built[i].id == 3793) break;
      integer(CB_BUILTIN + built[i].id);
      return 1;
    }
  int idx = findNative(id);
  // A timed end callback belongs to the worker's own continuation.
  // Retain a separate handle, ineligible for ordinary indirect calls.
  int endWait=idx>=0 && !J.taskAddress && suspends(idx) && J.i>=6 &&
      J.t[J.i-2].k=='&' && J.t[J.i-3].k=='=' && J.t[J.i-4].k==TK_NAME &&
      equal(J.t[J.i-4].s,"task_end_cb") && !nativeDecls[idx].params &&
      !nativeDecls[idx].kind && !nativeDecls[idx].variadic;
  int leftAction=leftActionAddress(J.i-1) && nativeDocAction(idx);
  int docWait=idx>=0 && ((leftAction && suspends(idx)) || editorCallback(J.i-1));
  if (idx < 0 || (!J.taskAddress && !endWait && !docWait && suspends(idx)) || inputFunction(id) || timerFunction(id) ||
      (nativeDecls[idx].params>6 && !indirect) || nativeDecls[idx].variadic)
    return 0;
  if (aotActive) {
    if (nDeps >= ITEMS(aotDeps)) {
      bad();
      return 0;
    }
    // The linker still needs Spawn's target body, but the target's
    // waits belong to its own task and continuation slots.
    aotDeps[nDeps++] = idx | (J.taskAddress==1 || endWait || docWait || leftAction ? 0x80000000U : 0);
  }
  integer((endWait ? CB_END_NATIVE : docWait ? CB_DOC_NATIVE : NATIVE_ID) + idx);
  return 1;
}
// The stack contains an encoded address. Reject out-of-range values before
// windowing them onto the callback service range. An invalid address becomes
// the null function, reported through the same fault path as null data.
static void callbackInvoke(int ty) {
  if (!callbackType(ty) || K != '(') {
    bad();
    return;
  }
  emit(34);
  emit(120);
  integer(0);
  local(120);
  integer(CB_CALL);
  emit(84);
  emit(27);
  integer(J.ask && !aotActive ? CB_RESUMABLE_CALL : CB_CALL);
  emit(124);
  int n = typedArgs((ty >> 3) & 63, 0);
  int zeros=(ty-CB_TYPE)/CB_ZERO_STEP;
  while (n<(ty&7) && zeros-- > 0) {
    integer(0);
    n++;
  }
  if (n != (ty & 7)) {
    bad();
    return;
  }
  service(n);
  if (J.ask) suspendReturn();
  propagateException();
  J.kind = ty & CB_REAL ? RT_F64 : ty & CB_VOID ? 0 : ty & CB_STRING ? UINT8+PTR : 2;
}
// Static Wasm and prompt Wasm have separate function index spaces. A static
// sort can invoke a comparator supplied by the prompt through the existing
// synchronous resume import. Re-entry dispatches to a private funcref table
// here, without re-running any of the command's top-level statements.
static int callbackPrelude(void) {
  if (aotActive || !J.nfunc)
    return 0;
  int saved = J.offset;
  J.out = J.body;
  J.offset = J.funpos;
  integer(CB_ARGUMENT);
  integer(6);
  service(1);
  emit(34);
  emit(120);
  condition();
  for (int i = 0; i < 6; i++) {
    integer(CB_ARGUMENT);
    integer(i);
    service(1);
  }
  integer(0);
  local(120);
  emit(0xa7); // i32.wrap_i64
  emit(0x11);
  emit(0);
  emit(0); // call_indirect type 0, table 0
  emit(15);
  emit(11);
  int n = J.offset - J.funpos;
  J.out = J.main;
  J.offset = saved;
  return n;
}
