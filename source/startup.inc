
static void prepareManager(){DocTermNew();
WinVert(2,10,NULL);

sys_winmgr_task=SpawnMgr();
Fs->win_inhibit=WIG_TASK_DFT-WIF_SELF_BORDER
	-WIF_SELF_GRAB_SCROLL-WIF_SELF_CTRLS;
LBts(&Fs->display_flags,DISPLAYf_CHILDREN_NOT_ON_TOP);
LBts(&Fs->display_flags,DISPLAYf_SHOW);
}
void StartOS(){prepareManager();WallPaperInit();StartUpTasks();}