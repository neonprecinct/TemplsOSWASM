// V5.03 PrsExp uses the preceding argument's unqualified class name for
// lastclass. Capture it before the argument is coerced to the formal type.
static void sourceClass(int t) {
  J.classEnd = J.i;
  J.classType = t;
}
static int classArgument(int dest) {
  expression(255);
  int t = J.classEnd == J.i ? J.classType : J.kind == RT_F64 ? REAL_T : J.kind;
  coerce(dest);
  narrow(dest);
  return t;
}
// Use the JIT literal pool or its relocated AOT counterpart, just as if
// the string had appeared at the call site.
static void literalArgument(const char *s) {
  I64 len = StrLen((char *)s) + 1;
  if (len > sizeof J.str - J.sl) {
    bad();
    return;
  }
  integer((aotActive ? aotLiteral : (U32)J.str) + J.sl);
  memcpy(J.str + J.sl, s, len);
  J.sl += len;
}
static void emitClassName(int t) {
  static const char *const scalar[] = {
#include "sysclassnames.inc"
  };
  t &= PTR - 1;
  if (nativeRecord(t))
    literalArgument(nativeClasses[t - 256].name);
  else if (isClass(t) && t - CLASS_T < J.ns)
    literalArgument(J.structs[t - CLASS_T].name);
  else if (isRecord(t))
    literalArgument(records[t - RECORD_T].name);
  else if (t < ITEMS(scalar) && scalar[t])
    literalArgument(scalar[t]);
  else
    bad();
}
