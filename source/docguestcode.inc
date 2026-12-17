static Bool GDocRecalc(GDoc *doc,I64 flags);
static void GDocTop(GDoc *doc) {
  doc->cur_entry=doc->head.next;
  doc->cur_col=GE(doc->cur_entry)->min_col;
  doc->x=0;
  doc->y=0;
  doc->line_start_col=0;
  doc->top_line_num=0;


  GDocEntry *e=GE(doc->cur_entry);
  if(doc->flags&DOCF_FORM)
    while(e!=GE(doc) && ((!(0x3FFF8000000ULL&(1ULL<<e->type_u8)) &&
          !(e->de_flags&DOCEF_LINK)) || (e->de_flags&DOCEF_SKIP_IN_FORM)))
      e=GE(e->next);
  while(e->type_u8==DOCT_INDENT)
    e=GE(e->next);
  doc->cur_entry=(U32)e;
  doc->cur_col=e->min_col;
  GDocRecalc(doc,0);
}

static void GDocBottom(GDoc *doc) {
  doc->cur_entry=(U32)doc;
  doc->cur_col=0;
  GDocRecalc(doc,0);
}

static Bool GIsEditableText(GDocEntry *doc_e) {

  if (doc_e->type_u8==DOCT_TEXT&&!(doc_e->de_flags&DOCEG_DONT_EDIT))
    return TRUE;
  else
    return FALSE;

}

static GDocEntry *GDocEntryNewBase(GDoc *doc,I64 type,I64 de_flags,I64 x,I64 y,I64 page_line_num) {
if((type&255)>=DOCT_TYPES_NUM)return NULL;
  I64 size=(doc==dgPlainInput || (suiteUser==Fs && Fs && Fs->task_num==suiteId && (type&255)==DOCT_NEW_LINE)) && dgSeparator(type&255,de_flags|doldoc.dft_de_flags[type&255])?sizeof(GDocEntryBase):sizeof(GDocEntry);GDocEntry *res=(GDocEntry*)CAlloc(size,dgOwner(doc)); if(!res)return NULL;
  res->type=type;
  res->de_flags=de_flags|doldoc.dft_de_flags[type&255];
  res->x=x;
  res->y=y;
  res->page_line_num=page_line_num;
  return res;
}

static GDocEntry *GDocEntryNewTag(GDoc *doc,GDocEntry *doc_ce,char *tag) {
  I64 l=StrLen(tag);
  GDocEntry *res=GDocEntryNewBase(doc,doc_ce->type,doc_ce->de_flags,
	doc_ce->x,doc_ce->y,doc_ce->page_line_num);
  if(!res)return NULL; res->de_flags=doc_ce->de_flags; //Override
  res->max_col=l;
  res->tag=(U32)MAlloc(l+1,dgOwner(doc));if(!res->tag){Free((U8*)res);return NULL;}
  memcpy(GP(res->tag),tag,l+1);
  memcpy(&res->settings,&doc_ce->settings,sizeof(GDocSettings));
  return res;
}

static void GDocInsEntry(GDoc *doc,GDocEntry *doc_e) {
char *dst; GDocEntry *doc_ce=GE(doc->cur_entry),*doc_ne;
  doc_e->x=doc_ce->x;
  doc_e->y=doc_ce->y;
  doc_e->page_line_num=doc_ce->page_line_num;
  memcpy(&doc_e->settings,&doc_ce->settings,sizeof(GDocSettings));
  if (doc->cur_col>0 &&
	doc_ce->type_u8==DOCT_TEXT &&
	!(doc_ce->de_flags&(DOCEF_TAG_CB|DOCEF_DEFINE|DOCEF_AUX_STR|
	DOCEF_HTML_LINK|DOCEF_BIN_PTR_LINK)) &&
	doc->cur_col<doc_ce->max_col) {
    if(!checked(doc_ce->tag,doc->cur_col+1,1)||StrLen(literal(doc_ce->tag))<doc->cur_col)return;
    dst=(char*)GP(doc_ce->tag)+doc->cur_col;
    doc_ne=GDocEntryNewTag(doc,doc_ce,dst); if(!doc_ne)return;
    *dst=0;
    doc_ne->type=DOCT_TEXT|doc_ce->type&0xFFFFFF00;
    doc_ce->max_col=doc->cur_col;
    dgInsert(doc_ne,doc_ce);
    doc->cur_col=0;
    doc_ce=doc_ne;
  }
  if (doc_ce->type_u8==DOCT_TEXT && doc->cur_col>=doc_ce->max_col) {
    dgInsert(doc_e,doc_ce);
    doc->cur_entry=doc_e->next;
  } else {
    dgInsert(doc_e,GE(doc_ce->last));
    doc->cur_entry=(U32)doc_ce;
  }
  doc->cur_col=GE(doc->cur_entry)->min_col;

}

