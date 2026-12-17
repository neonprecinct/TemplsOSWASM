Bool WinInside(I64 x,I64 y,CTask *task,I64 border)
{//Is pixel (x,y) inside task's win? Border to FONT_WIDTH.
  if (!task) task=Fs;
  if (TaskValidate(task) && Bt(&task->display_flags,DISPLAYf_SHOW)) {
    if (Bt(&task->display_flags,DISPLAYf_NO_BORDER))
      border=0;
    if (task->pix_left-border<=x && x<=task->pix_right+border &&
	  task->pix_top-border<=y && y<=task->pix_bottom+border)
      return TRUE;
  }
  return FALSE;
}
CTask *WinRefocus(CTask *task)
{//Reset the focus task if NULL.


  if (!task) {
    task=sys_winmgr_task->last_task;
    while (TaskValidate(task) && task!=sys_winmgr_task) {
      if (!Bt(&task->win_inhibit,WIf_SELF_FOCUS)) {
	sys_focus_task=task;
	break;
      }
      task=task->last_task;
    }
  }

  return sys_focus_task;
}
I64 WinOnTopWindows()
{
  CTask *task,*task1,*first_moved_fwd=NULL;
  I64 res=0;

   //TODO Multiprocessor safe
  task=sys_winmgr_task->next_task;
  while (task!=sys_winmgr_task && task!=first_moved_fwd) {
    task1=task->next_task;
    if (!TaskValidate(task)) {

      return res;
    }
    if (Bt(&task->display_flags,DISPLAYf_WIN_ON_TOP) &&
	  task!=sys_winmgr_task->last_task) {
      TaskQueRem(task);
      TaskQueIns(task,sys_winmgr_task);
      res++;
      if (!first_moved_fwd)
	first_moved_fwd=task;
    }
    task=task1;
  }

  return res;
}
I64 WinToTop(CTask *task,Bool update_z_buf)
{//Put task's win on top of window stack.
  CTask *task1;
  I64 res=0;
  if (!task) task=Fs;
  if (!TaskValidate(task) || task->cpu)
    return 0;
  TaskDerivedValsUpdate(task);
  if (!sys_winmgr_task || task==sys_winmgr_task)
    return 0;


  if (!TaskValidate(task)) {

    return 0;
  }
  if (task!=sys_winmgr_task->last_task) {
    TaskQueRem(task);
    TaskQueIns(task,sys_winmgr_task);
    res++;
  }
  if (!Bt(&task->win_inhibit,WIf_SELF_FOCUS))
    sys_focus_task=task;
  res+=WinOnTopWindows();
  if (res && update_z_buf)
    WinZBufUpdate();
  return res;
}
CTask *WinFocus(CTask *task)
{//Set task as focus task.
  if (!task) task=Fs;


  if (!TaskValidate(task)||Bt(&task->win_inhibit,WIf_SELF_FOCUS))
    task=WinRefocus(sys_focus_task);
  WinToTop(sys_focus_task=task,TRUE);

  return sys_focus_task;
}
Bool WinHorz(I64 left,I64 right,CTask *task)
{//Set task's win left and right columns.
  I64 d=right-left;
  if (!task) task=Fs;
  if (!TaskValidate(task)) return FALSE;
  if (d<0) d=0;
  if (left>=TEXT_COLS) {
    left=TEXT_COLS-1;
    right=left+d;
  }
  if (right<0) {
    right=0;
    left=right-d;
  }
  if (left>right) {
    if (left>0)
      right=left;
    else
      left=right;
  }

   //TODO Multiprocessor safe
  if (task->win_left!=left || task->win_right!=right) {
    task->win_left=left;
    task->win_right=right;
    TaskDerivedValsUpdate(task);

    return TRUE;
  } else {

    return FALSE;
  }
}
Bool WinVert(I64 top,I64 bottom,CTask *task)
{//Set task's win top and bottom rows.
  I64 d=bottom-top;
  if (!task) task=Fs;
  if (!TaskValidate(task)) return FALSE;
  if (d<0) d=0;
  if (top>=TEXT_ROWS) {
    top=TEXT_ROWS-1;
    bottom=top+d;
  }
  if (bottom<=0) {
    bottom=1;
    top=bottom-d;
  }
  if (top>bottom) {
    if (top>=0)
      bottom=top;
    else
      top=bottom;
  }

   //TODO Multiprocessor safe
  if (task->win_top!=top || task->win_bottom!=bottom) {
    task->win_top=top;
    task->win_bottom=bottom;
    TaskDerivedValsUpdate(task);

    return TRUE;
  } else {

    return FALSE;
  }
}
U0 WinTileHorz()
{//Tile windows horizontally top-to-bottom.
  CTask *task,*last_task=Fs;
  I64 cnt,c,i,vert_size,no_border;

   //TODO Multiprocessor safe
  task=sys_winmgr_task;
  cnt=0;
  do {
    if (!Bt(&task->win_inhibit,WIf_SELF_FOCUS))
      cnt++;
    task=task->last_task;
  } while (task!=sys_winmgr_task);

  task=sys_winmgr_task;
  i=0;
  do {
    if (!Bt(&task->win_inhibit,WIf_SELF_FOCUS)) {
      no_border=Bt(&task->display_flags,DISPLAYf_NO_BORDER);
      c=cnt-(i&~3);
      if (!c)
	c=1;
      else if (c>4)
	c=4;
      vert_size=(TEXT_ROWS-1)/c;

      WinHorz(1-no_border,TEXT_COLS-2+no_border,task);
      WinVert((i&3)*vert_size+2-no_border,((i&3)+1)*vert_size+no_border,task);
      last_task=task;
      if ((i&3)==3)
	WinVert(task->win_top,TEXT_ROWS-2,task);
      i++;
    }
    task=task->last_task;
  } while (task!=sys_winmgr_task);
  WinVert(last_task->win_top,TEXT_ROWS-2,last_task);

}
U0 WinTileVert()
{//Tile windows vertically side-by-side.
  CTask *task,*last_task=Fs;
  I64 cnt,c,i,horz_size,no_border;

   //TODO Multiprocessor safe
  task=sys_winmgr_task;
  cnt=0;
  do {
    if (!Bt(&task->win_inhibit,WIf_SELF_FOCUS))
      cnt++;
    task=task->last_task;
  } while (task!=sys_winmgr_task);

  task=sys_winmgr_task;
  i=0;
  do {
    if (!Bt(&task->win_inhibit,WIf_SELF_FOCUS)) {
      no_border=Bt(&task->display_flags,DISPLAYf_NO_BORDER);
      c=cnt-(i&~3);
      if (!c)
	c=1;
      else if (c>4)
	c=4;
      horz_size=TEXT_COLS/c;
      WinHorz((i&3)*horz_size+1-no_border,((i&3)+1)*horz_size-1+no_border,task);
      WinVert(2-no_border,TEXT_ROWS-2+no_border,task);
      last_task=task;
      if ((i&3)==3)
	WinHorz(task->win_left,TEXT_COLS-2,task);
      i++;
    }
    task=task->last_task;
  } while (task!=sys_winmgr_task);
  WinHorz(last_task->win_left,TEXT_COLS-2,last_task);

}
U0 WinMax(CTask *task)
{//Maximize task's window
  I64 no_border;
  if (!task) task=Fs;
  if (!TaskValidate(task)) return;

   //TODO Multiprocessor safe
  no_border=Bt(&task->display_flags,DISPLAYf_NO_BORDER);
  WinHorz(1-no_border,TEXT_COLS-2+no_border,task);
  WinVert(2-no_border,TEXT_ROWS-2+no_border,task);
  WinToTop(task,TRUE);

}U0 TextBorder(CTask *task,
	I64 l,I64 r,I64 t,I64 b,I64 attr,Bool solid)
{//Plot border square. 30fps in Fs->draw_it() callback.
//Draws window borders or DolDoc text bttn borders.
  //Set task=sys_winmgr_task for no clipping.
  I64 i;
  if (!task) task=Fs;
  attr<<=8;
  TextChar(task,0,l-1,t-1,text.border_chars[6+solid]+attr);
  TextChar(task,0,r+1,t-1,text.border_chars[8+solid]+attr);
  TextChar(task,0,l-1,b+1,text.border_chars[10+solid]+attr);
  TextChar(task,0,r+1,b+1,text.border_chars[12+solid]+attr);
  for (i=l;i<=r;i++) {
    TextChar(task,0,i,t-1,text.border_chars[2+solid]+attr);
    TextChar(task,0,i,b+1,text.border_chars[2+solid]+attr);
  }
  for (i=t;i<=b;i++) {
    TextChar(task,0,l-1,i,text.border_chars[4+solid]+attr);
    TextChar(task,0,r+1,i,text.border_chars[4+solid]+attr);
  }
}U0 TextRect(I64 l,I64 r,I64 t,I64 b,I64 d)
{//Fill text rect. 30fps in Fs->draw_it() callback.
  I64 y,w;
  if (l>r || t>b) return;
  if (t<0) t=0;
  if (b>=TEXT_ROWS) b=TEXT_ROWS-1;
  if (l<0) l=0;
  if (r>=TEXT_COLS) r=TEXT_COLS-1;
  if (w=r-l+1)
    for (y=t;y<=b;y++)
      MemSetU32((U8*)gr.text_base+(y*TEXT_COLS+l)*sizeof(U32),d,w);
}
U0 WinZBufFill(CTask *task)
{//Not public
  I64 y,t,b,l,r,w;
  if (!Bt(&task->display_flags,DISPLAYf_NO_BORDER)) {
    if (task->win_top-1>0)
      t=task->win_top-1;
    else
      t=0;
    if (task->win_bottom+1<TEXT_ROWS)
      b=task->win_bottom+1;
    else
      b=TEXT_ROWS-1;
    if (task->win_left-1>0)
      l=task->win_left-1;
    else
      l=0;
    if (task->win_right+1<TEXT_COLS)
      r=task->win_right+1;
    else
      r=TEXT_COLS-1;
  } else {
    if (task->win_top>0)
      t=task->win_top;
    else
      t=0;
    if (task->win_bottom<TEXT_ROWS)
      b=task->win_bottom;
    else
      b=TEXT_ROWS-1;
    if (task->win_left>0)
      l=task->win_left;
    else
      l=0;
    if (task->win_right<TEXT_COLS)
      r=task->win_right;
    else
      r=TEXT_COLS-1;
  }
  t=ClampI64(t,0,TEXT_ROWS-1);
  b=ClampI64(b,t,TEXT_ROWS-1);
  l=ClampI64(l,0,TEXT_COLS-1);
  r=ClampI64(r,l,TEXT_COLS-1);
  if (w=r-l+1)
    for (y=t;y<=b;y++)
      fillOwner((U8*)windowOwners+(y*TEXT_COLS+l)*sizeof(U16),
	    windowRank[task-tasks],w);
}
static void WinUpdateOwners(void){CTask *task,*task1; U16 *ptr; I64 i,z=1;
    task1=task=sys_winmgr_task;
    do {
      if (!TaskValidate(task)) break;
      if (!task->closed && Bt(&task->display_flags,DISPLAYf_SHOW)) {
	windowRank[task-tasks]=z++;
	WinZBufFill(task);
      }
      task=task->next_task;
    } while (task!=task1 && z<0x10000);

    windowUncovered=0;
    for (ptr=windowOwners,i=TEXT_ROWS*TEXT_COLS;i;i--)
      windowUncovered|=1ULL<<*ptr++;
}
#define WIf_SELF_BORDER		8
#define WIf_FOCUS_TASK_BORDER	24
#define WIF_FOCUS_TASK_BORDER	0x01000000
#define MSG_KEY_DOWN		2
#define CH_CTRLM	0x0D
#define CH_SHIFT_ESC	0x1C

