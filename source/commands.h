// Re-enter the linked V5.03 command loop with a task-owned source buffer.
// Keep bootstrap expressions available for intrinsics and session variables.
// A data export is a guest heap address, never a Wasm function handle.
static int dataExport(char *id,I64 *v) {
  if (!Fs || Fs<tasks+2 || Fs>=tasks+2+MAX_USERS) return 0;
  GTable *table=(GTable*)guestHashTable();
  if (!table) return 0;
  GHash *entry=guestHashLookup((U8*)id,table,HTT_EXPORT_SYS_SYM,1,TRUE,NULL);
  if (!entry || !(entry->type&HTF_IMM) || MSize((U8*)entry)<__builtin_offsetof(GHash,sub_idx))
    return 0;
  *v=HashVal(entry);
  return 1;
}
static int packedStatements;
API int packedStatementCount(void) { return packedStatements; }
static int runPackedLine(char *p) {
  char declaration[48] = {0};
  // Symbol lookup observes memoryFault. A previous command's reported
  // bad address must not disable the next command's packed procedures.
  memoryFault = 0;
  int named = packedPrompt(p, declaration);
  if (!named) {
    if (!((*p >= '0' && *p <= '9') || *p == '(' || *p == '-' || *p == '~' || *p == '!'))
      return 0;
    char *end = scalarEnd(p);
    if (!end) return 0;
    while (*end == ' ' || *end == 9) end++;
    if (*end) return 0;
  }
  memoryFault = trap = exceptionPending = reentry = statementMemoryFault = 0;
  fuel = 2000000;
  if (named) trial = envs[Fs - tasks - 2];
  env = &trial;
  syncWorld();
  U8 *src = StrNew((U8 *)p, Fs);
  if (!src)
    return 0;
  U32 cc = lexerService(1450, (U32)src, 0, 0, 0);
  if (!cc) {
    Free(src);
    return 0;
  }
  // This exact buffer has just passed whole-line lookahead. Its ordinary
  // expressions need no second source scan inside LexStmt2Bin.
  if (named && !*declaration) statementSession(cc)->promptExpressions=1;
  lexerService(1452, cc, 0, 0, 0);
  guestTask()[OFF_tasks_new_answer] = 0;
  int before = packedBodyCount;
  I64 result;
  GHash *previous = NULL;
  GTable *table = (GTable *)guestHashTable();
  U32 kind=named==PF_DATA_DECL ? HTT_EXPORT_SYS_SYM : named==PF_GLOBAL_DECL ? HTT_GLBL_VAR : named==PF_CLASS_DECL ? HTT_CLASS : HTT_FUN;
  if (named && *declaration) {
    previous = guestHashLookup((U8 *)declaration,table,kind,1,TRUE,NULL);
    // Compile the real command-loop invocation. Declarations do not
    // execute their own bodies, yet still have a normal Wasm entry point.
    resetProgram(0);
    J.out = J.main;
    integer(NATIVE_ID + findNative("ExeCmdLine"));
    integer(cc);
    service(1);
    emit(11);
    int size = programModule();
    result = execute(code, size);
  } else
    result = isoRoutine("ExeCmdLine", cc, 0, 0, 0, 0, 0);
  GHash *binding=NULL;
  if (named==PF_GLOBAL_DECL || named==PF_CLASS_DECL || named==PF_DATA_DECL)
    binding=guestHashLookup((U8 *)declaration,table,kind,1,TRUE,NULL);
  int ok = !memoryFault && !statementMemoryFault && !trap && !exceptionPending &&
           !getWorld((U8 *)cc + LA_CC_error_cnt, 8) && !getWorld((U8 *)cc + LA_CC_token, 8) &&
           (named==PF_DATA_DECL ? binding && binding!=previous :
            named==PF_CLASS_DECL ? binding && binding!=previous && pfRememberClass((U32)binding) :
            named==PF_GLOBAL_DECL ? binding && binding!=previous && pfVariable(declaration)
                                 : guestTask()[OFF_tasks_new_answer] || packedBodyCount != before);
  lexerService(1451, cc, 0, 0, 0);
  if (trap) {
    message("Integer arithmetic trap");
    Fs->answer_type = 0;
    return 1;
  }
  if (!ok) {
    int division=exceptionPending && guestTask() &&
                 getWorld(guestTask()+OFF_tasks_except_ch,8)==DIVZERO_CH;
    // PrsFunJoin puts the new symbol in the table before parsing the
    // body to allow recursion. Unlink a failed definition so an earlier
    // working version remains callable after a syntax error.
    if (named && *declaration && before == packedBodyCount && !memoryFault) {
      GHash *entry = guestHashLookup((U8 *)declaration,table,kind,1,TRUE,NULL);
      if (entry && entry!=previous && named==PF_GLOBAL_DECL) {
        pfReleaseVariable((U8 *)entry);
        HashRemDel(entry,table,1);
      } else if (entry && entry != previous && (named==PF_CLASS_DECL ||
                 MSize((U8 *)entry) == LA_FUN_SIZE*(PTR_STARS_NUM+1))) {
        isoRoutine("ClassMemberLstDel", (U32)entry, 0, 0, 0, 0, 0);
        HashRemDel(entry,table,1);
      }
    }
    if (division) {
      message("Integer division error (DivZero)");
      Fs->answer_type=0;
    } else if (named)
      message(memoryFault || statementMemoryFault ? "Invalid memory access or allocation" : "Compiler error in declaration or call");
    memoryFault = exceptionPending = trap = 0;
    // Never retry a line whose declaration or arguments may have run.
    return named || division;
  }
  packedStatements++;
  Fs->answer = result;
  Fs->answer_type = guestTask()[OFF_tasks_new_answer] ? guestTask()[OFF_tasks_answer_type] : 0;
  if (Fs->answer_type==LX_RT_I0 || Fs->answer_type==RT_U0) Fs->answer_type=0;
  Fs->new_answer = TRUE;
  return 1;
}
#include "packedinclude.h"
// HomeSys.HC queues several statements on one command line. The last
// statement may be a directive. Use Lex with directives disabled to avoid
// treating quoted or commented text as a request to open a source file.
static int terminalInclude(char *line) {
  if (!at(line,"#")) return 0;
  CCmpCtrl cc;
  U8 buf[512];
  CmpCtrlNew(&cc,line,0);
  cc.str_buf=buf;
  cc.str_cap=sizeof buf;
  int last=';',k;
  while ((k=Lex(&cc)) && k!=LX_ERROR) {
    if (last==';' && k=='#' && Lex(&cc)==LX_TK_IDENT && equal(cc.ident,"include"))
      return 1;
    last=k;
  }
  return 0;
}
static void runLine(char *line) {
  char input[512];
  StrCpy(input, line);
  char *p = input;
  while (*p == ' ')
    p++;
  if (!*p)
    return;
  // Numeric and packed statements may install a new current module
  // without entering executeSource. Retire the old +TC indices first.
  outputTagCount = 0;
  if (match(p, "#include") || terminalInclude(p)) {
    if (!packedProgramInclude(p)) executeSource(p, 1);
    return;
  }
  trap = 0;
  if (runPackedLine(p))
    return;
  int n = (*p != 39 && *p != '"') ? runInteger(p) : 0;
  if (n) {
    if (trap) {
      message("Integer arithmetic trap");
      Fs->answer_type = 0;
    }
    return;
  }
  executeSource(input, 0);
  return;
}
#include "debugcalls.h"
