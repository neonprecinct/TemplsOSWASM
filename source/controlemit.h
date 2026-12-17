// Adapt the V5.03 label API to relative Wasm block depths. Only labels
// proven to belong to the current procedure are supplied to BackB.
static int packedTests,packedFlags,packedCmpBranches,packedRealBranches;
API int packedTestBranchCount(void) {return packedTests;}
API int packedFlagBranchCount(void) {return packedFlags;}
API int packedCompareBranchCount(void) {return packedCmpBranches;}
API int packedRealBranchCount(void) {return packedRealBranches;}

// PrsAddOp emits a saved middle value and then IC_AND_AND. When a
// two-comparison chain is immediately tested for false, both predicates
// may branch to that same label. A true first predicate falls through,
// with its already evaluated middle operand saved by the branch selector.
static int pfComparisonTest(PackedOp *ops,int i,int n) {
  if (i+1<n && pfBranchTest(ops[i+1].op)) return i+1;
  if (ops[i].flags&LA_ICF_PUSH_CMP) {
    if (i+3>=n || ops[i+1].op!=IC_NOP1 || ops[i+2].op!=IC_PUSH_CMP) return 0;
    int j=i+3;
    while (j<n && !(ops[j].flags&LA_ICF_POP_CMP)) {
      if ((ops[j].flags&LA_ICF_PUSH_CMP) || ops[j].op==IC_LABEL ||
          ops[j].op==IC_END_EXP || ops[j].op==IC_JMP || pfBranchTest(ops[j].op)) return 0;
      j++;
    }
    if (j+3>=n || ops[j].op<IC_EQU_EQU || ops[j].op>IC_LESS_EQU ||
        (ops[j].flags&LA_ICF_PUSH_CMP) || ops[j+1].op!=IC_NOP1 ||
        ops[j+2].op!=IC_AND_AND || !(ops[j+2].flags&LA_ICF_POP_CMP) ||
        ops[j+3].op!=IC_BR_ZERO) return 0;
    ops[j+2].op=IC_NOP1;
    return j+3;
  }
  if (i+3<n && (ops[i].flags&LA_ICF_POP_CMP) && ops[i+1].op==IC_NOP1 &&
      ops[i+2].op==IC_NOP1 && (ops[i+2].flags&LA_ICF_POP_CMP) &&
      ops[i+3].op==IC_BR_ZERO) return i+3;
  return 0;
}

