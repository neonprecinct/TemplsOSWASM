// Arithmetic, powers and comparisons for the statement backend. Convert
// only after both operands have been evaluated, then preserve the mixed
// result's type for chained operations, calls and assignment.
static void realOperand(int kind) { emit(kind == RT_F64 ? 0xbf : kind==UINT64 ? 0xba : 0xb9); }
// Lower IC_CARRY to ordinary Wasm data flow. Source functions with a
// Carry expression get one extra i64 local. A call cannot corrupt the
// caller's bit and modules without Carry emit no extra arithmetic.
static void arithmeticCarry(int op) {
  setlocal(118);
  setlocal(117);
  if (op == IC_ADD || op == IC_SUB) {
    local(117);
    local(118);
    if (op == IC_ADD) {
      emit(0x7c);
      local(117);
    }
    emit(0x54); // result <u lhs for addition, lhs <u rhs for subtraction
    emit(0xad);
    setlocal(127);
  } else {
    local(118);
    integer(63);
    emit(0x83);
    asBool();
    emit(4);
    emit(64);
    local(117);
    if (op == IC_SHL) {
      integer(64);
      local(118);
    } else {
      local(118);
      integer(1);
    }
    emit(0x7d);
    emit(0x88);
    integer(1);
    emit(0x83);
    setlocal(127);
    emit(11);
  }
  local(117);
  local(118);
}
// A failed integer division unwinds to the nearest HolyC handler. Keep
// the fast path in Wasm and evaluate the operands just once, even with
// side effects or an active input checkpoint.
static void integerDivide(int opcode) {
  static const U8 test[]={DIVISOR_ZERO(117,118)};
  static const U8 overflow[]={DIVISION_OVERFLOW(117,118)};
  for (int i=0;i<sizeof test;i++) emit(test[i]);
  if (opcode==0x7f)
    for (int i=0;i<sizeof overflow;i++) emit(overflow[i]);
  emit(4);emit(64);
  integer(EXCEPT_DIVIDE);
  rawService(0);
  drop();
  if (J.handlerDepth)
    branch(12,1+J.labelDepth-J.handlerDepth+J.expressionBlocks);
  else {
    releaseLocals();
    integer(0);
    emit(15);
  }
  emit(11);
  local(117);local(118);
  emit(opcode);
}
static void typedBin(int op, int left, int right) {
  if (op != IC_POWER && left != RT_F64 && right != RT_F64) {
    if (J.trackCarry && (op == IC_ADD || op == IC_SUB || op == IC_SHL || op == IC_SHR))
      arithmeticCarry(op);
    // OptFixupBinaryOp1 uses unsigned arithmetic if either operand is
    // unsigned. Narrow integer loads already extend into the 64-bit lane.
    if (op==IC_DIV || op==IC_MOD) {
      int uns=left==UINT64 || right==UINT64;
      integerDivide((op==IC_DIV ? 0x7f : 0x81)+uns);
      J.kind=uns ? UINT64 : 2;
      return;
    }
    if (left==UINT64 || right==UINT64) {
      J.kind=UINT64;
      if(op==IC_SHR){emit(0x88);return;}
      if(op>=IC_EQU_EQU && op<=IC_LESS_EQU){
        static const int ops[]={0x51,0x52,0x54,0x5a,0x56,0x58};
        emit(ops[op-IC_EQU_EQU]);emit(173);J.kind=2;return;
      }
    }else J.kind=2;
    bin(op);
    return;
  }
  setlocal(118);
  if (op==IC_AND || op==IC_OR || op==IC_XOR || op==IC_SHL || op==IC_SHR) {
    // V5.03 OptFixupBinaryOp1 promotes both operands before OptPass012
    // combines their 64-bit payloads and assigns the result class F64.
    // ICShift takes the low six bits of the promoted count and uses
    // arithmetic right shift unless the class has RTF_UNSIGNED.
    realOperand(left);
    emit(0xbd);
    local(118);
    realOperand(right);
    emit(0xbd);
    bin(op);
    J.kind=RT_F64;
    return;
  }
  if (op == IC_POWER || op == IC_MOD) {
    setlocal(117);
    integer(op == IC_POWER ? 800 : 801);
    local(117);
    realOperand(left);
    emit(0xbd);
    local(118);
    realOperand(right);
    emit(0xbd);
    service(2);
    J.kind = RT_F64;
    return;
  }
  realOperand(left);
  local(118);
  realOperand(right);
  if (op >= IC_EQU_EQU && op <= IC_LESS_EQU) {
    static const int ops[] = {0x61, 0x62, 0x63, 0x66, 0x64, 0x65};
    emit(ops[op - IC_EQU_EQU]);
    emit(173);
    J.kind = 2;
    return;
  }
  switch (op) {
  case IC_ADD:
    emit(0xa0);
    break;
  case IC_SUB:
    emit(0xa1);
    break;
  case IC_MUL:
    emit(0xa2);
    break;
  case IC_DIV:
    emit(0xa3);
    break;
  default:
    bad();
    return;
  }
  emit(0xbd);
  J.kind = RT_F64;
}
static int updateOp(int op) {
  switch (op) {
  case TK_PLUS:
    return IC_ADD;
  case TK_MINUS:
    return IC_SUB;
  case TK_TIMES:
    return IC_MUL;
  case TK_DIVIDE:
    return IC_DIV;
  case TK_MODULO:
    return IC_MOD;
  case TK_BITAND:
    return IC_AND;
  case TK_BITOR:
    return IC_OR;
  case TK_BITXOR:
    return IC_XOR;
  case TK_LSHIFT:
    return IC_SHL;
  case TK_RSHIFT:
    return IC_SHR;
  default:
    bad();
    return 0;
  }
}
