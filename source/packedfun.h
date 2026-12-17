// V5.03 PrsFun supplies a typed local list and a queue of source-level
// intermediate operations. Each automatic uses a Wasm local for its value
// or a reference to its addressable storage.
// Frame-relative address expressions in that queue name slots only.
enum { PACKED_INVOKE = 3776, PACKED_ARGUMENT, PF_ARGS = 5, PF_DIRECT_ARGS = 7, PF_LOCALS = GUEST_EXTERNAL_SLOTS,
       PF_LABELS = 1536, PF_VALUES = 48, PF_PC = 110, PF_RETURN = 111, PF_COMPARE = 112, PF_FRAME = 113, PF_OLD = 114, PF_TEMP = 56 };
static I64 packedArgs[COMPILER_LEVELS][PF_ARGS];
static int packedArgsLive[COMPILER_LEVELS];
static int packedBodyCount;
API int packedFunctionCount(void) { return packedBodyCount; }

typedef struct {
  U32 record, module;
  int argc, result, vars, defaults, lastClass, variadic, type[PF_LOCALS];
  I64 offset[PF_LOCALS], value[PF_DIRECT_ARGS];
} PackedSignature;
static PackedSignature packedSignatures[ITEMS(guestExpressions)];
#include "objectapi.h"

static int pfScalar(int ty) {
  return ty == 2 || ty == REAL_T || (ty >= UINT8 && ty <= BOOL8) ||
         (nativeRecord(ty) && classBase(ty) && width(ty)==width(classBase(ty)));
}
static int pfRecord(int ty) {
  return isClass(ty) && ty - CLASS_T<J.ns && J.structs[ty - CLASS_T].packedAddress;
}
static int pfAggregate(int ty) { return vectorType(ty) || pfRecord(ty) || (guestCompilerPass && nativeRecord(ty) && !classBase(ty)); }
// Expose record pointers from the V5.03 task, queue and reflection APIs.
// Require exact type and offset matches, with an extent for array fields.
static int pfMeta(int ty) {
  if (!nativeRecord(ty)) return 0;
  if (guestCompilerPass || classBase(ty)) return 1;
  const char *s=nativeClasses[ty-256].name;
  return equal(s,"CHeapCtrl") || equal(s,"CBlkDevGlbls") || equal(s,"CHash") || equal(s,"CHashDefineStr") ||
         equal(s,"CHashTable") || equal(s,"CHashClass") ||
         equal(s,"CMemberLst") || equal(s,"CMemberLstMeta") || equal(s,"CTask") || equal(s,"CCPU") ||
         equal(s,"CQue") || equal(s,"CQueVectU8") || equal(s,"CJobCtrl") ||
         equal(s,"CJob") || equal(s,"CCtrl") || equal(s,"CKeyDevEntry") ||
         equal(s,"CCmpCtrl") || equal(s,"CLexFile") || equal(s,"CDoc") || equal(s,"CDocEntry");
}
static int pfType(int ty) {
  return ty > 0 && (pfScalar(ty % PTR) || (ty >= PTR && (ty % PTR == 1 || pfMeta(ty%PTR) || pfAggregate(ty%PTR))));
}
static int pfMetaField(int parent, int type, U64 offset) {
  if (!pfMeta(parent) || (!pfType(type) && !(guestCompilerPass && nativeRecord(type))) || offset>=(U64)width(parent) ||
      offset+width(type)>width(parent)) return 0;
  // An original project header creates private copies of the types
  // of context fields, including the hash table reached through Fs.
  // Check the whole record before using the resident pointer ABI.
  // Leave the private pointer type on the stack for subsequent uses.
  if (J.objectModule && type>=PTR && pfRecord(type%PTR)) {
    int stars=type/PTR;
    U32 root=J.structs[type%PTR-CLASS_T].packedAddress;
    char tag[48];
    if (!packedName(tag,getWorld((U8 *)root+OFF_meta_cc_str,8))) return 0;
    U32 off=guestClassLookup(tag)-(U32)world.class_records;
    if (off>=sizeof world.class_records || off%sizeof world.class_records[0] ||
        !laFieldType(root,off/sizeof world.class_records[0],0,1,0)) return 0;
    int native=nativeType(tag);
    if (!native) return 0;
    type=native+stars*PTR;
  }
  const NativeClass *rec=nativeClasses+(parent-256);
  for (int i=rec->begin; i<rec->end; i++) {
    const NativeField *f=nativeFields+i;
    if (f->offset!=offset || f->type!=type) continue;
    if (f->count<=1) return 1;
    if (!width(type) || f->count>(width(parent)-offset)/width(type)) return 0;
    // NativeField stores flattened counts. Only trust a one-dimensional
    // member described by the immutable class catalog, never a guest edit.
    U32 delta=guestClassLookup((char *)rec->name)-(U32)world.class_records;
    if (delta>=sizeof world.class_records) return 0;
    const GuestClassMeta *c=guestClassData+delta/sizeof world.class_records[0];
    for (int j=c->first;j<c->end;j++) {
      const GuestMemberMeta *m=guestMemberData+j;
      if (m->offset==offset && m->count==f->count && m->dim1==m->dim0+1 &&
          equal(m->name,f->name)) return f->count;
    }
  }
  return 0;
}
static int pfKind(int ty) {
  if (ty>=PTR) return ty;
  return ty == REAL_T ? RT_F64 : ty == UINT64 ? UINT64 : 2;
}
typedef struct { int bytes; U32 prototype; ArrayShape shape; } PackedLocal;
static int pfSignature(U64 address, PackedSignature *sig,PackedLocal *storage) {
  if (address > 0xffffffffU || !address) return 0;
  U8 *p = (U8 *)(U32)address;
  if (MSize(p) != LA_FUN_SIZE * (PTR_STARS_NUM+1) ||
      !(getWorld(p + LA_FUN_type, 4) & HTT_FUN)) return 0;
  *sig = (PackedSignature){.record = address};
  U32 n = getWorld(p + LA_FUN_arg_cnt, 4);
  // Wider saved signatures and variadic calls use the same argument
  // vector layout as the linked Wasm compiler. Host callbacks still
  // need a word for their target handle and use the smaller fixed ABI.
  if (n > (J.objectModule ? ARG_LIMIT : PF_ARGS)) return 0;
  sig->argc = n;
  sig->variadic = !!(getWorld(p+LA_FUN_flags,2)&GUEST_VARARGS_FLAG);
  if (sig->variadic && !J.objectModule) return 0;
  sig->result = packedType(getWorld(p + LA_FUN_return_class, 8));
  if (sig->result != 1 && !pfType(sig->result)) return 0;
  U64 link = getWorld(p + LA_FUN_member_lst_and_root, 8);
  while (link) {
    if (sig->variadic && sig->vars==n) {
      U64 tail=link;
      if (!laVarargMembers(&tail,n)) return 0;
      // PrsDotDotDot sets the argv member's size to one word despite
      // its nominal [127] extent. The passed vector owns its storage.
      for (int j=0;j<2;j++) {
        U8 *item=(U8 *)(U32)link;
        sig->type[n+j]=2;
        sig->offset[n+j]=getWorld(item+OFF_meta_mm_offset,8);
        link=getWorld(item+OFF_meta_mm_next,8);
      }
      sig->vars+=2;
      storage[n+1].bytes=-1;
      continue;
    }
    U8 *m = (U8 *)(U32)link;
    int i = sig->vars++;
    if (link > 0xffffffffU || i >= PF_LOCALS || MSize(m) != sizeof world.member_records[0] ||
        (getWorld(m + OFF_meta_mm_flags,2)&LA_MLF_STATIC))
      return 0;
    sig->type[i] = packedType(getWorld(m + OFF_meta_mm_member_class, 8));
    int ty=sig->type[i];
    // A scalar class such as CICType can have both a by-value ABI
    // and addressable members (raw_type at 0 and mode at 1).
    if (nativeRecord(ty) && classBase(ty)) storage[i].bytes=width(ty);
    U64 fp=getWorld(m+OFF_meta_mm_fun_ptr,8);
    if (fp) {
      // A single-star declarator refers to the second record in a
      // CHashFun array. Its base is the signature named by IC_CALL_START.
      if (fp>0xffffffffU || fp<LA_FUN_SIZE || ty<PTR ||
          MSize((U8 *)(U32)(fp-LA_FUN_SIZE))!=LA_FUN_SIZE*(PTR_STARS_NUM+1)) return 0;
      storage[i].prototype=fp-LA_FUN_SIZE;
    }
    if (!pfType(ty) && !pfAggregate(ty)) return 0;
    U8 *dim=m+OFF_meta_mm_dim;
    int array=getWorld(dim+OFF_meta_dim_next,8)!=0;
    if (array || pfAggregate(ty)) {
      U64 count=getWorld(dim+OFF_meta_dim_total_cnt,8);
      U64 bytes=getWorld(m+OFF_meta_mm_size,8);
      int elements=0;
      if (i<sig->argc || !count || !bytes || bytes>=sizeof packedBytes || count>bytes ||
          count*width(ty)!=bytes ||
          !packedShape(dim,count,array,&elements,&storage[i].shape)) return 0;
      storage[i].bytes=bytes;
    }
    sig->offset[i] = getWorld(m + OFF_meta_mm_offset, 8);
    if (!J.objectModule && i < sig->argc && (getWorld(m + OFF_meta_mm_flags, 2) & LA_MLF_DFT_AVAILABLE)) {
      sig->defaults |= 1 << i;
      if (getWorld(m+OFF_meta_mm_flags,2)&LA_MLF_LASTCLASS) sig->lastClass|=1<<i;
      sig->value[i] = getWorld(m + OFF_meta_mm_dft_val, 8);
    }
    link = getWorld(m + OFF_meta_mm_next, 8);
  }
  return sig->vars >= sig->argc+2*sig->variadic;
}
static PackedSignature *pfLookup(U64 record) {
  if (!record || record > 0xffffffffU) return NULL;
  for (int i = 0; i < ITEMS(guestExpressions); i++) {
    ExpressionModule *m = guestExpressions + i;
    PackedSignature *sig = packedSignatures + i;
    if (m->routine == record && sig->record == record && m->owner == Fs && m->guest &&
        (U32)m->guest == sig->module && MSize(m->guest) == m->length &&
        MSize((U8 *)(U32)record) >= LA_FUN_SIZE &&
        getWorld((U8 *)(U32)record + LA_FUN_exe_addr, 8) == sig->module)
      return sig;
  }
  return NULL;
}
static PackedSignature *pfNamed(char *name) {
  if (!packedBodyCount || !Fs) return NULL;
  return pfLookup((U32)guestHashLookup((U8 *)name, (GTable *)guestHashTable(), HTT_FUN,
                                       1, FALSE, NULL));
}
static int packedAddress(char *name) {
  PackedSignature *fn = pfNamed(name);
  return fn ? CB_PACKED + (fn - packedSignatures) : 0;
}
static I64 invokePackedFunction(U64 address, I64 *args) {
  if (jitDepth+1 >= COMPILER_LEVELS) return 0;
  int depth = jitDepth+1;
  memcpy(packedArgs[depth], args, sizeof packedArgs[depth]);
  packedArgsLive[depth] = 1;
  I64 result = callExpression(address);
  packedArgsLive[depth] = 0;
  return result;
}
// An indirect call can resolve only a live packed function owned by this
// task, with the expected argument count. Never dispatch a service number
// supplied by a guest function pointer.
enum { PACKED_CALLBACK=3785 };
static I64 packedCallback(U64 handle, I64 *args) {
  // The source parser emits CHashFun.exe_addr for &fn. Metadata can
  // also carry a callback handle from an earlier prompt expression.
  U32 slot=(U32)handle-CB_PACKED;
  if (slot>=ITEMS(guestExpressions) && (U32)handle)
    for (slot=0;slot<ITEMS(guestExpressions);slot++)
      if (packedSignatures[slot].module==(U32)handle) break;
  if (slot<ITEMS(guestExpressions)) {
    PackedSignature *sig=packedSignatures+slot;
    if (sig->argc==handle>>32 && sig==pfLookup(sig->record))
      return invokePackedFunction(sig->module,args);
  }
  memoryFault=1;
  return 0;
}
static I64 packedLastFun(U64 argc, I64 vector) {
  U8 *task = guestTask();
  if (!task) return 0;
  PackedSignature *sig = pfLookup(getWorld(task + OFF_tasks_last_fun,8));
  if (!sig || argc > sig->argc) return 0;
  I64 args[PF_ARGS] = {0};
  if (argc) {
    U8 *supplied = checked(vector, argc * 8, 0);
    if (!supplied) return 0;
    memcpy(args,supplied,argc*8);
  }
  for (int i=argc; i<sig->argc; i++) {
    if (!(sig->defaults & (1 << i))) return 0;
    args[i] = sig->value[i];
  }
  return invokePackedFunction(sig->module,args);
}
static int packedFunctionCall(char *name) {
  PackedSignature *sig = pfNamed(name);
  if (!sig) return 0;
  int paren = accept('('), last=0;
  integer(PACKED_INVOKE);
  integer(sig->module);
  for (int i = 0; i < sig->argc; i++) {
    if (!paren || K == ',' || K == ')') {
      if (!(sig->defaults & (1 << i))) {
        bad();
        return 1;
      }
      if (last && (sig->lastClass & (1 << i))) emitClassName(last);
      else integer(sig->value[i]);
      last=sig->type[i];
    } else if (sig->lastClass & (2 << i))
      last=classArgument(sig->type[i]);
    else exprAs(sig->type[i]);
    if (paren && i+1 < sig->argc && K != ')') need(',');
  }
  if (paren) need(')');
  service(sig->argc + 1);
  propagateException();
  J.kind = sig->result == 1 ? 0 : pfKind(sig->result);
  sourceClass(sig->result);
  return 1;
}