static I64 GDocEntrySize(GDocEntry *doc_e) {
  I64 res;
  if (!doc_e) return 0;
  res=MSize2((U8*)doc_e);
  if (doc_e->de_flags & DOCEF_TAG)
    res+=dgSize(doc_e->tag);
  if (doc_e->de_flags & DOCEF_AUX_STR)
    res+=dgSize(doc_e->aux_str);
  if (doc_e->de_flags & DOCEF_DEFINE)
    res+=dgSize(doc_e->define_str);
  if (doc_e->de_flags & DOCEF_HTML_LINK)
    res+=dgSize(doc_e->html_link);
  if (doc_e->de_flags & DOCEF_LEFT_MACRO)
    res+=dgSize(doc_e->left_macro);
  if (doc_e->de_flags & DOCEF_RIGHT_MACRO)
    res+=dgSize(doc_e->right_macro);
  if (doc_e->de_flags & DOCEF_BIN_PTR_LINK)
    res+=dgSize(doc_e->bin_ptr_link);
  if (doc_e->de_flags & DOCEF_REMALLOC_DATA)
    res+=dgSize(doc_e->data);
  return res;
}

static Bool GDocBinsValidate(GDoc *doc,Bool loading) {

      if(doc->bin_head.next==(U32)&doc->bin_head && !loading){doc->cur_bin_num=1;return TRUE;}
      GDocBin *index[DG_BIN_MAX+1]={0};
      U32 refs[DG_BIN_MAX+1]={0};
      for(GDocBin *node=GB(doc->bin_head.next);node!=&doc->bin_head;node=GB(node->next))
        index[node->num]=node;
      for(GDocEntry *e=GE(doc->head.next);e!=GE(doc);e=GE(e->next)){
        if(e->de_flags&DOCEF_BIN_PTR_LINK)return FALSE;
        if(e->de_flags&DOCEF_HAS_BIN){
          if(e->bin_num<=0||e->bin_num>DG_BIN_MAX||!index[e->bin_num])return FALSE;
          refs[e->bin_num]++;
        }
      }
      if(loading)for(int i=1;i<=DG_BIN_MAX;i++)
        if(index[i] && (!refs[i] || refs[i]!=index[i]->use_cnt))return FALSE;
  GDocBin *b,*b1;
  GDocEntry *doc_e,*doc_e2;
  I64 renum_num=0;
  b=GB(doc->bin_head.next);
  while (b!=&doc->bin_head) {
    b->use_cnt=0;
    b->tmp_use_cnt=0;
    b->renum_num=-1;
    dgFree(b->tag);
    b->tag=0;
    b=GB(b->next);
  }
  doc_e=GE(doc->head.next);
  while (doc_e!=GE(doc)) {
    doc_e2=GE(doc_e->next);
    if (doc_e->de_flags & DOCEF_HAS_BIN) {
      if (b=index[doc_e->bin_num]) {
	doc_e->bin_data=(U32)b; if (doc_e->de_flags & DOCEF_BIN_PTR_LINK)
	  b->tmp_use_cnt=2147483647;
	if (!b->use_cnt++)
	  b->renum_num=++renum_num;
	doc_e->bin_num=b->renum_num;
	if (!b->tag && doc_e->de_flags&DOCEF_TAG && doc_e->tag && *literal(doc_e->tag))
	  b->tag=(U32)StrNew(GP(doc_e->tag),dgOwner(doc));
      } else {
	return FALSE;}
    }
    doc_e=doc_e2;
  }

  b=GB(doc->bin_head.next);
  doc->cur_bin_num=1;
  while (b!=&doc->bin_head) {
    b1=GB(b->next);
    if (!b->use_cnt) {
      dgBinRemove(b);} else {
      b->num=b->renum_num;
      if (b->num>=doc->cur_bin_num)
	doc->cur_bin_num=b->num+1;
    }
    b=b1;
  }
return !memoryFault;
}

static void GDocEntryDel(GDoc *doc,GDocEntry *doc_e) {
    if (doc->cur_entry==(U32)doc_e)
      doc->cur_entry=doc_e->next;
    dgRemove(doc_e);
    if (doc_e->de_flags & DOCEF_TAG)
      dgFree(doc_e->tag);
    if (doc_e->de_flags & DOCEF_AUX_STR)
      dgFree(doc_e->aux_str);
    if (doc_e->de_flags & DOCEF_DEFINE)
      dgFree(doc_e->define_str);
    if (doc_e->de_flags & DOCEF_HTML_LINK)
      dgFree(doc_e->html_link);
    if (doc_e->de_flags & DOCEF_LEFT_MACRO)
      dgFree(doc_e->left_macro);
    if (doc_e->de_flags & DOCEF_RIGHT_MACRO)
      dgFree(doc_e->right_macro);
    if (doc_e->de_flags & DOCEF_BIN_PTR_LINK)
      dgFree(doc_e->bin_ptr_link);
    if (doc_e->de_flags & DOCEF_HAS_BIN)
      dgBinDel(doc,doc_e->bin_data);
    if (doc_e->de_flags & DOCEF_REMALLOC_DATA)
      dgFree(doc_e->data);
Free((U8*)doc_e);
}