static int pfBranchIC(PackedOp *ops,int i,int offset,PackedValue *stack,int target,
                     int num,int depth,int object,int decrement) {
  if ((U32)target>=num || (U32)depth>num) return 0;
  int compare=offset!=0,op=ops[i].op,first=num-depth,test=ops[i+offset].op;
  int floatArg=stack[0].kind==RT_F64,real=compare && floatArg;
  int uns=stack[0].kind==UINT64 || (compare && stack[1].kind==UINT64);
  int raw=floatArg ? RT_F64 : uns ? RT_U64 : RT_I64;
  if (decrement && (compare || floatArg || decrement<1 || decrement+6>=PF_TEMP)) return 0;
  U8 *ic=CAlloc(LA_IC_SIZE,Fs),*label=CAlloc(LA_CM_SIZE,Fs);
  if (!ic || !label) {Free(ic);Free(label);return 0;}
  // Work on a private label. addr is a block index including the
  // subroutine continuations, never a pointer or an instruction address.
  putWorld(label+LA_CM_type,LA_CMT_LABEL,4);
  putWorld(label+LA_CM_addr,target,8);
  putWorld(label+LA_CM_rip,first,8);
  putWorld(ic+OFF_meta_ic_ic_data,(U32)label,8);
  // Carry the exact extent of this procedure's block index. An
  // unbounded guest label cannot opt into extended depths by itself.
  putWorld(label+LA_CM_use_cnt,num,8);
  putWorld(ic+OFF_meta_ic_ic_precedence,test,2);
  putWorld(ic+OFF_meta_ic_ic_class,scalarClass(raw),8);
  U64 flags=ops[i].flags&(LA_ICF_USE_UNSIGNED|LA_ICF_PUSH_CMP|LA_ICF_POP_CMP);
  if (real) flags|=LA_ICF_USE_F64;
  if (decrement) {
    flags|=LA_ICF_BY_VAL;
    op=test==IC_BR_ZERO ? IC_BR_MM_ZERO : IC_BR_MM_NOT_ZERO;
  }
  if (compare) {
    int save=!real && (flags&LA_ICF_PUSH_CMP);
    op+= (save ? IC_BR_EQU_EQU2 : IC_BR_EQU_EQU)-IC_EQU_EQU;
  }
  putWorld(ic+OFF_meta_ic_ic_code,op,2);
  if (real && stack[0].literal && !stack[1].literal) flags|=LA_ICF_ALT_TEMPLATE;
  putWorld(ic+OFF_meta_ic_ic_flags,flags,8);
  putWorld(ic+OFF_meta_ic_res+LA_ARG_reg,PF_PC,2);
  putWorld(ic+OFF_meta_ic_res+LA_ARG_disp,depth,8);
  for (int k=0;k<=compare;k++) {
    int imm=decrement ? 0 : stack[k].literal;
    U64 v=imm ? ops[imm-1].data : 0;
    int type=!compare && !floatArg && imm && v<=255 ? RT_U8 : raw;
    U8 *arg=ic+(k ? OFF_meta_ic_arg2 : OFF_meta_ic_arg1);
    putWorld(arg+LA_ARG_type,type|(imm ? LA_MDF_IMM : LA_MDF_REG),2);
    putWorld(arg+LA_ARG_reg,decrement ? decrement+6 : PF_TEMP+k,2);
    putWorld(arg+LA_ARG_disp,v,8);
  }
  U8 body[26];
  int n=pfGroupOutput(ic,1,0,2,sizeof body,body);
  Free(label);
  int cut=getWorld(ic+OFF_meta_ic_ic_last_start,2);
  if (n<2 || n>26 || cut>=n || (compare && !cut)) {Free(ic);return 0;}
  // An if/while condition and the branch it feeds can carry different
  // source lines. Preserve both even though the selector fuses them.
  if (decrement && object) unitMark(ops[i].line,J.offset+cut);
  if (compare && object && !(flags&LA_ICF_PUSH_CMP)) unitMark(ops[i+offset].line,J.offset+cut);
  for (int j=0;j<n;j++) emit(body[j]);
  Free(ic);
  packedFlags++;
  if (compare) {
    packedComparisons++;
    if (real) packedRealBranches++;
    else packedCmpBranches++;
  } else if (!decrement) packedTests++;
  return 1;
}

// A private typed label contains the static target and first open
// block. PrsSwitch's start blocks save their own continuation in an
// assigned local. Neither the jump nor its return carries a pointer.
static int pfDispatch(int op,int target,int num,int depth,int resume) {
  _Static_assert(PF_PC==110 && PF_TEMP==56,"passbackend.py dispatcher slots");
  if ((U32)target>=num || (U32)depth>num || num>PF_LABELS) return 0;
  int first=num-depth;
  if (op!=IC_JMP && (resume<7 || resume>=PF_TEMP || target>=first ||
                     (op==IC_SUB_CALL && !depth))) return 0;
  U8 *ic=CAlloc(LA_IC_SIZE,Fs),*label=CAlloc(LA_CM_SIZE,Fs);
  if (!ic || !label) {Free(ic);Free(label);return 0;}
  putWorld(label+LA_CM_type,LA_CMT_LABEL,4);
  putWorld(label+LA_CM_addr,target,8);
  putWorld(label+LA_CM_rip,first,8);
  putWorld(ic+OFF_meta_ic_ic_code,op,2);
  putWorld(ic+OFF_meta_ic_ic_data,(U32)label,8);
  putWorld(ic+OFF_meta_ic_arg1+LA_ARG_reg,resume,2);
  putWorld(ic+OFF_meta_ic_res+LA_ARG_reg,PF_PC,2);
  putWorld(ic+OFF_meta_ic_res+LA_ARG_disp,depth,8);
  // A direct br uses only its depth. Dispatcher jumps materialize a
  // target slot, plus a return slot for a subroutine call.
  int size=depth<128 ? 2 : 3;
  if (op==IC_JMP && target>=first) size=target-first<128 ? 2 : 3;
  else {
    size+=op==IC_RET || target+1<64 ? 4 : 5;
    if (op==IC_SUB_CALL) size+=first+1<64 ? 4 : 5;
  }
  int ok=pfGroup(ic,1,0,size,size);
  Free(label);
  Free(ic);
  return ok;
}
