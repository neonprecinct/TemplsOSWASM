// Run the verified original linked procedures in the suite peer.
static int suiteProc(const char *file,const char *name) {
  for(int i=0;i<ITEMS(nativeDecls);i++)
    if(equal(nativeDecls[i].file,file) && equal(nativeDecls[i].name,name) && tableSlot(i))
      return NATIVE_ID+i;
  return 0;
}
static const char *suiteRequest;
static Bool suiteKeys(CTask *task,const char *keys) {
  while(*keys) {
    I64 ch=*keys++;
    I64 sc=isoRoutine("Char2ScanCode",ch,0,0,0,0,0);
    if(!isoRoutine("TaskMsg",taskPtr(task),0,2,ch,sc,0))return FALSE;
  }
  return TRUE;
}
static Bool suiteFile(CTask *task) {
  if(!suiteRequest || !task || task!=suiteUser || task->task_num!=suiteId ||
     jitDepth || (!isoCaller(0,"TSFile") && !(isoCaller(0,"TSFileChar") &&
     equal(suiteRequest,"::/Demo/Graphics/ScrnCapture"))))return FALSE;
  const char *request=suiteRequest;
  suiteRequest=NULL;
  CTask *caller=Fs;
  Fs=task;
  Bool ok=FALSE;
  if(equal(request,"::/Demo/Graphics/ScrnCapture")){
    char *path="~/DemoScrnShot.GR.Z";
    ok=pathDrive("/Home")==&suiteHome && fileIO(path,NULL) && readSize>16 &&
       accessFile(path,NULL,3) && !fileIO(path,NULL);
  } else if(equal(request,"::/Demo/DolDoc/NumBible")){
    char *path="~/DemoNumBible.DD.Z";
    U8 *text=fileIO(path,NULL);
    int lines=0;
    if(text && readSize>0 && pathDrive("/Home")==&suiteHome){
      U8 *end=text+readSize;
      while(text<end){
        U8 *start=text;
        int n=0;
        while(text<end && text-start<8 && *text>='0' && *text<='9') n=n*10+*text++-'0';
        if(text-start<5 || n!=lines+1 || text>=end || (*text!=' ' && *text!='\n'))break;
        while(text<end && *text!='\n')text++;
        if(text<end)text++;
        lines++;
      }
      ok=text==end && lines>0 && accessFile(path,NULL,3) && !fileIO(path,NULL);
      U8 *source=fileIO("::/Misc/Bible.TXT.Z",NULL);
      int expected=0;
      if(source){
        for(int i=0;i<readSize;i++)if(source[i]=='\n')expected++;
        if(readSize && source[readSize-1]!='\n')expected++;
      }
      ok=ok && expected==lines;
    }
  } else if(equal(request,"cleanup")){
    ok=pathDrive("/Home")==&suiteHome && accessFile("~/DemoFPrintF.DD.Z",NULL,3);
  } else if(equal(request,"::/Demo/Dsk/FPrintF")){
    int fn=suiteProc("Demo/Dsk/FPrintF.HC","FPrintFDemo");
    if(fn && suiteKeys(task,"~/DemoFPrintF.DD.Z\033")){
      svc(fn,0,0,0,0,0,0);
      ok=fileIO("~/DemoFPrintF.DD.Z",NULL) && readSize>0;
      if(ok)suiteRequest="cleanup";
    }
  } else if(equal(request,"::/Demo/WebLogDemo/WebLogRep")){
    int fn=suiteProc("Demo/WebLogDemo/WebLogRep.HC","WebLogRep");
    U8 *mask=StrNew((U8*)"*.log*",task),*out=StrNew((U8*)"~/DemoWebLog.DD.Z",task);
    if(fn && mask && out && suiteKeys(task,"\n\n\033")){
      svc(fn,(U32)mask,(U32)out,0,0,0,0);
      ok=fileIO((char*)out,NULL) && readSize>0;
    }
    Free(mask);Free(out);
  } else if(equal(request,"::/Demo/RegistryDemo")){
    const char *file="Demo/RegistryDemo.HC";
    int fn=suiteProc(file,"Game");
    U8 *score=NULL;
    for(int i=0;i<ITEMS(guestRecords);i++)
      if(guestRecords[i].file && equal(guestRecords[i].file,file) &&
        equal(guestRecords[i].name,"best_score"))score=guestRecords[i].address;
    U8 *root=StrNew((U8*)"DemoCompany/Game1",task);
    U8 *child=StrNew((U8*)"DemoCompany/Game1/SimpleVal",task);
    U8 *a=StrNew((U8*)"F64 best_score=1.23;\n",task);
    U8 *b=StrNew((U8*)"1234;\n",task);
    if(fn && score && root && child && a && b){
      U64 saved=getWorld(world.sys_registry_doc,8),old=getWorld(score,8);
      Environment *callerEnv=env;
      env=&envs[task-tasks-2];
      putWorld(world.sys_registry_doc,0,8);
      isoRoutine("RegDft",(U32)root,(U32)a,0,0,0,0);
      isoRoutine("RegDft",(U32)child,(U32)b,0,0,0,0);
      isoRoutine("RegExe",(U32)root,0,0,0,0,0);
      svc(fn,0,0,0,0,0,0);
      ok=isoRoutine("RegExe",(U32)child,0,0,0,0,0)==1235;
      GDoc *local=(GDoc*)(U32)getWorld(world.sys_registry_doc,8);
      putWorld(world.sys_registry_doc,saved,8);
      putWorld(score,old,8);env=callerEnv;
      if(local)GDocDel(local);
    }
    Free(root);Free(child);Free(a);Free(b);
  } else if(equal(request,"::/Demo/RevFileDemo/Rev")){
    int fn=suiteProc("Demo/RevFileDemo/Rev.HC","Rev");
    U8 *src=StrNew((U8*)"::/Demo/RevFileDemo/DemoPoemBwd.DD.Z",task);
    U8 *dst=StrNew((U8*)"~/DemoPoemFwd.DD.Z",task);
    GDoc *clip=GDocNew(NULL,taskPtr(task));
    if(fn && src && dst && clip){
      accessFile("~/DemoPoemFwd.DD.Z",NULL,3);
      U64 saved=getWorld(world.sys_clip_doc,8);
      putWorld(world.sys_clip_doc,(U32)clip,8);
      svc(fn,(U32)src,(U32)dst,0,0,0,0);
      putWorld(world.sys_clip_doc,saved,8);
      ok=fileIO((char*)dst,NULL) && readSize>0;
    }
    if(clip)GDocDel(clip);
    Free(src);Free(dst);
  } else if(equal(request,"::/Demo/ToHtmlToTXTDemo/HtmlGen")){
    const char *file="Demo/ToHtmlToTXTDemo/ToHtml.HC";
    int fn=suiteProc(file,"ToHtml"),link=suiteProc(file,"TOSLinkCvt1");
    U8 *src=StrNew((U8*)"::/Demo/ToHtmlToTXTDemo/DemoInPage.DD.Z",task);
    U8 *dst=StrNew((U8*)"~/DemoOutPage",task);
    I64 *args=(I64*)CAlloc(80,task);
    if(fn && link && src && dst && args){
      args[0]=(U32)src;args[1]=(U32)dst;args[6]=80;args[7]=TRUE;args[8]=link;
      svc(fn,(U32)args,0,0,0,0,0);
      ok=fileIO("~/DemoOutPage.html",NULL) && readSize>0;
    }
    Free(src);Free(dst);Free((U8*)args);
  }
  Fs=caller;
  return ok && !memoryFault && !trap && !exceptionPending;
}