static void GDocRst(GDoc *doc,Bool is_old) {
GDocSettings *s; GDocEntryBase *doc_e; if(is_old){ GDocEntry *doc_e,*doc_e2;
    doc_e=GE(doc->head.next);
    while (doc_e!=GE(doc)) {
      doc_e2=GE(doc_e->next);
      GDocEntryDel(doc,doc_e);
      doc_e=doc_e2;
    }
    GDocUndo *u=GU(doc->undo_head.next),*u8;
    while (u!=&doc->undo_head) {
      u8=GU(u->next);
      dgFree(u->body);Free((U8*)u);
      u=u8;
    }
dgBinReset(doc); }
  doc->flags&=DOCF_BREAK_UNLOCKED;
  doc->head.next=doc->head.last=(U32)doc;
  doc->bin_head.next=doc->bin_head.last=(U32)&doc->bin_head;
  doc->undo_head.next=doc->undo_head.last=(U32)&doc->undo_head;
  doc->undo_head.time_stamp=0;
  doc->undo_cnt=0;
  doc->cur_bin_num=1;
  doc->dollar_buf_ptr=0;
  doc->cmd_U8=CH_SPACE;
  doc->page_line_num=0;
  doc->best_d=I64_MAX;

  s=&doc->settings_head;
  s->left_margin=(I16)DOC_DFT;
  s->right_margin=(I16)DOC_DFT;
  s->indent=0;
  s->page_len=66;
  s->header=(I16)DOC_DFT;
  s->footer=(I16)DOC_DFT;
  s->state=DOCSS_NORMAL;
  s->comment_depth=0;
  s->paren_depth=0;
  s->brace_depth=0;
  s->shifted_x=0;
  s->shifted_y=0;
  s->cur_text_attr=s->dft_text_attr=DOC_ATTR_DFT_TEXT;

  doc_e=&doc->head;
  doc_e->type=DOCT_ERROR;
  doc_e->de_flags=0;
  doc_e->x=0;
  doc_e->y=0;
  doc_e->min_col=0;
  doc_e->max_col=0;
  doc_e->page_line_num=doc->page_line_num;
  memcpy(&doc_e->settings,s,sizeof(GDocSettings));

  GDocTop(doc);

}

static GDoc *GDocNew(char *filename,I64 task) {
if(filename&&StrLen(filename)>=256)return NULL;
  GDoc *doc;
  if(!task)task=(U32)guestTask(); CTask *owner=dgTask(task); if(!owner)return NULL;
  doc=(GDoc*)CAlloc(sizeof(GDoc),owner);if(!doc)return NULL;
  if (filename)
    StrCpy((char*)doc->filename.name,filename);
  else
    StrCpy((char*)doc->filename.name,"~/Tmp.DD.Z");
  GEdFindText *find=(GEdFindText*)CAlloc(sizeof(GEdFindText),owner); if(!find){Free((U8*)doc);return NULL;} doc->find_replace=(U32)find;
  find->scan_fwd=TRUE;
  find->match_case=TRUE;
  find->pmt=TRUE;
  
  doc->dollar_buf_size=84;
  doc->dollar_buf=(U32)MAlloc(doc->dollar_buf_size,owner);if(!doc->dollar_buf){Free((U8*)find);Free((U8*)doc);return NULL;}
  doc->max_entries=I64_MAX;
  doc->win_task=task;
  doc->mem_task=task;
  GDocRst(doc,FALSE);
  doc->doc_signature=DOC_SIGNATURE_VAL;
  return doc;
}

static void GDocDel(GDoc *doc) {
  if (!doc || doc->doc_signature!=DOC_SIGNATURE_VAL) return;
  
  doc->doc_signature=0;
  GDocRst(doc,TRUE);
  dgFree(doc->find_replace);
  dgFree(doc->dollar_buf);
  
  Free((U8*)doc);
}

