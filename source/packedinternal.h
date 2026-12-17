// The V5.03 parser emits non-template intrinsics as
// CALL_START, arguments in reverse order, IC operation, CALL_END.
// Floating templates (Sqr through ATan) omit both delimiters.
// Use the immutable source declaration for dispatch, never the value
// of an editable guest function pointer as a browser service ID.
static int pfInternalOp(int op) {
  for (int i=0; i<ITEMS(guestInternalData); i++)
    if (guestInternalData[i].op == op) return i;
  return -1;
}
// AdamErr is variadic. Its only resumable dependency is Adam's
// TaskWait(adam_task). The emitter must guard that call at run time.
enum { PACKED_ADAM_READY=3913 };
static int pfAdamDiagnostic(const GuestInternalMeta *m) {
  return m->op==-2 && equal(m->name,"AdamErr");
}
static int pfInternalService(const GuestInternalMeta *m) {
  if (m->project && !guestCompilerPass) return UNAVAILABLE;
  for (int j=0; built[j].name; j++)
    if (equal((char *)m->name,built[j].name)) {
      // Packed procedures have the actual compiler hash and CCmpCtrl.
      // Select the linked LexExpression2Bin body, keeping the bootstrap
      // expression service for code requiring bootstrap-only symbols.
      if (built[j].id==1461) break;
      return built[j].id;
    }
  // The remaining compiler services are V5.03 bodies in the resident module.
  int i=findNative((char *)m->name);
  if (m->op<0 && i>=0 && nativeDecls[i].core && tableSlot(i) &&
      (m->op==-2)==nativeDecls[i].variadic &&
      nativeDecls[i].params==m->argc &&
      (!suspends(i) ||
       // LexGetChar references the project prompt reader at EOF. Saved
       // compilation runs synchronously on buffers (CCF_PMT excluded).
       // Bind this edge to the same replaceable slot as other project
       // calls, without exposing waiting functions to ordinary units.
       (guestCompilerPass && m->project==i+1 && !m->argc &&
        equal(m->name,"CmdLinePmt") && equal(nativeDecls[i].file,"Compiler/CMisc.HC")) ||
       (pfAdamDiagnostic(m) &&
        equal(nativeDecls[i].file,"Kernel/Job.HC")))) return NATIVE_ID+i;
  return UNAVAILABLE;
}
#include "mathemit.h"
#include "unaryemit.h"
#include "bitemit.h"
#include "intrinsicemit.h"
#include "queueemit.h"
static int pfInternal(int index, PackedSignature *fn, PackedValue *stack, int sp, PackedOp *ops,int test,int follow) {
  const GuestInternalMeta *m=guestInternalData+index;
  int op=m->op, n=m->argc, a=PF_TEMP+sp-1, b=a-1;
  if ((op==IC_FS || op==IC_GS) && !n && sp<PF_VALUES) {
    return pfContextAccess(op,0,0,0);
  }
  if (sp<n || n<1 || n>2) return 0;
  for (int i=sp-n; i<sp; i++) if (stack[i].slot<0) return 0;
  PackedValue first=stack[sp-1];
  if (op>=IC_BT && op<=IC_LBTC) {
    if (n!=2 || stack[sp-2].slot) return 0;
    PackedValue index=stack[sp-2];
    if (!first.slot) {local(a); pfConvert(first.kind,UINT8+PTR); setlocal(a);}
    local(b); pfConvert(index.kind,2); setlocal(b);
    U64 imm=index.literal && index.kind!=RT_F64 ? ops[index.literal-1].data : ~(U64)0;
    return pfBit(m,b,first,fn,imm,test);
  }
  if (op==IC_MOD_U64 && n==2) {
    int x=first.slot-1, id=pfInternalService(m);
    if (id==UNAVAILABLE || stack[sp-2].slot) return 0;
    if (x>=0 && (first.kind!=fn->type[x]+PTR || width(fn->type[x])!=8)) return 0;
    if (x<0) { local(a); pfConvert(first.kind,UINT64+PTR); setlocal(a); }
    local(b); pfConvert(stack[sp-2].kind,UINT64); setlocal(b);
    local(b); emit(0x50); emit(4); emit(0x7e);
    // Keep the existing ModU64 fault on zero, without entering div_u.
    integer(id); integer(0); integer(0); service(2);
    emit(5);
    if (!pfIntrinsic(op,x>=0 ? 7+x : a,b,first,stack[sp-2])) return 0;
    emit(11);
    return 1;
  }
  if (op>=IC_SWAP_U8 && op<=IC_SWAP_I64 && n==2 && first.slot && stack[sp-2].slot) {
    int x=first.slot-1, y=stack[sp-2].slot-1;
    int bytes=1<<(op-IC_SWAP_U8);
    if (first.kind!=fn->type[x]+PTR || stack[sp-2].kind!=fn->type[y]+PTR ||
        width(fn->type[x])!=bytes || width(fn->type[y])!=bytes) return 0;
    if (!pfIntrinsic(op,7+x,7+y,first,stack[sp-2])) return 0;
    local(7+x); narrow(fn->type[x]); setlocal(7+x);
    local(7+y); narrow(fn->type[y]); setlocal(7+y);
    integer(0);
    return 1;
  }
  // Convert each argument only after evaluating it. In particular ToBool
  // tests the original F64 and ToF64 preserves unsigned conversion.
  for (int i=0; i<n; i++) {
    PackedValue arg=stack[sp-1-i];
    if (arg.slot) return 0;
    const GuestArgumentMeta *param=guestArgumentData+m->first+i;
    int t=packedType((U32)guestClassAt(param->type,param->stars));
    if (op==IC_TO_I64 || op==IC_TO_F64 || op==IC_TO_BOOL) continue;
    if (!t || (!pfType(t) && t<PTR)) return 0;
    local(a-i); pfConvert(arg.kind,t); setlocal(a-i);
  }
  switch (op) {
    case IC_QUE_INIT: case IC_QUE_INS: case IC_QUE_INS_REV: case IC_QUE_REM:
      return pfQueue(op,a,b,first,n==2 ? stack[sp-2] : (PackedValue){0});
    case IC_STRLEN:
      return pfTransfer(PF_LENGTH,0,a,0);
    case IC_TO_BOOL:
      return pfLogic(op,a,first,(PackedValue){0},0,0);
    case IC_TO_F64: case IC_TO_I64: case IC_TOUPPER:
      return pfUnary(op,a,first,ops);
    case IC_SQRT: case IC_ABS: case IC_SQR:
    case IC_SIN: case IC_COS: case IC_TAN: case IC_ATAN:
      return pfTemplate(m,a,follow);
    case IC_ABS_I64: case IC_SIGN_I64:
    case IC_SQR_I64: case IC_SQR_U64:
      return pfIntrinsic(op,a,0,first,(PackedValue){0});
    case IC_BSF: case IC_BSR:
      return pfBitScan(op,a);
    case IC_MIN_I64: case IC_MIN_U64: case IC_MAX_I64: case IC_MAX_U64:
      return pfIntrinsic(op,a,b,first,stack[sp-2]);
    case IC_SWAP_U8: case IC_SWAP_U16: case IC_SWAP_U32: case IC_SWAP_I64:
      if (!pfIntrinsic(op,a,b,first,stack[sp-2])) return 0;
      integer(0);
      break;
    default: {
      // Pointer operations share the ordinary checked memory services.
      // Trig uses the same math boundary as all other HolyC calls.
      int id=pfInternalService(m);
      if (id==UNAVAILABLE) return 0;
      integer(id);
      for (int i=0;i<n;i++) local(a-i);
      service(n);
      break;
    }
  }
  return 1;
}

