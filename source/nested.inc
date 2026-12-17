static I64 nestedPrint(U8 *fmt,I64 argc,I64 *argv)
{//JIT Compile and execute text from a printf().
  I64 res;
  U8 *buf=StrPrintJoin(NULL,fmt,argc,argv);
  res=buf ? nestedCompile((char *)buf,0,-1,NULL) : 0;
  Free(buf);
  return res;
}
static I64 nestedFile(char *name, char *ext,int argc,I64 *argv)
{//JIT Compile and execute a file.
  I64 res;
  char name2[512];
  if(!validSourceName(name))return 0;
  ExtDft(name2,name,ext);
  char st[544];
  putInclude(st,name2);
  res=nestedCompile(st,1,argc,argv);
  return res;
}
static I64 nestedRun(char*name,I64 argc,I64*argv)
{//$LK,"ExeFile",A="MN:ExeFile"$() with args using $LK,"LastFun",A="MN:LastFun"$().
  return nestedFile(name,"HC.Z",argc,argv);
}
static I64 nestedPopUp(U8 *buf,CTask *parent,U8 *_pu_task)
{//Execute code in $LK,"PopUp",A="MN:PopUp"$ task.
  I64 res;
  if (!buf || !*buf || memoryFault || Fs==&program || jitDepth+1>=COMPILER_LEVELS) return 0;
  CTask *task=spawnServant(parent);if(!task)return 0;
  if (!parent) {
    if(!queueServant(task,(char*)buf)){closeTerminal(task);return 0;}
    if (_pu_task) putWorld(_pu_task,taskPtr(task),8);
    return 0;
  } else {
    putWorld(guestTask()+OFF_tasks_popup_task,taskPtr(task),8);

    if (_pu_task) putWorld(_pu_task,taskPtr(task),8);
    res=runServant(task,(char*)buf);
    putWorld(guestTask()+OFF_tasks_popup_task,0,8);
    closeTerminal(task);
    if (_pu_task) putWorld(_pu_task,0,8);
    return res;
  }
}
static I64 nestedPopUpPrint(U8 *fmt,I64 argc,I64 *argv)
{//Execute code in $LK,"PopUp",A="MN:PopUp"$ task.
  U8 *buf=StrPrintJoin(NULL,fmt,argc,argv);
  I64 res;
  res=nestedPopUp(buf,Fs,NULL);
  Free(buf);
  return res;
}
static void nestedInStr(U8 *fmt,I64 argc,I64 *argv)
{//Send InFile code to self.
  U8 *buf=StrPrintJoin(NULL,fmt,argc,argv);
  if(buf)submitProgram(Fs,(char*)buf,0);
  Free(buf);
}

static void nestedXTalkStr(CTask *task,U8 *fmt,I64 argc,I64 *argv)
{//Send InFile code to other task.
  U8 *buf=StrPrintJoin(NULL,fmt,argc,argv);
  if(buf)submitProgram(task,(char*)buf,0);
  Free(buf);
}

static void nestedXTalkStrWait(CTask *task,U8 *fmt,I64 argc,I64 *argv)
{//Send InFile code to other task and wait for it to idle.
  U8 *buf=StrPrintJoin(NULL,fmt,argc,argv);
  if(buf)submitProgram(task,(char*)buf,1);
  Free(buf);
}