// Select whole scalar definitions for the packed parser. Existing program
// compilation handles more complex declarations, intrinsics and literals.
// Look ahead on a separate cursor so the active Lex session consumes each
// token exactly once, through PrsStmt.
enum { PF_STATEMENT, PF_FILE, PF_PROMPT, PF_SCRIPT };
enum { PF_GLOBAL_DECL=2, PF_CLASS_DECL, PF_DATA_DECL };
#include "packedbounds.h"
#include "packedscripts.h"
#include "packedclasses.h"
static int pfPromptFollowing(CCmpCtrl *scan,int named);
// A callable object-file external need not be suitable for the
// scalar prompt path. Let reportCalls enable J.trackStack first.
static int pfScanInternal(char *name) {
  int id=internalByName(name);
  if (id>=0 && guestInternalData[id].op<0 && tracksGuestFrames(name)) return -1;
  return id;
}
#include "packedvariables.h"
#include "packedprompt.h"
static int pfCommandEnd(CCmpCtrl *scan) {
  int k = Lex(scan);
  while (k == ';') k = Lex(scan);
  return k;
}
static int pfSourceLocation(char *tag) {
  return equal(tag,"__DIR__") || equal(tag,"__FILE__") || equal(tag,"__LINE__");
}
static int pfCallTail(CCmpCtrl *scan, int mode, char *declared,PackedScript *script,int needName) {
  for (int i = 0; i < 480; i++) {
    int k = Lex(scan);
    if (k=='.' || k==LX_TK_DEREFERENCE) {
      if (Lex(scan)!=LX_TK_IDENT || (!J.ns && (!script || !script->classes) &&
          !pfIntTag(scan->ident))) return 0;
      continue;
    }
    if (k == ';') return mode==PF_PROMPT ? pfPromptFollowing(scan,!needName) : !needName;
    if (k==LX_TK_IDENT && needName &&
        (pfNamed(scan->ident) || pfVariable(scan->ident) || pfPromptInternal(scan->ident)))
      needName=0;
    if (k=='<' || k=='>' || k=='!' || k=='~' || k=='|' || k=='^' ||
        k==LX_TK_EQU_EQU || k==LX_TK_NOT_EQU || k==LX_TK_LESS_EQU || k==LX_TK_GREATER_EQU ||
        k==LX_TK_AND_AND || k==LX_TK_OR_OR || k==LX_TK_XOR_XOR ||
        k==LX_TK_SHL || k==LX_TK_SHR) continue;
    I64 value;
    if (k == LX_TK_IDENT && (pfSourceLocation(scan->ident) || pfScriptFind(script,scan->ident) ||
                            findConstant(scan->ident,&value) || realConstant(scan->ident,&value) ||
                            numericDefinition(scan->ident,&value) || (declared && equal(scan->ident,declared)) ||
                            pfNamed(scan->ident) || pfVariable(scan->ident) || pfScanInternal(scan->ident)>=0)) continue;
    if (k == LX_TK_CHAR_CONST || k == LX_TK_STR || k == LX_TK_I64 || k == LX_TK_F64 || k == '(' || k == ')' || k == ',' ||
        k == '+' || k == '-' || k == '*' || k == '/' || k == '%' || k=='[' || k==']' || k=='&') continue;
    return 0;
  }
  return 0;
}
// The ISO command loop already consumes successive statements. Decide
// the route for the entire line before the first expression can run.
// No declarations here: a later failure could otherwise require rolling
// back several new bindings. Use the same lookahead cursor throughout.
static int pfPromptFollowing(CCmpCtrl *scan,int named) {
  int head=pfCommandEnd(scan);
  if (!head) return named;
  do {
    if (head==LX_TK_PLUS_PLUS || head==LX_TK_MINUS_MINUS) {
      if (Lex(scan)!=LX_TK_IDENT) return 0;
      int ty=pfVariable(scan->ident);
      if (!ty || !pfVariableTail(scan,PF_STATEMENT,ty,NULL)) return 0;
    } else if (head==LX_TK_IDENT) {
      int ty=pfVariable(scan->ident);
      if (ty) {
        if (!pfVariableTail(scan,PF_STATEMENT,ty,NULL)) return 0;
      } else if (!(pfNamed(scan->ident) || pfPromptInternal(scan->ident)) ||
                 !pfCallTail(scan,PF_STATEMENT,NULL,NULL,0)) return 0;
    } else if ((!pfExprHead(head) && head!=LX_TK_STR && head!=LX_TK_CHAR_CONST) ||
               !pfCallTail(scan,PF_STATEMENT,NULL,NULL,0)) return 0;
  } while ((head=pfCommandEnd(scan)));
  return 1;
}
static int packedSource(char *source, int mode, char *declName,CCmpCtrl *active) {
  if (!source) return 0;
  static CCmpCtrl peek;
  static U8 text[8192];
  CmpCtrlNew(&peek, source, 0);
  // ExePutS2 keeps one compiler control across declarations. Its
  // definitions are visible to lookahead, but the lookahead must never
  // evaluate directives or advance the real compiler's cursor.
  if (active && (active->flags&LX_DIRECTIVES)) {
    peek.flags|=LX_IN_CONDITION;
    peek.def_count=active->def_count;
    peek.def_size=active->def_size;
    copyLexDefs(&peek.arena,active);
  }
  peek.str_buf = text;
  peek.str_cap = sizeof text;
  if (mode!=PF_FILE && Fs>=tasks+2 && Fs<tasks+2+MAX_USERS) {
    Environment *live=envs+(Fs-tasks-2);
    if (mode==PF_PROMPT || mode==PF_SCRIPT) J.ns=J.nf=0;
    if (!J.ns && !pfLoadClasses(live)) return 0;
  }
  static PackedScript catalog;
  PackedScript *script=mode==PF_SCRIPT ? &catalog : NULL;
  if (script) {
    memset(script,0,sizeof *script);
    peek.flags|=LX_IN_CONDITION;
  }
  int statements=0;
declaration:;
  int head=script ? pfCommandEnd(&peek) : Lex(&peek);
  if (mode==PF_STATEMENT && head==LX_TK_IDENT && equal(peek.ident,"asm")) return PF_DATA_DECL;
  if (mode==PF_PROMPT && declName && head==LX_TK_IDENT && equal(peek.ident,"asm")) {
    if (Lex(&peek)!='{' || Lex(&peek)!=LX_TK_IDENT || StrLen(peek.ident)>=48) return 0;
    StrCpy(declName,peek.ident);
    return PF_DATA_DECL;
  }
  // Preserve the fast scalar parser for pure arithmetic. Mixed expressions
  // may begin with a literal or unary operation before the first call.
  if ((mode==PF_PROMPT || mode==PF_STATEMENT) && pfExprHead(head)) {
    // Prefix writes need a directly addressable binding. Computed
    // lvalues such as ++*Lookup(p,i) still use the lvalue compiler.
    if (head==LX_TK_PLUS_PLUS || head==LX_TK_MINUS_MINUS) {
      if (Lex(&peek)!=LX_TK_IDENT) return 0;
      int ty=pfVariable(peek.ident);
      return ty && pfVariableTail(&peek,mode,ty,NULL);
    }
    return pfCallTail(&peek,mode,NULL,NULL,1);
  }
  if (mode!=PF_FILE && (head==LX_TK_STR || head==LX_TK_CHAR_CONST)) {
    int accept=pfCallTail(&peek,mode,NULL,script,0);
    if (!script || !accept) return accept;
    script->calls++;
    if (++statements>256) return 0;
    goto declaration;
  }
  if (script) {
    if (!head) return pfScriptReady(script);
    if (++statements>256) return 0;
    if (head=='#') {
      // Object definitions may set extents and constants. Never evaluate
      // a conditional, stream block or nested include during this scan.
      if (LexOne(&peek)!=LX_TK_IDENT || !equal(peek.ident,"define") ||
          !LexDefineRead(&peek)) return 0;
      goto declaration;
    }
    if (head!=LX_TK_IDENT) return 0;
    int kind=pfScriptFind(script,peek.ident);
    if (kind==PS_CLASS) {
      if (!pfInstances(&peek,Lex(&peek),script)) return 0;
      goto declaration;
    }
    if (kind==PS_CELL) {
      if (!pfVariableTail(&peek,mode,0,script)) return 0;
      goto declaration;
    }
    if (kind==PS_FUNCTION || pfScanInternal(peek.ident)>=0 ||
        equal(peek.ident,"ExePrint") || equal(peek.ident,"Type")) {
      if (!pfCallTail(&peek,PF_STATEMENT,NULL,script,0)) return 0;
      if (kind==PS_FUNCTION) script->calls++;
      goto declaration;
    }
  } else {
    if (head!=LX_TK_IDENT) return 0;
    if (mode!=PF_FILE && pfFlow(peek.ident)) return pfControl(&peek);
    int global=mode!=PF_FILE ? pfVariable(peek.ident) : 0;
    if (global) return pfVariableTail(&peek,mode,global,NULL);
    if ((mode!=PF_FILE && pfNamed(peek.ident)) ||
        (mode==PF_STATEMENT && pfScanInternal(peek.ident)>=0) ||
        (mode==PF_PROMPT && pfPromptInternal(peek.ident)))
      return pfCallTail(&peek,mode,NULL,NULL,0);
  }
  if (equal(peek.ident, "public") && Lex(&peek) != LX_TK_IDENT) return 0;
  if (equal(peek.ident,"class") || equal(peek.ident,"union")) {
    int kind=pfClassDecl(&peek,mode,declName,script);
    if (kind && script) goto declaration;
    return kind;
  }
  int ty = pfTypeName(peek.ident);
  if ((!pfScalar(ty) && !pfAggregate(ty) && !pfMeta(ty) && ty != 1) || freeModuleSlot(1) < 0) return 0;
  int first = Lex(&peek);
  int stars=0;
  while (first == '*') { stars++; first=Lex(&peek); }
  if (first != LX_TK_IDENT) return 0;
  char names[PF_LOCALS+1][48];
  StrCpy(names[0], peek.ident);
  if (declName) StrCpy(declName, names[0]);
  int next=Lex(&peek);
  if (next!='(') {
    if (mode==PF_FILE || (!pfScalar(ty) && !pfAggregate(ty)) || stars>=PTR_STARS_NUM) return 0;
    int kind=pfVariableDecl(&peek,next,ty,stars,names[0],mode,script);
    if (kind && script) {
      if (!pfScriptAdd(script,names[0],PS_CELL)) return 0;
      goto declaration;
    }
    return kind;
  }
  if ((pfAggregate(ty) || pfMeta(ty)) && !stars) return 0;
  int n = 1, declaring = 0, braces = 0, parens = 1, declList = 0;
  int inCase=0,usesVector=vectorType(ty)||pfMeta(ty);
  for (int i = 0; i < 2048; i++) {
    int token = Lex(&peek);
    if (token==':' || token==';') inCase=0;
    if (token=='.' || token==LX_TK_DEREFERENCE) {
      if (Lex(&peek)!=LX_TK_IDENT || (!J.ns && !usesVector && (!script || !script->classes) &&
          !pfIntTag(peek.ident))) return 0;
      continue;
    }
    // Unnamed formal parameters and wide signatures use the vector ABI.
    if (!braces && declaring && (token == ',' || token == ')')) return 0;
    if (token == LX_TK_IDENT) {
      char *s = peek.ident;
      if (pfSourceLocation(s) || equal(s,"sizeof") || equal(s,"switch")) continue;
      if (equal(s,"case")) { inCase=1; continue; }
      if (equal(s,"goto")) {
        if (Lex(&peek)!=LX_TK_IDENT) return 0;
        continue;
      }
      char *end = peek.start + StrLen(s);
      while (*end == ' ' || *end == 9) end++;
      if (*end == ':') continue;
      int named=pfTypeName(s);
      if (!braces && equal(s,"lastclass")) {
        if (n<3) return 0; // The first parameter has no preceding class.
        continue;
      }
      if (equal(s,"Fs")) usesVector=1;
      if ((pfScalar(named) || named==1) && *end=='(' && !parens && braces) {
        if (n==ITEMS(names) || Lex(&peek)!='(' || Lex(&peek)!='*' ||
            Lex(&peek)!=LX_TK_IDENT) return 0;
        StrCpy(names[n++],peek.ident);
        if (Lex(&peek)!=')' || Lex(&peek)!='(') return 0;
        int arg=0, k=Lex(&peek);
        while (k!=')') {
          if (arg++>=PF_ARGS || k!=LX_TK_IDENT || !pfScalar(pfTypeName(peek.ident))) return 0;
          while ((k=Lex(&peek))=='*') {}
          if (k==LX_TK_IDENT) k=Lex(&peek);
          if (k==',') k=Lex(&peek);
          else if (k!=')') return 0;
        }
        continue;
      }
      int earlier=pfScriptFind(script,s);
      if (pfScalar(named) || pfAggregate(named) || pfMeta(named) || earlier==PS_CLASS) {
        if (pfMeta(named)) usesVector=1;
        if (vectorType(named)) usesVector=1;
        if (pfAggregate(named) && *end!='*' && !braces) return 0;
        if (braces && parens) continue; // Scalar cast or sizeof operand.
        declaring = 1;
        declList = braces && !parens;
        continue;
      }
      if (declaring) {
        if (n == ITEMS(names) || (!braces && n > PF_ARGS)) return 0;
        if (*end=='[') {
          if (!braces) return 0;
          // Inferred arrays and initializer lists still use the general
          // declaration compiler. PrsArrayDims handles constant extents.
          while (*end=='[') {
            if (end[1]==']') return 0;
            while (*end && *end!=']') end++;
            if (!*end) return 0;
            end++;
            while (*end==' ' || *end==9) end++;
          }
          if (*end=='=') return 0;
        } else if (*end=='=') {
          end++;
          while (*end==' ' || *end==9) end++;
          if (*end=='{') return 0;
        }
        StrCpy(names[n++],s);
        declaring = 0;
        continue;
      }
      if (equal(s,"return") || equal(s,"if") || equal(s,"else") || equal(s,"while") ||
          equal(s,"for") || equal(s,"do") || equal(s,"break")) continue;
      int j = 0;
      while (j < n && !equal(names[j],s)) j++;
      I64 value;
      if (j == n && !pfNamed(s) && pfScanInternal(s)<0) {
        if (earlier) continue;
        int ty=pfVariable(s);
        if (vectorType(ty%PTR)) usesVector=1;
        if (!ty && !findConstant(s,&value) && !realConstant(s,&value) && !numericDefinition(s,&value)) return 0;
      }
    } else if (token == '{') braces++;
    else if (token == '(') parens++;
    else if (token == ')') parens--;
    else if (token == ';' && braces) declList = 0;
    else if (token == ',' && declList && !parens) declaring = 1;
    else if (token == '}') {
      if (--braces < 0) return 0;
      if (!braces) {
        if (mode == PF_STATEMENT) return 1;
        if (script) {
          if (!pfScriptAdd(script,names[0],PS_FUNCTION)) return 0;
          goto declaration;
        }
        int next = pfCommandEnd(&peek);
        if (!next) return 1;
        return mode==PF_PROMPT && next==LX_TK_IDENT &&
               equal(peek.ident,names[0]) && pfCallTail(&peek,PF_PROMPT,names[0],NULL,0);
      }
    // DolDoc binary tokens need the include owner's attachment context.
    // The scalar compiler has no value for them in the identifier slot.
    } else if (!token || token == LX_ERROR || token == LX_TK_INS_BIN ||
               (token == LX_TK_STR && !braces) ||
               (token == LX_TK_ELLIPSIS && !inCase) ||
               token == '#' || (token == ';' && !braces))
      return 0;
  }
  return 0;
}

