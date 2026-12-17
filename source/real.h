// Keep the service and user-function ABI uniform. Registers and individual
// floating operations use Wasm f64, bitcast only across the i64 boundary.
static I64 realBits(F64 value) {
  union {
    F64 d;
    I64 n;
  } x = {.d = value};
  return x.n;
}
static F64 realValue(I64 value) {
  union {
    F64 d;
    I64 n;
  } x = {.n = value};
  return x.d;
}
#define MATH_IMPORT(n) __attribute__((import_module("math"), import_name(n)))
MATH_IMPORT("atan") F64 ATan(F64);
MATH_IMPORT("atan2") F64 angleYX(F64, F64);
MATH_IMPORT("tan") F64 Tan(F64);
MATH_IMPORT("exp") F64 Exp(F64);
MATH_IMPORT("log") F64 Ln(F64);
MATH_IMPORT("log2") F64 Log2(F64);
MATH_IMPORT("log10") F64 Log10(F64);
MATH_IMPORT("pow") F64 mathPower(F64, F64);
static F64 power(F64 x, F64 y) {
  if (!y)
    return 1;
  if (!x)
    return 0;
  F64 a = mathPower(__builtin_fabs(x), y);
  return (x < 0 && __builtin_fabs(y) < 0x1p53 && ((I64)y & 1)) ? -a : a;
}
static F64 Arg(F64 x, F64 y) { return angleYX(y, x); }
// Binary remainder with a truncating quotient. Reducing the exact
// significands avoids overflow and cancellation in x-trunc(x/y)*y.
static F64 realMod(F64 x,F64 y) {
  const U64 sign=1ULL<<63, inf=0x7ff0000000000000ULL, bit=1ULL<<52;
  U64 sx=realBits(x)&sign, a=realBits(x)&~sign, b=realBits(y)&~sign;
  if (!b || a>=inf || b>inf) return __builtin_nan("");
  if (a<b) return x;
  if (a==b) return realValue(sx);
  int ex=a>>52,ey=b>>52;
  if (ex) a=(a&(bit-1))|bit;
  else {
    int shift=__builtin_clzll(a)-11;
    a<<=shift; ex=1-shift;
  }
  if (ey) b=(b&(bit-1))|bit;
  else {
    int shift=__builtin_clzll(b)-11;
    b<<=shift; ey=1-shift;
  }
  // During reduction a is below 2*b. Skip all zero quotient bits
  // with one shift, stopping when both significands share a scale.
  while (ex>ey) {
    if (a>=b) a-=b;
    if (!a) return realValue(sx);
    int shift=__builtin_clzll(a)-11;
    if (shift<1) shift=1;
    if (shift>ex-ey) shift=ex-ey;
    a<<=shift; ex-=shift;
  }
  if (a>=b) a-=b;
  if (!a) return realValue(sx);
  int shift=__builtin_clzll(a)-11;
  a<<=shift; ex-=shift;
  // A nonzero exact remainder cannot be below the least subnormal.
  if (ex<=0) a>>=1-ex;
  else a+=((U64)ex-1)<<52;
  return realValue(sx|a);
}
#define Sqrt __builtin_sqrt
#define SqrI64(n) ((I64)(n) * (I64)(n))
#define GR_SCALE 4294967296.0
#define REAL_PI 3.14159265358979323846
typedef struct __attribute__((packed)) {
  F64 x, y;
} Complex;
typedef struct __attribute__((packed)) {
  I32 x, y, z;
} CD3I32;
#include "real.inc"

static int realConstant(const char *name,I64 *bits) {
  for (int i=0;i<sizeof realConstants/sizeof realConstants[0];i++)
    if (name[0]==realConstants[i].name[0] && equal(name,realConstants[i].name)) {
      *bits=realConstants[i].bits;
      return 1;
    }
  return 0;
}