static I64 GDocSize(GDoc *doc) {
  I64 res=0;

  if (!doc || doc->doc_signature!=DOC_SIGNATURE_VAL) return 0;
  GDocEntry *doc_e;

  doc_e=GE(doc->head.next);
  while (doc_e!=GE(doc)) {
    res+=GDocEntrySize(doc_e);
    doc_e=GE(doc_e->next);
  }

  GDocUndo *u=GU(doc->undo_head.next);
  while (u!=&doc->undo_head) {
    res+=dgSize(u->body);
    res+=MSize2((U8*)u);
    u=GU(u->next);
  }

  res+=dgSize(doc->find_replace);
  res+=dgSize(doc->dollar_buf);
  res+=MSize2((U8*)doc);

      for(GDocBin *b=GB(doc->bin_head.next);b!=&doc->bin_head;b=GB(b->next))
        res+=dgSize((U32)b)+dgSize(b->tag)+dgSize(b->data);
      return res;
}

static GDoc *GDocPut(I64 task) {
if(!task)task=(U32)guestTask(); if(!dgTask(task))return NULL; GDoc *res=dgTaskDoc(task,OFF_tasks_put_doc);
  if (res && res->doc_signature==DOC_SIGNATURE_VAL)
    return res;
  else
    return NULL;
}

static GDoc *GDocDisplay(I64 task) {
if(!task)task=(U32)guestTask(); if(!dgTask(task))return NULL; GDoc *res=dgTaskDoc(task,OFF_tasks_display_doc);
  if (res && res->doc_signature==DOC_SIGNATURE_VAL)
    return res;
  else
    return NULL;
}

static GDoc *GDocBorder(I64 task) {
if(!task)task=(U32)guestTask(); if(!dgTask(task))return NULL; GDoc *res=dgTaskDoc(task,OFF_tasks_border_doc);
  if (res && res->doc_signature==DOC_SIGNATURE_VAL)
    return res;
  else
    return NULL;
}

static GDocEntry *GDocPrint(GDoc *doc,U8 *fmt,I64 argc,I64 *argv) {
  U8 *buf=StrPrintJoin(NULL,fmt,argc,argv);
  GDocEntry *res=buf?GDocPutS(doc,(char*)buf):NULL;
  Free(buf);
  return res;
}

static void GDocPrintAtomic(GDoc *doc,U8 *fmt,I64 argc,I64 *argv) {
I64 old_flags;
  old_flags=doc->flags;
  doc->flags|=DOCF_NO_CURSOR;
  GDocPrint(doc,fmt,argc,argv);
  
  doc->flags=old_flags;

}

static U8 *GDocScanLine(GDoc *doc,GDocEntry *doc_e,I64 *cur_col,GDocEntry **_do_e_end) {
  GDocEntry *doc_e2=doc_e;
  
  U8 *dst,*src,*start,*res;
  I64 i=0;
  if (cur_col)
    *cur_col=-1;
  while (doc_e2!=GE(doc) && doc_e2->type_u8!=DOCT_NEW_LINE) {
    if (doc_e2->de_flags&DOCEF_TAG && doc_e2->tag) {
      src=(U8*)literal(doc_e2->tag);
      i+=StrLen(src);
    } else if (doc_e2->type_u8==DOCT_TAB)
      i++;
    else if (doc_e2->type_u8==DOCT_SHIFTED_X ||
	  doc_e2->type_u8==DOCT_SHIFTED_Y) {
      if (doc_e2->attr<0)
	i++;
      i+=6; //$$SY,3$$
    }
    doc_e2=GE(doc_e2->next);
  }
  if(memoryFault)return NULL; res=MAlloc(i+1,NULL);if(!res)return NULL;
  dst=res;
  while (doc_e!=GE(doc) && doc_e->type_u8!=DOCT_NEW_LINE) {
    start=dst;
    if (doc_e->de_flags&DOCEF_TAG && doc_e->tag) {
      src=(U8*)literal(doc_e->tag);
      while (*src)
	*dst++=*src++;
    } else if (doc_e->type_u8==DOCT_TAB)
      *dst++='\t';
    else if (doc_e->type_u8==DOCT_SHIFTED_Y) {
      memcpy(dst,"$SY,",4); dst+=4;
      if (doc_e->attr<0)
	*dst++='-';
      *dst++='0'+AbsI64((I8)doc_e->attr); //Supposedly -7 to 7 (single digit)
      *dst++='$';
    } else if (doc_e->type_u8==DOCT_SHIFTED_X) {
      memcpy(dst,"$SX,",4); dst+=4;
      if (doc_e->attr<0)
	*dst++='-';
      *dst++='0'+AbsI64((I8)doc_e->attr); //Supposedly -7 to 7 (single digit)
      *dst++='$';
    }
    if ((U32)doc_e==doc->cur_entry && cur_col)
      *cur_col=start-res+doc->cur_col;
    doc_e=GE(doc_e->next);
  }
  if (_do_e_end) *_do_e_end=doc_e;
  *dst=0;
  if ((U32)doc_e==doc->cur_entry && cur_col && !doc->cur_col)
    *cur_col=dst-res;
return res;
}