enum { WIN_HIT_NONE=-1, WIN_HIT_MENU=-2, WIN_HIT_CLOSE=-3 };
#define DOC_ABOUT_PATH "::/Doc/AboutTempleOS.DD.Z"
#define DOC_HELP_PATH "::/Doc/HelpIndex.DD.Z"
#define PERSONAL_MENU_PATH "~/PersonalMenu.DD.Z"
#define PERSONAL_NOTES_COMMAND "Ed(\"~/PersonalNotes.DD.Z\");"
static I64 isoRoutine(char *,I64,I64,I64,I64,I64,I64);
static I64 WinCaptionPost(U32 task,int mode) {
  if (mode==WIN_HIT_MENU) return isoRoutine("TaskMsg",task,0,MSG_KEY_DOWN,CH_CTRLM,0x43200000432,0);
  if (mode==WIN_HIT_CLOSE) return isoRoutine("TaskMsg",task,0,MSG_KEY_DOWN,CH_SHIFT_ESC,0,0);
  return 0;
}
static int WinBorderRegion(CTask *task, int col, int row,
                           U32 task_mask, U32 focus_mask, U32 display) {
  Bool has_border=!Bt(&display,DISPLAYf_NO_BORDER);
  if (!Bt(&task_mask,WIf_SELF_BORDER) && has_border &&
	    (!TaskValidate(sys_focus_task)||
	    !Bt(&focus_mask,WIf_FOCUS_TASK_BORDER))) {
    if (task->win_top==row+1 &&
		task->win_left-1<=col && col<=task->win_right+1) {
      if (task->win_left<=col && col<task->win_left+4) return WIN_HIT_MENU;
      if (task->win_right-2<=col && col<=task->win_right) return WIN_HIT_CLOSE;
      return 0;
    }
    if (task->win_left==col+1 &&
		task->win_top-1<=row && row<=task->win_bottom+1) return 1;
    if (task->win_right+1==col &&
		task->win_bottom+1==row) return 2;
    if (task->win_bottom==row-1 &&
		task->win_left<=col && col<=task->win_right) return 3;
    if (task->win_right==col-1 &&
		task->win_top<=row && row<=task->win_bottom) return 4;

  }
  return WIN_HIT_NONE;
}
static int WinBorderHit(CTask *task,int col,int row) {
  return WinBorderRegion(task,col,row,task->win_inhibit,
      sys_focus_task ? sys_focus_task->win_inhibit : 0,task->display_flags);
}
static void WinDragAxis(Bool vertical,I64 first,I64 last,CTask *task);
static void WinDragStep(CTask* task,int mode,int col,int row,int x,int y) {
 if(!TaskValidate(task))return;
 switch(mode) {
 case 0: WinDragAxis(FALSE,col-x,task->win_width-1+col-x,task);
		WinDragAxis(TRUE,row+1,task->win_height+row,task); break;
 case 1: WinDragAxis(FALSE,col+1,task->win_width+col,task);
		WinDragAxis(TRUE,row-y,
		      task->win_height-1+row-y,task); break;
 case 2: WinDragAxis(FALSE,task->win_left,col-1,task);
		WinDragAxis(TRUE,task->win_top,row-1,task); break;
 case 3: WinDragAxis(TRUE,task->win_top,row-1,task); break;
 case 4: WinDragAxis(FALSE,task->win_left,col-1,task); break;
 }
}

#define PICTURE_TRANSPARENT 0xFF
