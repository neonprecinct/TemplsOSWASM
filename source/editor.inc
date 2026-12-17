U0 EdLiteUpdate(CLine *head,CLine *cur_line,I64 cur_col,I64 line_start_col)
{
  I64 ch,i,j,k,k2,cursor_col,cursor_row=-1;
  U8 *st;
  CLine *tmpl=cur_line;
  Bool done_eof=FALSE;
  edX=edY=0;
  for (i=0;i<Fs->win_height/2;i++)
    if (tmpl->last!=head)
      tmpl=tmpl->last;
  for (i=0;i<Fs->win_height;i++) {
    if (cursor_row<0 && tmpl==cur_line) {
      k=0;
      for (j=0;j<cur_col;j++)
	if (tmpl->line[j]=='\t')
	  k=(k+8)&~7;
	else
	  k++;
      cursor_col=k;
      cursor_row=i;
    }
    if (tmpl!=head) {
      st=tmpl->line;
      k=0;
      j=0;
      while (ch=*st++) {
	if (ch=='\t')
	  k2=(k+8)&~7;
	else
	  k2=k+1;
	if (line_start_col<=k&&k<line_start_col+Fs->win_width) {
	  edPrint(ch=='\t'?32:ch);
	  j=k2-line_start_col;
	}
	k=k2;
      }
      if (j<Fs->win_width)
	edX=0,edY++;
      tmpl=tmpl->next;
    } else {
      if (!done_eof) {
	for(char*p="<EOF>";*p;p++)edPrint(*p);
	done_eof=TRUE;
      }
      edX=0,edY++;
    }
  }
 TextChar(Fs,0,cursor_col-line_start_col,cursor_row,(0xe0<<8)|cur_line->line[cur_col]);}
static int editMove(int sc){
 CLine*tmpl;int i;switch(sc){  case SC_CURSOR_UP:
	    if (cur_line->last!=&edHead)
	      cur_line=cur_line->last;
	    if (cur_col>StrLen(cur_line->line))
	      cur_col=StrLen(cur_line->line);
	    break;
	  case SC_CURSOR_DOWN:
	    if (cur_line!=&edHead)
	      cur_line=cur_line->next;
	    if (cur_col>StrLen(cur_line->line))
	      cur_col=StrLen(cur_line->line);
	    break;
	  case SC_CURSOR_RIGHT:
	    cur_col++;
	    if (cur_col>StrLen(cur_line->line)) {
	      tmpl=cur_line->next;
	      if (tmpl!=&edHead) {
		cur_col=0;
		cur_line=tmpl;
	      } else
		cur_col=StrLen(cur_line->line);
	    }
	    break;
	  case SC_CURSOR_LEFT:
	    if (cur_col)
	      cur_col--;
	    else {
	      tmpl=cur_line->last;
	      if (tmpl!=&edHead) {
		cur_line=tmpl;
		cur_col=StrLen(tmpl->line);
	      }
	    }
	    break;
	  case SC_PAGE_UP:
	    for (i=1;i<Fs->win_height;i++) {
	      if (cur_line->last!=&edHead)
		cur_line=cur_line->last;
	      if (cur_col>StrLen(cur_line->line))
		cur_col=StrLen(cur_line->line);
	    }
	    break;
	  case SC_PAGE_DOWN:
	    for (i=1;i<Fs->win_height;i++) {
	      if (cur_line!=&edHead)
		cur_line=cur_line->next;
	      if (cur_col>StrLen(cur_line->line))
		cur_col=StrLen(cur_line->line);
	    }
	    break;
	default:return 0;}return 1;}