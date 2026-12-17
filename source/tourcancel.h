// The suite command immediately following PortTourSeries belongs to the
// automatic run. Keep the return to Tour.IN and unrelated jobs in order.
static void playDropSuite(void){
  for(unsigned i=received;i!=sent;i++){
    PendingText *p=&pending[i%32];
    if(p->target!=play.host || p->code!=1 ||
       !equal(p->command,"#include \"::/Misc/OSTestSuite.HC\";"))continue;
    for(unsigned j=i;j+1!=sent;j++)pending[j%32]=pending[(j+1)%32];
    sent--;
    break;
  }
}
API void cancelPointer(void);
static int playValid(CTask *task,I64 id){
  return task && TaskValidate(task) && task->task_num==id;
}
static void playAbort(int error){
  endTourMacro();
  int hostLive=playValid(play.host,play.hostId);
  play.error=error;
  if(hostLive)playDropSuite();
  if(playValid(play.child,play.childId)){
    Fs=play.child;
    // At this scheduler boundary no guest call is on the stack. Discard
    // the child's continuation via the TaskEnd path. Do not replay Esc
    // indefinitely into an unresponsive timer, editor or animation.
    if(activeCommand.owner==Fs){
      endingTask=Fs;
      sourceDone(0);
      endingTask=NULL;
      activeCommand.owner=NULL;
      editing=graphicActive=debugStepping=0;
      formButtons.doc=docAction.fp=0;
      clearPeer();
      cancelPointer();
    }
    if(hostLive)WinFocus(play.host);
    closeTerminal(play.child);
    toneHz=0;
    memoryFault=trap=exceptionPending=0;
  }
  play.child=NULL;
  play.active=0;
  releaseKeys();
  if(hostLive){
    Fs=play.host;
    WinFocus(Fs);
    message(error==9?"Automatic exercise cancelled":"Automatic exercise stopped");
    deliverMessages();
  }
  updateAC();
  invalidate();
}
static void playDispatch(void){
  if(!playValid(play.host,play.hostId))return playAbort(1);
  if(play.child && !playValid(play.child,play.childId))return playAbort(5);
  if(play.stop)return playAbort(9);
  if(play.child && clockms()>=play.limit)return playAbort(6);
  if(play.error)return playAbort(play.error);
  playInject=1;
  playTick();
  playInject=0;
  if(play.active && play.error)playAbort(play.error);
}
