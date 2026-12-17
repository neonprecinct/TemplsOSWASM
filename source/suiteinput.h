// One scripted peer at a time. XTalkWait submits the real include, then
// each following string supplies key messages for the peer's suspended JIT.
static struct {
  CTask *parent,*target;
  U64 parentId,targetId;
  int bytes,started,waiting,failed;
  char request[544];
  PausedChain state;
} scriptInput;
static void discardLine(void);
static int scriptOwner(CTask *task) {
  return !jitDepth && task && task==scriptInput.target && Fs==scriptInput.parent &&
         TaskValidate(task) && task->task_num==scriptInput.targetId && Fs->task_num==scriptInput.parentId;
}
static int startScriptPeer(CTask *task,const char *name){
  if (jitDepth || !task || task==Fs || !TaskValidate(task) || question || !reentry)return 0;
  if(!isoCaller(0,"DoDefine") && !isoCaller(0,"DoExceptions") &&
     !isoCaller(0,"DoPrompt") && !isoCaller(0,"DoPhoneNumWords") &&
     !isoCaller(0,"DoSuggestedSpelling") && !isoCaller(0,"DoMiniCompiler") &&
     !isoCaller(0,"DoFileRead") && !isoCaller(0,"DoLastClass") &&
     !isoCaller(0,"DoDemoDoc"))return 0;
  scriptInput.parent=Fs;scriptInput.parentId=Fs->task_num;
  scriptInput.target=task;scriptInput.targetId=task->task_num;
  scriptInput.started=scriptInput.waiting=scriptInput.failed=scriptInput.bytes=0;
  if(isoCaller(0,"DoDemoDoc")){
    if(StrLen(name)>480)return 0;
    StrCpy(scriptInput.request,"Ed(\"");
    StrCpy(scriptInput.request+4,(char*)name);
    StrCpy(scriptInput.request+StrLen(scriptInput.request),"\");");
  }else putInclude(scriptInput.request,(char*)name);
  StrCpy(scriptInput.request+StrLen(scriptInput.request),"\n");
  memset(&scriptInput.state,0,sizeof scriptInput.state);
  scriptInput.state.parentDepth=reentry;
  memset(scriptInput.state.pc,255,sizeof scriptInput.state.pc);
  return 1;
}
static int finishScriptPeer(CTask *task){
  if (!scriptOwner(task))return 0;
  scriptInput.target=NULL;
  if(scriptInput.waiting)discardLine();
  return scriptInput.started && !scriptInput.failed && !scriptInput.waiting;
}
static int runScriptPeer(CTask *task,char *source){
  if(!scriptOwner(task))return 0;
  if(scriptInput.failed)return 1;
  CTask *parent=Fs;
  Environment *caller=env;
  PausedChain *oldChain=chain;
  int oldQuestion=question,oldFile=compilingFile,oldAnswered=answered,oldReply=reply,oldFuel=fuel;
  answered=0;
  Fs=task;env=&envs[task-tasks-2];chain=&scriptInput.state;question=0;
  if(!scriptInput.started){
    scriptInput.started=1;
    if(equal(source,scriptInput.request)){
      scriptInputBytes=0;compilingPeerInput=1;
      nestedCompile(source,1,-1,NULL);
      compilingPeerInput=0;scriptInput.bytes=scriptInputBytes;
      if(!scriptInput.bytes || jitFrames[1].err)scriptInput.failed=1;
    }else scriptInput.failed=1;
  }else{
    jitDepth=1;compilingFile=1;
    for(U8 *p=(U8*)source;*p;p++){
      if(!scriptInput.waiting || memoryFault || trap || exceptionPending){scriptInput.failed=1;break;}
      if(scriptInput.waiting>0){
        reply=YorN(upper(*p));
        if(reply<0){scriptInput.failed=1;break;}
        answered=scriptInput.waiting;
      }else if(!isoRoutine("TaskMsg",taskPtr(task),0,2,*p,isoRoutine("Char2ScanCode",*p,0,0,0,0,0),0)){
        scriptInput.failed=1;break;
      }
      question=0;
      fuel=isoCaller(0,"DoPhoneNumWords")?12000000:2000000;
      execute(J.main,scriptInput.bytes);
      scriptInput.waiting=question;
    }
    jitDepth=0;
  }
  if(question < -1||trap||memoryFault||exceptionPending)scriptInput.failed=1;
  scriptInput.waiting=question;
  answered=oldAnswered;reply=oldReply;fuel=oldFuel;
  Fs=parent;env=caller;chain=oldChain;question=oldQuestion;compilingFile=oldFile;
  return 1;
}
