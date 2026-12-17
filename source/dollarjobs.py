"""V5.03 DolDoc command and clipboard adaptations for guest documents."""

from pathlib import Path
import re


def adapt(f, s):
    s = editing(f, s)
    if f.name in ("ClipCut", "ClipCopy"):
        s = s.replace(
            "  CDoc *doc2=sys_clip_doc;",
            "  CDoc *doc2=sys_clip_doc;if(!doc||!doc2||doc==doc2)return;",
        )
        s = s.replace(
            "QueIns(doc_ne,doc2->head.last);",
            "if(!doc_ne){doc_e->type|=DOCET_SEL;break;}QueIns(doc_ne,doc2->head.last);",
        )
    if f.name == "DocFlagsToggle":
        # The text loader cannot reconstruct bins in plain mode. Refuse
        # this conversion before freeing the original document.
        s = s.replace(
            "  Bool\tunlock=DocLock(doc);",
            """  if(doc->bin_head.next!=&doc->bin_head && tog_flags&(DOCF_PLAIN_TEXT|DOCF_PLAIN_TEXT_TABS))throw('BinText');
  I64 before=doc->flags;
  Bool unlock=DocLock(doc);""",
        )
        s = s.replace(
            "  st=DocSave(doc,&size);",
            """  st=DocSave(doc,&size);
  if(!st){doc->flags=before;if(unlock)DocUnlock(doc);return;}""",
        )
    if f.name == "DocEntryToggle":
        s = s.replace(
            "  Bool unlock=DocLock(doc),old_color_names;",
            """  if(doc->cur_entry!=doc && doc->cur_entry->de_flags&DOCEF_HAS_BIN)throw('BinText');
  Bool unlock=DocLock(doc),old_color_names;""",
        )
        s = s.replace(
            'DocPrint(doc,"$$$$%$$Q$$$$",st);',
            'DocPrint(doc,"$$$$%$$Q$$$$",st);Free(st);',
        )
    if f.name == "PrsDollarCmd":
        s = s.replace("#assert DOCT_ERROR==DOCT_TYPES_NUM-1", "")
        s = s.replace(
            "  CHashTable *old_hash_table_lst=",
            "  if(!cc)return NULL;CHashTable *old_hash_table_lst=",
        )
    if f.name == "DocPrintPartial":
        s = s.replace("  ptr=buf;", "  if(!buf)return;ptr=buf;")
    if f.name == "DocInit":
        # boot-time lists already live in the Adam hash table
        s = (
            s[: s.index("  DefineLstLoad(")]
            + "  if(doldoc.hash)return;\n"
            + s[s.index("  doldoc.hash=") :]
        )
        s = s.replace("sizeof(doldoc.dft_de_flags)", "8*DOCT_TYPES_NUM").replace(
            "sizeof(doldoc.dft_type_flags)", "4*DOCT_TYPES_NUM"
        )
    if f.name == "DocEntryNewBase":
        s = s.replace("type.u8[0]", "type&255").replace(
            "sizeof(CDocEntryBase)", "sizeof(CDocEntry)"
        )
    if f.name == "Doc2PlainText":
        s = s.replace("doc_e->type.u16[1]&0x1F", "(doc_e->type>>16)&0x1F")

    return s


