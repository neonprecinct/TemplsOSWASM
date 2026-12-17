GDocEntry *doc_e=e;char *src;I64 ch;
switch (doc_e->type_u8) {
	case DOCT_CURSOR:
	  if (!(doc->flags&DOCF_NO_CURSOR))
	  DG_BYTE(5);
	  break;
	case DOCT_TAB:
	  DG_BYTE('\t');
	  break;
	case DOCT_NEW_LINE:
	  if (doc->flags&DOCF_CARRIAGE_RETURN)
	    DG_BYTE('\r');
	  DG_BYTE('\n');
	  break;
	case DOCT_SOFT_NEW_LINE:
	  break;
	case DOCT_TEXT:
	{    src=literal(doc_e->tag);char *base=src;
	    while (ch=*src++) {
	      DG_BYTE(ch);
	      if (ch=='$' && (!(doc->flags & (DOCF_PLAIN_TEXT|
		    DOCF_PLAIN_TEXT_TABS)) || doc->flags&DOCF_DBL_DOLLARS))
		DG_BYTE(ch);
	    if(mark && src-base==doc->cur_col)DG_BYTE(5);
}
	    break;
	  }
	default:return -1;}
