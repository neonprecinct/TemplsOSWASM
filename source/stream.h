// ISO PrsStreamBlk owns the CStreamBlk list. The prompt's outer lexer and
// its token array live on the Wasm side. A separate activation compiles the
// enclosed program and returns StreamPrint's bytes to that outer lexer.
typedef struct {
  CCmpCtrl *outer;
  U32 control;
  char *text;
  int ran, ok;
} StreamContext;
static StreamContext streamContexts[COMPILER_LEVELS];
static char *documentDefine(char *name) {
  if (!name || !*name)
    return NULL;
  LexDefine d;
  if (lexLocal(displayMacros+jitDepth,J.numDefines,name,&d)) return d.data;
  return (char *)Define((U8 *)name);
}

// V5.03 KW_DEFINE allocates a CHashDefineStr. Most definitions can stay
// local to a compiler invocation. HashPublic explicitly asks to retain one
// in the current task, including the ones generated in an InsReg branch.
static U8 publishedBuckets[256];
static GHash *publishHash(U8 *name, I64 mask, Bool value) {
  if (value && mask == HTT_DEFINE_STR && name && !memoryFault) {
    LexDefine d;
    if (lexLocal(displayMacros+jitDepth,J.numDefines,(char *)name,&d)) {
      GHash *old = taskFind(name, currentTable(), HTT_DEFINE_STR, sizeof(GHash));
      if (!old || old->cnt != -1 || !equal(literal(old->data), d.data))
        if (!DefineLoad(name, (U8 *)d.data))
          return NULL;
    }
  }
  GHash *entry = HashPublic(name, mask, value);
  if (value && entry && (entry->type & HTT_DEFINE_STR))
    publishedBuckets[HashStr(name) & 255] = 1;
  return entry;
}
// GrGlbls publishes the current grid dimensions in the task hash. Keep
// those real DefinePrint side effects, but always read code operands
// through the runtime grid services. A resize can occur between two
// calls to the same function. Array extents still pin their layer size.
static int gridDimension(const char *name) {
  return equal(name,"TEXT_COLS") || equal(name,"TEXT_ROWS");
}
// Check the task's live table on each new compile. Never cache a pointer
// into an old module or a task heap across a terminal close or HashRemDel.
// Copy into the Lex arena before any nested #exe can modify the hash.
static const LexDefine *lexPublished(CCmpCtrl *cc, char *name) {
  if (!streamReady || !Fs || aotActive || !publishedBuckets[HashStr((U8 *)name) & 255])
    return NULL;
  if (gridDimension(name)) return NULL;
  GHash *entry = guestHashLookup((U8 *)name, currentTable(), HTT_DEFINE_STR, 1, TRUE, NULL);
  if (!entry || !(entry->type & HTF_PUBLIC) || MSize((U8 *)entry) < sizeof(GHash) ||
      entry->cnt != -1 || !entry->data || cc->def_count >= ITEMS(cc->arena.defs))
    return NULL;
  char *data = literal(entry->data);
  if (memoryFault || !data)
    return NULL;
  int length = StrLen(data) + 1;
  char *replacement=lexReserve(cc,name);
  if (!replacement || length>sizeof cc->arena.text-(replacement-cc->arena.text)) return NULL;
  memcpy(replacement,data,length);
  return lexCommit(cc,replacement,length);
}

