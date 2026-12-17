// A second terminal may suspend a scalar command in GetKey. It needs a
// separate Wasm entry point, statement cursors, literal pool and globals,
// just as Spawn does. The foreground remains the owner of screen callbacks.
static struct {
  CTask *owner;
  U64 serial;
  int level, bytes, result;
  F64 started;
  U8 module[sizeof code];
  Environment symbols;
  SessionLiterals literals;
  PausedChain frames;
  WorkerRows rows;
} reader;
static int liveReader(void) {
  return reader.owner && reader.owner->task_num==reader.serial &&
         TaskValidate(reader.owner) && !reader.owner->closed;
}
API int readerWaiting(void) {
  return liveReader() && sys_focus_task==reader.owner;
}
static void readerRun(int ch,int scan) {
  int previousLevel=jitDepth, oldQuestion=question, budget=fuel;
  Environment *caller=env;
  PausedChain *previous=chain;
  CTask *task=Fs;
  jitDepth=reader.level;
  Fs=reader.owner;
  env=&reader.symbols;
  chain=&reader.frames;
  static SessionLiterals saved;
  saveLiterals(&saved);
  loadLiterals(&reader.literals);
  question=0;
  fuel=200000;
  if (ch>=0) {
    if (ch==13) ch=10;
    if (!scan && ch>0 && ch<256) scan=isoRoutine("Char2ScanCode",ch,0,0,0,0,0);
    if (!isoRoutine("TaskMsg",taskPtr(Fs),0,2,ch,scan,0)) memoryFault=1;
  }
  managerCompiling++;
  peerExecuting=2;
  I64 result=memoryFault?0:execute(reader.module,reader.bytes);
  peerExecuting=0;
  managerCompiling--;
  if (question!=-1 || memoryFault || exceptionPending || trap) {
    reader.owner=NULL;
    if (memoryFault || exceptionPending || trap) {
      message(memoryFault?"Unsupported peer access":"Peer execution trapped");
      Fs->new_answer=0;
    } else {
      envs[Fs-tasks-2]=reader.symbols;
      Fs->answer=result;
      Fs->answer_type=reader.result;
      Fs->answer_time=now()-reader.started;
      Fs->new_answer=1;
    }
  }
  question=oldQuestion;
  fuel=budget;
  trap=memoryFault=exceptionPending=0;
  loadLiterals(&saved);
  jitDepth=previousLevel;
  chain=previous;
  env=caller;
  Fs=task;
}
static void startReader(int bytes,F64 start) {
  reader.owner=Fs;
  reader.serial=Fs->task_num;
  reader.level=jitDepth;
  reader.result=J.result;
  reader.started=start;
  reader.bytes=bytes;
  memcpy(reader.module,code,bytes);
  reader.symbols=*env;
  saveLiterals(&reader.literals);
  memset(&reader.frames,0,sizeof reader.frames);
  memset(&reader.rows,0,sizeof reader.rows);
  memset(reader.frames.pc,255,sizeof reader.frames.pc);
  memset(reader.rows.cursor,255,sizeof reader.rows.cursor);
  reader.frames.rows=&reader.rows;
  reader.frames.workerDepth=jitDepth;
  readerRun(-1,0);
}
static void readerKey(int ch,int scan) {
  CTask *terminal=reader.owner;
  readerRun(ch<0?0:ch,scan);
  if (!liveReader()) {
    CTask *old=Fs;
    Fs=terminal;
    CmdLinePmt();
    Fs=old;
  }
}
