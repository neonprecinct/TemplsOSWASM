// Replace Kernel/KMathA SYS_POW with Wasm f64 arithmetic. Operand values are
// already promoted by OptPass012Power. Reserve locals 0/1 for comparison
// chains so a power may itself appear between two comparison operators.
static void emitPower(void) {
  enum {
    base = 2,
    exponent = 3,
    result = 4,
    root = 5,
    part = 6,
    half = 7,
    get = 0x20,
    set = 0x21,
    tee = 0x22,
    flt = 0x63,
    fge = 0x66,
    feq = 0x61,
    fne = 0x62,
    absolute = 0x99,
    trunc = 0x9d,
    sqrt_op = 0x9f,
    add = 0xa0,
    sub = 0xa1,
    mul = 0xa2,
    divide = 0xa3,
    iff = 4,
    empty = 0x40,
    end = 11,
    loop = 3,
    br = 12,
    br_if = 13,
    block = 2
  };
#define ZERO 0x44, 0, 0, 0, 0, 0, 0, 0, 0
#define ONE 0x44, 0, 0, 0, 0, 0, 0, 240, 63
#define TWO 0x44, 0, 0, 0, 0, 0, 0, 0, 64
  // clang-format off
  static const U8 ops[]={
    set,exponent,set,base,
    ONE,set,result,
    get,exponent,ZERO,fne,iff,empty,
      get,base,ZERO,feq,iff,empty,
        ZERO,set,result, // SYS_POW: 0 to a nonzero power returns zero
      5, // else
        // A non-finite nonzero exponent has no finite binary expansion.
        get,exponent,get,exponent,sub,ZERO,fne,iff,empty,
          get,exponent,get,exponent,sub,set,result,
        5,
        // Invert before exponentiating so negative powers can be subnormal.
        get,exponent,ZERO,flt,iff,empty,
          ONE,get,base,divide,set,base,
        end,
        get,exponent,absolute,trunc,set,part,
        get,exponent,absolute,get,part,sub,set,half,
        get,base,absolute,set,root,
        // The fractional exponent is a binary fraction. Each successive
        // bit multiplies by a square root of the previous factor.
        block,empty,loop,empty,
          get,half,ZERO,feq,br_if,1,
          get,root,sqrt_op,tee,root,ONE,feq,br_if,1,
          get,half,get,half,add,tee,half,ONE,fge,iff,empty,
            get,result,get,root,mul,set,result,
            get,half,ONE,sub,set,half,
          end,
          br,0,
        end,end,
        // Exponentiation by squaring; the sign of a negative base applies
        // iff the truncated integral exponent is odd, as in SYS_POW.
        block,empty,loop,empty,
          get,part,ZERO,feq,br_if,1,
          get,part,TWO,divide,trunc,set,half,
          get,half,get,half,add,get,part,fne,iff,empty,
            get,result,get,base,mul,set,result,
          end,
          get,base,get,base,mul,set,base,
          get,half,set,part,br,0,
        end,end,
        end,
      end,
    end,
    get,result
  };
  // clang-format on
#undef ZERO
#undef ONE
#undef TWO
  memcpy(code + pos, ops, sizeof ops);
  pos += sizeof ops;
}