// A Wasm local has no address. These single-cell references live only
// between argument evaluation and read-back of a synchronous output
// parameter. Repeated references to one local alias the same cell.
enum { PACKED_OUT = 3781 };
static I64 packedOut(I64 slot, I64 load, I64 initial) {
  if ((U64)slot>=ITEMS(world.external_refs)) {
    memoryFault=1;
    return 0;
  }
  U8 *p=world.external_refs[slot];
  if (load) {
    I64 result=getWorld(p,8);
    putWorld(p,0,8);
    return result;
  }
  putWorld(p,initial,8);
  return (U32)p;
}

// Cf_EXTERN makes PrsFunCall emit IC_CALL_INDIRECT2 with the address of
// CHashFun.exe_addr. Validate its identity in pfEmit, then bind a checked
// service by the ISO declaration. No guest address is embedded in Wasm.
static int pfExternal(const GuestInternalMeta *m, PackedSignature *fn, PackedValue *stack, int sp) {
  int id=pfInternalService(m), n=m->argc;
  if (id==UNAVAILABLE || n<0 || n>(m->project>0 && guestCompilerPass && id>=NATIVE_ID ? 16 : 6) || sp<n || sp-n>=PF_VALUES) return 0;
  U64 refs=0;
  if (n<=6) integer(id);
  for (int i=0; i<n; i++) {
    int k=sp-1-i;
    const GuestArgumentMeta *a=guestArgumentData+m->first+i;
    int ty=packedType((U32)guestClassAt(a->type,a->stars));
    if (ty==DATE64_T) ty=2;
    if ((i==2 && equal(m->name,"QSortI64")) || (i==3 && equal(m->name,"QSort"))) {
      int key=guestCompilerPass ? internalByRecord(stack[k].callback) : -1;
      if (key>=0) {
        int slot=guestInternalData[key].project-1;
        if ((U32)slot>=ITEMS(nativeDecls) || nativeDecls[slot].variadic ||
            nativeDecls[slot].params!=2 || nativeDecls[slot].kind!=2) return 0;
      } else {
        PackedSignature *compare=pfLookup(stack[k].callback);
        if (!compare || compare->argc!=2 || compare->result!=2) return 0;
      }
    }
    if (!ty || (ty<PTR && !pfScalar(ty))) return 0;
    if (stack[k].slot) {
      if (stack[k].slot<0) return 0;
      int x=stack[k].slot-1;
      // Only these fixed-width output parameters cannot retain the
      // reference or access beyond the addressed object.
      if (width(fn->type[x])!=8 || stack[k].kind!=fn->type[x]+PTR ||
          !((id==READ && (i==1 || i==2)) ||
            (id==3840 && i==1 && fn->type[x]==UINT8+PTR) ||
            (equal((char *)m->name,"Str2I64") && i==2) ||
            (equal((char *)m->name,"Str2F64") && i==1))) return 0;
      refs|=1ULL<<x;
      integer(PACKED_OUT); integer(x); integer(0); local(7+x); service(3);
    } else {
      local(PF_TEMP+k);
      pfConvert(stack[k].kind,ty);
    }
  }
  if (n>6) {
    packArguments(n,0,0,id);
    service(1);
    releaseArguments();
  } else if (!pfInvokeIC(IC_CALL_INDIRECT2,n,0,0,0)) return 0;
  for (int i=0; refs; i++,refs>>=1)
    if (refs&1) {
      integer(PACKED_OUT); integer(i); integer(1); service(2); setlocal(7+i);
    }
  int ty=packedType((U32)guestClassAt(m->result,m->stars));
  if (ty==1) {if (!pfAdjust(1)) return 0;integer(0);}
  else if (pfType(ty)) narrow(ty);
  else return 0;
  return 1;
}

