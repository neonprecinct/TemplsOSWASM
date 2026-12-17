// Run code through a second activation of the same Wasm compiler. The parent
// still owns its locals, literal pool, and control state. A single fuel count
// applies across nested executions. Children cannot take over the keyboard.
static int validSourceName(char *s) {
  if (!s || !*s || StrLen(s) > 480)
    return 0;
  for (char *p = s; *p; p++)
    if (*p == '"' || *p == '\\' || (U8)*p < 32)
      return 0;
  return 1;
}
static void putInclude(char *out, char *file) {
  StrCpy(out, "#include \"");
  StrCpy(out + StrLen(out), file);
  StrCpy(out + StrLen(out), "\";");
}
// Enter this mode only when executing a prompt or source file. Syntax
// probes and the offline link pass continue to reject executable #exe.
static int compileWithStreams(int include) {
  // A mounted project's #exe prelude can have performed Cd even when a
  // later include or declaration fails. Restore both task views if the
  // outer compilation did not produce a module.
  char callerDir[sizeof Fs->dir];
  if (include) StrCpy(callerDir,Fs->dir);
  int previous = streamReady;
  streamReady = 1;
  int size = programCompile(sourceText);
  streamReady = previous;
  if (!size && include && !equal(callerDir,Fs->dir)) {
    StrCpy(Fs->dir,callerDir);
    publishGuestDirectory();
  }
  return size;
}
#include "ostestframe.h"
static int scriptInputBytes;
static Environment beforeCompile[COMPILER_LEVELS];
static int loadProcedures(char *src,int isfile,I64 *result);
static I64 nestedCompile(char *src, int isfile, int argc, I64 *args) {
  if (jitDepth >= COMPILER_LEVELS - 1 || trap || memoryFault || !src) {
    if (jitDepth >= COMPILER_LEVELS - 1)
      message("Compiler nesting limit");
    return 0;
  }
  // #exe in a file already inherits that file's lexical definitions.
  // As for the enclosing include, do not concatenate unrelated snippets
  // from the interactive terminal. A prompt #exe still sees its functions.
  int streamFile=J.included && inheritedDefs[jitDepth+1];
  int n = StrLen(src), old = (isfile || streamFile) ? 0 : StrLen(env->definitions);
  if (old + n >= sizeof sourceText - 2) {
    message("Source limit exceeded");
    return 0;
  }
  I64 loaded=0;
  if (J.loadCalls && !jitDepth && !aotActive && !streamReady && argc<0 &&
      n<sizeof sourceText && loadProcedures(src,isfile,&loaded))
    return loaded;
  int parentFile = compilingFile;
  jitDepth++;
  beforeCompile[jitDepth] = *env;
  // PrsStreamBlk runs inside the enclosing file. Its source can itself
  // contain directives and must retain that file's command-line flag.
  compilingFile = isfile || streamFile;
  if (old)
    memcpy(sourceText, env->definitions, old);
  StrCpy(sourceText + old, src);
  nestedArgs[jitDepth] = argc;
  if (argc > 0)
    memcpy(nestedValues[jitDepth], args, argc * sizeof(I64));
  int managed = isfile && jitDepth==1 && !aotActive && frameOwner(Fs) &&
                equal(framePeer.request,src) && frameCaller();
  if (managed) {
    framePeer.request[0]=0;
    compilingPeerFrame=framePeer.mode;
  }
  int len = isfile && !aotActive ? compileWithStreams(1) : programCompile(sourceText);
  if (managed) {
    compilingPeerFrame=0;
    // The compiler's main instruction buffer is free after module
    // emission. Reuse it only while this activation remains intact.
    if (len>sizeof J.main || J.drawOwner) {
      len=0;
      bad();
    }
    J.peerLength=len;
    if (len) {
      memcpy(J.main,code,len);
      newDrawingWindow(J.displayFile);
    }
  }
  I64 result = 0;
  if (!len) {
    *env = beforeCompile[jitDepth];
    message("Compiler error in nested source");
  } else {
    if (J.warnings)
      message("Warning: Assert Failed");
    if (compilingPeerInput && jitDepth==1 && len<=sizeof J.main) {
      scriptInputBytes=len;
      memcpy(J.main,code,len);
    }
    result = managed && framePeer.mode==2 ? runTimedFrame(1) : execute(code, len);
    if (!trap && !memoryFault) {
      if (!isfile && J.definitionsOnly && old + n + 2 < sizeof env->definitions) {
        StrCpy(env->definitions, sourceText);
        StrCpy(env->definitions + n + old, "\n");
      }
      if (isfile) {
        // Included procedures and variables are local to that file.
        // Preserve writes to existing globals, then drop any new symbols.
        env->count = beforeCompile[jitDepth].count;
        memcpy(env->vars, beforeCompile[jitDepth].vars, sizeof env->vars);
      }
      if ((U64)result - (U32)J.str < (U64)J.sl)
        result = (U32)StrNew((U8 *)literal(result), NULL);
    } else
      *env = beforeCompile[jitDepth];
  }
  jitDepth--;
  compilingFile = parentFile;
  return result;
}
#include "suiteinput.h"
static void submitProgram(CTask *task, char *source, int wait) {
  if (!task || !source || memoryFault || jitDepth >= COMPILER_LEVELS - 1)
    return;
  if (wait && runScriptPeer(task,source))return;
  if (wait) {
    CTask *caller = Fs;
    Environment *parent = env;
    if (task != Fs) {
      if (task < tasks + 2 || task >= tasks + 2 + MAX_USERS)
        return;
      Fs = task;
      env = &envs[task - tasks - 2];
    }
    while (*source == ' ' || *source == '\t' || *source == '\n')
      source++;
    if (task!=caller && reportCall(source)) {
      startReportPeer(caller,task,source);
      env=parent;
      Fs=caller;
      return;
    }
    I64 r = nestedCompile(source, match(source, "#include"), -1, NULL);
    if (task != caller) {
      task->answer = r;
      task->answer_type = jitFrames[jitDepth + 1].result;
    }
    env = parent;
    Fs = caller;
    if (task != caller) retireTask(task);
  } else {
    if (sent - received >= 32 || StrLen(source) > 500) {
      message("Task input limit");
      return;
    }
    PendingText *p = &pending[sent++ % 32];
    p->code = 1;
    p->target = task;
    StrCpy(p->command, source);
  }
}
// Foreground callers get a return value. Posted jobs run after the
// caller has returned. Neither path owns an independent keyboard loop.
static I64 runServant(CTask *child, char *src) {
  CTask *caller = Fs;
  Environment *parent = env;
  Fs = child;
  env = &envs[child - tasks - 2];
  while (*src == ' ' || *src == '\t' || *src == '\n')
    src++;
  I64 value = nestedCompile(src, match(src, "#include"), -1, NULL);
  Fs = caller;
  env = parent;
  return value;
}
static int queueServant(CTask *child, char *src) {
  if (sent - received >= 32 || StrLen(src) > 500)
    return 0;
  PendingText *job = pending + (sent++ % 32);
  job->target = child;
  job->code = 2;
  StrCpy(job->command, src);
  return 1;
}
#include "nested.inc"
static I64 nestedService(int id, I64 a, I64 b, I64 c, I64 d, I64 e, I64 f, I64 *args) {
  switch (id) {
  case 1320: {
    CTask *parent = b ? commandTarget(b) : NULL;
    if (b && !parent)
      return 0;
    U8 *out = c ? checked(c, 8, 1) : NULL;
    return nestedPopUp((U8 *)literal(a), parent, out);
  }
  case 1321:
    return nestedPopUpPrint((U8 *)literal(a), 5, args);
  case 1310:
    if (c || d) {
      message("Compiler flags or context unsupported");
      return 0;
    }
    {
      char *src = literal(a);
      return nestedCompile(src, match(src, "#include"), -1, NULL);
    }
  case 1311:
    return nestedPrint((U8 *)literal(a), 5, args);
  case 1312:
  case 1313:
    if (b) {
      message("Compiler flags unsupported");
      return 0;
    }
    if (id == 1312)
      return nestedFile(literal(a), "HC.Z", -1, NULL);
    if (f < 0 || f > 3)
      return 0;
    // A single packed function uses CMain's RunFile and LastFun. Keep
    // the file compiler for source needing the larger bootstrap grammar.
    if (packedFile(literal(a))) {
      I64 *v = (I64 *)MAlloc(6 * sizeof(I64), NULL);
      if (!v) return 0;
      v[0]=a; v[1]=b; v[2]=f; v[3]=c; v[4]=d; v[5]=e;
      I64 result = isoRoutine("RunFile", (U32)v, 0, 0, 0, 0, 0);
      Free((U8 *)v);
      return result;
    }
    return nestedRun(literal(a), f, args + 1);
  case 1314:
    nestedInStr((U8 *)literal(a), 5, args);
    break;
  case 1315:
    nestedXTalkStr(commandTarget(a), (U8 *)literal(b), 4, args + 1);
    break;
  case 1316:
    nestedXTalkStrWait(commandTarget(a), (U8 *)literal(b), 4, args + 1);
    break;
  case 1317: {
    char name[512], st[544];
    char *path = literal(a);
    if (!validSourceName(path))
      break;
    ExtDft(name, path, "IN.Z");
    putInclude(st, name);
    submitProgram(Fs, st, 0);
    break;
  }
  case 1318:
    queueText(Fs, (U8 *)literal(a), 5, args);
    break;
  case 1319: {
    CTask *t = commandTarget(a);
    if (!t)
      break;
    U8 *buf = StrPrintJoin(NULL, (U8 *)literal(b), 4, args + 1);
    if (!buf)
      break;
    if (scriptOwner(t) || (StrLen(buf) && buf[StrLen(buf) - 1] == '\n'))
      submitProgram(t, (char *)buf, 1);
    else
      queueText(t, (U8 *)"%s", 1, (I64[]){(U32)buf});
    Free(buf);
    break;
  }
  }
  return 0;
}