static int packedDefinition(CCmpCtrl *cc) { return packedSource(cc->start, PF_STATEMENT, NULL,cc); }
static int packedPrompt(char *line, char *declName) {
  if (!ident((U8)*line) && *line!=34 && *line!=39 && *line!='+' &&
      *line!='-' && *line!='(' && *line!='!' && *line!='~' &&
      (*line<'0' || *line>'9')) return 0;
  return packedSource(line, PF_PROMPT, declName,NULL);
}
static int packedFile(char *path) {
  char name[512];
  if (!path || StrLen(path) > 480) return 0;
  ExtDft(name,path,"HC.Z");
  char *text = (char *)fileIO(name,NULL);
  if (!text || readSize >= 65535) return 0;
  return packedSource(text, PF_FILE, NULL,NULL);
}

typedef struct { int op; U64 data, cls, flags, line; } PackedOp;
typedef struct { int kind, slot, start, scale, record, axis, stride; U32 callback; int parts, literal, negate, loadedWord; } PackedValue;
static int pfAddressType(PackedValue address, U64 cls) {
  // PrsAddOp attaches the left operand's class to an addition, even
  // for index+pointer. Use the recovered pointer's element type to
  // read or write exactly that width. Explicit casts update kind too.
  int ty=address.kind-PTR;
  return pfType(ty) ? ty : packedType(cls);
}
#include "passgroup.h"
#include "addressemit.h"
static int pfBytes(U8 *text, U64 n);
static int pfString(U64 address) {
  if (!address || address>0xffffffffU) return 0;
  U8 *cm = (U8 *)(U32)address;
  if (MSize(cm)!=LA_CM_SIZE || getWorld(cm+LA_CM_type,4)!=LA_CMT_STR_CONST) return 0;
  U64 raw=getWorld(cm+LA_CM_str,8), n=getWorld(cm+LA_CM_st_len,8);
  if (!raw || raw>0xffffffffU || !n || n>8192) return 0;
  U8 *text = (U8 *)(U32)raw;
  if (MSize(text)<n || text[n-1]) return 0;
  return pfBytes(text,n);
}
static int pfBytes(U8 *text, U64 n) {
  for (int i=0; i<n; i+=32) {
    I64 chunk[4]={0};
    memcpy(chunk,text+i,n-i<32 ? n-i : 32);
    integer(PACKED_STRING); integer(n); integer(i);
    for (int j=0; j<4; j++) integer(chunk[j]);
    service(6);
    if (n-i>32 && !pfAdjust(1)) return 0;
  }
  return 1;
}
static int pfAssignment(int op) {
  static const int binops[] = {IC_SHL,IC_SHR,IC_MUL,IC_DIV,IC_MOD,IC_AND,IC_OR,IC_XOR,IC_ADD,IC_SUB};
  return binops[op-IC_SHL_EQU];
}
static void pfConvert(int kind, int target) {
  J.kind = kind;
  coerce(target);
  narrow(target);
}
#include "logicemit.h"
#include "dataemit.h"
#include "callemit.h"
#include "packedinternal.h"
// Positive slot numbers name Wasm locals. Negative numbers name
// mutable scalar globals in a standalone CmpBuf object. Zero denotes
// a checked address in the running session.
static int pfSlotType(PackedSignature *fn,int slot) {
  return slot>0 ? fn->type[slot-1] : unit.cell[-1-slot].type;
}
static void pfGet(int slot) {
  if (slot>0) local(6+slot);
  else {emit(0x23); emit(-1-slot);}
}
static void pfSet(int slot) {
  if (slot>0) setlocal(6+slot);
  else {emit(0x24); emit(-1-slot);}
}
static void pfRelease(int active) {
  if (!active) return;
  integer(PACKED_STORAGE); integer(0); local(PF_FRAME); service(2); drop();
}
#include "packedswitch.h"
#include "packedtry.h"
#include "branchemit.h"
#include "initemit.h"
#include "floatemit.h"
#include "selectemit.h"
#include "controlemit.h"
#include "intemit.h"
#include "stepemit.h"
static int pfEmit(LexSession *session, PackedSignature *fn, PackedOp *ops, int n, int object,
                  PackedLocal *storage,PackedCallPass *callPass) {
  compilerPacked++;
  PackedLabel labels[PF_LABELS]={0};
  PackedTry regions[64];
  int regionCount=0;
  int num=0,reg=7+fn->vars;
  for (int i=0;i<n;i++) {
    if (ops[i].op==IC_CALL_START && !ops[i].data && i+1<n && ops[i+1].op==IC_GET_LABEL) {
      if (!object || regionCount==ITEMS(regions) || !pfTryPattern(ops,n,i,regions+regionCount))
        return 0;
      regionCount++;
    } else if (ops[i].op==IC_LABEL) {
      U64 key=ops[i].data;
      if (!key || num==ITEMS(labels) || pfLabelIndex(labels,num,key)>=0) return 0;
      labels[num++].address=key;
    } else if (ops[i].op==IC_SUB_CALL) {
      // Start-block calls need a distinct continuation, even if several
      // precede a single case body. Reserve a dispatcher target for it.
      if (num==ITEMS(labels)) return 0;
      num++;
    } else if (ops[i].op==IC_RET && i+1<n) {
      int k=0;
      while (k<regionCount && regions[k].done!=i+1) k++;
      if (k<regionCount) continue;
      // PrsSwitch emits RET, LABEL, SUB_CALL for a shared start block.
      // Each lexical block saves its own continuation, so nested switch
      // statements do not overwrite the enclosing block's return label.
      if (i+2>=n || ops[i+1].op!=IC_LABEL || ops[i+2].op!=IC_SUB_CALL) return 0;
      int j=pfLabelIndex(labels,num,ops[i+2].data);
      if (j<0 || labels[j].resume || reg>=PF_TEMP) return 0;
      labels[j].resume=reg++;
    }
  }
  if (n < 3) return 0;
  if (fn->record) {
    if (ops[0].op != IC_ENTER || ops[n-1].op != IC_LEAVE) return 0;
  } else if (ops[n-2].op != IC_RETURN_VAL2 || ops[n-1].op != IC_RET) return 0;
  // Parameters arrive through the browser's fixed no-argument execute
  // import, or as standard Wasm call arguments during direct recursion.
  int parameters=fn->argc+2*fn->variadic;
  // The linked procedure ABI reserves the last word for dispatch.
  // A saved project's ordinary seven-argument exports use all seven.
  int vector=fn->variadic || fn->argc>(guestCompilerPass ? 6 : PF_DIRECT_ARGS);
  if (vector) {
    // Copy straight to the destination locals. The incoming vector is
    // argument zero, local six remains the direct-call recursion guard.
    local(0); setlocal(117);
    for (int i=0;i<fn->argc+fn->variadic;i++) {
      integer(MEM_READ); argumentSlot(i); integer(8); service(2);
      narrow(fn->type[i]); setlocal(7+i);
    }
    if (fn->variadic) {
      argumentSlot(fn->argc+1);
      setlocal(7+fn->argc+1);
    }
  }
  int grouped=object && !vector && parameters>=2 && parameters<=6;
  for (int i=0;i<fn->argc;i++) if (width(fn->type[i])!=8) grouped=0;
  if (grouped && !pfTransfer(PF_ARG_COPY,parameters,0,0)) return 0;
  for (int i=0; !vector && !grouped && i<parameters; i++) {
    if (object) local(i);
    else {
      local(6); emit(0x50); emit(4); emit(0x7e);
      integer(CB_ARGUMENT); integer(i); local(i); integer(PACKED_ARGUMENT); service(3);
      emit(5); local(i); emit(11);
    }
    narrow(fn->type[i]); setlocal(7+i);
  }
  if (object && !vector && fn->argc==7) {
    // Parameter six has been copied to its ordinary HolyC local.
    // Restore the depth local, leaving external invocations at zero.
    int slot=unitDepthSlot();
    if (!slot) return 0;
    emit(0x23); emit(slot-1); setlocal(6);
    integer(0); emit(0x24); emit(slot-1);
  }
  // Take addresses consistently even for uses before the address-taking
  // expression. Arguments are copied once, after their declared narrowing.
  int frame=0;
  for (int i=0; i+3<n; i++)
    if (ops[i].op==IC_RBP && ops[i+1].op==IC_IMM_I64 &&
        ops[i+2].op==IC_ADD && (ops[i+3].op==IC_ADDR || ops[i+3].op==IC_HOLYC_TYPECAST ||
        (i+4<n && ops[i+3].op==IC_IMM_I64 && !ops[i+3].data && ops[i+4].op==IC_ADD)))
      for (int j=0; j<fn->vars; j++)
        if (fn->offset[j]==(I64)ops[i+1].data &&
            (ops[i+3].op!=IC_IMM_I64 || pfParts(fn->type[j],packedType(ops[i+4].cls)-PTR))) {
          // PrsUnaryModifier casts the *address* of an lvalue before
          // dereferencing it. Give it real storage, just as with '&'.
          if (!storage[j].bytes) storage[j].bytes=width(fn->type[j]);
          if (ops[i+3].op==IC_HOLYC_TYPECAST) {
            int view=packedType(ops[i+3].cls)-PTR;
            if (!pfType(view) || width(view)>storage[j].bytes) return 0;
          }
        }
  for (int j=0; j<fn->vars; j++) {
    if (storage[j].bytes<0) continue; // argv points into the caller's vector
    int fill=j>=parameters && *world.guest_sys_var_init_flag;
    if (!storage[j].bytes) {
      if (fill) {
        if (!pfLocalInit(width(fn->type[j]),0)) return 0;
        narrow(fn->type[j]); setlocal(7+j);
      }
      continue;
    }
    frame=1;
    integer(PACKED_STORAGE);
    if (fill) {
      if (!pfLocalInit(storage[j].bytes,1)) return 0;
      service(4);
    } else {
      integer(storage[j].bytes); local(PF_FRAME);
      if (j<parameters) local(7+j);
      else integer(0);
      service(3);
    }
    setlocal(PF_FRAME);
    local(PF_FRAME); integer(0xffffffffLL); emit(131); setlocal(7+j);
  }
  // Forward jumps use relative block depths. Back edges and lexical
  // subroutines re-enter the dispatcher through the execution guard.
  emit(3); emit(64);
  integer(STOP); service(0); emit(0x50); emit(4); emit(64);
  pfRelease(frame); integer(0); emit(15); emit(11);
  for (int i=0; i<=num; i++) { emit(2); emit(64); }
  local(PF_PC); emit(0xa7);
  branch(0x0e,num+1);
  for (int i=0; i<=num; i++) pfBranchDepth(i);
  emit(0); emit(11);
  int depth = num, sp = 0, calls = 0;
  PackedTry *active[16];
  int entered=0, nextTry=0;
  J.handlerDepth=0;
  PackedValue stack[PF_VALUES];
  PackedSignature *targets[16],prototypes[16];
  _Static_assert(ITEMS(unit.pending)==ITEMS(targets),"nested calls");
  int callStart[16], externalArgs[16]={0}, internal[16], compareKind = 0;
  for (int i=fn->record != 0; i<n-1 && !J.err; i++) {
    int op = ops[i].op;
    U64 data = ops[i].data;
    int at = J.offset;
    if (op == IC_NOP1 || op == IC_NOP2) continue;
    if (object) unitMark(ops[i].line,at);
    PackedTry *current=entered ? active[entered-1] : NULL;
    int protected=0;
    if (regionCount) {
      J.labelDepth=depth+1;
      J.handlerDepth=0;
      for (int k=0;k<entered;k++) if (i<active[k]->untry) {
        protected++;
        J.handlerDepth=active[k]->depth;
      }
    }
    if (nextTry<regionCount && i==regions[nextTry].begin) {
      PackedTry *t=regions+nextTry++;
      int handler=pfLabelIndex(labels,num,ops[t->handler].data);
      int untry=pfLabelIndex(labels,num,ops[t->untry].data);
      int id=findNative("SysTry");
      if (sp || calls || entered==ITEMS(active) || untry<num-depth ||
          handler!=untry+1 || id<0 || (current && t->done>=current->done)) return 0;
      t->depth=num-handler+1;
      active[entered++]=t;
      integer(NATIVE_ID+id);integer(handler+1);integer(untry+1);rawService(2);drop();
      i+=6;
    } else if (op == IC_LABEL) {
      if (sp || !depth) return 0;
      emit(11); depth--;
      if (current && i==current->untry) {
        pfUnwind(1);
        i+=4; // The normal path jumps over the catch.
      } else if (current && i==current->handler) {
        pfUnwind(1);
        integer(EXCEPT_ENTER);service(0);emit(0xa7);emit(4);emit(64);
        pfUnwind(protected);pfRelease(frame);integer(0);emit(15);emit(11);
      }
    } else if (current && i==current->done-1) {
      if (op!=IC_RET || sp || calls) return 0;
      --entered;
      integer(EXCEPT_LEAVE);service(0);drop();
      pfPropagate(frame);
    } else if (op==IC_CALL_INDIRECT2 && current && !calls) {
      // A return in a protected statement contains a bare SysUntry
      // call per enclosing region. A catch has already removed its own.
      if (sp || i+entered>=n) return 0;
      for (int k=0;k<entered;k++)
        if (!pfTrySymbol(ops[i+k],"SysUntry",0)) return 0;
      pfUnwind(protected);
      i+=entered-1;
    } else if (op == IC_JMP || op == IC_BR_ZERO || op == IC_BR_NOT_ZERO) {
      int j=pfLabelIndex(labels,num,data);
      if (j<0 || sp != (op != IC_JMP)) return 0;
      if (sp) {
        if (stack[0].slot || !pfBranchIC(ops,i,0,stack,j,num,depth,object,0)) return 0;
      } else if (!pfDispatch(op,j,num,depth,0)) return 0;
      sp = 0;
    } else if (op==IC_SWITCH || op==IC_NOBOUND_SWITCH) {
      if (!i || sp!=2 || stack[0].slot || stack[1].slot ||
          ops[i-1].op!=IC_IMM_I64 || !pfSwitch(labels,num,depth,data,ops[i-1].data,op==IC_NOBOUND_SWITCH))
        return 0;
      sp=0;
    } else if (op==IC_SUB_CALL || op==IC_RET) {
      int j=pfLabelIndex(labels,num,op==IC_SUB_CALL ? data : ops[i+2].data);
      if (sp || j<0 || !pfDispatch(op,j,num,depth,labels[j].resume)) return 0;
      if (op==IC_SUB_CALL) { emit(11); depth--; }
    } else if (op==IC_MOV_FS || op==IC_MOV_GS) {
      // OptPass012 fuses the context pointer and a typed field read.
      int ty=packedType(ops[i].cls);
      if (sp>=PF_VALUES || !ty || !pfContextAccess(op,PF_TEMP+sp,ty,data)) return 0;
      stack[sp++]=(PackedValue){pfKind(ty),0,at};
    } else if (op == IC_RBP) {
      // Resolve the source frame reference against CMemberLst offsets.
      if (i+2 >= n || ops[i+1].op != IC_IMM_I64 || ops[i+2].op != IC_ADD ||
          sp >= PF_VALUES) return 0;
      int j = 0;
      while (j < fn->vars && fn->offset[j] != (I64)ops[i+1].data) j++;
      if (j == fn->vars) return 0;
      if (storage[j].bytes) {
        int shape=storage[j].shape.rank ? ITEMS(session->globals)+1+j : 0;
        if (!pfTransfer(PF_ADDRESS,PF_TEMP+sp,7+j,0)) return 0;
        stack[sp++]=(PackedValue){fn->type[j]+PTR,0,at,0,shape};
      } else stack[sp++] = (PackedValue){pfKind(fn->type[j]), j+1, at};
      i += 2;
    } else if (op == IC_DEREF) {
      if (!sp) return 0;
      PackedValue *v = stack+sp-1;
      if (v->slot) {
        int slotType=pfSlotType(fn,v->slot);
        v->loadedWord=slotType==2 || slotType==UINT64;
        v->kind = pfKind(slotType);
        if (v->slot<0) {pfGet(v->slot);setlocal(PF_TEMP+sp-1);}
        else if (!pfTransfer(PF_COPY,PF_TEMP+sp-1,6+v->slot,0)) return 0;
      } else {
        int ty = pfAddressType(*v,ops[i].cls);
        if (v->kind<PTR || !pfType(ty) || !pfTransfer(PF_LOAD,PF_TEMP+sp-1,PF_TEMP+sp-1,ty)) return 0;
        v->kind = pfKind(ty);
      }
      // IC_IMM_I64 may have held the address of a global. The loaded
      // value is not a compile-time constant, even for a scalar global.
      // An extent on the address bounds its source record or array.
      // A pointer read from it refers to a separate backing allocation.
      if (v->kind>=PTR) v->parts=0;
      v->slot = v->record = v->stride = v->literal = 0;
    } else if (op == IC_ADDR) {
      if (!sp) return 0;
      if (stack[sp-1].slot<0) return 0;
      if (stack[sp-1].slot) stack[sp-1].kind=fn->type[stack[sp-1].slot-1]+PTR;
      else if (stack[sp-1].kind<PTR) return 0;
    } else if (op==IC_ADDR_IMPORT) {
      if (!object || sp>=PF_VALUES) return 0;
      int id=pfDataImport(session,data);
      if (!id || ops[i].cls!=getWorld((U8 *)(U32)data+OFF_meta_gv_var_class,8)+sizeof world.cmp_types[0][0]) return 0;
      if (id==PACKED_SHARED) {
        char symbol[48];
        if (!packedName(symbol,getWorld((U8 *)(U32)data+OFF_meta_gv_import_name,8))) return 0;
        integer(PACKED_SHARED);
        if (!pfBytes((U8 *)symbol,StrLen(symbol)+1)) return 0;
        service(1);
        setlocal(PF_TEMP+sp);
        stack[sp++]=(PackedValue){.kind=2+PTR,.start=at,.parts=1};
        continue;
      }
      if (id>=GLOBAL_START) { integer(GET); integer(id); service(1); }
      else { integer(id); service(0); }
      setlocal(PF_TEMP+sp);
      int base=id>=GLOBAL_START ? guestRecords[id-GLOBAL_START].type : UINT32;
      stack[sp++]=(PackedValue){.kind=base+PTR,.start=at,
        .parts=id<GLOBAL_START ? ITEMS(strMaps[0]) : guestRecords[id-GLOBAL_START].count ?: 1};
    } else if (op==IC_ABS_ADDR) {
      PackedSignature *target=pfLookup(data);
      if (sp>=PF_VALUES || object || !target) return 0;
      integer(CB_PACKED+(target-packedSignatures)); setlocal(PF_TEMP+sp);
      stack[sp++]=(PackedValue){.kind=2,.start=at,.callback=target->record};
    } else if (op == IC_RIP) {
      if (sp>=PF_VALUES) return 0;
      emitLocation();
      setlocal(PF_TEMP+sp);
      stack[sp++] = (PackedValue){2,0,at};
    } else if (op == IC_STR_CONST) {
      if (sp >= PF_VALUES || !pfString(data)) return 0;
      setlocal(PF_TEMP+sp);
      stack[sp++] = (PackedValue){PTR+UINT8,0,at};
    } else if (op == IC_SIZEOF && i+1<n && ops[i+1].op==IC_MUL) {
      if (!sp || stack[sp-1].slot) return 0;
      stack[sp-1].scale = 1;
      i++;
    } else if (op == IC_SIZEOF || op == IC_IMM_I64 || op == IC_IMM_F64) {
      if (sp >= PF_VALUES) return 0;
      // PrsFunCall encodes even a floating default as IC_IMM_I64,
      // preserving its member class and the raw F64 bits.
      int kind = op == IC_IMM_F64 || ops[i].cls == scalarClass(RT_F64) ? RT_F64 :
                 ops[i].cls == scalarClass(RT_U64) ? UINT64 : 2;
      // Address of a project function. PrsUnaryTerm emits the address
      // of the private CHashFun.exe_addr and one dereference. Encode
      // the verified linked ID, never the temporary metadata address.
      if (guestCompilerPass && object && op==IC_IMM_I64 && i+1<n &&
          ops[i+1].op==IC_DEREF && data>=LA_FUN_exe_addr) {
        int key=internalByRecord(data-LA_FUN_exe_addr);
        if (key>=0) {
          const GuestInternalMeta *m=guestInternalData+key;
          int serviceId=pfInternalService(m);
          if (m->project<=0 || serviceId!=NATIVE_ID+m->project-1) return 0;
          if (!pfTransfer(PF_LITERAL,PF_TEMP+sp,serviceId,0)) return 0;
          stack[sp++]=(PackedValue){.kind=2,.start=at,.callback=(U32)world.internal_funs[key]};
          i++;
          continue;
        }
      }
      int record=0;
      if (op==IC_IMM_I64 && session->nglobals) {
        int ty=pfVariableType(session,data,ops[i].cls,&record);
        if (ty<0) return 0;
        if (ty && object) {
          U32 symbol=session->globals[record-1];
          int aggregate=pfAggregate(ty) ||
              (getWorld((U8 *)symbol+OFF_meta_gv_flags,8)&GUEST_GLOBAL_ARRAY);
          // Addressable globals in a data-bearing object need the same
          // per-instance allocation as its records. Pick storage on first
          // use. Keep later ordinary reads and stores on that allocation.
          // Never substitute the temporary compiler buffer's address.
          int address=unit.init && ops[i+1].op==IC_ADDR;
          int cell=unitCell(symbol,ty,data,aggregate || address);
          if (!cell) return 0;
          if (unit.cell[cell-1].bytes) {
            unitObjectAddress(cell-1);
            setlocal(PF_TEMP+sp);
            stack[sp++]=(PackedValue){ty+PTR,0,at,0,aggregate ? record : 0};
          } else stack[sp++]=(PackedValue){pfKind(ty),-cell,at};
          continue;
        }
        if (ty) kind=ty+PTR;
      }
      if (!(kind==RT_F64 && pfBuiltinReal(PF_TEMP+sp,data)) &&
          !pfTransfer(PF_LITERAL,PF_TEMP+sp,data,0)) return 0;
      stack[sp++] = (PackedValue){kind,0,at,0,record,0,
        op==IC_IMM_I64 && data>0 && data<=0x1000000 ? (int)data : 0};
      if(op==IC_IMM_I64 || op==IC_IMM_F64)stack[sp-1].literal=i+1;
    } else if (op == IC_END_EXP || op == IC_RETURN_VAL || op == IC_RETURN_VAL2) {
      if (!fn->record && op==IC_RETURN_VAL2 && !sp) {
        if (num) {
          // The final label of a compound statement produces no value.
          integer(0); setlocal(PF_RETURN); fn->result=1;
        }
        if (fn->result) continue;
      }
      if (sp != 1 || stack[0].slot) return 0;
      if (!fn->record) {
        fn->result = i && ops[i-1].op==IC_CALL_END && packedType(ops[i-1].cls)==1
                         ? 1 : stack[0].kind;
        local(PF_TEMP); setlocal(PF_RETURN);
      } else if (op == IC_RETURN_VAL) {
        if (width(fn->result)==8 && pfKind(fn->result)==stack[0].kind) {
          if (!pfTransfer(PF_RETURN_SLOT,PF_RETURN,PF_TEMP,0)) return 0;
        } else {
          local(PF_TEMP); pfConvert(stack[0].kind, fn->result); setlocal(PF_RETURN);
        }
      }
      sp = 0;
    } else if (op >= IC__PP && op <= IC_MM_) {
      if (!sp) return 0;
      int slot = stack[sp-1].slot, temp = PF_TEMP+sp-1;
      int ty = slot ? pfSlotType(fn,slot) : pfAddressType(stack[sp-1],ops[i].cls);
      if (!pfType(ty) || (!slot && stack[sp-1].kind<PTR)) return 0;
      // The fused instruction consumes the value and branches in a
      // single pass. Narrow, indirect and pointer lvalues still require
      // checked writeback before the branch can inspect the result.
      _Static_assert(PF_PC==110 && PF_TEMP==56,"passbackend.py decrement slots");
      if (op==IC_MM_ && sp==1 && slot>0 && ty<PTR && ty!=REAL_T &&
          width(ty)==8 && pfBranchTest(ops[i+1].op)) {
        int j=pfLabelIndex(labels,num,ops[i+1].data);
        if (j<0 || !pfBranchIC(ops,i+1,0,stack,j,num,depth,object,slot)) return 0;
        i++; sp=0; packedSteps++;
        continue;
      }
      int fold=pfPostFold(ops+i,n-i,ty,slot,fn,storage);
      if (!pfStep(ops+i,slot,temp,ty,fold)) return 0;
      i+=fold;
      stack[sp-1] = (PackedValue){pfKind(fold ? ty-PTR : ty),0,stack[sp-1].start};
    } else if (op == IC_ASSIGN || (op >= IC_SHL_EQU && op <= IC_SUB_EQU)) {
      if (sp < 2 || stack[sp-1].slot) return 0;
      int slot = stack[sp-2].slot, kind = stack[sp-1].kind, temp = PF_TEMP+sp-2;
      int ty = slot ? pfSlotType(fn,slot) : pfAddressType(stack[sp-2],ops[i].cls);
      // LexFirstRem receives its optional length address as an I64.
      // For a simple store through a loaded word use the lvalue's
      // width from the IC and the same checked MEM_UPDATE as a pointer.
      int wordAddress=op==IC_ASSIGN && stack[sp-2].loadedWord &&
          (stack[sp-2].kind==2 || stack[sp-2].kind==UINT64) && ty==2;
      if (!pfType(ty) || (!slot && stack[sp-2].kind<PTR && !wordAddress)) return 0;
      if (op==IC_ASSIGN) {
        int used=!fn->record || ops[i+1].op!=IC_END_EXP;
        if (!pfAssign(slot,temp,ty,kind,used)) return 0;
        if (used) setlocal(temp);
        --sp;
        stack[sp-1] = (PackedValue){pfKind(ty),0,stack[sp-1].start};
        continue;
      }
      int move=ty>=PTR && (op==IC_ADD_EQU || op==IC_SUB_EQU);
      if (!slot) { integer(MEM_UPDATE); local(temp); integer(signedWidth(ty)); }
      int left=pfKind(ty);
      // The right operand of an integer update can be an address
      // (e.g. rip2+=buf). Its numeric value is already in a word.
      if ((guestCompilerPass || compilerSealed) && (left==2 || left==UINT64) && kind>=PTR) kind=2;
      if ((left==2 || left==UINT64) && (kind==2 || kind==UINT64)) {
        // The local itself, or a single load into PF_OLD for a global
        // or checked address. Preserve temp for the eventual store.
        if (!slot) { local(temp); readAt(ty); setlocal(PF_OLD); }
        else if (slot<0) { pfGet(slot); setlocal(PF_OLD); }
        PackedValue target={.kind=left,.slot=slot};
        if (!pfInteger(ops,i,temp,target,stack[sp-1])) return 0;
        kind=J.kind;
      } else if ((left==RT_F64 || kind==RT_F64) && left<PTR && kind<PTR &&
                 (op==IC_ADD_EQU || op==IC_SUB_EQU || op==IC_MUL_EQU ||
                  op==IC_DIV_EQU || op==IC_MOD_EQU)) {
        if (!slot) {local(temp);readAt(ty);setlocal(PF_OLD);}
        else if (slot<0) {pfGet(slot);setlocal(PF_OLD);}
        if (!pfRealMath(pfAssignment(op),temp,left,kind,1,slot)) return 0;
        kind=J.kind;
      } else {
        if (move) integer(PACKED_OFFSET);
        if (slot) pfGet(slot);
        else { local(temp); readAt(ty); }
        local(temp+1);
        if (move) {
          integer(stack[sp-1].scale ? width(ty-PTR) : 1);
          integer(op==IC_SUB_EQU); service(4);
          kind=ty;
        } else {
          // A project rebuild may not use the prompt binary emitter.
          if (guestCompilerPass || compilerSealed) return 0;
          typedBin(pfAssignment(op),pfKind(ty),kind);
          kind = J.kind;
        }
      }
      pfConvert(kind,ty);
      if (slot) {pfSet(slot); pfGet(slot);}
      else {integer('='); service(4);}
      setlocal(temp);
      --sp;
      stack[sp-1] = (PackedValue){pfKind(ty),0,stack[sp-1].start};
    } else if (op==IC_SET_RAX) {
      // A function-pointer expression precedes its call arguments. Keep
      // its value in the Wasm operand slot across nested argument calls.
      if (!sp || stack[sp-1].slot || i+3>=n || ops[i+1].op!=IC_NOP2 ||
          ops[i+2].op!=IC_CALL_START || ops[i+3].op!=IC_PUSH_REGS) return 0;
    } else if (op == IC_CALL_START) {
      if (calls == ITEMS(targets)) return 0;
      if (pfCallPass(callPass,calls,op,sp)!=sp) return 0;
      if (i>=2 && ops[i-2].op==IC_SET_RAX) {
        int j=0;
        while (j<fn->vars && storage[j].prototype!=data) j++;
        PackedLocal params[PF_LOCALS]={0};
        if (j==fn->vars || !data || !pfSignature(data,prototypes+calls,params)) return 0;
        callStart[calls]=stack[sp-1].start;
        targets[calls]=prototypes+calls;
        calls++;
        i++;
        continue;
      }
      int id=internalByRecord(data);
      if (id>=0) {
        internal[calls]=id;
        callStart[calls]=at;
        targets[calls++]=NULL;
        continue;
      }
      PackedSignature *target = data == fn->record ? fn :
                                object ? unitLookup(data) : pfLookup(data);
      if (object && !target) {
        PackedLocal params[PF_LOCALS]={0};
        target=unit.pending+calls;
        if (!pfSignature(data,target,params) || target->argc+2*target->variadic!=target->vars) return 0;
      }
      if (!target) return 0;
      callStart[calls] = at;
      targets[calls++] = target;
    } else if ((op>=IC_SQR && op<=IC_ATAN) ||
               (calls && !targets[calls-1] && internal[calls-1]>=0 &&
                guestInternalData[internal[calls-1]].op==op)) {
      int enclosed = op<IC_SQR || op>IC_ATAN;
      int id = enclosed ? internal[calls-1] : pfInternalOp(op);
      // Only fuse a test directly consumed by the next branch. A call
      // end carries no operand and can therefore intervene.
      int next=i+1, test=0;
      if (enclosed && ops[next].op==IC_CALL_END) next++;
      if (op>=IC_BT && op<=IC_LBTC && sp==2 && next<n && pfBranchTest(ops[next].op))
        test=ops[next].op;
      // ToF64 followed by negation is a producer/consumer pair.
      // Keep the normal call-end validation and fuse only same-line IC.
      if (op==IC_TO_F64 && sp && stack[sp-1].kind!=RT_F64 &&
          next<n && ops[next].op==IC_UNARY_MINUS && ops[next].line==ops[i].line) {
        stack[sp-1].negate=1;
        ops[next].op=IC_NOP1;
      }
      // Link a same-line inline template to its producer. A second
      // service call would need another argument setup, so emit it separately.
      int follow=!enclosed && i+1<n && ops[i+1].op>=IC_SQR && ops[i+1].op<=IC_SQRT &&
                 ops[i+1].line==ops[i].line ? ops[i+1].op : 0;
      if (id<0 || !pfInternal(id,fn,stack,sp,ops,test,follow)) return 0;
      if (follow) ops[i+1].op=IC_NOP1;
      if (test) ops[next].op=IC_BR_NOT_ZERO;
      const GuestInternalMeta *m=guestInternalData+id;
      sp-=m->argc;
      int start=enclosed ? callStart[calls-1] : stack[sp].start;
      int ty=packedType((U32)guestClassAt(m->result,m->stars));
      if (enclosed) internal[calls-1]=~id;
      setlocal(PF_TEMP+sp);
      stack[sp++]=(PackedValue){pfKind(ty),0,start};
    } else if (op==IC_CALL_INDIRECT2 && calls && !targets[calls-1]) {
      int id=internal[calls-1];
      if (id<0 || data!=(U32)world.internal_funs[id]+OFF_meta_fun_exe_addr) return 0;
      const GuestInternalMeta *m=guestInternalData+id;
      int base=pfCallBase(callPass,calls);
      if (base<0 || base>sp || base>=PF_VALUES) return 0;
      int operands=sp-base;
      if (m->op==-2) {
        if (pfAdamDiagnostic(m)) {
          // Check before building a transient vararg vector. A busy
          // target has raised JobBusy and owns no new job or buffer.
          integer(PACKED_ADAM_READY); service(0); emit(0x50);
          emit(4); emit(64);
          pfRelease(frame); integer(0); emit(15); emit(11);
        }
        if (!pfPrint(m,stack,sp,operands)) return 0;
      } else if (m->op>=0 || operands!=m->argc || !pfExternal(m,fn,stack,sp)) return 0;
      if (J.handlerDepth) propagateException();
      else if (equal(m->name,"throw")) {
        // KExcept's linked throw has written the task exception state.
        // Do not run even one more guest statement in this frame.
        pfRelease(frame);
        integer(0); emit(15);
      }
      sp=base;
      externalArgs[calls-1]=operands;
      int ty=packedType((U32)guestClassAt(m->result,m->stars));
      internal[calls-1]=~id;
      setlocal(PF_TEMP+sp);
      stack[sp++]=(PackedValue){pfKind(ty),0,callStart[calls-1]};
    } else if (op==IC_CALL_INDIRECT) {
      if (!calls || targets[calls-1]!=prototypes+calls-1) return 0;
      PackedSignature *target=targets[calls-1];
      int base=pfCallBase(callPass,calls)-1;
      if (target->variadic || target->argc>PF_ARGS || base<0 || data!=target->argc*8 || sp!=base+1+target->argc) return 0;
      for (int j=0; j<target->argc; j++) {
        if (stack[--sp].slot) return 0;
        local(PF_TEMP+sp); pfConvert(stack[sp].kind,target->type[j]); setlocal(PF_TEMP+sp);
      }
      if (!pfInvokeIC(op,target->argc,0,0,PF_TEMP+base)) return 0;
      pfPropagate(frame); setlocal(PF_TEMP+base);
      stack[base]=(PackedValue){pfKind(target->result),0,callStart[calls-1]};
    } else if (op == IC_CALL || op == IC_CALL_INDIRECT2) {
      if (!calls || !targets[calls-1] || targets[calls-1]==prototypes+calls-1) return 0;
      PackedSignature *target = targets[calls-1];
      int base=pfCallBase(callPass,calls);
      if (base<0 || base>=PF_VALUES) return 0;
      int operands=sp-base, extra=operands-target->argc-1;
      int byVector=target->variadic || target->argc>(guestCompilerPass ? 6 : PF_DIRECT_ARGS);
      if (target->variadic) {
        if (!object || extra<0 || operands>ARG_LIMIT+1) return 0;
        for (int j=base;j<sp;j++) if (stack[j].slot) return 0;
        externalArgs[calls-1]=operands;
      } else if (operands!=target->argc) return 0;
      if (!object && target != fn) {
        integer(PACKED_INVOKE); integer(target->module);
      } else {
        local(6); integer(128); emit(0x5a); emit(4); emit(64);
        pfRelease(frame); integer(0); emit(15); emit(11);
      }
      for (int j=0; j<target->argc; j++) {
        if (stack[--sp].slot) return 0;
        local(PF_TEMP+sp); pfConvert(stack[sp].kind,target->type[j]);
      }
      if (target->variadic) {
        // PrsFunCall emits the tail in reverse order followed by argc
        // and the fixed operands. Keep the extra words' exact bit patterns.
        --sp;
        while (sp>base) local(PF_TEMP+--sp);
        packArguments(target->argc,1,extra,0);
      } else if (byVector) packArguments(target->argc,0,0,0);
      if (!object && target != fn) {
        if (!pfInvokeIC(op,target->argc+1,0,0,0)) return 0;
      } else {
        int pendingCall=object && target==unit.pending+calls-1;
        if (pendingCall && (op!=IC_CALL_INDIRECT2 ||
            data!=target->record+LA_FUN_exe_addr)) return 0;
        int index=pendingCall ? unit.count+1 : object ? target->module : 1;
        int arity=byVector ? 1 : target->argc;
        if ((arity<7 && !pfAdjust(arity-6)) ||
            !pfInvokeIC(IC_CALL,arity,index,object ? unit.count+1 : 1,0) ||
            (pendingCall && !unitDeferCall(target))) return 0;
        if (byVector) releaseArguments();
      }
      pfPropagate(frame);
      setlocal(PF_TEMP+sp);
      stack[sp++] = (PackedValue){pfKind(target->result),0,callStart[calls-1]};
    } else if (op == IC_CALL_END) {
      if (!calls) return 0;
      int base=pfCallPass(callPass,calls,op,sp);
      if (base<0) return 0;
      --calls;
      // An indirect call replaces the function pointer. Other calls
      // append one Wasm result to the restored operand stack.
      if (targets[calls]==prototypes+calls) --base;
      if (base<0 || base>=PF_VALUES || sp!=base+1) return 0;
      sp=base+1;
      if (targets[calls] ? targets[calls]->record!=data :
          internal[calls]>=0 || internalByRecord(data)!=~internal[calls]) return 0;
    } else if (op == IC_ADD_RSP1 || op == IC_ADD_RSP) {
      if (!calls) return 0;
      if (targets[calls-1]) {
        if (targets[calls-1]==prototypes+calls-1 && op==IC_ADD_RSP) {
          if (data!=8) return 0;
        } else if (data!=8*(targets[calls-1]->variadic ?
                    externalArgs[calls-1] : targets[calls-1]->argc)) return 0;
      } else {
        if (internal[calls-1]>=0) return 0;
        const GuestInternalMeta *m=guestInternalData+~internal[calls-1];
        if (m->op>=0 || data!=8*externalArgs[calls-1]) return 0;
      }
    } else if (op==IC_SHL_CONST || op==IC_SHR_CONST) {
      // PrsFunCall can run OptPass012 on the arguments. It folds a
      // power-of-two multiplier (e.g. n*sizeof(F64)) into a shift
      // carrying its own immediate, with no second stack operand.
      if (!sp || stack[sp-1].slot || stack[sp-1].kind==RT_F64 ||
          stack[sp-1].kind>=PTR) return 0;
      PackedValue count={.kind=2,.literal=i+1};
      if (!pfInteger(ops,i,PF_TEMP+sp-1,stack[sp-1],count)) return 0;
      setlocal(PF_TEMP+sp-1);
      stack[sp-1]=(PackedValue){J.kind,0,stack[sp-1].start};
    } else if (op == IC_NOT || op == IC_COM || op == IC_UNARY_MINUS ||
               op == IC_HOLYC_TYPECAST) {
      if (!sp || stack[sp-1].slot) return 0;
      int temp = PF_TEMP+sp-1;
      PackedValue operand=stack[sp-1];
      stack[sp-1].literal=0;
      if (op == IC_HOLYC_TYPECAST) {
        int ty = packedType(ops[i].cls);
        if (!pfType(ty)) return 0;
        stack[sp-1].kind = pfKind(ty);
        if (!pfTransfer(PF_CAST,0,temp,ty)) return 0;
        narrow(ty);
      } else if (op == IC_NOT) {
        if (!pfLogic(op,temp,operand,(PackedValue){0},0,
                     operand.literal ? ops[operand.literal-1].data : 0)) return 0;
        stack[sp-1].kind = 2;
      } else if (op==IC_UNARY_MINUS && operand.kind==RT_F64 &&
                 ops[i+1].op==IC_TO_I64 && ops[i+1].line==ops[i].line) {
        // Defer this sign change until the consuming conversion can
        // invoke CmpNoteFloatOp on both records in the same pass.
        stack[sp-1]=operand;
        stack[sp-1].negate=1;
        continue;
      } else if (!pfUnary(op,temp,operand,ops)) return 0;
      setlocal(temp);
    } else if (op == IC_PUSH_CMP) {
      // The middle operand in a comparison chain is evaluated once.
      if (!compareKind || sp == PF_VALUES) return 0;
      local(PF_COMPARE); setlocal(PF_TEMP+sp);
      stack[sp++] = (PackedValue){compareKind,0,at};
      compareKind = 0;
    } else if (op == IC_AND_AND || op == IC_OR_OR || op == IC_XOR_XOR) {
      if (sp < 2 || stack[sp-2].slot || stack[sp-1].slot) return 0;
      --sp;
      PackedValue lhs = stack[sp-1], rhs = stack[sp];
      if (!pfLogic(op,PF_TEMP+sp-1,lhs,rhs,object,0)) return 0;
      stack[sp-1].kind = 2;
      stack[sp-1].literal=0;
    } else if (op==IC_MUL && ops[i+1].op==IC_ADD && sp>=3 &&
               stack[sp-3].record && stack[sp-2].stride &&
               ops[i].cls==ops[i+1].cls && packedType(ops[i].cls)>=PTR) {
      // PrsUnaryModifiers emits the byte stride before the subscript and
      // then MUL, ADD. Check each axis against its CArrayDim before adding.
      PackedValue *base=stack+sp-3;
      Sym array;
      if (base->record>(int)ITEMS(session->globals)) {
        int j=base->record-ITEMS(session->globals)-1;
        array.type=fn->type[j];
        array.shape=storage[j].shape;
      } else if (base->record<0) {
        Field *field=&J.fields[-1-base->record];
        array.type=field->type;
        array.shape=field->shape;
      } else if (!packedBinding((U8 *)session->globals[base->record-1],&array)) return 0;
      if (base->axis>=array.shape.rank || stack[sp-1].slot) return 0;
      int axis=base->axis++, step=width(array.type)*array.shape.dims[axis].total_cnt;
      if (step!=stack[sp-2].stride) return 0;
      integer(MEM_INDEX); local(PF_TEMP+sp-3); local(PF_TEMP+sp-1);
      integer(step); integer(array.shape.dims[axis].cnt); service(4);
      sp-=2; setlocal(PF_TEMP+sp-1);
      if (base->axis==array.shape.rank) base->record=0;
      i++;
    } else if (op==IC_MUL && ops[i+1].op==IC_ADD && sp>=3 &&
               stack[sp-3].kind>=PTR && stack[sp-2].stride &&
               ops[i].cls==ops[i+1].cls && packedType(ops[i].cls)>=PTR) {
      // A decayed pointer has no CArrayDim left. Bound the unscaled
      // subscript against its backing allocation, before it could wrap.
      PackedValue *base=stack+sp-3;
      if (base->slot || stack[sp-1].slot ||
          stack[sp-2].stride!=width(base->kind-PTR)) return 0;
      if (base->parts) {
        // Bound scalar union views and native member arrays to their
        // own length, even in a larger enclosing allocation.
        integer(MEM_INDEX); local(PF_TEMP+sp-3); local(PF_TEMP+sp-1);
        integer(stack[sp-2].stride); integer(base->parts); service(4);
        base->parts=0;
      } else {
        integer(PACKED_OFFSET); local(PF_TEMP+sp-3); local(PF_TEMP+sp-1);
        integer(stack[sp-2].stride); integer(0); integer(1); service(5);
      }
      sp-=2; setlocal(PF_TEMP+sp-1);
      i++;
    } else if (op==IC_ADD && sp>=2 && i && ops[i-1].op==IC_IMM_I64 &&
               (pfAggregate(stack[sp-2].kind-PTR) || pfMeta(stack[sp-2].kind-PTR) ||
                (!ops[i-1].data && pfParts(stack[sp-2].kind-PTR,packedType(ops[i].cls)-PTR))) &&
               // A folded stride on a pointer-to-record expression
               // can share its IC classes with a member displacement.
               // Adding whole records of exactly the same type is
               // checked by PACKED_OFFSET below, not member lookup.
               !(stack[sp-2].kind==packedType(ops[i].cls) &&
                 width(stack[sp-2].kind-PTR)>0 &&
                 (I64)ops[i-1].data%width(stack[sp-2].kind-PTR)==0) &&
               ops[i-1].cls==ops[i].cls &&
               packedType(ops[i].cls)>=PTR) {
      // PrsUnaryModifiers emits the member byte offset followed by ADD.
      // Validate the parent record before applying it. A negative record
      // selects an array field's dimensions for subsequent subscripts.
      PackedValue *base=stack+sp-2;
      if (base->slot || stack[sp-1].slot) return 0;
      int parent=base->kind-PTR, type=packedType(ops[i].cls)-PTR;
      int size=width(parent), shape=0;
      U64 offset=ops[i-1].data;
      if (!size) return 0;
      if (pfIntView(parent)) {
        base->parts=pfParts(parent,type);
        if (!base->parts || offset) return 0;
      } else if (vectorType(parent)) {
        // KernelA's CD2/CD3 variants and Complex have homogeneous
        // components. Check the typed member offset before using it.
        if (type!=vectorItem(parent) || offset>=size || offset%width(type)) return 0;
      } else if (pfMeta(parent)) {
        if (guestCompilerPass && type==1 && offset==size && ops[i+1].op==IC_ADDR) {
          // CVI2.base is a U0 marker for variable payload storage.
          // Check the declaring class and require a real first byte.
          const NativeClass *rec=nativeClasses+(parent-256);
          int k=rec->begin;
          while(k<rec->end && (nativeFields[k].offset!=offset || nativeFields[k].type!=1)) k++;
          if (k==rec->end) return 0;
          size++;
        } else {
          int count=pfMetaField(parent,type,offset);
          if (!count) return 0;
          // The last IC links back to CCodeCtrl.coc_head. That sentinel
          // is exactly a CIntermediateCodeBase. Check the declaring
          // record for inherited fields, the full node for every other field.
          if (guestCompilerPass && parent==nativeType("CIntermediateCode")) {
            int header=nativeType("CIntermediateCodeBase");
            if (header && pfMetaField(header,type,offset)==1) size=width(header);
          }
          // CCodeCtrl.coc_next_misc and coc_last_misc form a CQue
          // sentinel. Only the two link pointers share this layout.
          if (guestCompilerPass && type==parent+PTR && (offset==0 || offset==8) &&
              parent==nativeType("CCodeMisc"))
            size=width(nativeType("CQue"));
          if (count>1) base->parts=count;
        }
      } else {
        if (!isClass(parent) || parent-CLASS_T>=J.ns) return 0;
        Structure *record=J.structs+(parent - CLASS_T);
        if (record->first<0 && (packedType(record->packedAddress)!=parent ||
            record->first<0)) return 0;
        int index=record->first;
        while (index<record->last && (J.fields[index].type!=type ||
               J.fields[index].offset!=offset)) index++;
        if (index==record->last) return 0;
        // Hash chains mix subclasses. A CHash field only needs a live
        // CHash prefix. A derived field still requires its full owner.
        size=J.fields[index].declaringBytes;
        if (size<=0 || size>record->n) return 0;
        if (J.fields[index].shape.rank) {
          shape=-1-index;
          // A flexible last member starts one past the fixed prefix.
          // Require space for its first element before forming a pointer.
          if (offset==size) size+=width(type);
        }
      }
      if (!pfAddress(PF_TEMP+sp-2,size)) return 0;
      base->kind=type+PTR;
      base->axis=0;
      base->record=shape;
      --sp;
    } else if ((op >= IC_POWER && op <= IC_SUB) || (op >= IC_EQU_EQU && op <= IC_LESS_EQU) ||
               op == IC_SHL || op == IC_SHR) {
      if (sp < 2 || stack[sp-2].slot || stack[sp-1].slot) return 0;
      int integerPair=(stack[sp-2].kind==2 || stack[sp-2].kind==UINT64) &&
                      (stack[sp-1].kind==2 || stack[sp-1].kind==UINT64);
      int selected=(op==IC_MUL && integerPair) ||
          (op>=IC_EQU_EQU && op<=IC_LESS_EQU &&
           (integerPair || (stack[sp-2].kind==RT_F64 && stack[sp-1].kind==RT_F64)));
      int branchAt=0;
      if (ops[i].flags & LA_ICF_PUSH_CMP) {
        if (compareKind) return 0;
        if (!selected) {local(PF_TEMP+sp-1); setlocal(PF_COMPARE);}
        compareKind = stack[sp-1].kind;
      }
      --sp;
      PackedValue lhs = stack[sp-1], rhs = stack[sp];
      if (((op==IC_ADD || op==IC_SUB) && lhs.kind>=PTR && rhs.kind<PTR) ||
          (op==IC_ADD && rhs.kind>=PTR && lhs.kind<PTR)) {
        // PrsAddOp marks integer offsets with IC_SIZEOF. Other offsets
        // (e.g. member displacements) are bytes already.
        int reverse=rhs.kind>=PTR;
        J.kind=reverse ? rhs.kind : lhs.kind;
        integer(PACKED_OFFSET);
        local(PF_TEMP+sp-1+reverse); local(PF_TEMP+sp-reverse);
        integer((reverse ? lhs : rhs).scale ? width(J.kind-PTR) : 1);
        integer(op==IC_SUB); service(4);
      } else if (op==IC_POWER || (op==IC_MOD && (lhs.kind==RT_F64 || rhs.kind==RT_F64))) {
        if (!pfRealMath(op,PF_TEMP+sp-1,lhs.kind,rhs.kind,0,0)) return 0;
      } else if (integerPair && op==IC_AND && sp==1 && pfBranchTest(ops[i+1].op)) {
        if (!pfAndBranch(ops,ops[i+1].op,lhs,rhs)) return 0;
        // The source selector has already applied the branch polarity.
        ops[i+1].op=IC_BR_NOT_ZERO;
      } else if (integerPair && (op==IC_DIV || op==IC_MOD || op==IC_SHL || op==IC_SHR ||
                 (op>=IC_AND && op<=IC_SUB))) {
        if(!pfInteger(ops,i,PF_TEMP+sp-1,lhs,rhs))return 0;
      } else if (selected && op!=IC_MUL && sp==1 && (branchAt=pfComparisonTest(ops,i,n))) {
        // A comparison consumed immediately by a branch can leave its
        // Wasm i32 predicate on the stack. Keep other results as i64.
        int target=pfLabelIndex(labels,num,ops[branchAt].data);
        if (!pfBranchIC(ops,i,branchAt-i,stack,target,num,depth,object,0)) return 0;
        sp=0;
        if (!(ops[i].flags&LA_ICF_PUSH_CMP)) i=branchAt;
        continue;
      } else if (selected) {
        if(!pfSelect(ops,i,PF_TEMP+sp-1,lhs,rhs))return 0;
      } else if (lhs.kind==RT_F64 && rhs.kind==RT_F64 &&
                 (op==IC_ADD || op==IC_SUB || op==IC_MUL || op==IC_DIV)) {
        if(!pfFloat(ops,i,PF_TEMP+sp-1,lhs,rhs))return 0;
      } else {
        // A pointer comparison or pointer difference consumes integer
        // words. Keep address movement on PACKED_OFFSET above, and use
        // the installed selector for word operations during a rebuild.
        if (guestCompilerPass || compilerSealed) {
          int reg=PF_TEMP+sp-1;
          if (lhs.kind>=PTR) lhs.kind=2;
          if (rhs.kind>=PTR) rhs.kind=2;
          int real=lhs.kind==RT_F64 || rhs.kind==RT_F64;
          if (real) {
            pfRealOperand(reg,lhs.kind);
            pfRealOperand(reg+1,rhs.kind);
            lhs.kind=rhs.kind=RT_F64;
            lhs.literal=rhs.literal=0;
          }
          if (real && (op==IC_ADD || op==IC_SUB || op==IC_MUL || op==IC_DIV)) {
            if (!pfFloat(ops,i,reg,lhs,rhs)) return 0;
          } else if (op==IC_MUL || (op>=IC_EQU_EQU && op<=IC_LESS_EQU)) {
            if (!pfSelect(ops,i,reg,lhs,rhs)) return 0;
          } else {
            // Bitwise real operations consume the promoted F64 payload.
            if (real) lhs.kind=rhs.kind=2;
            if (!pfInteger(ops,i,reg,lhs,rhs)) return 0;
            if (real) J.kind=RT_F64;
          }
        } else {
          local(PF_TEMP+sp-1); local(PF_TEMP+sp);
          typedBin(op,lhs.kind,rhs.kind);
        }
      }
      setlocal(PF_TEMP+sp-1);
      stack[sp-1] = (PackedValue){J.kind,0,lhs.start};
    } else return 0;
  }
  if (entered || nextTry!=regionCount || sp || calls || depth || compareKind || J.err) return 0;
  emit(11);
  pfRelease(frame); local(PF_RETURN); emit(11);
  return object ? J.offset : programModule();
}