// PrsFunCall emits the variable arguments in reverse order followed by
// argc and fmt. Restore the logical argument order without re-evaluating
// any operand, using the same formatting ABI as other Wasm functions.
static int pfPrint(const GuestInternalMeta *m,PackedValue *stack,int sp,int n) {
  int id=pfInternalService(m);
  int fixed=m->argc;
  if (id==UNAVAILABLE || fixed<1 || fixed>2 || n<fixed+1 ||
      n>ARG_LIMIT+1 || sp<n) return 0;
  for (int i=sp-n;i<sp;i++) if (stack[i].slot) return 0;
  int linked=id>=NATIVE_ID;
  if (!linked && n<=7) integer(id);
  for (int i=1;i<=fixed;i++) local(PF_TEMP+sp-i);
  for (int i=sp-fixed-2;i>=sp-n;i--) local(PF_TEMP+i);
  if (linked) {
    packArguments(fixed,1,n-fixed-1,id);
    if (!pfInvokeIC(IC_CALL_INDIRECT2,1,0,0,0)) return 0;
    releaseArguments();
  } else if (n<=7) {
    if (!pfInvokeIC(IC_CALL_INDIRECT2,n-1,0,0,0)) return 0;
  } else vectorFormatCall(id,n-1);
  int ty=packedType((U32)guestClassAt(m->result,m->stars));
  if (ty==1) {if (!pfAdjust(1)) return 0;integer(0);}
  else if (!pfType(ty)) return 0;
  return 1;
}
