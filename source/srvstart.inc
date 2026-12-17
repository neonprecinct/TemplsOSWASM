static void SrvCmdLine(I64 dummy)
{
  (void)dummy;
  Fs->win_inhibit=WIG_USER_TASK_DFT;
  SrvStartUp();
  Fs->waiting=1;
}