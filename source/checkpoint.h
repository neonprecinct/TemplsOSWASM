// An input expression can call functions, allocate storage or change variables
// before it reaches GetKey. On reentry those operations have already finished.
// Keep their results per suspended procedure and call site. Only statements
// with a potential wait use these wrappers. Ordinary calls remain direct.
#define INPUT_SITES 128
static void rawService(int n) {
  if (adaptedService(n))return;
  while (n++ < 6)
    integer(0);
  rawCall(0);
}
// Install the child slot only for an actual call. In particular a
// checkpoint hit must not consume a slot. Pop on suspension as well as
// return. On resume the same path visits the same saved child cursors.
static void checkpointCall(int id) {
  if (!id || id != J.scope || !J.ask || aotActive) {
    rawCall(id);
    return;
  }
  integer(INPUT_PUSH);
  integer(id);
  rawService(1);
  emit(80); // i64.eqz
  emit(4);
  emit(64);
  integer(0);
  emit(15);
  emit(11);
  rawCall(id);
  integer(INPUT_POP);
  integer(id);
  rawService(1);
  drop();
}
static void call(int id) {
  if (!J.recordCalls) {
    checkpointCall(id);
    return;
  }
  int scope = J.scope;
  int site = J.site++;
  if (site >= INPUT_SITES) {
    bad();
    return;
  }
  // Both service and user calls have seven i64 arguments. Waiting
  // procedures store their locals in J.pausedLocals, leaving these free.
  for (int j = 6; j >= 0; j--)
    setlocal(100 + j);
  integer(INPUT_HAS);
  integer(scope);
  integer(site);
  rawService(2);
  emit(0xa7); // i32.wrap_i64
  emit(4);
  emit(126); // if (result i64)
  integer(INPUT_LOAD);
  integer(scope);
  integer(site);
  rawService(2);
  emit(5);
  integer(INPUT_SAVE);
  integer(scope);
  integer(site);
  for (int j = 0; j < 7; j++)
    local(100 + j);
  checkpointCall(id);
  rawService(3);
  emit(11);
}
