// Three literal reports in Misc/OSTestSuite end in a linked GetChar.
// Only the exact calls made by the suite may retain this nested reader.
// Its private PC chain survives the parent's Sleep. PostMsgWait queues
// the original key in the child and the resumed GetChar consumes it.
static PausedChain reportChain;
static U64 reportGeneration;
static I64 runReportPeer(void) {
  PausedChain *old=chain;
  int previous=question;
  chain=&reportChain;
  question=0;
  execute(J.main,J.peerLength);
  int state=question;
  question=previous;
  chain=old;
  if(memoryFault || trap || exceptionPending)return -1;
  return state==-1?2:state?-1:0;
}
static int reportCall(char *src) {
  return jitDepth==0 && !aotActive && isoCaller(0,"OSTestSuite") &&
         (equal(src,"DrvView;\n") || equal(src,"DskView;\n") || equal(src,"ATARep;\n"));
}
static void startReportPeer(CTask *parent,CTask *task,char *src) {
  jitDepth=1;
  int old=compilingFile;
  compilingFile=0;
  nestedArgs[jitDepth]=-1;
  StrCpy(sourceText,src);
  beginProgram(sourceText);
  compilingPeerInput=J.mainWait=J.ask=1;
  int len=J.err?0:finishProgram();
  compilingPeerInput=0;
  if(!len || len>sizeof J.main || !J.mainWait || J.definitionsOnly || J.drawOwner)bad();
  if(!J.err) {
    reportGeneration=++framePeer.generation;
    framePeer.parent=parent;
    framePeer.parentId=parent->task_num;
    framePeer.task=task;
    framePeer.taskId=task->task_num;
    framePeer.request[0]=0;
    memset(&reportChain,0,sizeof reportChain);
    memset(reportChain.pc,255,sizeof reportChain.pc);
    memcpy(J.main,code,len);
    J.peerLength=len;
    newDrawingWindow(src);
    if(runReportPeer()!=2) {
      J.peerLength=0;
      framePeer.task=framePeer.parent=NULL;
      graphicActive=0;
      bad();
    }
  }
  compilingFile=old;
  jitDepth=0;
}
static I64 resumeReportPeer(CTask *task,I64 key) {
  if(jitDepth || !frameOwner(task) || !jitFrames[1].peerLength ||
     Fs!=framePeer.parent || Fs->task_num!=framePeer.parentId ||
     memoryFault || trap || exceptionPending)return -1;
  if(!key)return 2;
  CTask *parent=Fs;
  Environment *saved=env;
  jitDepth=1;
  Fs=task;
  env=&envs[task-tasks-2];
  int state=runReportPeer();
  J.peerLength=0;
  graphicActive=0;
  framePeer.task=framePeer.parent=NULL;
  jitDepth=0;
  env=saved;
  Fs=parent;
  newDrawingWindow(J.displayFile);
  return state;
}