// A packed queue has already been parsed into typed IC. Clear the
// emitter state and spelling index, leaving the full-program parser's
// token, declaration, import, class and continuation tables untouched.
// Their counts are reset and packedLayout initializes each used entry.
static void beginPackedEmitter(void) {
  #define CLEAR_PART(a,b) memset(&J.a,0,__builtin_offsetof(__typeof__(J),b)-__builtin_offsetof(__typeof__(J),a))
  CLEAR_PART(spellingSlots,defineStart);
  CLEAR_PART(streamOptions,defaults);
  J.nImports=J.nImportValues=J.nPending=J.nExtern=0;
  CLEAR_PART(layoutActive,str);
  CLEAR_PART(drawOwner,pausedLocals);
  #undef CLEAR_PART
  J.offset=J.objectModule=J.trackCarry=J.siteCount=0;
  J.pendingBytes=J.scannedSource=0;
  J.source=NULL;
  J.out=J.main;
}
static U32 emitPackedFunction(LexSession *session, U8 *head, U64 record, I64 sizeOut, I64 typeOut, int object) {
  if (jitDepth+1 >= COMPILER_LEVELS) return 0;
  // Reject a saturated address catalog instead of lowering a missed
  // global as an immediate pointer into the compiler's private heap.
  if (object && session->nglobals>=ITEMS(session->globals)) return 0;
  // OptPass012 is one large V5.03 procedure, including its switch bodies.
  static PackedOp ops[32768];
  int n = 0;
  U64 next = getWorld(head,8), prev = (U32)head;
  while (next != (U32)head) {
    if (!next || next > 0xffffffffU || n == ITEMS(ops)) return 0;
    U8 *p = (U8 *)(U32)next;
    if (MSize(p) != LA_IC_SIZE || getWorld(p + OFF_meta_ic_last,8) != prev) return 0;
    ops[n++] = (PackedOp){getWorld(p+OFF_meta_ic_ic_code,2),
                          getWorld(p+OFF_meta_ic_ic_data,8),
                          getWorld(p+OFF_meta_ic_ic_class,8),
                          getWorld(p+OFF_meta_ic_ic_flags,8),
                          getWorld(p+OFF_meta_ic_ic_line,8)};
    prev = next;
    next = getWorld(p+OFF_meta_ic_next,8);
  }
  if (prev != getWorld(head+8,8)) return 0;
  ++jitDepth;
  beginPackedEmitter();
  J.objectModule=object;
  if (!object && env && !pfLoadClasses(env)) {--jitDepth;return 0;}
  if (!object && !record && session->cc.def_count) {
    copyLexDefs(displayMacros+jitDepth,&session->cc);
    J.numDefines=session->cc.def_count;
  }
  PackedSignature fn = {0};
  PackedLocal storage[PF_LOCALS]={0};
  int valid = !record || pfSignature(record,&fn,storage);
  if (object) {
    fn.module = unit.count + 1;
    unitBeginLines(session,record);
  }
  PackedCallPass *callPass=NULL;
  for (int i=0;valid && i<n;i++) if (ops[i].op==IC_CALL_START) {
    callPass=(PackedCallPass *)CAlloc(sizeof *callPass,Fs);
    if (!callPass) valid=0;
    break;
  }
  int size = valid ? pfEmit(session,&fn,ops,n,object,storage,callPass) : 0;
  Free((U8 *)callPass);
  U32 ptr = object ? unitAppend(&fn,size)
                   : saveModule(size, fn.result==1 ? LX_RT_I0 : fn.result==RT_F64 ? RT_F64 : RT_I64, typeOut, -1, record);
  --jitDepth;
  if (ptr && sizeOut) putWorld((U8 *)(U32)sizeOut,size,8);
  if (ptr && record && !object) {
    for (int i=0; i<ITEMS(guestExpressions); i++)
      if (ptr == (U32)guestExpressions[i].guest) {
        fn.module = ptr;
        packedSignatures[i] = fn;
        break;
      }
    packedBodyCount++;
  }
  return ptr;
}
