// ICBitOps returns the old bit for Bt/Bts/Btr/Btc. For modifying
// operations it also leaves the new value for checked writeback. An
// address may denote an arbitrary bit array rather than a single word.
enum { PACKED_BIT_READ=3842, PF_BIT_MASK=119, PF_BIT_ADDRESS=124 };
static int packedBitTests,packedMasks,packedSingleBits,packedBitBranches;
API int packedBitBranchCount(void) {return packedBitBranches;}
API int packedBitCount(void) {return packedBitTests;}
API int packedMaskCount(void) {return packedMasks;}
API int packedSingleBitCount(void) {return packedSingleBits;}

static int pfBit(const GuestInternalMeta *m,int b,PackedValue value,PackedSignature *fn,U64 imm,int test) {
  int op=m->op,slot=value.slot-1,write=op!=IC_BT;
  int id=pfInternalService(m);
  if (id==UNAVAILABLE || (slot>=0 && (value.kind!=fn->type[slot]+PTR ||
                                      fn->type[slot]==REAL_T))) return 0;
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  U8 *index=ic+OFF_meta_ic_arg1,*word=ic+OFF_meta_ic_arg2,*res=ic+OFF_meta_ic_res;
  U64 flags=(slot>=0 ? LA_ICF_BY_VAL : 0)|(op>=IC_LBTS ? LA_ICF_LOCK : 0);
  int code=op;
  if (test) {
    int base=op>=IC_LBTS ? op-IC_LBTS+IC_BTS : op;
    code=(test==IC_BR_ZERO ? IC_BR_NOT_BT : IC_BR_BT)+base-IC_BT;
  }
  putWorld(ic+OFF_meta_ic_ic_code,code,2);
  putWorld(ic+OFF_meta_ic_ic_flags,flags,8);
  putWorld(index+LA_ARG_type,RT_I64|(imm<=63 ? LA_MDF_IMM : LA_MDF_REG),2);
  putWorld(index+LA_ARG_reg,b,2);
  putWorld(index+LA_ARG_disp,slot>=0 ? imm : imm&7,8);
  putWorld(word+LA_ARG_type,RT_I64|LA_MDF_REG,2);
  putWorld(word+LA_ARG_reg,slot>=0 ? 7+slot : b+1,2);
  putWorld(word+LA_ARG_disp,PF_OLD,8);
  putWorld(res+LA_ARG_type,RT_I64|LA_MDF_REG,2);
  putWorld(res+LA_ARG_reg,b,2);
  putWorld(res+LA_ARG_disp,PF_BIT_MASK,8);
  int reset=op==IC_BTR || op==IC_LBTR;
  int expected=15+(imm<=63 ? 0 : 4)+(reset ? 8 : write ? 5 : 0);
  if (test) {
    expected=15-(test==IC_BR_ZERO)+(reset ? 8 : write ? 5 : 0);
    U64 bit=slot>=0 ? imm : imm&7;
    if (!write && imm<=63 && bit<8) expected-=bit<6 ? 3 : 2;
  }
  U8 body[27];
  int count=expected<=sizeof body ? pfGroupOutput(ic,1,0,expected,expected,body) : 0;
  Free(ic);
  if (!count) return 0;
  if (slot>=0) {
    local(b); integer(width(fn->type[slot])*8); emit(0x54); emit(4); emit(0x7e);
  } else {
    // Check the full signed bit index before masking or pointer arithmetic.
    // Both load and store finish in one non-yielding task slice, including
    // the lock-prefixed variants on this single-threaded runtime.
    integer(PACKED_BIT_READ); local(b+1); local(b); integer(write); service(3);
    setlocal(PF_BIT_ADDRESS);
    local(PF_BIT_ADDRESS); integer(255); emit(0x83); setlocal(PF_OLD);
    local(b); integer(7); emit(0x83); setlocal(b);
  }
  for (int k=0;k<count;k++) emit(body[k]);
  if (slot>=0) {
    if (write) {narrow(fn->type[slot]); setlocal(7+slot);}
    emit(5); integer(id); integer(0); local(b); service(2);
    if (test==IC_BR_ZERO) {emit(0x50); emit(0xad);}
    emit(11);
  } else if (write) {
    setlocal(PF_OLD);
    integer(MEM_UPDATE); local(PF_BIT_ADDRESS); integer(8); emit(0x88);
    integer(1); local(PF_OLD); integer('='); service(4); drop();
  }
  if (test) packedBitBranches++;
  packedBitTests++;
  return 1;
}

static int pfBitScan(int op,int value) {
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  putWorld(ic+OFF_meta_ic_ic_code,op,2);
  putWorld(ic+OFF_meta_ic_arg1+LA_ARG_type,LA_MDF_REG|RT_I64,2);
  putWorld(ic+OFF_meta_ic_arg1+LA_ARG_reg,value,2);
  int n=op==IC_BSF ? 9 : 6;
  int ok=pfGroup(ic,1,0,n,n);
  Free(ic);
  return ok;
}
