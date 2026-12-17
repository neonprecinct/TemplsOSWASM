
static int gxControlsEnabled(U8 *owner) {
  U32 task_mask=getWorld(owner+OFF_tasks_win_inhibit,4),focus_mask=0;
  if (TaskValidate(sys_focus_task))
    focus_mask=getWorld((U8 *)taskPtr(sys_focus_task)+OFF_tasks_win_inhibit,4);
  if (!Bt(&task_mask,2)&&
	    (!TaskValidate(sys_focus_task)||
	    !Bt(&focus_mask,18))) {
    return TRUE;
  }
  return FALSE;
}
static void gxClickControl(U8 *c,I64 flags,int right,int down,int x,int y) {
  int left=0,top=0;
  if (flags&GX_CTRLF_BORDER) {
		left-=FONT_WIDTH;
		top -=FONT_HEIGHT;
	      }
  int member=right?GX_CTRL_right_click:GX_CTRL_left_click;
  gxControlCall(c,member,4,x-left,y-top,down);
}
static int gxCaptureBit(int right) {
  return right?GX_CTRLF_CAPTURE_RIGHT_MS:GX_CTRLF_CAPTURE_LEFT_MS;
}
static void gxWheelControl(U8 *c,U64 z,U64 my_ms_z) {
  gxControlCall(c,GX_CTRL_wheel_chg,2,z-my_ms_z,0,0);
}
