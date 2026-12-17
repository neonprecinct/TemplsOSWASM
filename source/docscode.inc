static I64 PrsDocFlagSingle(DdLex *cc,I64 *_de_flags,U32 *_type,Bool turn_on)
{
  I64 res=-1;

  if (cc->token==DD_ID && (res=ddLookup(cc->cur_str,ST_DOC_FLAGS))>=0) {

    if (res<64) {
      if(turn_on)*_de_flags|=1LL<<res;else *_de_flags&=~(1LL<<res);
      switch (res) {
	case DOCEf_BLINK:
	case DOCEf_INVERT:
	case DOCEf_UNDERLINE:
	case DOCEf_SEL:
	  if(turn_on)*_type|=1U<<res;else *_type&=~(1U<<res);
	  break;
      }
    }
    ddNext(cc);	//skip flag
  }
  return res;
}
static I64 PrsDocFlags(DdLex *cc,I64 *_de_flags,U32 *_type)
{
  I64 res=-1;
  Bool turn_on;
  while (TRUE) {
    if (cc->token=='+')
      turn_on=TRUE;
    else if (cc->token=='-')
      turn_on=FALSE;
    else
      break;
    ddNext(cc);
    res=PrsDocFlagSingle(cc,_de_flags,_type,turn_on);
  }
  return res;
}
static void DocInit(){DdLex input={.p=ddDefaults},*cc=&input; I64 i; ddNext(cc);  while (cc->token==DD_ID) {
    if ((i=ddLookup(cc->cur_str,ST_DOC_CMDS))>=0) {
      ddNext(cc);
      PrsDocFlags(cc,&doldoc.dft_de_flags[i],&doldoc.dft_type_flags[i]);
    }
    if (cc->token==';'||i<0)
      ddNext(cc);
  }
}
static DdEntry *DocEntryNewBase(DdDoc *doc,I64 type,I64 de_flags,
	I64 x,I64 y,I64 page_line_num)
{//See also $LK,"MAllocIdent",A="FF:::/Adam/DolDoc/DocRecalc.HC,MAllocIdent"$ and $MA-X+PU,"DdEntry",LM="F(\"sizeof(DdEntry)\");View;"$.
  DdEntry *res=ddAlloc(doc);
  res->type=type;
  res->de_flags=de_flags|doldoc.dft_de_flags[type&255];
  res->x=x;
  res->y=y;
  res->page_line_num=page_line_num;
  return res;
}
static void DocInsEntry(DdDoc*doc,DdEntry*doc_e){DdEntry*doc_ce=doc->cur_entry;  doc_e->x=doc_ce->x;
  doc_e->y=doc_ce->y;
  doc_e->page_line_num=doc_ce->page_line_num;
  if (doc_ce->type_u8==DOCT_TEXT && doc->cur_col>=doc_ce->max_col) {
    ddInsert(doc_e,doc_ce);
    doc->cur_entry=doc_e->next;
  } else {
    ddInsert(doc_e,doc_ce->last);
    doc->cur_entry=doc_ce;
  }
  doc->cur_col=doc->cur_entry->min_col;
}
static DdEntry *PrsDollarCmd(DdDoc *doc,char *st){
   I64 i,j,attr=DOC_DFT; DdEntry*doc_e;
   DdLex input={.p=st},*cc=&input;
   if(ddNext(cc)!=DD_ID)return NULL;
   if((i=ddLookup(cc->cur_str,ST_DOC_CMDS))<0){
    if((attr=ddLookup(cc->cur_str,ST_COLORS))<0)return NULL;
    i=DOCT_FOREGROUND;
   }
       ddNext(cc); //skip cmd code
      doc_e=ddAlloc(doc);
      doc_e->type=i;
      doc_e->de_flags=doldoc.dft_de_flags[i];
      doc_e->type|=doldoc.dft_type_flags[i];
PrsDocFlags(cc,&doc_e->de_flags,&doc_e->type); switch(i){
case DOCT_PAGE_LEN:
	case DOCT_LEFT_MARGIN:
	case DOCT_RIGHT_MARGIN:
	case DOCT_HEADER:
	case DOCT_FOOTER:
	case DOCT_INDENT:
	case DOCT_FOREGROUND:
	case DOCT_BACKGROUND:
	case DOCT_DFT_FOREGROUND:
	case DOCT_DFT_BACKGROUND:
	case DOCT_WORD_WRAP:
	case DOCT_HIGHLIGHT:
	case DOCT_BLINK:
	case DOCT_INVERT:
	case DOCT_UNDERLINE:
	case DOCT_SHIFTED_X:
	case DOCT_SHIFTED_Y:
	  while (cc->token==',')
	    ddNext(cc);
	  if (cc->token)
	    doc_e->attr=ddNum(cc);
	  else
	    doc_e->attr=attr;
	  break;
case DOCT_CURSOR_MOVEMENT:
     ddCursorArgs(cc,doc_e);return doc_e;
}
   while(cc->token){
     if(cc->token==','){ddNext(cc);continue;}
     // As in PrsDollarCmd's processed_flags scan, a second positional
     // string on a link supplies its auxiliary destination.
     int flag=doc_e->tag && i==DOCT_LINK ? DOCEf_AUX_STR : DOCEf_TAG;
     if(cc->token==DD_ID){
       flag=PrsDocFlagSingle(cc,&doc_e->de_flags,&doc_e->type,TRUE);
       if(flag<0)break;
       if(cc->token=='='){
         cc->macro=(i==DOCT_MACRO || i==DOCT_SPRITE || i==DOCT_BTTN) && (flag==DOCEf_LEFT_MACRO || flag==DOCEf_RIGHT_MACRO);
         ddNext(cc);
       }
     }
     if(cc->token==DD_STRING){
       if(flag==DOCEf_TAG)doc_e->tag=ddCopy(doc,cc->cur_str,StrLen(cc->cur_str));
       if(flag==DOCEf_DEFINE)doc_e->define_str=ddCopy(doc,cc->cur_str,StrLen(cc->cur_str));
       if(flag==DOCEf_HTML_LINK){
         doc_e->de_flags|=DOCEF_HTML_LINK;
         doc_e->html_link=ddCopy(doc,cc->cur_str,StrLen(cc->cur_str));
       }
       if(flag==DOCEf_AUX_STR){
         doc_e->de_flags|=DOCEF_AUX_STR;
         doc_e->aux_str=ddCopy(doc,cc->cur_str,StrLen(cc->cur_str));
       }
       if((i==DOCT_MACRO || i==DOCT_SPRITE || i==DOCT_BTTN) && flag==DOCEf_LEFT_MACRO){      doc_e->left_macro=ddCopy(doc,cc->cur_str,StrLen(cc->cur_str));
	      
	      if (i==DOCT_MACRO && !doc_e->tag)
		doc_e->tag=doc_e->left_macro;
	    }
       if((i==DOCT_MACRO || i==DOCT_SPRITE || i==DOCT_BTTN) && flag==DOCEf_RIGHT_MACRO){      doc_e->right_macro=ddCopy(doc,cc->cur_str,StrLen(cc->cur_str));
	      
	      if (i==DOCT_MACRO && !doc_e->tag)
		doc_e->tag=doc_e->right_macro;
	    }
     }
     ddNext(cc);
   }
   return doc_e;
 }
