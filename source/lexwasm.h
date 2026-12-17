// V5.03 ICToI64 requests truncation toward zero. Invalid conversions
// with masked floating exceptions yield the indefinite signed integer.
// Wasm's plain conversion would trap on NaN, infinity and overflow.
// Preserve a single evaluation of the operand and guard it before the
// conversion. abs(x) < 2^63 also rejects NaN. The lower bound itself
// returns I64_MIN in either case. The scratch local holds the bits.
#define CHECKED_TRUNC64(slot) \
  0x22,slot,0xbf,0x99,0x44,0,0,0,0,0,0,0xe0,0x43,0x63, \
  0x04,0x7e,0x20,slot,0xbf,0xb0,0x05,0x42,0x7f,0x42,63,0x86,0x0b
static void numericToInt(void) {
  static const U8 ops[]={0xbd,CHECKED_TRUNC64(10)};
  memcpy(code+pos,ops,sizeof ops);
  pos+=sizeof ops;
}

// Shared guard for i64.div_s, i64.div_u and both remainder operations.
// MIN / -1 is the only signed quotient outside i64. MIN % -1 is zero.
#define DIVISOR_ZERO(x,y) 0x21,y,0x21,x,0x20,y,0x50
#define DIVISION_OVERFLOW(x,y) \
  0x20,y,0x42,0x7f,0x51,0x20,x,0x42,1,0x42,63,0x86,0x51,0x71,0x72

// The scalar ABI is () -> i64 with no imports. A conditional consumes
// only truth, so 2 is reserved for failure in checked conditions. A full
// numeric expression must distinguish every i64 payload. Keep a second
// fault return available for collision detection in callExpression.
#define NUMERIC_DIVISION_TAG 0x4469765a65726fLL
static int numericFaultByte;
static void numericDivision(int op,int uns) {
  static const U8 test[]={DIVISOR_ZERO(8,9)};
  static const U8 overflow[]={DIVISION_OVERFLOW(8,9)};
  memcpy(code+pos,test,sizeof test);pos+=sizeof test;
  if (!uns && op==IC_DIV) {
    memcpy(code+pos,overflow,sizeof overflow);pos+=sizeof overflow;
  }
  static const U8 dispatch[]={4,64,0x20,11,15,11,0x20,8,0x20,9};
  memcpy(code+pos,dispatch,sizeof dispatch);pos+=sizeof dispatch;
  code[pos++]=(op==IC_DIV ? 0x7f : 0x81)+uns;
}

// Short-circuit boundaries are attached to the tree's left producer by
// OptPass3. Both branches of a Wasm if must leave the same result type.
static void truthI32(CHashClass *c) {
  if (CmpRawType(c) == RT_F64) {
    code[pos++] = 0x44;
    memset(code + pos, 0, 8);
    pos += 8;
    code[pos++] = 0x62;
  } else {
    code[pos++] = 0x50;
    code[pos++] = 0x45;
  }
}

static void startLogical(CIntermediateCode *i) {
  truthI32(i->ic_class);
  if (i->ic_flags & ICF_START_XOR)
    return;
  code[pos++] = 4;
  code[pos++] = 126;
  if (i->ic_flags & ICF_START_OR) {
    code[pos++] = 0x42;
    code[pos++] = 1;
    code[pos++] = 5;
  }
}
static void finishLogical(CIntermediateCode *i) {
  truthI32(i->t.arg2_class);
  if (i->ic_code == IC_XOR_XOR) {
    code[pos++] = 0x73;
    code[pos++] = 0xad;
    return;
  }
  code[pos++] = 0xad;
  if (i->ic_code == IC_AND_AND) {
    code[pos++] = 5;
    code[pos++] = 0x42;
    code[pos++] = 0;
  }
  code[pos++] = 11;
}

static void numericLocal(int op, int slot) {
  code[pos++] = op;
  code[pos++] = slot;
}
static void numericInt(I64 n) {
  code[pos++] = 0x42;
  leb(n, 1);
}

// Emit instructions directly for the scalar _intern declarations parsed
// from KernelB.HH. No service or memory import is needed in numeric modules.
static Bool emitIntrinsic(CIntermediateCode *i) {
  enum { get = 32, set = 33, tee = 34, x = 8, y = 9 };
  int op = i->ic_code;
  int arg = CmpRawType(i->t.arg1_class);
  switch (op) {
  case IC_ADD_CONST:
  case IC_SUB_CONST:
    numericInt(i->ic_data);
    code[pos++] = op == IC_ADD_CONST ? 0x7c : 0x7d;
    break;
  case IC_HOLYC_TYPECAST:
    if (arg == RT_F64 && i->ic_class->raw_type != RT_F64)
      code[pos++] = 0xbd;
    if (arg != RT_F64 && i->ic_class->raw_type == RT_F64)
      code[pos++] = 0xbf;
    break;
  case IC_TO_I64:
    if (arg == RT_F64)
      numericToInt();
    break;
  case IC_TO_F64:
    if (arg != RT_F64)
      code[pos++] = arg == RT_U64 ? 0xba : 0xb9;
    break;
  case IC_TO_BOOL:
    truthI32(i->t.arg1_class);
    code[pos++] = 0xad;
    break;
  case IC_SQRT:
    code[pos++] = 0x9f;
    break;
  case IC_ABS:
    code[pos++] = 0x99;
    break;
  case IC_SQR:
    numericLocal(tee, 2);
    numericLocal(get, 2);
    code[pos++] = 0xa2;
    break;
  case IC_SQR_I64:
  case IC_SQR_U64:
    numericLocal(tee, x);
    numericLocal(get, x);
    code[pos++] = 0x7e;
    break;
  case IC_ABS_I64:
    numericLocal(tee, x);
    numericInt(0);
    code[pos++] = 0x53;
    code[pos++] = 4;
    code[pos++] = 126;
    numericInt(0);
    numericLocal(get, x);
    code[pos++] = 0x7d;
    code[pos++] = 5;
    numericLocal(get, x);
    code[pos++] = 11;
    break;
  case IC_SIGN_I64:
    numericLocal(tee, x);
    numericInt(0);
    code[pos++] = 0x55;
    numericLocal(get, x);
    numericInt(0);
    code[pos++] = 0x53;
    code[pos++] = 0x6b;
    code[pos++] = 0xac;
    break;
  case IC_BSR:
    numericLocal(set, x);
    numericInt(63);
    numericLocal(get, x);
    code[pos++] = 0x79;
    code[pos++] = 0x7d;
    break;
  case IC_BSF:
    numericLocal(tee, x);
    code[pos++] = 0x50;
    code[pos++] = 4;
    code[pos++] = 126;
    numericInt(-1);
    code[pos++] = 5;
    numericLocal(get, x);
    code[pos++] = 0x7a;
    code[pos++] = 11;
    break;
  case IC_MIN_I64:
  case IC_MIN_U64:
  case IC_MAX_I64:
  case IC_MAX_U64:
    numericLocal(set, y);
    numericLocal(tee, x);
    numericLocal(get, y);
    numericLocal(get, x);
    numericLocal(get, y);
    code[pos++] = 0x53 + op - IC_MIN_I64;
    code[pos++] = 0x1b;
    break;
  default:
    return FALSE;
  }
  return TRUE;
}
