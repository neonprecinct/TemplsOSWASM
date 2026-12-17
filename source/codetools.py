"""Keep the ISO code-tools menu, actions and scanner in the modal editor."""


def adapt(f, s):
    if f.name == "PopUpEdFmt":
        s = s[:s.index('"$$GREEN$$')] + r'''"$$GREEN$$Compile Check saves this file first. Alt-Backspace undoes edits.$$FG$$\n");
''' + s[s.index("  i=PopUpMenu"):]
    if f.name == "EdCodeTools2":
        # Instead of spawning a native task and loading SysTmp, use the
        # prompt's compiler in check-only mode on this one mounted file.
        s = s[:s.index("    case EF_CMP_CHK:")] + '''    case EF_CMP_CHK:
      if (!DocWrite(doc)) {
        PopUpOk("Save failed");
        break;
      }
      r=PortCodeCheck(doc);
      if (!r)
        PopUpOk("Compile Check passed");
      else if (r>0) {
        goto_line_num=r;
        st=MStrPrint("Has Errors on line %d",r);
        PopUpOk(st);
        Free(st);
      } else
        PopUpOk("Compile Check failed");
      break;
''' + s[s.index("    case EF_REINDENT:"):]
        s = s.replace("DocCaptureUndo(doc,TRUE);", "if(tool_action!=EF_CMP_CHK)DocCaptureUndo(doc,TRUE);")
        s = s.replace("Bool okay,unlock=", "Bool unlock=")
        s = s.replace("*st,*st2,*prj_file;", "*st;")
        s = s.replace("  CTask *task=NULL;\n  CJob *tmpc;", "")
        s = s.replace("  if (task)\n    Kill(task,FALSE);", "")
        # Full-screen DocRecalc would merge these short runs with the
        # line text. Keep the inserted span's actual length for editing.
        s = s.replace("doc_ne->max_col=1;", "doc_ne->max_col=i;doc_ne->de_flags|=DOCEF_TAG;")
        s = s.replace("indent=EdRICode(doc);", "indent=EdRICode(doc);if(indent){")
        s = s.replace("QueVectU8Del(indent);", "QueVectU8Del(indent);}else PopUpOk(\"Cannot scan function\");")
    if f.name == "EdRICode":
        # Public CCmpCtrl pointers are packed views of private lexer
        # sessions. Attach the suffix at the caret as source to both
        # original lookahead lexers, rather than mutating the packed view.
        s = s.replace("  CmpCtrlDel(rx->cc1);", """  if (rx->cc1->error_cnt || rx->cc2->error_cnt) {
    QueVectU8Del(rx->indent);
    rx->indent=NULL;
  }
  CmpCtrlDel(rx->cc1);""")
        s = s[:s.index("  rx->cc1=")] + r'''  U8 *src=DocSave(doc),*p;
  I64 y=doc->cur_entry->y,flags=CCF_KEEP_NEW_LINES|CCF_DONT_FREE_BUF|CCF_NO_DEFINES;
  if (!src) {Free(rx);return NULL;}
  p=src;
  while (*p && y)
    if (*p++=='\n') y--;
  while (*p && *p!='{' && *p!='\n') p++;
  if (*p=='{') {
    rx->cc1=CmpCtrlNew(p,flags,doc->filename.name);
    rx->cc2=CmpCtrlNew(p,flags,doc->filename.name);
  }
  Free(src);
  if (!rx->cc1 || !rx->cc2) {
    if (rx->cc1) CmpCtrlDel(rx->cc1);
    if (rx->cc2) CmpCtrlDel(rx->cc2);
    Free(rx);
    return NULL;
  }
''' + s[s.index("  rx->indent="):]
    if f.name == "EdRILex":
        # Both streams are already rooted at the current body.
        a = s.index("      tmpf=rx->cc2->lex_include_stk;")
        s = s[:a] + s[s.index("      QueVectU8Put", a):]
        s = s.replace("  CLexFile *tmpf;\n", "")
        s = s.replace("tmpf->cur_entry->y", "rx->indent->min_idx+rx->cc2->last_line_num-1")
    if f.name == "EdRAGetU8":
        # EdCursorRight normally splits off each character and the
        # display pass rejoins the adjacent text runs. While collecting
        # labels keep the run intact so EdReplace sees whole labels.
        s = s.replace("EdCursorRight(doc);", """if (IsEditableText(doc->cur_entry) &&
          doc->cur_col+1<doc->cur_entry->max_col)
      doc->cur_col++;
    else if (IsEditableText(doc->cur_entry)) {
      doc->cur_entry=doc->cur_entry->next;
      doc->cur_col=doc->cur_entry->min_col;
    } else EdCursorRight(doc);""")
    if f.name == "EdPopUpChSC":
        s = s.replace("  DocPut->flags|=DOCF_SIZE_MIN;\n", "")
        s = s.replace("GetMsg(_ch,&sc,1<<MSG_KEY_DOWN)", "*_ch=GetKey(&sc,FALSE)")
        s = s.replace("sc.u8[0]", "(sc&255)")
    if f.name == "EdChSC":
        s = s[:s.index("  U8 buf")] + "  DocCaptureUndo(doc,TRUE);EdPopUpChSC(&ch,&sc);\n" + s[s.index("  if (ch=="):]
    if f.name == "TemplateCtrlSlider":
        # Ask for values directly in the active modal task and release the
        # resulting queue here (originally freed by Kill of that task).
        s = s[:s.index("  task=User(")] + "  m=CtrlSliderGet;\n" + s[s.index("  DocPrint(doc,"):]
        s = s.replace("  CTask *task;\n", "")
        s = s.replace("Kill(task);", """while(m->next_slider!=&m->next_slider) {
    tmps=m->next_slider;
    QueRem(tmps);
    Free(tmps->name);
    Free(tmps);
  }
  Free(m->glbl_name);
  Free(m);""")
    return s
