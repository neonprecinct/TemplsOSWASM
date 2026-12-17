static DdEntry *dgParse(DdDoc *doc, char*st,GDoc *persistent) {
 char *ptr=st,*ptr2,*ptr3,*ptr4,*st2;
 I64 ch,j;
 DdEntry *doc_e=NULL,*res=NULL;
 int char_bmp=doc->plain;
   while (*ptr && !doc->full) {
    ptr2=ptr;
    do ch=*ptr++;
    while (!dgStop(persistent,ch));
    ptr--;
if((j=ptr-ptr2)){
  doc_e=DocEntryNewBase(doc,DOCT_TEXT,0,0,0,0);
  doc_e->tag=ddCopy(doc,ptr2,j);doc_e->max_col=j;DocInsEntry(doc,doc_e);
 }
 if(!ch) break;
       switch (ch) {
	case 5:
	  doc_e=DocEntryNewBase(doc,
		DOCT_CURSOR,0,0,0,0);
	  DocInsEntry(doc,doc_e);
	  ptr++;
	  break;
	case '\t':
	  doc_e=DocEntryNewBase(doc,
		DOCT_TAB,0,0,0,0);
	  DocInsEntry(doc,doc_e);
	  ptr++;
	  break;
	case '$':
	  ptr++; //skip first dollar
	  ptr2=ptr;
	  while (*ptr && *ptr!='$')
	    ptr++;
	  if (*ptr) {
	    *ptr=0; //zero second dollar
	    if (ptr-1==ptr2 && *ptr2==5) {
	      doc_e=DocEntryNewBase(doc,
		    DOCT_CURSOR,0,0,0,0);
	      DocInsEntry(doc,doc_e);
	      ptr2++;
	    }
	    if (ptr==ptr2) {
	      doc_e=DocEntryNewBase(doc,
		    DOCT_TEXT,0,0,0,0);
	      doc_e->max_col=1;
	      doc_e->tag="$";
       DocInsEntry(doc,doc_e);
	    } else {
	      st2=ddTmp; if(ptr-ptr2>=sizeof(ddTmp)){*ptr++=36;break;}
	      ptr3=ptr2;
	      ptr4=st2;
	      while (ch=*ptr3++) {
		if (ch==5) {
		  doc_e=DocEntryNewBase(doc,
			DOCT_CURSOR,0,0,0,0);
		  DocInsEntry(doc,doc_e);
		} else
		  *ptr4++=ch;
	      }
	      *ptr4=0;
	      if (doc_e=PrsDollarCmd(doc,st2)) {
		res=doc_e;doc_e->command=ddCopy(doc,st2,StrLen(st2));
		DocInsEntry(doc,doc_e);
	      }
	      
	    }
	    *ptr++='$';
	  }
	  break;
	default:
	  doc_e=DocEntryNewBase(doc,
		DOCT_NEW_LINE,0,0,0,0);
	  DocInsEntry(doc,doc_e);
	  if (ch=='\r')
	    while (*ptr=='\r')
	      ptr++;
	  if (*ptr=='\n')
	    ptr++;
	  while (*ptr=='\r')
	    ptr++;
      }
    }
  
 return res;}