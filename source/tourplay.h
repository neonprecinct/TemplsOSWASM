// Run each source in its own User task. The tour itself has already
// yielded to the terminal queue. No foreground compiler frame is borrowed.
typedef struct {int type,a,b,c;} PlayAction;
typedef struct {const char *title,*path,*raw; int len,first,count;} PlayDemo;
#include "tourplay.inc"
static struct {
  CTask *host,*child;
  I64 hostId,childId;
  int active,index,pos,error,blocked,completed,delivered,stop;
  double deadline,limit;
} play;
API int tourRunning(void){return play.active;}
API int tourCase(void){return play.index;}
API int tourCursor(void){return play.pos;}
API int tourFailure(void){return play.error;}
API int tourCompleted(void){return play.completed;}
API int tourEvents(void){return play.delivered;}
API int tourWaitKind(void){return question;}
static int playStart(void){
  if(play.active||jitDepth||Fs==&program||!TaskValidate(Fs))return 0;
  U8 *file=fileIO("::/Misc/OSTestSuite.HC.Z",NULL);
  if(!file||readSize!=sizeof(tourSuiteText)-1||MemCmp(file,(U8*)tourSuiteText,readSize))return 0;
  memset(&play,0,sizeof(play));
  play.host=Fs;
  play.hostId=Fs->task_num;
  play.active=1;
  play.deadline=clockms()+1;
  return 1;
}
static void playTick(void);
static void playDispatch(void);
// External Escape and break chords cancel the whole series. A scripted
// Shift-Esc belongs to the current program and must not stop the series.
static int playInject;
static int playExternal(void){return play.active && !playInject;}
API int tourCancel(void){
  if(!playExternal())return 0;
  play.stop=1;
  play.deadline=0;
  return 1;
}
