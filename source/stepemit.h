// Prefix/postfix operators use one private IC buffer. The checked
// lvalue load and write stay outside the selector. ICSlashOp narrows
// the new value before the prefix result or writeback can observe it.
enum { PF_RESULT = 115, PF_SAVED, PF_SOURCE };
static int packedSteps, packedPointerSteps, packedFloatSteps;
API int packedStepCount(void) { return packedSteps; }
API int packedPointerStepCount(void) { return packedPointerSteps; }
API int packedFloatStepCount(void) { return packedFloatSteps; }

#include "fusedemit.h"
static int pfStep(PackedOp *p,int slot,int temp,int ty,int fold) {
  int post=p->op==IC__PP || p->op==IC__MM;
  int op=p->op==IC__MM || p->op==IC_MM_ ? IC_SUB : IC_ADD;
  int direct=slot>0, reg=direct ? slot+6 : PF_OLD;
  int raw=ty==REAL_T ? RT_F64 : RT_I64;
  U32 cls=scalarClass(raw);
  if (ty<PTR) {
    if (packedType(cls)!=(ty==REAL_T ? REAL_T : 2) ||
        getWorld((U8 *)cls+OFF_meta_cc_ptr_stars_cnt,1)) return 0;
  } else {
    // BackB obtains its stride from the preceding class record.
    // Reject forged, mismatched or out-of-layout class addresses.
    if (packedType(p->cls)!=ty) return 0;
    cls=p->cls;
    U32 prev=cls-sizeof world.cmp_types[0][0];
    if (packedType(prev)!=ty-PTR ||
        !getWorld((U8 *)cls+OFF_meta_cc_ptr_stars_cnt,1) ||
        getWorld((U8 *)prev+OFF_meta_cc_size,8)!=width(ty-PTR)) return 0;
  }
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  putWorld(ic+OFF_meta_ic_ic_code,p->op,2);
  putWorld(ic+OFF_meta_ic_ic_flags,direct ? LA_ICF_BY_VAL : 0,8);
  putWorld(ic+OFF_meta_ic_ic_class,cls,8);
  U8 *arg=ic+OFF_meta_ic_arg1, *res=ic+OFF_meta_ic_res;
  putWorld(arg+LA_ARG_type,raw|(direct ? LA_MDF_REG : 0),2);
  putWorld(arg+LA_ARG_reg,reg,2);
  putWorld(arg+LA_ARG_disp,PF_OLD,8);
  putWorld(res+LA_ARG_type,raw|LA_MDF_REG,2);
  putWorld(res+LA_ARG_reg,PF_RESULT,2);
  int storage=ty<PTR ? pfTransferRaw(ty) : RT_I64;
  putWorld(ic+OFF_meta_ic_arg1_type_pointed_to,storage,1);
  if (fold)
    pfFusedIC(ic,cls,ty-PTR,fold,op);
  U8 body[43];
  int n=pfGroupOutput(ic,1,0,11,sizeof body,body);
  // The fused forms handle only scalar or pointer elements (at most
  // eight bytes). Plain pointer updates may need a longer LEB stride.
  int ok;
  if (fold) ok=n==(fold==1 && direct ? 39 : 43);
  else if (ty>=PTR) ok=n>=24 && n<=32;
  else if (ty==REAL_T) ok=n==(post ? 20 : 18);
  else {
    int suffix=storage==RT_U8 ? 4 : storage==RT_U16 ? 5 :
               storage==RT_U32 ? 2 : storage<RT_I64 ? 1 : 0;
    ok=n==11+suffix;
  }
  if (!ok) { Free(ic); return 0; }
  if (!direct) {
    if (slot) pfGet(slot);
    else { local(temp); readAt(ty); }
    setlocal(reg);
  }
  if (ty>=PTR) { integer(PACKED_OFFSET); local(reg); }
  for (int k=0;k<n;k++) emit(body[k]);
  Free(ic);
  if (ty!=REAL_T) local(PF_RESULT);
  if (post) narrow(ty);
  if (!direct) {
    if (!slot) { integer(MEM_UPDATE); local(temp); integer(signedWidth(ty)); }
    local(reg);
    if (slot) pfSet(slot);
    else { integer('='); service(4); drop(); }
  }
  setlocal(temp);
  if (fold==1) packedPostLoads++;
  if (fold>1) packedPostStores++;
  packedSteps++;
  if (ty>=PTR) packedPointerSteps++;
  if (ty==REAL_T) packedFloatSteps++;
  return 1;
}