static void GDocDump(GDoc *doc) {
  U8 *st;
  GDocEntry *doc_e,*doc_e2;
  
  doc_e=GE(doc->head.next);
  while (doc_e!=GE(doc)) {
    st=GDocScanLine(doc,doc_e,NULL,&doc_e2);
    if(!st)return;puts1((char*)st);
    Free(st);
    doc_e=doc_e2;
    if (doc_e->type_u8==DOCT_NEW_LINE) {
      RawPutChar(10);
      
      doc_e=GE(doc_e->next);
    }
  }

}

static void GDocDelToNum(GDoc *doc,I64 num) {
  GDocEntry *doc_e=GE(doc->head.next),*doc_e2;
  while (num>0&&num-- && doc_e!=GE(doc)) {
    doc_e2=GE(doc_e->next);
    if (!(doc_e->de_flags & (DOCEF_HOLD|DOCEF_FILTER_SKIP))) {
      if ((U32)doc_e==doc->cur_entry) {
	doc->cur_entry=(U32)doc_e2;
	doc->cur_col=doc_e2->min_col;
      }
      GDocEntryDel(doc,doc_e);
    }
    doc_e=doc_e2;
  }
}

static void GDocDelToEntry(GDoc *doc,GDocEntry *clear_entry,Bool clear_holds) {
  GDocEntry *doc_e=GE(doc->head.next),*doc_e2;
  while (doc_e!=GE(doc)) {
    doc_e2=GE(doc_e->next);
    if (!(doc_e->de_flags & (DOCEF_HOLD|DOCEF_FILTER_SKIP))||clear_holds) {
      if ((U32)doc_e==doc->cur_entry) {
	doc->cur_entry=(U32)doc_e2;
	doc->cur_col=doc_e2->min_col;
      }
      GDocEntryDel(doc,doc_e);
    }
    if (doc_e==clear_entry)
      break;
    doc_e=doc_e2;
  }
}

static Bool GDocCursor(Bool show,GDoc *doc) {
Bool old=!(doc->flags&DOCF_HIDE_CURSOR);if(show)doc->flags&=~DOCF_HIDE_CURSOR;else doc->flags|=DOCF_HIDE_CURSOR;return old;
}

static Bool GDocHighlightCursor(Bool show,GDoc *doc) {
Bool old=!(doc->flags&DOCF_DONT_HIGHLIGHT_CURSOR);if(show)doc->flags&=~DOCF_DONT_HIGHLIGHT_CURSOR;else doc->flags|=DOCF_DONT_HIGHLIGHT_CURSOR;return old;
}

static Bool GDocScroll(Bool show,GDoc *doc) {
Bool old=!(doc->flags&DOCF_NO_SCROLL_BARS);if(show)doc->flags&=~DOCF_NO_SCROLL_BARS;else doc->flags|=DOCF_NO_SCROLL_BARS;return old;
}

static I64 GDocCharDist(GDoc *doc,I64 x,I64 y) {
  return (dgSquare((U64)doc->x-x)+dgSquare((U64)doc->y-y))*8*8;
}

