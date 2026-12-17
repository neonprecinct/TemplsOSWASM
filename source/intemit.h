// Invoke BackA's integer selectors on the packed compiler path. The two
// input expressions have already run once and own neighboring Wasm locals.
static int packedDivs,packedMods,packedShifts,packedImmediate;
static int packedBinary,packedUpdate,packedIndirect;
API int packedBinaryCount(void) {return packedBinary;}
API int packedUpdateCount(void) {return packedUpdate;}
API int packedIndirectUpdateCount(void) {return packedIndirect;}
API int packedDivCount(void) {return packedDivs;}
API int packedModCount(void) {return packedMods;}
API int packedShiftCount(void) {return packedShifts;}
API int packedImmediateCount(void) {return packedImmediate;}

static int pfInteger(PackedOp *ops,int i,int left,PackedValue lhs,PackedValue rhs) {
  int op=ops[i].op;
  int update=op>=IC_SHL_EQU && op<=IC_SUB_EQU;
  if (update) op=pfAssignment(op);
  if (op==IC_SHL_CONST) op=IC_SHL;
  if (op==IC_SHR_CONST) op=IC_SHR;
  int shift=op==IC_SHL || op==IC_SHR, divide=op==IC_DIV || op==IC_MOD;
  int uns=lhs.kind==UINT64 || rhs.kind==UINT64;
  int raw=uns ? RT_U64 : RT_I64;
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  int direct=update && lhs.slot;
  int target=direct ? (lhs.slot>0 ? lhs.slot+6 : PF_OLD) : left;
  int indirect=update && !lhs.slot;
  int reverse=!shift && !divide && !update && !rhs.literal && lhs.literal && op!=IC_SUB;
  int imm=(reverse ? lhs : rhs).literal;
  U64 value=imm ? ops[imm-1].data : 0;
  int bitwise=update && op>=IC_AND && op<=IC_XOR;
  U64 flags=(ops[i].flags&LA_ICF_USE_UNSIGNED)|(direct ? LA_ICF_BY_VAL : 0);
  if (bitwise && ops[i+1].op==IC_END_EXP) flags|=LA_ICF_RES_NOT_USED;
  int code=ops[i].op;
  if (imm && !update) {
    if (op==IC_ADD) code=IC_ADD_CONST;
    if (op==IC_SUB) code=IC_SUB_CONST;
    if (op==IC_SHL) code=IC_SHL_CONST;
    if (op==IC_SHR) code=IC_SHR_CONST;
  }
  putWorld(ic+OFF_meta_ic_ic_code,code,2);
  putWorld(ic+OFF_meta_ic_ic_flags,flags,8);
  putWorld(ic+OFF_meta_ic_ic_class,scalarClass(raw),8);
  putWorld(ic+OFF_meta_ic_ic_data,value,8);
  putWorld(ic+OFF_meta_ic_arg1_type_pointed_to,raw,1);
  U8 *a=ic+OFF_meta_ic_arg1,*b=ic+OFF_meta_ic_arg2,*r=ic+OFF_meta_ic_res;
  putWorld(a+LA_ARG_type,raw|LA_MDF_REG,2);
  putWorld(a+LA_ARG_reg,target+reverse,2);
  putWorld(a+LA_ARG_disp,indirect ? PF_OLD : 0,8);
  putWorld(b+LA_ARG_type,raw|(imm ? LA_MDF_IMM : LA_MDF_REG),2);
  putWorld(b+LA_ARG_reg,left+1-reverse,2);
  putWorld(b+LA_ARG_disp,value,8);
  putWorld(r+LA_ARG_type,raw|LA_MDF_REG,2);
  putWorld(r+LA_ARG_reg,left+reverse,2);
  if (bitwise) putWorld(r+LA_ARG_disp,PF_BIT_MASK,8);
  U8 body[15];
  int n=pfGroupOutput(ic,1,0,2,sizeof body,body);
  // The one-bit rewrite changes arg2 from a materialized literal to a
  // bit index. Its result is the new value consumed by normal writeback.
  int mask=bitwise && !getWorld(ic+OFF_meta_ic_arg2+LA_ARG_reg,2);
  int ok=mask ? n==(op==IC_AND ? 15 : 12) :
         divide||shift ? n==5 : n==2 || (n>=5 && n<=14);
  if (!ok ||
      (divide && (body[4]<0x7f || body[4]>0x82))) {
    Free(ic);
    return 0;
  }
  for (int k=0;k<n-divide;k++) emit(body[k]);
  // The operation selected by HolyC uses the same zero, overflow and
  // exception propagation machinery as the other integer emitter.
  if (divide) integerDivide(body[4]);
  Free(ic);
  if (update) {
    if (bitwise) packedMasks++;
    if (mask) packedSingleBits++;
    packedUpdate++;
    if (indirect) packedIndirect++;
  } else if (shift) packedShifts++;
  else if (op==IC_DIV) packedDivs++;
  else if (op==IC_MOD) packedMods++;
  else if (imm) packedImmediate++;
  else packedBinary++;
  J.kind=uns ? UINT64 : 2;
  return 1;
}
