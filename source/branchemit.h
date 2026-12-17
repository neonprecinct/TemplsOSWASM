// BackC emission counts distinguish source-generated selectors from
// bootstrap code. Mode 0..2 indicates local, mutable global or memory.
static int packedAssignments[3],packedAndBranches;
API int packedAssignCount(int mode) {
  return (U32)mode<3 ? packedAssignments[mode] : 0;
}
API int packedAndBranchCount(void) {return packedAndBranches;}
static int pfAssign(int slot,int temp,int ty,int kind,int used) {
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  int mode=slot>0 ? 0 : slot<0 ? 1 : 2;
  U8 *target=ic+OFF_meta_ic_arg1,*value=ic+OFF_meta_ic_arg2;
  putWorld(ic+OFF_meta_ic_ic_code,IC_ASSIGN,2);
  if (slot) putWorld(ic+OFF_meta_ic_ic_flags,LA_ICF_BY_VAL,8);
  putWorld(target+LA_ARG_type,(slot>=0 ? LA_MDF_REG : 0)|RT_I64,2);
  putWorld(target+LA_ARG_reg,slot>0 ? 6+slot : slot<0 ? -1-slot : temp,2);
  putWorld(target+LA_ARG_disp,signedWidth(ty),8);
  putWorld(value+LA_ARG_reg,temp+1,2);
  putWorld(value+LA_ARG_disp,MEM_UPDATE,8);
  if (used) putWorld(ic+OFF_meta_ic_res+LA_ARG_type,LA_MDF_REG|RT_I64,2);
  // Convert once, before the store. The selector returns the narrowed
  // value, including a sign-extended result from a checked memory store.
  local(temp+1); pfConvert(kind,ty); setlocal(temp+1);
  int n=slot ? (used ? 6 : 4) : (used ? 17 : 18);
  int ok=pfGroup(ic,1,0,n,n);
  Free(ic);
  if (!ok) return 0;
  packedAssignments[mode]++;
  return 1;
}

static int pfBranchTest(int op) {
  return op==IC_BR_ZERO || op==IC_BR_NOT_ZERO;
}

static int pfAndBranch(PackedOp *ops,int test,PackedValue lhs,PackedValue rhs) {
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  putWorld(ic+OFF_meta_ic_ic_code,test==IC_BR_ZERO ? IC_BR_AND_ZERO : IC_BR_AND_NOT_ZERO,2);
  for (int k=0;k<2;k++) {
    U8 *arg=ic+(k ? OFF_meta_ic_arg2 : OFF_meta_ic_arg1);
    int imm=(k ? lhs : rhs).literal;
    putWorld(arg+LA_ARG_reg,PF_TEMP+1-k,2);
    putWorld(arg+LA_ARG_type,RT_I64|(imm ? LA_MDF_IMM : LA_MDF_REG),2);
    if (imm) putWorld(arg+LA_ARG_disp,ops[imm-1].data,8);
  }
  int ok=pfGroup(ic,1,0,7,12);
  Free(ic);
  if (!ok) return 0;
  J.kind=2;
  packedAndBranches++;
  return 1;
}
