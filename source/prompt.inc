void CmdLinePmt(){char *st;  if (Fs->new_answer) {
    if ((Fs->answer_type&~1)!=RT_I0) {
      if (Fs->answer_type==RT_F64)
	printAnswer("%8.6fs ansf=%15.7g\n");
      else
	printAnswer("%8.6fs ans=0x%08X=%d\n");
    } else {
      printAnswer("%8.6fs\n");
      Fs->answer=0;
    }
    Fs->new_answer=FALSE;
  }
  if (st=Fs->dir) {
    puts1(st);

  }
  RawPutChar('>');
}