def binary_copy(source):
    """Lower the ISO DocEntryCopy binary branch for the packed 64-bit ABI."""
    a = source.index("  if (doc_e->de_flags & DOCEF_HAS_BIN) {")
    b = source.index("  if (doc_e->de_flags & DOCEF_REMALLOC_DATA)", a)
    block = source[a:b]
    block = block.replace(
        "tmpb=MAllocIdent(doc_e->bin_data,task);",
        """GDocBin *tmpb=(GDocBin*)dgClone(doc_e->bin_data,task);
    if(!tmpb)goto no_copy;""",
    )
    block = block.replace(
        "tmpb->data=MAllocIdent(doc_e->bin_data->data,task);",
        """tmpb->data=(U32)dgClone(GB(doc_e->bin_data)->data,task);
    if(!tmpb->data){Free((U8*)tmpb);goto no_copy;}
    tmpb->use_cnt=1;
    tmpb->tmp_use_cnt=0;""",
    )
    block = block.replace("doc_ne->bin_data=tmpb;", "doc_ne->bin_data=(U32)tmpb;")
    block = block.replace("*doc_e->tag", "*literal(doc_e->tag)")
    block = block.replace(
        "tmpb->tag=StrNew(doc_e->tag,task);",
        "tmpb->tag=(U32)StrNew(GP(doc_e->tag),task);",
    )
    block = block.replace(
        "tmpb->tag=NULL;",
        """tmpb->tag=0;
    if(doc_e->de_flags&DOCEF_TAG && doc_e->tag && *literal(doc_e->tag) && !tmpb->tag){
      doc->cur_bin_num--;
      dgFree(tmpb->data);
      Free((U8*)tmpb);
      goto no_copy;
    }""",
    )
    block = block.replace(
        "QueIns(tmpb,doc->bin_head.last);",
        """tmpb->last=doc->bin_head.last;
    tmpb->next=(U32)&doc->bin_head;
    GB(tmpb->last)->next=(U32)tmpb;
    doc->bin_head.last=(U32)tmpb;""",
    )
    # Detect a failed component allocation only after all source pointers
    # have been replaced so GDocEntryDel can safely reclaim the clone.
    checks = re.findall(
        r"if \(doc_e->de_flags & (DOCEF_\w+)\)\s+doc_ne->(\w+)=MAllocIdent", source
    )
    assert len(checks) == 8
    guards = "".join(
        f"  if((doc_e->de_flags&{flag})&&doc_e->{field}&&!doc_ne->{field})goto no_copy;\n"
        for flag, field in checks
    )
    return guards + block


