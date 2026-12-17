  for (book=0;book<book_cnt;book++) {
    while (doc_e!=GE(res) && doc_e->y+1<line) {
      doc_e1=GE(doc_e->next);
      GDocEntryDel(res,doc_e);
      doc_e=doc_e1;
    }
    res->cur_entry=(U32)doc_e;
    res->cur_col=0;
    GDocPrint(res,(U8*)"$TR,\"%s\"$\n$ID,2$",1,(I64[]){(U32)DefineSub(book,(U8*)"ST_BIBLE_BOOKS")});
    line=bookStart(book+1);
    chapter=1;
    while (doc_e!=GE(res) && doc_e->y+1<line) {
      doc_e1=GE(doc_e->next);
      if (doc_e->type_u8==DOCT_TEXT && StrMatch((U8*)":1 ",(U8*)literal(doc_e->tag))) {
	res->cur_entry=(U32)doc_e;
	res->cur_col=0;
	if (open_chapter) {
	  GDocPutS(res,"$ID,-2$");
	  open_chapter=FALSE;
	}
	GDocPrint(res,(U8*)"$TR,\"%d\"$\n$ID,2$",1,(I64[]){chapter++});
	open_chapter=TRUE;
      } else if (chapter==1) {
	doc_e1=GE(doc_e->next);
	GDocEntryDel(res,doc_e);
	doc_e=doc_e1;
      }
      doc_e=doc_e1;
    }
    res->cur_entry=(U32)doc_e;
    res->cur_col=0;
    if (open_chapter) {
      GDocPutS(res,"$ID,-2$");
      open_chapter=FALSE;
    }
    GDocPutS(res,"$ID,-2$");
  }
  while (doc_e!=GE(res)) {
    doc_e1=GE(doc_e->next);
    GDocEntryDel(res,doc_e);
    doc_e=doc_e1;
  }
