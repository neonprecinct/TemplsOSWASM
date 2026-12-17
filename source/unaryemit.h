// BackB integer unary and conversion selectors share the packed compiler
// ABI. BackFA's pass-7 links keep an adjacent F64 producer and consumer
// on the Wasm stack, avoiding a round trip through an integer local.
static int packedUnaries[6],packedFloatLinks;
API int packedUnaryCount(int i) {return (U32)i<6 ? packedUnaries[i] : 0;}
API int packedFloatLinkCount(void) {return packedFloatLinks;}

static int pfUnary(int op,int temp,PackedValue arg,PackedOp *ops) {
  enum { NEGATE, COMPLEMENT, UPPER, TO_INT, TO_REAL, REAL_NEGATE };
  int mode=op==IC_COM ? COMPLEMENT : op==IC_TOUPPER ? UPPER :
           op==IC_TO_I64 ? TO_INT : op==IC_TO_F64 ? TO_REAL :
           arg.kind==RT_F64 ? REAL_NEGATE : NEGATE;
  int pair=arg.negate,count=1+pair;
  int kinds[]={pair && mode==TO_INT ? REAL_NEGATE : mode,
               mode==TO_INT ? TO_INT : REAL_NEGATE};
  int raw=arg.kind==RT_F64 ? RT_F64 : arg.kind==UINT64 ? RT_U64 : RT_I64;
  U8 *code=CAlloc(count*LA_IC_SIZE,Fs);
  if (!code) return 0;
  for (int k=0;k<count;k++) {
    int which=kinds[k],imm=which==REAL_NEGATE && !k && arg.literal;
    U8 *ic=code+k*LA_IC_SIZE,*a=ic+OFF_meta_ic_arg1;
    putWorld(ic+OFF_meta_ic_ic_code,which==REAL_NEGATE ? IC_UNARY_MINUS : op,2);
    putWorld(a+LA_ARG_type,(k ? RT_F64 : raw)|(imm ? LA_MDF_IMM : LA_MDF_REG),2);
    putWorld(a+LA_ARG_reg,temp,2);
    if (imm) putWorld(a+LA_ARG_disp,ops[arg.literal-1].data,8);
    putWorld(ic+OFF_meta_ic_res+LA_ARG_reg,temp,2);
    if (which==REAL_NEGATE) putWorld(ic+OFF_meta_ic_res+LA_ARG_type,RT_F64,2);
  }
  int length=0;
  for (int k=0;k<count;k++) {
    int which=kinds[k];
    int expected=5;
    if (which==UPPER) expected=17;
    if (which==REAL_NEGATE) expected+=((!k && arg.literal) ? 6 : 0)-(k ? 3 : pair);
    if (which==TO_REAL) expected=raw==RT_F64 ? 2 : 4-pair;
    if (which==TO_INT) expected=raw==RT_F64 ? 29-pair : 2;
    length+=expected;
  }
  int ok=pfGroup(code,count,pair,length,length);
  Free(code);
  if (!ok) return 0;
  for (int k=0;k<count;k++) packedUnaries[kinds[k]]++;
  packedFloatLinks+=pair;
  return 1;
}
