// Only wakeups cross this boundary. The CJob queue, source string, flags
// and completion records all live in the packed guest structures.
static I64 isoRoutine(char *, I64, I64, I64, I64, I64, I64);
static Environment adamEnv;
static CTask *coreSubmitter;
static I64 jobWake(I64, I64);
// A pending wake must survive contention on either end of the request.
// These offsets and masks come from the ISO's CJobCtrl and CJob layouts.
static int jobBlocked(CTask *t, int terminal) {
  if (!t || !TaskValidate(t)) return 0;
  U8 *ctrl=(U8 *)taskPtr(t)+OFF_tasks_srv_ctrl;
  if (getWorld(ctrl+OFF_job_ctrl_flags,8)&JOB_BUSY_MASK) return 1;
  I64 first=getWorld(ctrl,8);
  if (!first || first==(U32)ctrl || (U64)first>0xffffffffU) return 0;
  U8 *job=(U8 *)(U32)first;
  if (MSize(job)!=JOB_ITEM_SIZE) return 0;
  // A message in front of a terminal command must be consumed by
  // ScanMsg. Keep its wake until then. A worker resumes ScanMsg itself.
  I64 code=getWorld(job+OFF_job_code,8),msg;
  if (code<JOB_FIRST_EXEC)
    return terminal && getWorld(job,8)!=(U32)ctrl &&
           findConstant("JOBT_MSG",&msg) && code==msg;
  if (getWorld(job+OFF_job_flags,8)&JOB_AUTO_FREE_MASK) return 0;
  I64 recipient=getWorld(job+OFF_job_master,8);
  CTask *master=recipient ? gdTask(recipient) : NULL;
  return master && TaskValidate(master) &&
      (getWorld((U8 *)taskPtr(master)+OFF_tasks_srv_ctrl+OFF_job_ctrl_flags,8)&JOB_BUSY_MASK);
}
// An editor can submit a source file to a fresh user task and wait for
// that terminal to exit before accepting its next queued command. Keep
// both task numbers since either terminal's slot may be reused.
typedef struct {
  CTask *child;
  U64 childId, parentId;
} TerminalJoin;
static TerminalJoin childWait[MAX_USERS];
static int waitingForChild(CTask *parent) {
  if (parent<tasks+2 || parent>=tasks+2+MAX_USERS) return 0;
  TerminalJoin *entry=childWait+(parent-tasks-2);
  return entry->child && parent->task_num==entry->parentId &&
         TaskValidate(entry->child) && entry->child->task_num==entry->childId;
}
static int runInChild(I64 path) {
  char command[544];
  char *name=literal(path);
  CTask *owner=Fs;
  if (memoryFault || jitDepth || !validSourceName(name) || sent-received>25 ||
      owner<tasks+2 || owner>=tasks+2+MAX_USERS || !TaskValidate(owner) ||
      waitingForChild(owner))return 0;
  putInclude(command,name);
  CTask *child=newTerminal();
  if (!child)return 0;
  childWait[owner-tasks-2]=(TerminalJoin){child,child->task_num,owner->task_num};
  putWorld((U8 *)taskPtr(child)+OFF_tasks_parent_task,taskPtr(owner),8);
  submitProgram(child,command,0);
  submitProgram(child,"\"Press <CTRL-ALT-x> to kill the task.\\n\";",0);
  WinFocus(child);
  return 1;
}
static CTask *releaseChild(CTask *child) {
  for (int i=0;i<MAX_USERS;i++) {
    TerminalJoin *entry=childWait+i;
    CTask *parent=tasks+2+i;
    if (entry->child==child && entry->childId==child->task_num) {
      entry->child=NULL;
      if (TaskValidate(parent) && parent->task_num==entry->parentId)return parent;
    }
  }
  return NULL;
}
static int pendingBlocked(PendingText *job) {
  return waitingForChild(job->target) || suspended(job->target) || (job->code==3 && jobBlocked(job->target,1));
}
static I64 drainJobs(CTask *target, int fromQueue) {
  if (!target || !TaskValidate(target) || suspended(target))
    return 0;
  CTask *caller = Fs;
  Environment *parent = env;
  if (target == adam_task)
    env = &adamEnv;
  else if (caller != target || fromQueue)
    env = &envs[target - tasks - 2];
  Fs = target;
  I64 n = isoRoutine("JobsHndlr", 0, 0, 0, 0, 0, 0);
  if (!memoryFault && !trap && !endingTask) {
    // InputFilterTask compiles the posted HolyC. Its output becomes
    // terminal input. Preserve the original target through nested jobs.
    FilterOutput sink = {target}, *prev = inputSink;
    inputSink = &sink;
    isoRoutine("InputFilterTask", 0, 0, 0, 0, 0, 0);
    inputSink = prev;
    if (sink.length > 500)
      memoryFault = 1;
    else if (sink.length && !endingTask)
      queueInput(target, sink.text);
  }
  Fs = caller;
  env = parent;
  if (target != caller || fromQueue)
    retireTask(target);
  // An earlier job may have exposed a blocked completion farther
  // down the same queue. Keep one notification for a later turn.
  if(TaskValidate(target) && jobBlocked(target,1)){
    U8 *ctrl=(U8 *)taskPtr(target)+OFF_tasks_srv_ctrl;
    if(getWorld(ctrl,8)!=(U32)ctrl)jobWake(taskPtr(target),0);
  }
  return n;
}
// TaskEnd runs only at a scheduler boundary. A worker can yield from
// its end callback, so redirect and resource release are separate visits.
// The phase is consumed once by the linked routine. Even an earlier trap
// or a failed command with exhausted fuel must not strand drive locks.
enum { END_REDIRECT=1, END_RELEASE=2 };
static int taskEndPhase;
static I64 visitTaskEnd(int phase) {
  CTask *end=endingTask;
  int old=taskEndPhase, budget=fuel, fault=memoryFault;
  int priorTrap=trap, pendingException=exceptionPending;
  endingTask=NULL;
  memoryFault=trap=exceptionPending=0;
  fuel=100000;
  taskEndPhase=phase;
  I64 result=isoRoutine("TaskEnd",0,0,0,0,0,0);
  taskEndPhase=old;
  fuel=budget;
  memoryFault|=fault;
  trap|=priorTrap;
  exceptionPending|=pendingException;
  endingTask=end;
  return result;
}
static int validWorkerFunction(I64, int);
static int publishWorkerQueue(I64 addr, int insert);
static int acceptsWorkerJob(int i);
static I64 sethLifecycle(I64 addr, I64 mode);
static I64 jobWake(I64 addr, I64 mode) {
  if (mode>=10 && mode<=13) return sethLifecycle(addr,mode);
  if (mode==8 || mode==9) return publishWorkerQueue(addr,mode==8);
  if (mode==7) {
    if (addr!=taskPtr(Fs)) return 0;
    int phase=taskEndPhase;
    taskEndPhase=0;
    return phase;
  }
  if(mode==5 || mode==6){
    // A synchronous call cannot borrow a sleeping continuation.
    // Spawn may retain one. Packed symbols belong to the submitter.
    if((U64)addr-CB_PACKED<ITEMS(guestExpressions)){
      PackedSignature *sig=packedSignatures+(addr-CB_PACKED);
      CTask *saved=Fs;
      if(coreSubmitter && (saved==adam_task || saved==secondarySeth))Fs=coreSubmitter;
      int ok=sig->record && pfLookup(sig->record)==sig && sig->argc<=1;
      Fs=saved;
      return ok;
    }
    return validWorkerFunction(addr,mode==6);
  }
  if (mode==4) {
    // Never enter JobResGet's Yield loop on the compositor stack.
    // Run its original result scan and disposal for completed jobs only.
    int ty=nativeType("CJob"),offset,count;
    I64 bit;
    if (addr>0 && addr<=0xffffffffU && nativeRecord(ty) &&
        MSize((U8 *)(U32)addr)>=width(ty) &&
        nativeMember(ty,"flags",&offset,&count)==2 &&
        findConstant("JOBf_DONE",&bit) && (U64)bit<64 &&
        (getWorld((U8 *)(U32)addr+offset,8)&(1ULL<<bit)))
      return isoRoutine("JobResGet",addr,0,0,0,0,0);
    memoryFault=1;
    return 0;
  }
  if(mode==3){
    CTask *receiver=addr==taskPtr(adam_task) ? adam_task :
        secondarySeth && sethCount>1 && addr==taskPtr(secondarySeth) ? secondarySeth : NULL;
    if(!receiver || !TaskValidate(receiver))return 0;
    // Execute in the receiving task while the submitting command's
    // Wasm table, arguments and globals are still current.
    CTask *sender=Fs,*before=coreSubmitter;
    if(!before || (sender!=adam_task && sender!=secondarySeth))coreSubmitter=sender;
    Fs=receiver;
    I64 n=isoRoutine("CoreAPSethInit",0,0,0,0,0,0);
    if(exceptionPending && sender!=receiver)
      putWorld((U8 *)taskPtr(sender)+OFF_tasks_except_ch,
               getWorld(guestTask()+OFF_tasks_except_ch,8),8);
    Fs=sender;
    coreSubmitter=before;
    return n;
  }
  if (mode == 2) {
    // A synchronous result read may precede the normal end-of-command
    // event-loop drain. Keep other queued commands in their original order.
    unsigned count = sent - received;
    for (unsigned i = 0; i < count && received != sent; i++) {
      unsigned at = received;
      while (at != sent && (pending[at % 32].code != 3 || pendingBlocked(&pending[at % 32])))
        at++;
      if (at == sent)
        break;
      CTask *target = pending[at % 32].target;
      while (at != received) {
        pending[at % 32] = pending[(at - 1) % 32];
        at--;
      }
      received++;
      drainJobs(target, 0);
      if (memoryFault || trap || endingTask)
        break;
    }
    return 0;
  }
  int slot=workerId(addr);
  if (slot>=0) {
    // A worker's scheduler watches its real next_waiting link. Do not
    // schedule a terminal wake or borrow the submitter's environment.
    if (mode==-2 || mode==-3)
      return (mode==-2 || !jitDepth) && acceptsWorkerJob(slot) ? 2 : 0;
    if (mode==1 && !jitDepth && acceptsWorkerJob(slot)) {
      U8 *head=world.tasks[WORKER_BASE+slot]+OFF_tasks_srv_ctrl;
      U64 first=getWorld(head,8);
      if (first && first<=0xffffffffU && first!=(U32)head) {
        U8 *job=(U8 *)(U32)first;
        if (MSize(job)==JOB_ITEM_SIZE && getWorld(job+OFF_job_code,8)==JOB_FIRST_EXEC)
          return pumpWorker(slot);
      }
    }
    return mode==0;
  }
  CTask *t = addr == taskPtr(adam_task) ? adam_task : commandTarget(addr);
  if (!t || !addr)
    return 0;
  if (mode == 1 && !suspended(t))
    return drainJobs(t, 0);
  for (unsigned j = received; j != sent; j++)
    if (pending[j % 32].code == 3 && pending[j % 32].target == t)
      return 1;
  if (sent - received >= 32)
    return 0;
  if (mode < 0)
    return 1;
  PendingText *p = pending + sent++ % 32;
  p->target = t;
  p->code = 3;
  p->command[0] = 0;
  return 1;
}
