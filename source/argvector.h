// Wasm procedures keep the original seven-i64 ABI. A call with more than
// six fixed operands, or one accepting ..., passes an 8-byte argument
// vector in its first parameter. Extra operands retain their exact bits.
// In V5.03 argc counts the tail after the declared parameters, and argv
// points at its first element.
enum { ARG_COUNT_MASK = 31, ARG_VOID = 32, ARG_VARIADIC = 64, ARG_LIMIT = 32 };
static int needsVector(int signature) {
  return (signature & ARG_VARIADIC) || (signature & ARG_COUNT_MASK) > 6;
}
static int extraArguments(int paren, int fixed) {
  int extra = 0;
  if (!paren || K == ')')
    return 0;
  if (fixed)
    need(',');
  while (!J.err && K != ')') {
    if (fixed + extra >= ARG_LIMIT) {
      bad();
      break;
    }
    if (K == ',')
      integer(0);
    else
      expression(255);
    extra++;
    if (!accept(','))
      break;
  }
  return extra;
}
static void argumentSlot(int index) {
  local(117);
  if (index) {
    integer(8 * index);
    emit(124);
  }
}
static void writeArgument(int index) {
  setlocal(118);
  integer(MEM_UPDATE);
  argumentSlot(index);
  integer(8);
  local(118);
  integer('=');
  service(4);
  drop();
}
// Operands have already been evaluated left to right. Consume them last
// to first, so no partial vector or scratch local spans a nested expression.
static void packArguments(int fixed, int variadic, int extra, int target) {
  integer(NEW_OBJECT);
  integer(8 * (fixed + !!variadic + extra));
  integer(1);
  service(2);
  setlocal(117);
  if (variadic) {
    for (int i = extra; i; --i)
      writeArgument(fixed + i);
    integer(extra);
    writeArgument(fixed);
  }
  for (int i = fixed; i; --i)
    writeArgument(i - 1);
  // Keep the caller's release operation under the invocation on the
  // operand stack. This survives recursion and preserves the return value.
  integer(DEALLOC);
  local(117);
  if (target)
    integer(target);
  local(117);
}
static void releaseArguments(void) {
  setlocal(117);
  service(1);
  drop();
  local(117);
}
static void unpackArguments(int signature) {
  int fixed = signature & ARG_COUNT_MASK;
  local(0);
  setlocal(117);
  int words = fixed;
  if (signature & ARG_VARIADIC) {
    words++;
    argumentSlot(words);
    setlocal(words);
  }
  for (int j = 0; j < words; j++) {
    integer(MEM_READ);
    argumentSlot(j);
    integer(8);
    service(2);
    setlocal(j);
  }
}

// A print shortcut and a named formatting call have the same tail. Keep
// the small direct service call when it fits, including nested arguments.
static int callExceeds(int paren,int limit) {
  int depth = 0, commas = 0;
  for (int j = J.i + paren; j < J.nt; j++) {
    int k = J.t[j].k;
    if (k == ';' || (!depth && k == ')'))
      break;
    if (k == '(' || k == '[')
      depth++;
    else if (k == ')' || k == ']')
      depth--;
    else if (!depth && k == ',' && ++commas == limit)
      return 1;
  }
  return 0;
}
static int longFormatCall(int paren) { return callExceeds(paren,6); }
static void vectorFormatCall(int id, int n) {
  int fixed = id == 1051 || id == 1052 || id == 1150 || id == 1151 ? 2 : 1;
  if (n <= 6 || n > ARG_LIMIT) {
    bad();
    return;
  }
  packArguments(fixed, 1, n - fixed, 1056);
  integer(id);
  service(2);
  releaseArguments();
}
