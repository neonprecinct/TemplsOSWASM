// V5.03 calls the integer and real comparison selectors with distinct
// comparison operations. A saved middle operand belongs to PF_COMPARE.
// The argument producers have already evaluated all side effects.
_Static_assert(PF_COMPARE==112,"comparison save local in wasmbackend.py");
static int packedComparisons, packedMultiplies;
API int packedComparisonCount(void) {return packedComparisons;}
API int packedMultiplyCount(void) {return packedMultiplies;}
static int pfSelect(PackedOp *ops,int i,int left,PackedValue lhs,PackedValue rhs) {
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  int opcode=ops[i].op, mul=opcode==IC_MUL, real=lhs.kind==RT_F64;
  U64 flags=ops[i].flags&(LA_ICF_PUSH_CMP|LA_ICF_USE_UNSIGNED);
  if (real) flags|=LA_ICF_USE_F64;
  int uns=lhs.kind==UINT64 || rhs.kind==UINT64;
  int raw=real ? RT_F64 : uns ? RT_U64 : RT_I64;
  putWorld(ic+OFF_meta_ic_ic_code,opcode,2);
  putWorld(ic+OFF_meta_ic_ic_flags,flags,8);
  putWorld(ic+OFF_meta_ic_ic_class,scalarClass(raw),8);
  for(int k=0;k<2;k++){
    U8 *a=ic+(k ? OFF_meta_ic_arg2 : OFF_meta_ic_arg1);
    int imm=mul ? (k ? rhs : lhs).literal : 0;
    putWorld(a+LA_ARG_type,raw|(imm ? LA_MDF_IMM : LA_MDF_REG),2);
    putWorld(a+LA_ARG_reg,left+k,2);
    if(imm)putWorld(a+LA_ARG_disp,ops[imm-1].data,8);
  }
  int count=mul ? 5 : (real ? 8 : 6)+((flags&LA_ICF_PUSH_CMP) ? 4 : 0);
  int ok=pfGroup(ic,1,0,count,count);
  Free(ic);
  if (!ok) return 0;
  if(mul)packedMultiplies++;
  else packedComparisons++;
  J.kind=mul && uns ? UINT64 : 2;
  return 1;
}
