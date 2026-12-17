// Each packed temporary is a Wasm local below 128. The selector can emit
// local.get directly for an identity or a pair of reinterprets plus an
// arithmetic instruction and a final i64.reinterpret_f64. Use a private
// intermediate record so that tree links in the input queue remain valid.
static int floatSelected;
API int packedFloatCount(void) { return floatSelected; }
static int pfFloat(PackedOp *ops,int i,int left,PackedValue lhs,PackedValue rhs) {
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  int op=ops[i].op;
  putWorld(ic+OFF_meta_ic_ic_code,op,2);
  putWorld(ic+OFF_meta_ic_res+LA_ARG_type,LA_MDF_REG|RT_F64,2);
  // Keep the original literal across arbitrary code for the other
  // operand. A cast or unary operation cancels literal provenance.
  for(int k=0;k<2;k++){
    U8 *a=ic+(k ? OFF_meta_ic_arg2 : OFF_meta_ic_arg1);
    int imm=(k ? rhs : lhs).literal;
    putWorld(a+LA_ARG_type,RT_F64|(imm ? LA_MDF_IMM : 0),2);
    putWorld(a+LA_ARG_reg,left+k,2);
    if(imm)putWorld(a+LA_ARG_disp,ops[imm-1].data,8);
  }
  U8 bytes[8];
  int n=pfGroupOutput(ic,1,0,2,sizeof bytes,bytes);
  Free(ic);
  if (n!=2 && n!=8) return 0;
  for(int k=0;k<n;k++) emit(bytes[k]);
  floatSelected++;
  J.kind=RT_F64;
  return 1;
}