static Bool GDocRecalc(GDoc *doc,I64 flags) {

      if (!doc || (flags!=0 && flags!=1)) return FALSE;
      CTask *win = dgTask(doc->win_task);
      I64 width=win?win->win_width:80, height=win?win->win_height:60;
      I64 x,y,k,i,col,col2,best_d=I64_MAX,best_col=0,D,d2;
      GDocSettings settings=doc->settings_head,*s=&settings;
      GDocEntry *best_doc_e=GE(doc), *doc_e;
      Bool find_cursor=flags==1;
      I64 cur_u8_attr=s->cur_text_attr;
      x=y=0;
  doc->page_line_num=0;
    doc->min_x=2147483647; doc->min_y=2147483647;
    doc->max_x=(-2147483647-1); doc->max_y=(-2147483647-1);
      for(doc_e=GE(doc->head.next);;doc_e=GE(doc_e->next)) {
        Bool eof=doc_e==GE(doc);
        if(!eof && (doc_e->de_flags&(DOCEF_SKIP|DOCEF_FILTER_SKIP))) continue;
        if(!eof && doc_e->type_u8==DOCT_TEXT && doc_e->define_str &&
           (doc_e->de_flags&(DOCEF_TAG_CB|DOCEF_DEFINE|DOCEF_LST))==DOCEF_DEFINE) {
          // V5.03 uses the window's hash table, but the document's
          // memory owner. Allocate the new label before replacing the
          // old one so a checked lookup failure leaves it intact.
          if(!win || !TaskValidate(win))return FALSE;
          CTask *saved=Fs;
          Fs=win;
          GTable *table=currentTable();
          Fs=saved;
          CTask *mem_task=dgOwner(doc);
          GHash *tmph;
          U8 *tag;
    	  if (tmph=taskFind((U8*)literal(doc_e->define_str),
		table,HTT_DEFINE_STR,sizeof(GHash)))
	    tag=StrNew((U8*)literal(tmph->data),mem_task);
	  else
	    tag=CAlloc(1,mem_task);
          if(!tag || memoryFault){Free(tag);return FALSE;}
          if(doc_e->de_flags&DOCEF_TAG)dgFree(doc_e->tag);
          doc_e->tag=(U32)tag;
          doc_e->de_flags|=DOCEF_TAG;
    	doc_e->max_col=StrLen(tag);
	if (doc->cur_entry==(U32)doc_e && doc->cur_col>=doc_e->max_col) {
	  if (doc_e->max_col)
	    doc->cur_col=doc_e->max_col-1;
	  else
	    doc->cur_col=0;
	}
        }
        col=col2=0;
        D=I64_MAX;
          doc_e->x=x;
      doc_e->y=y;
      doc_e->page_line_num=doc->page_line_num;
      if (x<doc->min_x) doc->min_x=x;
      if (y<doc->min_y) doc->min_y=y;
      if (find_cursor) {
	D=GDocCharDist(doc,x,y);
	col=0;
      }
        // The linked layout has already scanned the source file. Keep
        // each outgoing lexer state across a linear geometry update.
        if(!eof && (doc_e->de_flags&DOCEF_HIGHLIGHT))
          dgLexState(s,&doc_e->settings);
        doc_e->settings=*s;
        if(!eof) {
          // DocTmpAttr also writes the resolved color byte into the
          // entry in V5.03. Share the source color selection with ddRender.
          DdEntry style={.type=doc_e->type,.de_flags=doc_e->de_flags};
          U32 color=DocTmpAttr(NULL,&style,cur_u8_attr);
          doc_e->settings.final_u32_attr=color;
          doc_e->type=(doc_e->type&~0xff00u)|(color&0xff00);
          switch (doc_e->type_u8) {
            case DOCT_NEW_LINE: case DOCT_SOFT_NEW_LINE:
    	y++;
	doc->page_line_num++;

	if (s->left_margin==(I16)DOC_DFT)
	  x=s->indent;
	else
	  x=s->indent+s->left_margin;

              if(s->page_len) doc->page_line_num%=s->page_len;
              break;
          case DOCT_TAB:
	k=(x+8) & ~7;
              x=k;
              break;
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

            default:
              if(doc_e->tag) {
                char *ptr=literal(doc_e->tag);
                if(memoryFault) return FALSE;
                while(*ptr++) {
                  if(find_cursor) {
                    d2=GDocCharDist(doc,x,y);
                    if(d2<D){D=d2;col=col2;}
                  }
                  col2++;x++;
                }
              }
          }
          switch (doc_e->type_u8) {
	case DOCT_CHECK_BOX:
	  doc_e->max_col=2;
	  break;
	case DOCT_LST:
	case DOCT_TREE:
	case DOCT_BTTN:
	case DOCT_LINK:
	case DOCT_MENU_VAL:
	case DOCT_MACRO:
	  doc_e->max_col=1;
	  break;
	default:
	  if (doc_e->de_flags & (DOCEF_TREE|DOCEF_LST))
	    doc_e->max_col=1;
	  else
	    doc_e->max_col=col2;
      }


        }
          if (x>doc->max_x) doc->max_x=x;
      if (y>doc->max_y) doc->max_y=y;
      if (D<=best_d && !(doc_e->de_flags&DOCEF_NO_CLICK_ON)) {
	best_d=D;
	best_doc_e=doc_e;
	best_col=col;
      }

        if(eof)break;
      }
      if(find_cursor){
         doc->cur_entry=(U32)best_doc_e;
         doc->cur_col=best_col;
         doc->best_d=best_d;
      }
      GDocEntry *cursor=GE(doc->cur_entry);
      if(doc->cur_col<0)doc->cur_col=0;
      if((U32)doc->cur_col>cursor->max_col)doc->cur_col=cursor->max_col;
          doc->y=cursor->y;
      doc->x=cursor->x+doc->cur_col;    doc->line=doc->y+1;
doc->col=doc->x+1;x=y=0;      if (doc->top_line_num-y+height-1>doc->max_y)
	doc->top_line_num=doc->max_y-(height-1)+y;
      if (doc->top_line_num-y<doc->min_y)
	doc->top_line_num=doc->min_y+y;

      if (doc->y-doc->top_line_num+y>height-1)
	doc->top_line_num=doc->y-(height-1)+y;
      if (doc->y-doc->top_line_num+y<0)
	doc->top_line_num=doc->y+y;

      if (doc->line_start_col-x+width-1>doc->max_x)
	doc->line_start_col=doc->max_x-(width-1)+x;
      if (doc->line_start_col-x<doc->min_x)
	doc->line_start_col=doc->min_x+x;

      if (doc->x-doc->line_start_col+x>width-1)
	doc->line_start_col=doc->x-(width-1)+x;
      if (doc->x-doc->line_start_col+x<0)
	doc->line_start_col=doc->x+x;return TRUE;
}

