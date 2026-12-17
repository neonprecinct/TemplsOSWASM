"""DocForm: preserve V5.03 class metadata and use the console as its viewport."""

from pathlib import Path
import ast, re
from survey import mask, paired


def emit(records, layouts, quote):
    # Resolve format literals against the already packed ISO class layouts.
    # Offsets come from PrsVarLst-compatible layout extraction, not host C.
    fields = {}
    for p in sorted(Path("T").rglob("*")):
        if p.suffix not in (".HC", ".HH"):
            continue
        raw = p.read_bytes().split(b"\0", 1)[0].decode("latin1")
        if "format" not in raw:
            continue
        masked = mask(raw)
        pairs = paired(masked)
        for m in re.finditer(r"\bclass\s+(\w+)\s*(?::\s*\w+\s*)?\{", masked):
            end = pairs.get(m.end() - 1)
            if not end:
                continue
            for f in re.finditer(
                r"\b(\w+)\s*(?:\[[^\]]+\])?\s+format\b", masked[m.end() : end]
            ):
                start = m.end() + f.end()
                text = ""
                while q := re.match(r'\s*("(?:\\.|[^"\\])*")', raw[start:end]):
                    text += ast.literal_eval(q[1])
                    start += q.end()
                if text:
                    fields[m[1], f[1]] = text.replace("$$", "$")
    defs = []
    for typ in ["CMemberLst", "CMemberLstMeta", "CArrayDim", "CHashClass"]:
        layout = layouts[typ]
        defs.append(f'#define FM_SIZE_{typ} {layout["size"]}')
        for name, field in layout["fields"].items():
            defs.append(f'#define FM_{typ}_{name} {field["offset"]}')
    defs.append(
        "static const struct { int id; const char *name, *format; } forms[] = {"
    )
    for i, (_, name, record, ids) in enumerate(records):
        for key in record["fields"]:
            if (name, key) in fields:
                defs.append(f"{{{i},{quote(key)},{quote(fields[name,key])}}},")
    defs.append("};")
    Path("formmetadata.inc").write_text("\n".join(defs) + "\n")


def safe_tag_redraw(source):
    # A tag callback may unlink its own row while DocRecalc is drawing.
    # Release its old string once and commit the new one only to a row
    # still on this document. Restart the layout when rows disappeared.
    # The previous settings pointer can alias a removed node.
    old = "doc_e->tag=(*doc_e->tag_cb)(doc,doc_e,mem_task);"
    assert source.count(old) == 1
    return source.replace(old, """{
              CDocEntry *active_tag;
              U8 *fresh_tag;
              doc_e->tag=NULL;
              fresh_tag=(*doc_e->tag_cb)(doc,doc_e,mem_task);
              active_tag=doc->head.next;
              while(active_tag!=doc && active_tag!=doc_e)
                active_tag=active_tag->next;
              if(active_tag==doc){
                Free(fresh_tag);
                DCDel(dc);
                Free(depth_buf);
                if(unlock)DocUnlock(doc);
                return DocRecalc(doc,recalc_flags);
              }
              if(active_tag->tag && active_tag->tag!=fresh_tag)
                Free(fresh_tag);
              else active_tag->tag=fresh_tag;
            }""")


