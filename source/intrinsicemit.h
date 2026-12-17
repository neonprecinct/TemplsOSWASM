// BackC sees arguments in stack order: for a two-argument call arg1 is
// the right-hand value and arg2 the left. References to address-taken
// objects use their checked addresses. Scalar locals use ICF_BY_VAL.
enum { PACKED_WRITE_PAIR=3841, PF_INTR_A=120, PF_INTR_B, PF_INTR_OUT };
_Static_assert(PACKED_WRITE_PAIR==3841 && MEM_READ==160 && MEM_UPDATE==161,
               "checked memory operations in passbackend.py");
static int packedMinMax,packedSquare,packedModU64,packedSwap;
API int packedMinMaxCount(void) { return packedMinMax; }
API int packedSquareCount(void) { return packedSquare; }
API int packedModU64Count(void) { return packedModU64; }
API int packedSwapCount(void) { return packedSwap; }

static int pfIntrinsic(int op,int a,int b,PackedValue first,PackedValue second) {
  int swap=op>=IC_SWAP_U8 && op<=IC_SWAP_I64;
  int sqr=op==IC_SQR_I64 || op==IC_SQR_U64;
  int mod=op==IC_MOD_U64, unary=op==IC_ABS_I64 || op==IC_SIGN_I64;
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  putWorld(ic+OFF_meta_ic_ic_code,op,2);
  putWorld(ic+OFF_meta_ic_ic_flags,first.slot ? LA_ICF_BY_VAL : 0,8);
  putWorld(ic+OFF_meta_ic_ic_data,MEM_READ,8);
  for (int i=0; i<2; i++) {
    int lhs=i || sqr || unary;
    int imm=!unary && !swap && (lhs ? first : second).literal;
    U8 *arg=ic+(i ? OFF_meta_ic_arg2 : OFF_meta_ic_arg1);
    putWorld(arg+LA_ARG_type,RT_I64|(imm ? LA_MDF_IMM : LA_MDF_REG),2);
    putWorld(arg+LA_ARG_reg,lhs ? a : b,2);
    putWorld(arg+LA_ARG_disp,i ? PF_INTR_B : PF_INTR_A,8);
  }
  U8 *res=ic+OFF_meta_ic_res;
  putWorld(res+LA_ARG_type,LA_MDF_REG|RT_I64,2);
  putWorld(res+LA_ARG_reg,(swap || mod) ? PF_INTR_OUT : b,2);
  putWorld(res+LA_ARG_disp,(swap || mod) ? MEM_UPDATE : PF_INTR_A,8);
  // Moving a conflicting operand to a scratch local adds four bytes.
  int expected;
  if (unary) expected=op==IC_ABS_I64 ? 13 : 14;
  else if (swap) expected=first.slot ? 8 : 92;
  else if (mod) expected=first.slot ? 12 : 67;
  else expected=sqr ? 5 : 10;
  U8 body[96];
  int n=pfGroupOutput(ic,1,0,expected,expected+((sqr || unary) ? 0 : 4),body);
  Free(ic);
  if (n!=expected && n!=expected+4) return 0;
  for (int i=0;i<n;i++) emit(body[i]);
  if (unary) return 1;
  if (swap) packedSwap++;
  else if (mod) packedModU64++;
  else if (sqr) packedSquare++;
  else packedMinMax++;
  return 1;
}