static I64 streamService(I64 ctrl, I64 output) {
  StreamContext *ctx = streamContexts + jitDepth;
  // Only the verified KCfgNew inside a live #exe can hand ownership
  // to the enclosing project. The V5.03 CKCfg begins with five pointers.
  if (!ctrl && streamReady && jitDepth && inheritedDefs[jitDepth] &&
      output==(U32)output && MSize((U8 *)(U32)output)==KCFG_BYTES) {
    ProjectConfig *cfg=projectConfig+jitDepth-1;
    releaseProjectConfig(cfg);
    cfg->ptr=(U8 *)(U32)output;
    memcpy(cfg->allocations,cfg->ptr,sizeof cfg->allocations);
    return 1;
  }
  if (!streamReady || !ctrl || ctrl != ctx->control)
    return 0;
  if (!output) {
    if (ctx->ran)
      return 1;
    ctx->ran = 1;
    Environment saved = *env;
    inheritedDefs[jitDepth + 1] = ctx->outer;
    nestedCompile(ctx->text, 0, -1, NULL);
    inheritedDefs[jitDepth + 1] = NULL;
    *env = saved;
    ctx->ok = !jitFrames[jitDepth + 1].err && !trap && !memoryFault && !exceptionPending &&
              fuel > 0;
    return 1;
  }
  if (!ctx->ran || !ctx->ok)
    return 0;
  char *src = literal(output);
  int size = StrLen(src) + 1;
  if (memoryFault || size > sizeof sourceText - J.sourceEnd) {
    ctx->ok = 0;
    return 0;
  }
  if (size > 1) {
    char *dest = sourceText + J.sourceEnd;
    memcpy(dest, src, size);
    J.sourceEnd += size;
    LexIncludeStr(ctx->outer, "StreamBlk", dest);
  }
  return 1;
}

static int streamBlock(CCmpCtrl *cc, char *base) {
  StreamContext *ctx = streamContexts + jitDepth;
  CLexFile *file = cc->lex_include_stk;
  if (!Fs || !env || !file || file->depth >= 15 || jitDepth + 1 >= COMPILER_LEVELS ||
      ctx->control || ++cc->evaluated > 256 || LexOne(cc) != '{')
    return 0;
  // LexOne ignores comments and quoted delimiters without running directives
  // inside this block. The child compiler processes them exactly once.
  char *first = cc->start + 1;
  int line = fileLine(file,cc->start);
  int depth = 1;
  while (depth) {
    int token = LexOne(cc);
    if (!token || token == LX_ERROR)
      return 0;
    if (token == '{')
      depth++;
    if (token == '}')
      depth--;
  }
  int len = cc->start - first;
  if (len < 0 || len + StrLen(env->definitions) >= sizeof sourceText - 2)
    return 0;
  U8 *block = CAlloc(len + 1, Fs);
  if (!block)
    return 0;
  memcpy(block, first, len);
  while (file->macro_origin && file->next)
    file = file->next;
  U8 *path = *file->full_name ? StrNew((U8 *)file->full_name, Fs) : NULL;
  I64 ctrl = lexerService(1450, (U32)block, J.included ? 0 : LA_CCF_CMD_LINE, (U32)path, 0);
  Free(path);
  if (!ctrl) {
    Free(block);
    return 0;
  }
  U8 *options=(U8 *)(U32)ctrl+LA_CC_opts;
  putWorld(options,J.streamOptions,8);
  U8 *task = guestTask();
  I64 old = getWorld(task + OFF_tasks_last_cc, 8);
  putWorld(task + OFF_tasks_last_cc, ctrl, 8);
  *ctx = (StreamContext){.outer = cc, .control = ctrl, .text = (char *)block};
  // A previous Cd(...);; can already have selected a lexical directory
  // before the outer statements run. Execute this block there, then
  // propagate an actual directory change to all following #includes.
  char saved[sizeof Fs->dir];
  StrCpy(saved,Fs->dir);
  if (*base && !equal(base,saved)) {
    StrCpy(Fs->dir,base);
    publishGuestDirectory();
  }
  streamLine[jitDepth+1]=line;
  isoRoutine("PrsStreamBlk", ctrl, 0, 0, 0, 0, 0);
  streamLine[jitDepth+1]=0;
  putWorld(task + OFF_tasks_last_cc, old, 8);
  int ok = ctx->ok && !memoryFault && !trap && !exceptionPending;
  if(ok)J.streamOptions=getWorld(options,8);
  if (ok && !equal(Fs->dir,*base ? base : saved))
    StrCpy(base,Fs->dir);
  else if (!equal(Fs->dir,saved)) {
    StrCpy(Fs->dir,saved);
    publishGuestDirectory();
  }
  *ctx = (StreamContext){0};
  lexerService(1451, ctrl, 0, 0, 0);
  return ok;
}