static DdEntry *DocPutS(DdDoc *doc, char*st) {
 char *ptr=st,*ptr2,*ptr3,*ptr4,*st2;
 I64 ch,j;
 DdEntry *doc_e=NULL,*res=NULL;
 int char_bmp=doc->plain;
   while (*ptr && !doc->full) {
    ptr2=ptr;
    do ch=*ptr++;
    while (!ddStop(char_bmp,ch));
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
		res=doc_e;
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
static I64 DocTmpAttr(DdDoc*doc, DdEntry*doc_e,I64 cur_u8_attr){
   U32 tmp_u32_attr=(cur_u8_attr&0xf0)<<8;
     switch (doc_e->type_u8) {
      case DOCT_SPRITE:
	if (doc_e->de_flags & DOCEF_LEFT_EXP)
	  tmp_u32_attr|=(cur_u8_attr&15)<<8;
	else if (doc_e->de_flags & DOCEF_LINK)
	  tmp_u32_attr|=(DOC_COLOR_LINK)<<8;
	else if (doc_e->de_flags & DOCEF_LEFT_MACRO)
	  tmp_u32_attr|=(DOC_COLOR_MACRO)<<8;
	else if (doc_e->de_flags & (DOCEF_TREE|DOCEF_LST))
	  tmp_u32_attr|=(DOC_COLOR_TREE)<<8;
	else
	  tmp_u32_attr|=(DOC_COLOR_BIN)<<8;
	break;
      case DOCT_HTML_CODE:
	tmp_u32_attr|=(DOC_COLOR_BIN)<<8;
	break;
      case DOCT_LINK:
	tmp_u32_attr|=(DOC_COLOR_LINK)<<8;
	break;
      case DOCT_MACRO:
	tmp_u32_attr|=(DOC_COLOR_MACRO)<<8;
	break;
      case DOCT_ANCHOR:
	tmp_u32_attr|=(DOC_COLOR_ANCHOR)<<8;
	break;
      case DOCT_TREE:
      case DOCT_LST:
	tmp_u32_attr|=(DOC_COLOR_TREE)<<8;
	break;
      default:
	tmp_u32_attr|=(cur_u8_attr&15)<<8;
    }
return tmp_u32_attr|(doc_e->type&0xFFFF0000);
 }
static int ddCursorX(int x,int width,U32 flags){int x0=0,k=0;
    if (flags & DOCEF_LEFT_X)
      x=x0;
    else if (flags & DOCEF_RIGHT_X)
      x=width+x0-k;
    else if (flags & DOCEF_CENTER_X)
      x=(width+x0-k)>>1;
  return x;
}
static int ddCursorY(int y,int height,U32 flags){int y0=0;    if (flags & DOCEF_TOP_Y)
      y=y0;
    else if (flags & DOCEF_BOTTOM_Y)
      y=height-1+y0;
    else if (flags & DOCEF_CENTER_Y)
      y=height>>1+y0;
  return y;
}
static void DocRecalc(DdDoc*doc,DdEntry*doc_e,DdSettings*s){
 I64 cur_u8_attr=s->cur_text_attr,i;
 switch(doc_e->type_u8){
       case DOCT_INDENT:
	if (doc_e->de_flags & DOCEF_LEFT_X)
	  i=doc_e->attr;
	else
	  i=s->indent+doc_e->attr;
	s->indent=i;
	break;
      case DOCT_FOREGROUND:
	cur_u8_attr&=0xF0;
	if (doc_e->attr==DOC_DFT)
	  cur_u8_attr|=s->dft_text_attr&0x0F;
	else
	  cur_u8_attr|=doc_e->attr;
	s->cur_text_attr=cur_u8_attr;
	break;
      case DOCT_BACKGROUND:
	cur_u8_attr&=0x0F;
	if (doc_e->attr==DOC_DFT)
	  cur_u8_attr|=s->dft_text_attr&0xF0;
	else
	  cur_u8_attr|=doc_e->attr<<4;
	s->cur_text_attr=cur_u8_attr;
	break;
      case DOCT_DFT_FOREGROUND:
	cur_u8_attr&=0xF0;
	if (doc_e->attr==DOC_DFT)
	  cur_u8_attr|=s->dft_text_attr&0xF;
	else
	  cur_u8_attr|=doc_e->attr;
	s->dft_text_attr=s->dft_text_attr&0xF0|cur_u8_attr&0x0F;
	s->cur_text_attr=cur_u8_attr;
	break;
      case DOCT_DFT_BACKGROUND:
	cur_u8_attr&=0x0F;
	if (doc_e->attr==DOC_DFT)
	  cur_u8_attr|=s->dft_text_attr&0xF0;
	else
	  cur_u8_attr|=doc_e->attr<<4;
	s->dft_text_attr=s->dft_text_attr&0x0F|cur_u8_attr&0xF0;
	s->cur_text_attr=cur_u8_attr;
	break;
      case DOCT_WORD_WRAP:
	if (doc_e->attr)
	  doc->flags|=DOCF_WORD_WRAP;
	else
	  doc->flags&=~DOCF_WORD_WRAP;
	break;
      case DOCT_HIGHLIGHT:
	if (doc_e->attr)
	  doc->flags|=DOCF_HIGHLIGHT;
	else
	  doc->flags&=~DOCF_HIGHLIGHT;
	break;
      case DOCT_BLINK:
	if (doc_e->attr)
	  doc->flags|=DOCF_BLINK;
	else
	  doc->flags&=~DOCF_BLINK;
	break;
      case DOCT_INVERT:
	if (doc_e->attr)
	  doc->flags|=DOCF_INVERT;
	else
	  doc->flags&=~DOCF_INVERT;
	break;
      case DOCT_UNDERLINE:
	if (doc_e->attr)
	  doc->flags|=DOCF_UNDERLINE;
	else
	  doc->flags&=~DOCF_UNDERLINE;
	break;
      case DOCT_SHIFTED_X:
	s->shifted_x=doc_e->attr;
	break;
      case DOCT_SHIFTED_Y:
	s->shifted_y=doc_e->attr;
	break;
}}
static void ddRecalcTree(DdDoc*doc,DdEntry*doc_e,DdSettings*s){
 DdEntry *doc_e2;
 Bool tree_collapsed;
 I64 i,j;
       if (doc_e->de_flags & DOCEF_TREE) {
	if (doc_e->de_flags & DOCEF_CHECKED_COLLAPSED)
	  tree_collapsed=TRUE;
	else
	  tree_collapsed=FALSE;
	doc_e2=doc_e->next;
	while (doc_e2!=&doc->head && doc_e2->type_u8!=DOCT_INDENT &&
	      !(doc_e2->de_flags & DOCEF_TREE))
	  doc_e2=doc_e2->next;
	if (doc_e2->type_u8==DOCT_INDENT) {
	  j=i=s->indent;
	  do {
	    if (tree_collapsed)
	      doc_e2->de_flags|=DOCEF_SKIP;
	    else
	      doc_e2->de_flags&=~DOCEF_SKIP;
	    if (doc_e2->type_u8==DOCT_INDENT) {
	      if (doc_e2->de_flags & DOCEF_LEFT_X)
		j=doc_e2->attr;
	      else
		j+=doc_e2->attr;
	    }
	    doc_e2=doc_e2->next;
	  } while (doc_e2!=&doc->head && j>i);
	}
      }
}
static void ddCollapse(DdDoc*doc,Bool collapse){DdEntry *doc_e;
  doc_e=doc->head.next;
  while (doc_e!=&doc->head) {
    if (doc_e->de_flags&DOCEF_TREE)
      doc_e->de_flags=(doc_e->de_flags&~DOCEF_CHECKED_COLLAPSED)|(collapse ? DOCEF_CHECKED_COLLAPSED : 0);
    doc_e=doc_e->next;
  }
}
static char *DocEntryLink(DdDoc *doc,DdEntry *doc_e)
{//MAlloc new str, either tag or aux_str if link.
  if (doc_e->de_flags&DOCEF_LINK) {
    if (doc_e->de_flags & DOCEF_AUX_STR)
      return doc_e->aux_str;
    else if (doc_e->de_flags & DOCEF_TAG)
      return doc_e->tag;
  }
  return NULL;
}static int EdLinkCvt(char *st,char**_filename,char**_needle_str,I64*_num){
 char *ptr,*needle_str=NULL,*filename2;I64 num=1,res;
   res=LK_FILE;
  if (StrLen(st)>3 && st[2]==':') {
    st[2]=0;
    filename2=st+3;
    switch (res=ddLookup(st,ST_LINK_TYPES)) {
      case LK_FILE_LINE:
      case LK_PLAIN_LINE:
      case LK_DOC_LINE:
	if (ptr=StrLastOcc(filename2,",")) {
	  *ptr=0;
	  num=decimal(ptr+1);
	}
	break;
      case LK_FILE_ANCHOR:
      case LK_DOC_ANCHOR:
	if (ptr=StrLastOcc(filename2,",")) {
	  *ptr=0;
	  needle_str=ptr+1;
	}
	break;
      case LK_FILE_FIND:
      case LK_PLAIN_FIND:
      case LK_DOC_FIND:
	if (ptr=StrLastOcc(filename2,",")) {
	  *ptr=0;
	  needle_str=ptr+1;
	  if (ptr=StrLastOcc(needle_str,":")) {
	    *ptr=0;
	    num=decimal(ptr+1);
	  }
	}
	break;
    }
  } else
    filename2=st;
*_filename=filename2;*_needle_str=needle_str;*_num=num; return res;}
static Bool DocFind(DdDoc *haystack_doc,I64 start_line_num,
char *needle,I64 match)
{//Find str by searching tags. Move cur_entry & center.
  Bool res=FALSE,unlock;
  DdEntry *doc_e;
  char *ptr;
  I64 i;
  if (haystack_doc) {
    res=TRUE;doc_e=haystack_doc->head.next;
     if (res) {
      if (needle) {
	res=FALSE;
	while (doc_e!=&haystack_doc->head) {
	  if (doc_e->de_flags&DOCEF_TAG && doc_e->tag &&
//TODO: handle multi-DocEntry strs
		(ptr=ddFind(needle,doc_e->tag))) {
	    i=ptr-doc_e->tag;
	    if (!--match) {
	      haystack_doc->cur_entry=doc_e;
	      if (i<doc_e->min_col) i=doc_e->min_col;
	      if (i>doc_e->max_col) i=doc_e->max_col;
	      haystack_doc->cur_col=i;
	      res=TRUE;
	      break;
	    }
	  }
	  doc_e=doc_e->next;
	}
      } else
	res=FALSE;
    }
  }return res;}
static Bool DocAnchorFind(DdDoc *haystack_doc,char *needle_str)
{//Find named anchor. Move cur_entry & center.
  Bool res=FALSE,unlock;
  DdEntry *doc_e;
  if (haystack_doc) {
    doc_e=haystack_doc->head.next;
    if (needle_str)
      while (doc_e!=&haystack_doc->head) {
	if (doc_e->type_u8==DOCT_ANCHOR && doc_e->de_flags & DOCEF_AUX_STR) {
	  if (doc_e->aux_str && equal(needle_str,doc_e->aux_str)) {
	    haystack_doc->cur_entry=doc_e;
	    haystack_doc->cur_col=doc_e->min_col;
	    res=TRUE;
	    break;
	  }
	}
	doc_e=doc_e->next;
      }
} return res;}
