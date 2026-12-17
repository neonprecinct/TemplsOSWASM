// The include router scans names only. None of these declarations become
// visible to the task until the ISO parser consumes them for real.
enum { PS_CELL=1, PS_CLASS, PS_FUNCTION };
typedef struct {
  char name[96][48];
  U8 kind[96];
  int count, calls, functions, classes;
} PackedScript;

static int pfScriptFind(PackedScript *script,char *name) {
  if (script)
    for (int i=script->count-1;i>=0;i--)
      if (equal(script->name[i],name)) return script->kind[i];
  return 0;
}

static int pfScriptAdd(PackedScript *script,char *name,int kind) {
  if (!script) return 1;
  if (script->count>=ITEMS(script->name) || pfScriptFind(script,name)) return 0;
  script->functions+=kind==PS_FUNCTION;
  script->classes+=kind==PS_CLASS;
  StrCpy(script->name[script->count],name);
  script->kind[script->count++]=kind;
  return 1;
}

static int pfScriptReady(PackedScript *script) {
  if (!script->calls) return 0;
  int available=0;
  for (int i=ITEMS(expressionImages);i<ITEMS(guestExpressions);i++) {
    ExpressionModule *m=guestExpressions+i;
    if (!m->guest || MSize(m->guest)!=m->length) available++;
  }
  return script->functions<=available;
}
