// The browser and Node drivers call the same wake and input entry points.
// A task pointer is valid only for the lifetime of its original task_num.
API void mouse(int,int,int);
static int liveVar(const char *name){
  Environment *scope=question<0 && activeCommand.owner==play.child?&trial:&envs[play.child-tasks-2];
  Sym *s=lookup(scope->vars,scope->count,(char*)name);
  return s && scope->v[s-scope->vars]!=0;
}
// Detach the recorded queue while the private F2 lesson runs. The
// user's existing entries stay allocated and retain their sentinel.
static struct {
  U8 links[16], name[sizeof world.captured_macro_name], repeat[8], limit[8];
  Bool active;
} tourMacro;
static void endTourMacro(void) {
  if(!tourMacro.active)return;
  QueDel((GQueue*)world.sys_macro_head,FALSE);
  memcpy(world.sys_macro_head,tourMacro.links,16);
  memcpy(world.captured_macro_name,tourMacro.name,sizeof tourMacro.name);
  memcpy(world.sys_macro_repeat_n,tourMacro.repeat,8);
  memcpy(world.macro_limit,tourMacro.limit,8);
  world.semas[GUEST_RECORD_MACRO][0]&=~1;
  tourMacro.active=FALSE;
}
static Bool beginTourMacro(void) {
  if(tourMacro.active || (world.semas[GUEST_RECORD_MACRO][0]&1) || getWorld(world.sys_macro_task,8))return FALSE;
  memcpy(tourMacro.links,world.sys_macro_head,16);
  memcpy(tourMacro.name,world.captured_macro_name,sizeof tourMacro.name);
  memcpy(tourMacro.repeat,world.sys_macro_repeat_n,8);
  memcpy(tourMacro.limit,world.macro_limit,8);
  U8 *head=world.sys_macro_head[0];
  putWorld(head,(U32)head,8);
  putWorld(head+8,(U32)head,8);
  tourMacro.active=TRUE;
  return TRUE;
}
static void playTick(void){
  double now=clockms();
  play.deadline=now+12;
  if(!TaskValidate(play.host)||play.host->task_num!=play.hostId){
    endTourMacro();play.active=0;play.error=1;return;
  }
  if(play.index==ITEMS(playlist) || (play.error && !play.child)){
    Fs=play.host;
    WinFocus(Fs);
    play.active=0;
    if(play.error)message("Automatic exercise stopped");
    deliverMessages();
    return;
  }
  const PlayDemo *d=playlist+play.index;
  if(!play.child){
    Fs=play.host;
    char path[512],command[512];
    ExtDft(path,(char*)d->path,"HC.Z");
    U8 *src=fileIO(path,NULL);
    if(!src||readSize!=d->len||MemCmp(src,(U8*)d->raw,readSize)){play.error=2;return;}
    play.child=newTerminal();
    if(!play.child){play.error=3;return;}
    Bool editor=equal(d->title,"CtrlR1")||equal(d->title,"F2Macro");
    if(editor && !beginSuiteHome(play.child)){
      closeTerminal(play.child);play.child=NULL;play.error=10;return;
    }
    Fs=play.child;WinFocus(Fs);
    play.childId=Fs->task_num;
    play.pos=play.blocked=0;
    if(editor){
      // Never open a real guest document even if a user has chosen
      // this same name. Both scripts cancel the task-local draft.
      if(pathDrive("T:/Home")!=&suiteHome ||
          (equal(d->title,"F2Macro") && !beginTourMacro())){
        play.error=10;return;
      }
      StrCpy(command,"Ed(\"T:/Home/TourScratch.DD.Z\");");
    }else putInclude(command,(char*)d->path);
    Fs->started=clockms();
    Fs->answer_type=0;
    printColor(2,command);RawPutChar(10);
    executeSource(command,1);
    if(!question&&!editing&&!anim)finish();
    if(memoryFault||trap||exceptionPending)play.error=4;
    play.deadline=clockms()+1;
    play.limit=clockms()+120000;
    return;
  }
  if(!TaskValidate(play.child)||play.child->task_num!=play.childId){
    endTourMacro();play.error=5;play.child=NULL;return;
  }
  Fs=play.child;
  if(play.stop||now>=play.limit)play.error=6;
  if(!play.error&&play.pos<d->count){
    // Initial map generation can span many cooperative worker slices.
    // Start the flight events once the map and draw callback are live.
    if(!play.pos && equal(d->title,"Talons") && (!liveVar("panel_head")||
       !liveVar("game_t0")||!getWorld(guestTask()+OFF_tasks_draw_it,8)))return;
    PlayAction e=actions[d->first+play.pos];
    if((e.type==5&&question!=-1&&question!=-2)||(e.type==6&&(question||anim||editing))){
      if(++play.blocked>4000)play.error=7;
      return;
    }
    play.blocked=0;
    play.pos++;
    play.delivered++;
    if(e.type==0)play.deadline=now+e.a;
    else if(e.type>=1 && e.type<=3){
      if(anim || question>0){
        if(e.type!=2)key(e.a);
        return;
      }
      if(!question){play.error=8;return;}
      if(e.type!=2)keyEvent(e.a,e.b,e.c,0);
      if(e.type!=1&&question)keyEvent(e.a,e.b,e.c,1);
      // JukeBox.HC stops its active SingleSong when the chooser exits.
      // Here the song runs on the chooser's terminal. Interrupt its
      // SleepUntil after delivering the real Shift-Esc press and release.
      if (e.type==3 && e.b==1 && e.c==512 && equal(d->title,"JukeBox") &&
          question==-3 && activeCommand.owner==play.child) {
        taskClock.interrupted=1;
        taskClock.deadline=clockms();
      }
    }else if(e.type==4){
      int x=e.a+(frame.width_internal-640)/2,y=e.b+(frame.height-480)/2;
      if(anim)mouse(x,y,e.c==4?2:e.c==5?1:0);
      else pointerEvent(x,y,e.c);
    }
    else if(e.type==7)key(e.a);
    return;
  }
  if(question){
    keyEvent(-1,1,512,0);
    if(question)keyEvent(-1,1,512,1);
    return;
  }
  endTourMacro();
  WinFocus(play.host);
  Fs=play.host;
  closeTerminal(play.child);
  play.child=NULL;
  if(!play.error){play.completed++;play.index++;}
}
