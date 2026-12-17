// The nested compiler normally rejects graphics waits. TSFileChar owns
// one byte-verified peer for the lifetime of each run. Its parent's Sleep
// handles the browser clock and its PostMsgWait supplies the real key.
// Never borrow the foreground anim/scan state or dispatch a stale slot.
static struct {
  CTask *parent,*task;
  I64 parentId,taskId;
  U64 generation;
  int mode;
  char request[544];
} framePeer;
static int frameOwner(CTask *task) {
  return task && task==framePeer.task && TaskValidate(task) &&
         task->task_num==framePeer.taskId;
}
static int frameCaller(void) {
  return isoCaller(0,framePeer.mode==2 ? "TSFile" : "TSFileChar");
}
static int startFramePeer(CTask *task,const char *name,int mode) {
  if (!task || task==Fs || jitDepth || graphicActive || !TaskValidate(task) ||
      !isoCaller(0,mode==2 ? "TSFile" : "TSFileChar"))
    return 0;
  framePeer.mode=mode;
  framePeer.generation++;
  framePeer.parent=Fs;
  framePeer.parentId=Fs->task_num;
  framePeer.task=task;
  framePeer.taskId=task->task_num;
  putInclude(framePeer.request,(char *)name);
  StrCpy(framePeer.request+StrLen(framePeer.request),"\n");
  return mode+1;
}
// A byte-checked timer-only child owns its native continuation chain.
// The caller drives each original Sleep, then the separate TSFile dwell.
static U32 logCallers[MAX_NATIVE_FRAMES];
static PausedChain timedChain;
static TaskClock timedClock;
static I64 runTimedFrame(int first) {
  TaskClock parentClock=taskClock;
  PausedChain *parentChain=chain;
  int parentQ=question,parentDepth=reentry;
  U32 callers[MAX_NATIVE_FRAMES];
  memcpy(callers,logCallers,sizeof callers);
  if(first){
    memset(&timedChain,0,sizeof timedChain);
    memset(timedChain.pc,255,sizeof timedChain.pc);
    timedClock=(TaskClock){.savedIdle=-1};
  }
  chain=&timedChain;
  taskClock=timedClock;
  if(!first){
    if(taskClock.savedIdle>=0){
      U8 *flags=guestTask()+OFF_tasks_task_flags;
      *flags=(*flags&~8)|(taskClock.savedIdle?8:0);
    }
    taskClock.ready=1;
  }
  reentry=question=0;
  I64 result=execute(J.main,J.peerLength);
  timedClock=taskClock;
  I64 delay=timedClock.deadline-(I64)clockms();
  J.peerDelay=question==-3 ? ClampI64(delay,1,2000) : question ? -1 : 0;
  taskClock=parentClock;
  chain=parentChain;
  question=parentQ;
  reentry=parentDepth;
  memcpy(logCallers,callers,sizeof callers);
  return result;
}
#include "reportpeer.h"
static I64 stepFramePeer(I64 address,I64 elapsed,I64 key) {
  CTask *task=commandTarget(address);
  if(!elapsed && framePeer.generation==reportGeneration && isoCaller(0,"OSTestSuite"))
    return resumeReportPeer(task,key);
  if (jitDepth || Fs!=framePeer.parent || Fs->task_num!=framePeer.parentId ||
      !frameOwner(task) || !frameCaller() || (U64)elapsed>(framePeer.mode==2?2000:33) ||
      !jitFrames[1].peerLength || memoryFault || trap || exceptionPending)
    return -1;
  Environment *savedEnv=env;
  CTask *parent=Fs;
  int oldFile=compilingFile;
  compilingFile=1;
  Fs=task;
  env=&envs[task-tasks-2];
  jitDepth=1;
  // A timer may cover several short Sleep calls. Execute each actual
  // iteration, including the cleanup after the final key. The caller
  // limits each batch to a single 33 ms refresh interval.
  if(framePeer.mode==2) {
    if(key)J.peerDelay=0;
    else if(elapsed && elapsed==J.peerDelay)runTimedFrame(0);
    else if(elapsed)J.peerDelay=-1;
  } else while (J.peerDelay && (key || (J.peerDelay>0 && elapsed>=J.peerDelay))) {
    if (!key) elapsed-=J.peerDelay;
    J.peerPhase=J.peerDelay<0 ? 2 : 1;
    J.peerKey=key;
    J.peerDelay=0;
    execute(J.main,J.peerLength);
    if (memoryFault || trap || exceptionPending || key)break;
  }
  if (framePeer.mode==1 && !key && J.peerDelay>0)J.peerDelay-=elapsed;
  int state=J.peerDelay<0?2:J.peerDelay>0;
  if(framePeer.mode==2)state=J.peerDelay;
  if (state<=0) {
    // Close only this child surface. Do not keep a blank graphics
    // window across the next peer command or bake it into the parent.
    J.peerLength=0;
    graphicActive=0;
    framePeer.task=framePeer.parent=NULL;
    newDrawingWindow(jitFrames[0].displayFile);
  }
  jitDepth=0;
  Fs=parent;
  env=savedEnv;
  compilingFile=oldFile;
  return (memoryFault || trap || exceptionPending) ? -1 : state;
}
