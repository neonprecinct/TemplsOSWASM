U0 DocTermNew()
{//Make into term win task with Put/Display/Border docs.
  CDoc *pdoc=DocNew();
  int link=findNative("TermRightClickLink");
  pdoc->max_entries=4096;
  Fs->border_src=BDS_CUR_DRV;
  pdoc->desc=0x6d726554;
  Fs->put_doc=Fs->display_doc=pdoc;
  Fs->border_doc=DocBorderNew(pdoc,link);
  Fs->cur_menu=MenuFile("::/Doc/EdPullDown.DD");
  Fs->page=0;

}U0 UserCmdLine(I64 dummy)
{//A user task ends-up calling this.
  (void)dummy;
  Fs->win_inhibit=WIG_USER_TASK_DFT;
  UserStartUp();
  if (!LBts(&Fs->display_flags,DISPLAYf_SHOW))
    failBoot();
  Fs->waiting=1;
}CTask *User(U8 *fmt)
{//Create user term task.
  U8 *st;
  CTask *task=Spawn(&UserCmdLine);
return task;}
U0 UserStartUp()
{//Run each time a user a spawned
  DocTermNew();
  Type("::/Doc/Start.DD");
  LBts(&Fs->display_flags,DISPLAYf_SHOW);
  WinToTop(NULL,TRUE);
  WinZBufUpdate();
  Dir();
}U0 SrvStartUp()
{//Run each time a srv task is spawned.
  DocTermNew();
  LBts(&Fs->display_flags,DISPLAYf_SHOW);
  WinToTop(NULL,TRUE);
  WinZBufUpdate();
}U0 StartUpTasks()
{
  CTask *user1,*user2;
  user1=User(NULL);
  user2=User(NULL);
  WinToTop(user1,TRUE);
  WinTileVert();
  bootTime=now();
  XTalk(user1,"Cd;#include \"Once\";\n");
  Silent(ON);	//no output to scrn
  ACInit("/*;!*/Bible.TXT*");
  Silent(OFF); //no output to scrn
}