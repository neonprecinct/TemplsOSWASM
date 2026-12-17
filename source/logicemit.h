// Boolean values at the HolyC ABI boundary are i64s. Inside a selector
// a condition is an i32, just like a Wasm if or br_if operand.
enum { PF_TRUTH = 118 };
static int packedLogic,packedLogicalNot,packedToBool;
API int packedLogicCount(void) { return packedLogic; }
API int packedNotCount(void) { return packedLogicalNot; }
API int packedToBoolCount(void) { return packedToBool; }

static int pfLogic(int op,int left,PackedValue lhs,PackedValue rhs,int object,U64 value) {
  int binary=op!=IC_TO_BOOL && op!=IC_NOT;
  int count=0;
  if (binary) {
    if (rhs.start<lhs.start || rhs.start>J.offset) return 0;
    count=J.offset-rhs.start;
    if (count>sizeof J.body || J.offset>sizeof J.main) return 0;
  }
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  putWorld(ic+OFF_meta_ic_ic_code,op,2);
  U8 *arg1=ic+OFF_meta_ic_arg1,*arg2=ic+OFF_meta_ic_arg2,*res=ic+OFF_meta_ic_res;
  int raw=lhs.kind==RT_F64 ? RT_F64 : op==IC_NOT && lhs.literal && value<=255 ? RT_U8 : RT_I64;
  putWorld(arg1+LA_ARG_type,raw|(lhs.literal ? LA_MDF_IMM : LA_MDF_REG),2);
  putWorld(arg1+LA_ARG_reg,left,2);
  putWorld(arg1+LA_ARG_disp,value,8);
  putWorld(arg2+LA_ARG_type,LA_MDF_REG|(rhs.kind==RT_F64 ? RT_F64 : RT_I64),2);
  putWorld(arg2+LA_ARG_reg,left+1,2);
  putWorld(res+LA_ARG_type,LA_MDF_REG|RT_I64,2);
  putWorld(res+LA_ARG_reg,left,2);
  putWorld(res+LA_ARG_disp,PF_TRUTH,8);
  U8 body[36];
  int n=pfGroupOutput(ic,1,0,3,sizeof body,body);
  int cut=getWorld(ic+OFF_meta_ic_ic_last_start,2);
  if (n<3 || n>36 || (binary && (!cut || cut>=n))) {Free(ic);return 0;}
  if (binary && J.offset>sizeof J.main-n) {Free(ic);return 0;}
  if (binary) {
    // In postfix IC both operands precede the operator. Move the RHS code
    // once into the selected arm, relocating source-map offsets with it.
    memcpy(J.body,J.main+rhs.start,count);
    J.offset=rhs.start;
    for (int k=0;k<cut;k++) emit(body[k]);
    if (object) unitShift(rhs.start,cut);
    // Instruction-location constants move with the selected arm too.
    for (int j=0;j<J.siteCount;j++) {
      U32 off=(U32)J.sites[j].addr-(U32)J.main;
      if (off>=(U32)rhs.start && off-(U32)rhs.start<(U32)count)
        J.sites[j].addr+=cut;
    }
    for (int k=0;k<count;k++) emit(J.body[k]);
    packedLogic++;
  } else {
    cut=0;
    if (op==IC_NOT) packedLogicalNot++;
    else packedToBool++;
  }
  for (int k=cut;k<n;k++) emit(body[k]);
  Free(ic);
  J.kind=2;
  return 1;
}
