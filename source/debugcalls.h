// Stop before the first direct call in a prompt command, before evaluating
// its arguments. The pending source belongs to the terminal. This path
// neither modifies Wasm instructions nor restarts a partially run module.
typedef struct {
  U32 address, symbol;
  int step;
  char text[512];
} DebugCall;
static DebugCall debugCalls[MAX_USERS];

static int debugTarget(char *line) {
  char name[48];
  while (*line==' ' || *line=='\t') line++;
  if (!ident((U8)*line)) return 0;
  int n=0;
  while (ident((U8)*line) || (*line>='0' && *line<='9')) {
    if (n>=sizeof name-1) return 0;
    name[n++]=*line++;
  }
  name[n]=0;
  while (*line==' ' || *line=='\t') line++;
  if (*line!='(' && *line!=';') return 0;
  int address=packedAddress(name);
  if (address) return address;
  for (int i=0; built[i].name; i++)
    if (equal(name,built[i].name))
      return built[i].id==UNAVAILABLE ? 0 : CB_BUILTIN+built[i].id;
  int index=findNative(name);
  return index>=0 && tableSlot(index) ? NATIVE_ID+index : 0;
}
// Separate direct, semicolon-terminated calls at source boundaries only.
// A quoted semicolon, nested invocation or escaped quote cannot end a step.
// Leave compound expressions, declarations and comments for ordinary G2.
static char *directCallEnd(char *p) {
  while (*p==' ' || *p=='\t') ++p;
  if (!ident((U8)*p)) return NULL;
  while (ident((U8)*p) || (*p>='0' && *p<='9')) ++p;
  while (*p==' ' || *p=='\t') ++p;
  if (*p=='(') {
    int level=1;
    ++p;
    while (level && *p) {
      if (*p=='"' || *p=='\'') {
        char delimiter=*p++;
        while (*p && *p!=delimiter) {
          if (*p=='\\' && *++p==0) return NULL;
          ++p;
        }
        if (!*p) return NULL;
      } else if (*p=='(') ++level;
      else if (*p==')') --level;
      else if (*p=='{' || *p=='}' || *p==';' ||
               (*p=='/' && (p[1]=='/' || p[1]=='*'))) return NULL;
      ++p;
    }
    if (level) return NULL;
  }
  while (*p==' ' || *p=='\t') ++p;
  if (*p!=';') return NULL;
  ++p;
  while (*p==' ' || *p=='\t') ++p;
  return p;
}
static int requestDebugStep(I64 task) {
  if (task!=(U32)guestTask() || Fs<tasks+2 || Fs>=tasks+2+MAX_USERS ||
      activeWorker || jitDepth) return 0;
  DebugCall *pending=debugCalls+(Fs-tasks-2);
  if (!pending->address || pending->step) return 0;
  for (char *s=pending->text; *s;) {
    if (!debugTarget(s) || !(s=directCallEnd(s))) return 0;
  }
  pending->step=1;
  return 1;
}
static int debugStop(DebugCall *pending,char *line) {
  U8 *task=guestTask();
  if (pending->address || !getWorld(task+OFF_tasks_bpt_lst,8)) return 0;
  memoryFault=trap=exceptionPending=0;
  fuel=2000000;
  int address=debugTarget(line);
  if (!address) return 0;
  U64 node=isoRoutine("BptFind",address,taskPtr(Fs),0,0,0,0);
  if (!node || node>0xffffffffU || MSize((U8*)(U32)node)<24 ||
      !*((U8*)(U32)node+16) || memoryFault) return 0;
  pending->address=address;
  pending->symbol=symbolFor(address);
  StrCpy(pending->text,line);
  putWorld(task+OFF_tasks_rip,address,8);
  isoRoutine("Dbg2",0,0,0,0,0,0);
  return 1;
}
static void run() {
  if (Fs<tasks+2 || Fs>=tasks+2+MAX_USERS || jitDepth || activeWorker) {
    runLine(Fs->line);
    return;
  }
  DebugCall *pending=debugCalls+(Fs-tasks-2);
  if (debugStop(pending,Fs->line)) return;
  runLine(Fs->line);
  if (!pending->address || question || editing || anim || endingTask==Fs ||
      (guestTask()[OFF_tasks_task_flags+1]&1)) return;
  U32 target=pending->address;
  int step=pending->step;
  pending->step=0;
  pending->address=0;
  putWorld(guestTask()+OFF_tasks_rip,0,8);
  if (debugTarget(pending->text)!=target || pending->symbol!=symbolFor(target)) {
    message("Debugger target changed");
    return;
  }
  Fs->answer_type=0;
  char *next=step?directCallEnd(pending->text):NULL;
  if (!next || !*next) {
    runLine(pending->text);
    return;
  }
  // Never rerun the executed prefix. Keep only the untouched calls for
  // later S/G2, retaining the identity check even across redefinitions.
  char first[sizeof pending->text];
  int width=next-pending->text;
  memcpy(first,pending->text,width);
  first[width]=0;
  U32 nextId=debugTarget(next), nextSymbol=symbolFor(nextId);
  for(int j=0;;++j){ pending->text[j]=next[j]; if(!next[j])break; }
  runLine(first);
  if (endingTask==Fs || !nextId || memoryFault || exceptionPending || trap) return;
  pending->address=nextId;
  pending->symbol=nextSymbol;
  putWorld(guestTask()+OFF_tasks_rip,nextId,8);
  isoRoutine("Dbg2",0,0,0,0,0,0);
}
