static void detachTerminal(CTask *task) {
  if (sys_focus_task==task) {
    sys_focus_task=NULL;
  }
  TaskQueRem(task);

}