static GDocEntry *GDocEntryCopy(GDoc *doc,GDocEntry *doc_e) {
CTask *task=dgOwner(doc);if(!doc_e||!dgCopyableBin(doc,doc_e))return NULL;
  GDocEntry *doc_ne=(GDocEntry*)MAllocIdent((U8*)doc_e,task);if(!doc_ne)return NULL;
  doc_ne->next=(U32)doc_ne;
  doc_ne->last=(U32)doc_ne;
  if (doc_e->de_flags & DOCEF_TAG)
    doc_ne->tag=(U32)dgClone(doc_e->tag,task);
  if (doc_e->de_flags & DOCEF_AUX_STR)
    doc_ne->aux_str=(U32)dgClone(doc_e->aux_str,task);
  if (doc_e->de_flags & DOCEF_DEFINE)
    doc_ne->define_str=(U32)dgClone(doc_e->define_str,task);
  if (doc_e->de_flags & DOCEF_HTML_LINK)
    doc_ne->html_link=(U32)dgClone(doc_e->html_link,task);
  if (doc_e->de_flags & DOCEF_LEFT_MACRO)
    doc_ne->left_macro=(U32)dgClone(doc_e->left_macro,task);
  if (doc_e->de_flags & DOCEF_RIGHT_MACRO)
    doc_ne->right_macro=(U32)dgClone(doc_e->right_macro,task);
  if (doc_e->de_flags & DOCEF_BIN_PTR_LINK)
    doc_ne->bin_ptr_link=(U32)dgClone(doc_e->bin_ptr_link,task);
  if (doc_e->de_flags & DOCEF_REMALLOC_DATA)
    doc_ne->data=(U32)dgClone(doc_e->data,task);
  if((doc_e->de_flags&DOCEF_TAG)&&doc_e->tag&&!doc_ne->tag)goto no_copy;
  if((doc_e->de_flags&DOCEF_AUX_STR)&&doc_e->aux_str&&!doc_ne->aux_str)goto no_copy;
  if((doc_e->de_flags&DOCEF_DEFINE)&&doc_e->define_str&&!doc_ne->define_str)goto no_copy;
  if((doc_e->de_flags&DOCEF_HTML_LINK)&&doc_e->html_link&&!doc_ne->html_link)goto no_copy;
  if((doc_e->de_flags&DOCEF_LEFT_MACRO)&&doc_e->left_macro&&!doc_ne->left_macro)goto no_copy;
  if((doc_e->de_flags&DOCEF_RIGHT_MACRO)&&doc_e->right_macro&&!doc_ne->right_macro)goto no_copy;
  if((doc_e->de_flags&DOCEF_BIN_PTR_LINK)&&doc_e->bin_ptr_link&&!doc_ne->bin_ptr_link)goto no_copy;
  if((doc_e->de_flags&DOCEF_REMALLOC_DATA)&&doc_e->data&&!doc_ne->data)goto no_copy;
  if (doc_e->de_flags & DOCEF_HAS_BIN) {
    GDocBin *tmpb=(GDocBin*)dgClone(doc_e->bin_data,task);
    if(!tmpb)goto no_copy;
    tmpb->data=(U32)dgClone(GB(doc_e->bin_data)->data,task);
    if(!tmpb->data){Free((U8*)tmpb);goto no_copy;}
    tmpb->use_cnt=1;
    tmpb->tmp_use_cnt=0;
    doc_ne->bin_num=doc->cur_bin_num;
    tmpb->num=doc->cur_bin_num++;
    doc_ne->bin_data=(U32)tmpb;
    if (doc_e->de_flags&DOCEF_TAG && doc_e->tag && *literal(doc_e->tag))
      tmpb->tag=(U32)StrNew(GP(doc_e->tag),task);
    else
      tmpb->tag=0;
    if(doc_e->de_flags&DOCEF_TAG && doc_e->tag && *literal(doc_e->tag) && !tmpb->tag){
      doc->cur_bin_num--;
      dgFree(tmpb->data);
      Free((U8*)tmpb);
      goto no_copy;
    }
    tmpb->last=doc->bin_head.last;
    tmpb->next=(U32)&doc->bin_head;
    GB(tmpb->last)->next=(U32)tmpb;
    doc->bin_head.last=(U32)tmpb;
  }
  return doc_ne;
no_copy:
  doc_ne->bin_data=0;
  GDocEntryDel(doc,doc_ne);
  return NULL;
}