def editing(f, s):
    if f.name == "DocFileEd":
        # No address of an incoming WebAssembly parameter is available.
        # Preserve the three ISO bit tests on their values instead.
        for flag in ("BAIL", "COLLAPSE", "UNCOLLAPSE"):
            s = s.replace(
                f"Bt(&edf_dof_flags,EDf_{flag})", f"(edf_dof_flags&EDF_{flag})"
            )
        s = s.replace("  try {", "  if(!filename||!_num)return FALSE;try {")
        s = s.replace("doc->desc='Edit';", "if(doc)doc->desc='Edit';")
        # AI/AA/AF/AL store a numeric CDoc address. Have the checked
        # DocSize service validate the allocation and queue before the
        # source reads the signature or hands the document to the editor.
        s = s.replace(
            "doc=Str2I64(filename);",
            "doc=Str2I64(filename);if(doc==macro_editor_doc || !DocSize(doc))return FALSE;",
        )
        s = s.replace(
            "DocWrite(doc);\n\t    if (edf_dof_flags&EDF_WAS_WRITE)\n\t      res=TRUE;",
            "if (DocWrite(doc)){if (edf_dof_flags&EDF_WAS_WRITE)res=TRUE;}else res=FALSE;",
        )
        # Esc accepts edits. Do not execute a macro or follow a link when
        # the caret happens to land on an active DolDoc entry.
        s = s.replace(
            "if (doc_e!=doc)\n\t    DocEntryRun(doc,doc_e,TRUE);",
            "if(doc_e!=doc && doc->flags&DOCF_FORM)DocEntryRun(doc,doc_e,TRUE);",
        )
    if f.name == "DocEd":
        # Move the interactive cases to the modal DocEd key loop. This
        # keeps ordinary noninteractive DocPutKey calls synchronous.
        keys = Path("T/Adam/DolDoc/DocPutKey.HC").read_text("latin1")
        cases = ""
        for key in "ABCKOPSTUVWXY":
            a = keys.index("case CH_CTRL" + key + ":")
            b = keys.index("case CH_CTRL" + chr(ord(key) + 1) + ":", a)
            cases += keys[a:b]
        # Control-I shares its character with Tab. Keep the physical
        # scan-code check that distinguishes an indent from a tab.
        a = keys.index("case CH_CTRLI:")
        cases += keys[a:keys.index("case '\\n':", a)]
        # DocPutKey's Ctrl-D opens the same mounted FileMgr as the
        # prompt. A nested Ed can open another manager, so preserve the
        # stack reserve used for editor links and restore the lock state.
        a = keys.index("case CH_CTRLD:")
        chooser = keys[a:keys.index("case CH_CTRLF:", a)]
        cases += chooser.replace("DocUnlock(doc);", """
          if(PortStackFree(Fs)<0x20000){
            PopUpOk("Close a document before opening another file manager.");
            break;
          }
          PortFormPaint(doc,origin,TRUE);
          Bool fm_lock=DocUnlock(doc);
        """).replace("DocLock(doc);", "if(fm_lock)DocLock(doc);")
        a = keys.index("case CH_CTRLZ:")
        cases += keys[a:keys.index("case '0'...", a)]
        # Reuse the ISO sprite resource case. The outer document is
        # normally unlocked while this modal editor is accepting input.
        a = keys.index("case CH_CTRLR:")
        sprite = keys[a:keys.index("case CH_CTRLS:", a)]
        sprite = sprite.replace("DocUnlock(doc);",
                                "PortFormPaint(doc,origin,TRUE);Bool relock=DocUnlock(doc);")
        sprite = sprite.replace("doc_ce->type_u8==DOCT_SPRITE",
                                "doc_e!=doc && doc_e->type_u8==DOCT_SPRITE && doc_e->bin_data")
        cases += sprite.replace("DocLock(doc);", "if(relock)DocLock(doc);")
        a = keys.index("case CH_CTRLG:")
        cases += keys[a:keys.index("case CH_BACKSPACE:", a)]
        import docwidgets
        s=s.replace("    if(doc_e==doc)continue;", """
    if((doc->flags&DOCF_FORM) && doc_e!=doc && doc_e->type_u8==DOCT_DATA &&
        doc_e->raw_type==RT_PTR && !ch && !(sc&(SCF_CTRL|SCF_ALT|SCF_KEY_DESC)) && (sc&255)==SC_F4){
""" + docwidgets.chooser(keys,True) + """
      continue;
    }
    if(doc_e==doc)continue;""")
        # DocPutKey's code tools run in the interactive editor. Close its
        # viewport before the modal menu takes over keyboard input.
        a = keys.index("case CH_CTRLL:")
        cases += keys[a:keys.index("case CH_CTRLM:", a)].replace(
            "DocUnlock(doc);", "PortFormPaint(doc,origin,TRUE);"
        ).replace("DocLock(doc);", "")
        # Ctrl-Shift-F searches files, outside the modal editor.
        cases += "case CH_CTRLF: if(!(sc&SCF_SHIFT))EdFindReplace(doc); break;"
        a = keys.index("doc->find_replace->scan_fwd=!(sc&SCF_SHIFT);")
        find_next = keys[a:keys.index("EdFindNext(doc);", a) + len("EdFindNext(doc);")]
        a = keys.index("case '[':")
        cases += keys[a:keys.index("      }\n  }", a)]
        cases = re.sub(
            r"if \(sc&SCF_KEY_DESC\)\s+KeyDescSet\([^;]*;\s+else\s+", "", cases
        )
        cursor = keys[keys.index("case SC_CURSOR_DOWN:"):keys.index("case SC_DELETE:")]
        cursor = re.sub(
            r"if \(sc&SCF_KEY_DESC\) \{.*?\}\s*else\s+", "", cursor, flags=re.S
        ).replace("doc_ce", "doc_e")
        assert "KeyDescSet" not in cases + cursor
        # The F6 and F7 commands borrow the editor's modal viewport.
        # Its key loop holds no DocLock while a drawing task owns input.
        song=keys[keys.index("case SC_F6:"):keys.index("case SC_F7:")]
        song=song[song.index("if (sc&SCF_SHIFT)",song.index("} else {")):song.index("GodSong;")+len("GodSong;")]
        song=song.replace("DocUnlock(doc);","").replace("DocLock(doc);","")
        start=keys.index("FifoU8Flush(god.fifo);",keys.index("case SC_F7:"))
        finish=keys.index("GodWord;",start)+len("GodWord;")
        cursor += """
          case SC_F6:
            if(!(sc&SCF_CTRL) && !(doc->flags&DOCF_IN_DOLLAR)){
              PortFormPaint(doc,origin,TRUE);
              """+song+"""
            }
            break;
          case SC_F7:
            if(!(sc&SCF_CTRL) && !(doc->flags&DOCF_IN_DOLLAR)){
              PortFormPaint(doc,origin,TRUE);
              """+keys[start:finish]+"""
            }
            break;
        """
        # Same lock, layout and modal loop as form controls, now also
        # dispatch document keys and ISO selection-aware cursor movement.
        s = s.replace(
            "if(!doc || !(doc->flags&DOCF_FORM))throw('FormOnly');",
            "U8 *st,*st2; CDoc *m; Bool linked_run; if(!doc)return FALSE;",
        )
        # Keep the Help, About and both Personal shortcuts inside
        # the editor's modal stack. Leave room to draw and unwind even
        # when a nested document calls the same command again.
        notes = keys[keys.index("case CH_CTRLM:"):keys.index("case CH_CTRLO:")]
        menu = notes[notes.index("m=DocRead("):notes.index("DocDel(m);")+len("DocDel(m);")]
        menu = menu.replace("DocMenu(m);", "if(m){m->desc='PersMenu';DocMenu(m);}")
        notes = notes[notes.index("Ed("):notes.index(";", notes.index("Ed("))+1]
        f1 = keys[keys.index("case SC_F1:"):keys.index("case SC_F2:")]
        help_body = f1[f1.index("if (sc&SCF_SHIFT)", f1.index("} else {")):f1.rindex("}")]
        # F5 on a link follows DocEntryLink and DocLinkFile. Only a run
        # of the open source itself may write that file. Queuing allows
        # an interactive included program to own the original keyboard.
        f5 = keys[keys.index("case SC_F5:"):keys.index("case SC_F6:")]
        path = f5[f5.index("st=StrNew(doc->filename.name);"):].split(";", 1)[0]
        start = f5.index("if (st2=DocEntryLink")
        target = f5[start:f5.index("} else {", start) + 1].replace("doc_ce", "doc_e")
        project = f5[f5.index("if (st2=DirFile"):f5.index("if (st) {")]
        project = project.replace("FileFind(st2)", "FileFind(st2,,FUF_JUST_FILES|FUF_Z_OR_NOT_Z)")
        s=s.replace("    if(ch==CH_SHIFT_ESC)break;",r"""
    if(!(doc->flags&DOCF_FORM) && !(sc&(SCF_ALT|SCF_KEY_DESC)) &&
       ((!ch && (sc&255)==SC_F1 && !(sc&SCF_CTRL)) ||
        (ch==CH_CTRLM && sc&SCF_CTRL && (sc&SCF_SHIFT || doc->desc!='PersMenu')))){
      group=0;
      if(PortStackFree(Fs)<0x20000){
        PopUpOk("Too many nested links. Close a document before following another.");
        continue;
      }
      PortFormPaint(doc,origin,TRUE);
      if(ch==CH_CTRLM){
        if(sc&SCF_SHIFT)""" + notes + r"""
        else {""" + menu + r"""}
      }else """ + help_body.strip() + r"""
      continue;
    }
    if(!ch && (sc&255)==SC_F5 && !(sc&(SCF_ALT|SCF_CTRL|SCF_KEY_DESC)) &&
       !(doc->flags&(DOCF_FORM|DOCF_IN_DOLLAR))){
      group=0;
      linked_run=doc_e!=doc && (doc_e->de_flags&DOCEF_LINK)!=0;
      if(linked_run){
        st=NULL;
        """ + target + r"""
        if(st && IsDir(st)){
          """ + project.strip() + r"""
        }
      }else if(doc->desc=='Edit'){
        """ + path + r""";
      }else continue;
      if(!st)continue;
      n=StrLen(st);
      if(!StrFirstOcc(st,"$$\"\\,") &&
         (n>3 && !StrICmp(st+n-3,".HC") || n>5 && !StrICmp(st+n-5,".HC.Z"))){
        if(!linked_run && (doc->undo_cnt || doc->flags&DOCF_UNDO_DIRTY) && !DocWrite(doc)){
          Free(st);
          PopUpOk("Save failed. Source remains open.");
          continue;
        }
        if(FileFind(st,,FUF_JUST_FILES|FUF_Z_OR_NOT_Z)){
          if(sc&SCF_SHIFT){
            AdamFile(st,FALSE);
            Free(st);
            continue;
          }
          // Browser extension to Ed's flags, run a file in a child
          // terminal and defer the editor's return until the child exits.
          if(!linked_run && dof_flags&0x1000) {
            if(!PortRunInChild(st)){
              Free(st);
              PopUpOk("No free task for F5.");
              continue;
            }
          } else InStr("#include \"%Q\";",st);
          if(linked_run){
            Free(st);
            PopUpOk("F5 queued. Close the editors to run the linked source.");
            continue;
          }
          InStr("Ed(\"FL:%Q,%d\");",st,doc->y+1);
          Free(st);
          if(outer_editor && !PortModalRun(2))PopUpOk("F5 queued. Close the parent editors to run the source.");
          break;
        }
      }
      Free(st);
      continue;
    }
    if(ch==CH_SHIFT_ESC)break;""")
        # Browsers may intercept Ctrl-L (location) and Ctrl-T (new
        # tab). Offer two otherwise unused editor keys before the normal
        # key handlers and undo grouping. The actual ISO cases still run.
        s=s.replace("    doc_e=doc->cur_entry;", """
    doc_e=doc->cur_entry;
    if(!(doc->flags&DOCF_FORM)){
      if(!ch && !(sc&(SCF_CTRL|SCF_ALT|SCF_KEY_DESC))){
        if((sc&255)==SC_F8){ch=CH_CTRLL;sc|=SCF_CTRL;}
        if((sc&255)==SC_F9){ch=CH_CTRLT;sc|=SCF_CTRL;}
      }
      if(ch==CH_CTRLT && sc&SCF_CTRL && !(sc&(SCF_ALT|SCF_KEY_DESC)) &&
          doc->bin_head.next!=&doc->bin_head){
        PopUpOk("Plain text conversion of embedded binary data is unavailable.");
        continue;
      }
    }""",1)
        # DocGetKey in the full editor clears a line filter before it
        # lets either escape key leave the surrounding editing session.
        s = s.replace(
            "    if(ch==CH_SHIFT_ESC)break;",
            """    if((ch==CH_ESC || ch==CH_SHIFT_ESC) && doc->find_replace->filter_lines){
      EdUndoFilter(doc);
      DocRecalc(doc);
      continue;
    }
    if(ch==CH_SHIFT_ESC)break;""",
        )
        s = s.replace(
            "    if(doc_e==doc)continue;",
            """    if(!(doc->flags&DOCF_FORM)){
      if(!ch && !(sc&(SCF_ALT|SCF_KEY_DESC))){
        switch(sc&255){"""
            + cursor
            + "case SC_F4: if(!(sc&SCF_CTRL)){"
            + docwidgets.chooser(keys,False)
            + "}break;"
            + """case SC_F3:
                if(!(sc&SCF_CTRL)){"""
            + find_next
            + """}
                break;
              default: DocPutKey(doc,ch,sc); break;
        }
      }
      else if(sc&SCF_CTRL && !(sc&(SCF_ALT|SCF_KEY_DESC))){
        switch(ch){"""
            + cases
            + """}
      }
      else DocPutKey(doc,ch,sc);
      DocRecalc(doc);
      continue;
    }
    if(doc_e==doc)continue;""",
        )
        s = s.replace("  if (res) {", "  if (res && doc->flags&DOCF_FORM) {")
    return s