def lower(f, s):
    if f.path == "Adam/DolDoc/DocRecalc.HC" and f.name == "DocRecalc":
        return safe_tag_redraw(s)
    if f.path=="Adam/DolDoc/DocWidgetWiz.HC":
        import docwidgets
        return docwidgets.output(f,s)
    if f.name in ("EdFindReplace","EdUndoFilter"):
        import docfilter
        s=docfilter.adapt(f,s)
    if f.path == "Adam/DolDoc/DocForm.HC" and f.name == "DocForm":
        s = s.replace(
            "HashFind(class_name,Fs->hash_table,HTT_CLASS)",
            "PortFormClass(_d,class_name)",
        )
        s = s.replace("&DOCEf_DFT_LEN", "DOCEf_DFT_LEN")
        s = s.replace("  Bool res=FALSE;", "  Bool res=FALSE,bad_field=FALSE;")
        s = s.replace(
            "  doc=DocNew;", "  doc=DocNew; if(!doc){Free(tmpc);throw('FormMem');}"
        )
        s = s.replace(
            "  if (doc->head.next!=doc)", "  if (!bad_field && doc->head.next!=doc)"
        )
        s = s.replace(
            "    if (doc_e->de_flags&DOCEF_REMALLOC_DATA) {\n      *doc_e->user_data",
            "    if (doc_e->user_data && doc_e->de_flags&DOCEF_REMALLOC_DATA) {\n      *doc_e->user_data",
        )
        s = s.replace("  return res;", "  if(bad_field)throw('FormType');return res;")
        s = s.replace(
            "      tmpc2=ml->member_class;",
            """      tmpc2=ml->member_class;
      if(!PortFormBind(doc,doc_e,ml,_d)){bad_field=TRUE;break;}""",
        )
        s = s.replace("  if (footer)", "  Free(tmpc);\n  if (footer)")
        return s
    if f.path == "Adam/DolDoc/DocRun.HC" and f.name == "DocEntryRun":
        # Retain the source's LM/RM and InStr vs In choice. PortMacroRun
        # supplies the modal editor's input queue instead of the prompt.
        def action(side):
            start = s.index(f"      if (doc_e->de_flags & DOCEF_{side.upper()}_MACRO)")
            stop = s.index("      }", s.index("has_action=TRUE;", start))
            raw = s[start:stop]
            raw = raw[:raw.index("if (doc_e->de_flags & DOCEF_POPUP)")] + raw[raw.index(f"if (doc_e->de_flags & DOCEF_{side.upper()}_IN_STR)"):]
            field = f"doc_e->{side}_macro"
            raw = raw.replace(f'InStr("%s",{field});',f"PortMacroRun(doc,{field},FALSE);")
            raw = raw.replace(f'In("%s",{field});',f"PortMacroRun(doc,{field},TRUE);")
            return raw.replace("\t}\n\thas_action=TRUE;", "\thas_action=TRUE;")

        head = s[: s.index("  try {")]
        left = s[
            s.index("      if (doc_e->de_flags & DOCEF_LEFT_EXP)") : s.index(
                "      if (doc_e->de_flags & DOCEF_LEFT_MACRO"
            )
        ]
        right = s[
            s.index("      if (doc_e->de_flags & DOCEF_RIGHT_EXP)") : s.index(
                "      if (doc_e->de_flags & DOCEF_RIGHT_MACRO"
            )
        ]
        return (
            head
            + """
  if((doc_e->type_u8==DOCT_BTTN || doc_e->type_u8==DOCT_MENU_VAL ||
     doc_e->type_u8==DOCT_SPRITE) && doc_e->scroll_len<0){DocUnlock(doc);throw('MenuArg');}
  if(doc_e->de_flags&DOCEF_LINK || (doc_e->de_flags&(DOCEF_LEFT_MACRO|DOCEF_RIGHT_MACRO) &&
      (doc!=macro_editor_doc || doc_e->type_u8!=DOCT_MACRO || doc_e->de_flags&DOCEF_POPUP))){
    DocUnlock(doc);throw('FormAct');
  }
  if(ch==CH_SPACE){
"""
            + left
            + action("left") + "      }\n"
            + """  }else if(ch=='\\n'){
"""
            + right
            + action("right") + "      }\n"
            + "  }\n"
            + s[s.index("  doc->cmd_U8=CH_SPACE;") :]
        )
    if f.path == "Adam/DolDoc/DocEd.HC" and f.name == "DocEd":
        # Same editor entry and scan pass, using a task-local modal display.
        # Keep the shell's put_doc installed for terminal rendering.
        return (
            """{
  I64 ch,sc,origin,n,i,field_end,radix,field_value;
  CDocEntry *field;
  U8 *field_text,*stop;
  Bool res=FALSE,unlock;
  CDocEntry *doc_e;
  CDoc *old_border_doc=DocBorder,*bdoc=NULL;
  I64 old_title_src=Fs->title_src,old_attr=Fs->text_attr;
  U8 *old_task_title;
  if(!doc || !(doc->flags&DOCF_FORM))throw('FormOnly');
"""
            + s[s.index("  if (dof_flags&DOF_WIN_MAX)") : s.index("  bdoc=DocNew;")]
            # Keep DocEd's title, status data bindings and callbacks in
            # HolyC. The owning editor refreshes the border at each input
            # wait instead of running a second concurrent document task.
            + "  if(!(doc->flags&DOCF_FORM)){\n"
            + s[s.index("  bdoc=DocNew;") : s.index("  DocRecalc(bdoc);")]
            + "    Fs->border_doc=bdoc;\n  }\n"
            + s[s.index("  DocRecalc(doc);") : s.index("  Fs->border_doc=bdoc;")]
            + s[s.index("  if (!(dof_flags&DOF_DONT_TEXT_ATTR))") :
                s.index("  if (!(dof_flags&DOF_DONT_SHOW))")]
            + r"""
  if(unlock)DocUnlock(doc);
  origin=PortFormPaint(doc,-1);
  while(TRUE){
    if(bdoc)DocRecalc(bdoc);
    PortFormPaint(doc,origin);
    ch=GetKey(&sc,FALSE);
    doc_e=doc->cur_entry;
    if(ch==CH_SHIFT_ESC)break;
    if(ch==CH_ESC && doc->flags&DOCF_FORM){
      // StrScan accepts a numerical prefix. Validate before writing any
      // bindings so an invalid suffix cannot commit a partial form.
      for(field=doc->head.next;field!=doc;field=field->next){
        if(field->type_u8!=DOCT_DATA || !field->scroll_len ||
           !field->tag || !field->aux_str || !*field->aux_str)continue;
        i=field->aux_str[StrLen(field->aux_str)-1];
        if(i!='d' && i!='X' && i!='b')continue;
        radix=10;
        if(i=='X')radix=16;
        if(i=='b')radix=2;
        field_text=field->tag+field->min_col;
        field_end=StrLen(field->tag);
        if(field->de_flags&DOCEF_HAS_TERMINATOR)field_end--;
        field_value=Str2I64(field_text,radix,&stop);
        if(stop<=field_text || stop!=field->tag+field_end ||
           stop[-1]=='+' || stop[-1]=='-' || stop[-1]==' ')break;
        if(field->raw_type==RT_U8 && !(0<=field_value<=255) ||
           field->raw_type==RT_I8 && !(-128<=field_value<=127) ||
           field->raw_type==RT_U16 && !(0<=field_value<=65535) ||
           field->raw_type==RT_I16 && !(-32768<=field_value<=32767) ||
           field->raw_type==RT_U32 && !(0<=field_value<=0xFFFFFFFF) ||
           field->raw_type==RT_I32 && !(-2147483648<=field_value<=2147483647))break;
      }
      if(field!=doc){
        doc->cur_entry=field;
        doc->cur_col=field_end;
        PortFormPaint(doc,origin);
        PopUpOk("Invalid integer. Check the value and range.");
        continue;
      }
    }
    if(ch==CH_ESC){res=TRUE;break;}
    if(doc_e==doc)continue;
    if(ch==CH_SPACE && (doc_e->de_flags&(DOCEF_LINK|DOCEF_POPUP))==(DOCEF_LINK|DOCEF_POPUP)){
      if(PortStackFree(Fs)<0x20000)continue;
      DocLock(doc);
      EdLeftClickLink(doc,doc_e);
      DocUnlock(doc);
      if(PortModalRun(3))break;
      if(doc_e->de_flags&DOCEF_SKIP_IN_FORM)DocFormFwd(doc);
      continue;
    }
    if((ch==CH_SPACE || ch=='\n') &&
       (doc_e->type_u8==DOCT_BTTN || doc_e->type_u8==DOCT_MENU_VAL ||
        (doc_e->type_u8==DOCT_SPRITE && doc_e->de_flags&(DOCEF_ESC|DOCEF_QUIT)))){
      if(doc_e->de_flags&DOCEF_QUIT)break;
      doc->cmd_U8=ch;
      if(!(doc_e->de_flags&(DOCEF_RIGHT_EXP|DOCEF_RIGHT_CB)))doc->cmd_U8=CH_SPACE;
      res=TRUE;break;
    }
    // Menu values can share a line (the JukeBox song grid). Retain
    // normal text and data-field cursor handling outside these entries.
    if(doc_e->type_u8==DOCT_MENU_VAL && !(sc&(SCF_CTRL|SCF_ALT|SCF_SHIFT))){
      if((sc&255)==SC_CURSOR_RIGHT)sc=SC_CURSOR_DOWN;
      else if((sc&255)==SC_CURSOR_LEFT)sc=SC_CURSOR_UP;
    }
    if(ch==CH_SPACE && doc_e->type_u8==DOCT_CHECK_BOX){
      DocEntryRun(doc,doc_e,FALSE);
      DocUnlock(doc);
    }else if(ch==CH_SPACE && doc_e->type_u8==DOCT_LST){
      n=DefineCnt(doc_e->define_str);
      if(n>0){
        for(i=0;i<n;i++)if(StrMatch(DefineSub(i,doc_e->define_str),doc_e->tag))break;
        DocDataFmt(doc,doc_e,(i+1)%n);
      }
    }else if(ch=='\t' || ch=='\n' || (sc&255)==SC_CURSOR_DOWN || (sc&255)==SC_CURSOR_UP){
      if((sc&255)==SC_CURSOR_UP || (ch=='\t' && sc&SCF_SHIFT)){
        doc->cur_entry=doc_e->last;
        DocFormBwd(doc);
      }else{
        doc->cur_entry=doc_e->next;
        DocFormFwd(doc);
        if(doc->cur_entry==doc_e || doc->cur_entry==doc)DocTop(doc);
      }
      doc->cur_col=doc->cur_entry->min_col;
    }else if(doc_e->type_u8==DOCT_DATA)
      PortFormEdit(doc,ch,sc);
  }
  PortFormPaint(doc,origin,TRUE);
  unlock=DocLock(doc);
"""
            + s[
                s.index("  if (res) {", s.index("  res=View;")) : s.index(
                    "  Fs->border_doc =old_border_doc;"
                )
            ]
            .replace(
                "doc_e->type_u8==DOCT_CHECK_BOX)",
                "doc_e->type_u8==DOCT_CHECK_BOX || doc_e->type_u8==DOCT_LST)",
            )
            .replace(
                "DocDataScan(doc,doc_e);",
                "{PortFormScan(doc,doc_e);DocDataScan(doc,doc_e);}",
            )
            + "  Fs->text_attr=old_attr;\n"
            + "  if(bdoc){\n    Fs->border_doc=old_border_doc;\n"
            + s[s.index("  if (Fs->title_src!=TTS_LOCKED_CONST)",s.index("  Fs->text_attr  =old_attr;")) :
                s.index("  if (dof_flags&DOF_SIZE_MIN) {")]
            + "  }\n  return res;\n}"
        )
    if f.path == "Adam/DolDoc/DocForm.HC" and f.name == "DocMenu":
        start = s.index("      if (DocEd(m,dof_flags)) {")
        body = s[start : s.index("    }\n  } catch {")]
        body = body.replace("goto dm_restart;", "continue;")
        return (
            """{
  CDocEntry *doc_e;
  I64 old_border_src=Fs->border_src,res=DOCM_CANCEL,has_action;
  if(!m)return res;
  if(m->desc=='PersMenu' && macro_editor_doc && !(m->flags&DOCF_FORM)){
    DocRecalc(m);
    m->cur_entry=m->head.next;
    m->flags|=DOCF_FORM;
    DocFormFwd(m);
    m->flags&=~DOCF_FORM;
    return DocEd(m,dof_flags|DOF_DONT_HOME);
  }
  m->desc='Menu';
  m->flags|=DOCF_FORM;
  Fs->border_src=BDS_CONST;
  while(TRUE){
"""
            + body
            + """
    break;
  }
  Fs->border_src=old_border_src;
  return res;
}"""
        )
    if f.path == "Adam/DolDoc/DocForm.HC" and f.name == "PopUpForm":
        return "{return DocForm(_d,class_name,dof_flags,header,footer);}"
    if f.path == "Adam/DolDoc/DocForm.HC" and f.name == "PopUpMenu":
        return s[: s.index("  return PopUpPrint")] + "  return DocMenu(doc,dof_flags);}"
    if f.path == "Adam/ADbg.HC" and f.name in ("ClassRep","ClassRepD"):
        # ClassRep2 is inlined for both public calls because its eight
        # parameters exceed the current Wasm service ABI. Do not re-interpret
        # nested classes or functions as scalars.
        src = Path("T/Adam/ADbg.HC").read_text("latin1")
        body = src[src.index("  unlock=DocLock(doc);") : src.index("    stars=tmpc2")]
        body = body.replace("ptr=_d(U8 *)+ml->offset;", "ptr=_d+ml->offset;")
        scalar = src[
            src.index('      DocPrint(doc,"$$GREEN$$') : src.index("      if (stars==1")
        ]
        cases = src[
            src.index("switch (tmpc2->raw_type)") : src.index(
                "if (dynamic)\n\t    DocDataFmt(doc,doc_e);"
            )
        ]
        dynamic=f.name=="ClassRepD"
        if dynamic:
            # Use the original live data elements on scalar fields. The
            # page owns the document. A failed widget must not supply a
            # destination pointer or prevent the next field being printed.
            cases,count=re.subn(r"if \(dynamic\) \{(.*?)\} else\s*DocPrint\([^;]*;",r"\1",cases,flags=re.S)
            assert count==9,count
            cases=re.sub(r"doc_e->data=ptr\((\w+) \*\)\+\+;",
                         r"if(doc_e){doc_e->data=ptr;DocDataFmt(doc,doc_e);}ptr+=sizeof(\1);",cases)
        else:
            cases = re.sub(r"if \(dynamic\) \{.*?\} else\s*", "", cases, flags=re.S)
            cases = re.sub(
                r"\*ptr\((\w+) \*\)\+\+\);", r"*ptr(\1 *));ptr+=sizeof(\1);", cases
            )
        assert "dynamic" not in cases and "++);" not in cases
        return (
            """{
  I64 i,j;
  U8 *ptr;
  CMemberLst *ml;
  Bool unlock;
  CHashClass *tmpc,*tmpc2;
  CDoc *doc=DocPut;
  CDocEntry *doc_e;
  if(fun || max_depth<=0 || !(tmpc=PortFormClass(_d,class_name,TRUE)))throw('ClassRep');
"""
            + body
            + scalar
            + r"""
      j=MinI64(ml->dim.total_cnt,32);
      if(tmpc2->type==HTT_CLASS) {
        if(max_depth>1) {
          DocPrint(doc,"\n$$ID,2$$");
          for(i=0;i<j;i++){
            """ + f.name + r"""(ptr,tmpc2->str,max_depth-1,FALSE,offset);
            ptr+=tmpc2->size;
          }
          DocPrint(doc,"$$ID,-2$$");
        }else DocPrint(doc,"<%s>",tmpc2->str);
      }else if(tmpc2->ptr_stars_cnt){
        for(i=0;i<j;i++){
          if(i)DocPrint(doc," ");
          DocPrint(doc,"%016X",*ptr(U64 *));
          ptr+=sizeof(U64);
        }
        if(j<ml->dim.total_cnt)DocPrint(doc,"...");
      }else {
        for(i=0;i<j;i++){
"""
            + cases
            + r"""
        }
        if(j<ml->dim.total_cnt)DocPrint(doc,"...");
      }
      DocPrint(doc,"\n");
      ml=ml->next;
    }
    if(unlock)DocUnlock(doc);
    Free(tmpc);
    DocPrint(doc,"\n");
    DocRecalc(doc);
}"""
        )
    return s