static void GDocInsDoc(GDoc *doc,GDoc *doc2) {
if(!doc2||doc2==doc)return;GDocEntry *doc_ne,*doc_e=GE(doc2->head.next);
  while (doc_e!=GE(doc2)) {
    if (doc_e->type_u8!=DOCT_SOFT_NEW_LINE) {
      doc_ne=GDocEntryCopy(doc,doc_e);
      if(!doc_ne){memoryFault=1;return;}GDocInsEntry(doc,doc_ne);
    }
    doc_e=GE(doc_e->next);
  }

}

static I64 GDocFilter(GDoc *doc,I64 mode,I64 sf_flags) {
  GDocEntry *doc_ce,*doc_e=NULL,*doc_e2,*saved_ll=NULL;
  GEdFindText *opt=(GEdFindText*)GP(doc->find_replace);
  if(mode==2) {
  if (!doc_e) doc_e=GE(doc->head.next);
  while (doc_e!=GE(doc)) {
    doc_e2=GE(doc_e->next);
    if (doc_e->type_u8==DOCT_SOFT_NEW_LINE) {
      if (doc->cur_entry==(U32)doc_e) {
	doc->cur_entry=(U32)doc_e2;
	doc->cur_col=GE(doc->cur_entry)->min_col;
      }
      GDocEntryDel(doc,doc_e);
    } else if (saved_ll && doc_e->type_u8==DOCT_NEW_LINE)
      break;
    doc_e=doc_e2;
  }

    return 0;
  }
  if((U64)doc->find_replace>0xffffffffU || MSize((U8*)opt)<sizeof(*opt))return -1;
  if(mode==0) {
  doc_ce=GE(doc->head.next);
  while (doc_ce!=GE(doc)) {
    doc_ce->de_flags&=~DOCEF_FILTER_SKIP;
    doc_ce=GE(doc_ce->next);
  }
  opt->filter_lines=0;

    return 0;
  }
  if(mode!=1 || !opt->filter_lines)return -1;
  int n=0;
  while(n<sizeof(opt->find_text) && opt->find_text[n])n++;
  if(n==sizeof(opt->find_text))return -1;
  I64 i=opt->filter_lines,res=0;
  if(i>4294967296LL)i=4294967296LL;
  if(i<0)i=-1;
  I64 prior=-2147483648LL;
  Bool ordered=TRUE,found;
      doc_ce=GE(doc->head.next);
      while (doc_ce!=GE(doc)) {
	if (doc_ce->y<prior)ordered=FALSE;
        prior=doc_ce->y;
        if (doc_ce->de_flags&DOCEF_TAG && doc_ce->tag &&
	      !(doc_ce->de_flags&DOCEF_FILTER_SKIP) &&
	      StrFind(opt->find_text,(U8*)literal(doc_ce->tag),sf_flags)) {
	  doc_ce->type|=1073741824U;
	  res++;
	} else
	  doc_ce->type&=~1073741824U;
	doc_ce=GE(doc_ce->next);
      }

  if(ordered){
  GDocEntry *before=NULL,*after=GE(doc->head.next);
  for(doc_ce=after;doc_ce!=GE(doc);doc_ce=GE(doc_ce->next)) {
    while(after!=GE(doc) && !(after->type&1073741824U))after=GE(after->next);
    if(after==doc_ce) {
      before=after;
      after=GE(after->next);
    }
    if(!(before && before->y>doc_ce->y-i) &&
       !(after!=GE(doc) && after->y<doc_ce->y+i))
      doc_ce->de_flags|=DOCEF_FILTER_SKIP;
  }
  }else{
      doc_ce=GE(doc->head.next);
      while (doc_ce!=GE(doc)) {
	if (!(doc_ce->de_flags&DOCEF_FILTER_SKIP)) {
	  found=FALSE;

	  doc_e=doc_ce;
	  while (doc_e!=GE(doc) && doc_e->y>doc_ce->y-i) {
	    if (doc_e->type&1073741824U) {
	      found=TRUE;
	      break;
	    } else
	      doc_e=GE(doc_e->last);
	  }

	  if (!found) {
	    doc_e=doc_ce;
	    while (doc_e!=GE(doc) && doc_e->y<doc_ce->y+i) {
	      if (doc_e->type&1073741824U) {
		found=TRUE;
		break;
	      } else
		doc_e=GE(doc_e->next);
	    }
	  }

	  if (!found)
	    doc_ce->de_flags|=DOCEF_FILTER_SKIP;
	}

	doc_ce=GE(doc_ce->next);
      }
  }
  doc_e=GE(doc->head.next);
  while (doc_e!=GE(doc)) {
    doc_e->type&=~1073741824U;
    doc_e=GE(doc_e->next);
  }
  return res;
}
