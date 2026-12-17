// Freestanding support for the Kernel/StrPrint formatter. Format into an
// owned buffer first, then commit one checked copy into the caller's string.
// This also permits a format argument to reference that same destination.
#define FORMAT_LIMIT ((I64)sizeof readbuf)
static void formatPut(U8 **dst, U8 ch, U8 **buf) {
  if (memoryFault || *dst - *buf >= FORMAT_LIMIT) {
    memoryFault = 1;
    return;
  }
  SPutChar(dst, ch, buf);
}
static U64 formatMod(U64 *n, U64 radix) {
  U64 x = *n % radix;
  *n /= radix;
  return x;
}
static F64 unscale10(F64 d, I64 n) {
  // Pow10I64's cached powers end at -308. Normalize subnormals in two steps.
  if (n < -308) {
    d *= 1e308;
    n += 308;
  }
  return d / Pow10I64(n);
}
#if __has_include("docguest.h")
static U8 *GuestDocSave(I64, I64 *);
#endif
static U8 *formatFile(I64 name, Bool document) {
  if (document) {
#if __has_include("docguest.h")
    return GuestDocSave(name, NULL);
#else
    memoryFault = 1;
    return NULL;
#endif
  }
  U8 *p = fileIO(literal(name), NULL);
  return p ? StrNew(p, NULL) : NULL;
}
static void addressText(U8 *s, U64 addr, I64 digitsLimit) {
  I64 n = 1;
  for (U64 v = addr; v > 15; v >>= 4)
    n++;
  if (digitsLimit > 0 && digitsLimit < n)
    n = digitsLimit;
  *StrPrintHex(s, addr, n) = 0;
}
// Only Wasm offsets have meaning here. The caller link is DolDoc syntax.
static void addressLink(U8 *buf, U8 *label, U64 addr) {
  char *s = (char *)buf;
  StrCpy(s, "$LK,\"");
  StrCpy(s + StrLen(s), (char *)label);
  StrCpy(s + StrLen(s), "\",A=\"AD:0x");
  addressText(buf + StrLen(s), addr, 0);
  StrCpy(s + StrLen(s), "\"$");
}
static void outputString(U8 *text);
static I64 printDocVector(I64 doc, U8 *fmt, I64 count, I64 *args, Bool atomic);
#include "formatlib.inc"
static I64 printJoinGuest(I64 a, I64 b, I64 n, I64 args) {
  I64 values[ARG_LIMIT] = {0};
  if (n < 0 || n > ARG_LIMIT)
    return strFail();
  if (n) {
    U8 *p = checked(args, n * 8, 0);
    if (!p)
      return 0;
    memcpy(values, p, n * 8);
  }
  U8 *dst = a ? checked(a, 1, 1) : NULL;
  if (memoryFault)
    return 0;
  return (U32)StrPrintJoin(dst, (U8 *)literal(b), n, values);
}

// Extra formatting operands supplied by a compiled wide call. Copy all
// words before invoking a formatter that may modify its destination.
static I64 printVector(I64 address, I64 id) {
  I64 args[ARG_LIMIT + 1];
  int fixed = id == 1051 || id == 1052 || id == 1150 || id == 1151 ? 2 : 1;
  U8 *p = checked(address, 8 * (fixed + 1), 0);
  if (!p)
    return 0;
  memcpy(args, p, 8 * (fixed + 1));
  I64 argc = args[fixed], *argv = args + fixed + 1;
  if (argc < 0 || argc > ARG_LIMIT - fixed)
    return strFail();
  if (!checked(address, 8 * (fixed + 1 + argc), 0))
    return 0;
  memcpy(argv, p + 8 * (fixed + 1), 8 * argc);
  U8 *fmt = (U8 *)literal(args[fixed - 1]);
  if (memoryFault)
    return 0;
  if (id == 1150 || id == 1151)
    return printDocVector(args[0], fmt, argc, argv, id == 1151);
  if (id == 1050)
    return (U32)MStrPrint(fmt, argc, argv);
  if (id == 1051) {
    U8 *dst = args[0] ? checked(args[0], 1, 1) : NULL;
    return memoryFault ? 0 : (U32)StrPrint(dst, fmt, argc, argv);
  }
  if (id == 1052) {
    U8 *dst = modifiedString(args[0]);
    return dst ? (U32)CatPrint(dst, fmt, argc, argv) : 0;
  }
  if (id == PRINT && guestSilent())
    return 0;
  CTask *saved = Fs;
  if (Fs == &program)
    Fs = sys_focus_task;
  if (id == PRINT)
    guestPrint(fmt, argc, argv);
  Fs = saved;
  return 0;
}
