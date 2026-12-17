"""Adapt the V5.03 macro popup to the foreground editor's modal input loop."""

import re
from pathlib import Path

# LEN in the source popup is an expression. Resolve it against the same
# release's string buffer size so that the terminator stays inside it.
STR_LEN = int(
    re.search(
        r"(?m)^#define STR_LEN (\d+)", Path("T/Kernel/KernelA.HH").read_text("latin1")
    )[1]
)


def adapt(f, s):
    if f.name == "EdLeftClickLink":
        # A popup borrows the same task's viewport and continuation, just
        # like a normal editor link. DocEntryLink owns the target copy.
        return (s[:s.index("    if (doc_e->de_flags & DOCEF_POPUP)")]
                + "    " + s[s.index("res=Ed(st);"):])
    if f.name == "DocEd":
        keys = Path("T/Adam/DolDoc/DocPutKey.HC").read_text("latin1")
        a = keys.index("SysMacroStripKey(&sys_macro_head,ch,sc);")
        strip = keys[a : keys.index("PlaySysMacro;", a)]
        # Recover the activation branch of EdCharIns here, in the loop
        # that owns this editor. A literal space or newline queued by In
        # carries no physical scan code and must not retrigger the label.
        # MA defaults include +X. The desktop normally sends Esc, leaves
        # the focus loop, then runs the action with exited=TRUE. This
        # modal editor delivers that phase directly to its own key queue.
        char = Path("T/Adam/DolDoc/DocChar.HC").read_text("latin1")
        start = char.index("  if ((ch==CH_SPACE",char.index("    ic_cont:"))
        trigger = char[start:char.index("    DocLock(doc);",start)]
        condition = trigger[:trigger.index("doc_ce->de_flags")]
        activate = trigger[trigger.index("    doc->cmd_U8=ch;"):].replace("doc_ce","doc_e")
        # Keep non-exiting actions in the normal undo and layout pass.
        # DocEntryRun toggles the bit. DocRecalc marks the subtree up to
        # the matching ID entry. No callback addresses are taken from disk.
        toggle = condition + """doc_e!=doc && (sc&255) &&
        !(doc->flags&DOCF_IN_DOLLAR) &&
        (doc_e->type_u8==DOCT_TREE || doc_e->type_u8==DOCT_CHECK_BOX) &&
        doc_e->de_flags&DOCEF_CHECK_COLLAPSABLE &&
        !(doc_e->de_flags&(DOCEF_LEFT_MACRO|DOCEF_RIGHT_MACRO|DOCEF_LEFT_CB|DOCEF_RIGHT_CB|
           DOCEF_LEFT_EXP|DOCEF_RIGHT_EXP|DOCEF_ESC|DOCEF_QUIT|DOCEF_LINK))){
""" + activate
        trigger = condition + r"""doc_e!=doc && (sc&255) &&
        !(doc->flags&DOCF_IN_DOLLAR) && doc_e->type_u8==DOCT_MACRO &&
        !(doc_e->de_flags&DOCEF_POPUP) &&
        ((ch==CH_SPACE && doc_e->left_macro) || (ch=='\n' && doc_e->right_macro))) {
""" + activate.replace("doc_e,FALSE","doc_e,TRUE")
        s = s.replace("      else DocPutKey(doc,ch,sc);",
                      "      else " + toggle + "    DocUnlock(doc);\n  }else "
                      + trigger + "    DocUnlock(doc);\n  }else DocPutKey(doc,ch,sc);")
        # The synchronous DocEntryRun callback table cannot suspend. Call
        # the ISO left-link handler directly from its owning editor before
        # Space can be recorded as an edit or discard the parent's redo.
        # Border tags invoke callbacks through DocRecalc. Leave 128 KiB
        # of the 257 task frames free so the new link can lay out its
        # border within the 128-deep indirect call limit.
        anchor = "    if(!ch && (sc&255)==SC_F5"
        s = s.replace(anchor, """    if(ch==CH_SPACE && (sc&255) && !(sc&(SCF_CTRL|SCF_SHIFT|SCF_ALT|SCF_KEY_DESC)) &&
       !(doc->flags&(DOCF_FORM|DOCF_IN_DOLLAR)) && doc_e!=doc && doc_e->de_flags&DOCEF_LINK){
      group=0;
      if(PortStackFree(Fs)<0x20000){
        PopUpOk("Too many nested links. Close a document before following another.");
        continue;
      }
      PortFormPaint(doc,origin,TRUE);
      DocLock(doc);
      EdLeftClickLink(doc,doc_e);
      DocUnlock(doc);
      if(PortModalRun(3))break;
      DocRecalc(doc);
      continue;
    }
""" + anchor)
        # DocEntryRun's +PU branches copy the selected LM/RM before
        # PopUp. Ask in the modal loop, where the caller's draft, undo
        # queue and viewport survive cancellation. The terminal scheduler
        # dispatches the copied HolyC after the editors yield the prompt.
        run = Path("T/Adam/DolDoc/DocRun.HC").read_text("latin1")
        copies = re.findall(r"st=StrNew\(doc_e->(?:left|right)_macro\);",run)
        assert len(copies)==2
        s = s.replace(anchor,r"""    if((sc&255) && !(sc&(SCF_CTRL|SCF_ALT|SCF_SHIFT|SCF_KEY_DESC)) &&
       !(doc->flags&(DOCF_FORM|DOCF_IN_DOLLAR)) && doc_e!=doc &&
       (doc_e->type_u8==DOCT_MACRO || doc_e->type_u8==DOCT_SPRITE || doc_e->type_u8==DOCT_BTTN) &&
       (doc_e->de_flags&DOCEF_POPUP || doc->desc=='PersMenu') &&
       ((ch==CH_SPACE && doc_e->left_macro) || (ch=='\n' && doc_e->right_macro))){
      group=0;
      if(PortStackFree(Fs)<0x20000){
        PopUpOk("Close a document before launching another program.");
        continue;
      }
      PortFormPaint(doc,origin,TRUE);
      if(ch==CH_SPACE)""" + copies[0] + "else " + copies[1] + r"""
      st2=MStrPrint("Run after closing the editors?\n%Q\n",st);
      Free(st);
      if(PopUp2("CANCEL",0,"RUN",1,st2)==1){
        doc->cmd_U8=ch;
        if(!PortMenuRun(doc,doc_e))
          PopUpOk("Cannot queue this popup command.");
        doc->cmd_U8=CH_SPACE;
      }
      Free(st2);
      continue;
    }
""" + anchor)
        # A personal menu retains its pictures and links. Apply the
        # original form traversal only while changing the selected row.
        # It has no editable fields and never writes the source document.
        end = "    if(ch==CH_SHIFT_ESC)break;"
        s = s.replace(end,r"""    if(doc->desc=='PersMenu'){
      if(ch==CH_ESC || ch==CH_SHIFT_ESC)break;
      if(doc_e!=doc && ch==CH_SPACE && doc_e->type_u8==DOCT_TREE &&
         doc_e->de_flags&DOCEF_CHECK_COLLAPSABLE){
        doc_e->de_flags^=DOCEF_CHECKED_COLLAPSED;
      }else if(ch=='\t' || !ch && ((sc&255)==SC_CURSOR_DOWN || (sc&255)==SC_CURSOR_UP)){
        doc->flags|=DOCF_FORM;
        if((sc&255)==SC_CURSOR_UP || sc&SCF_SHIFT){
          doc->cur_entry=doc_e->last;
          DocFormBwd(doc);
        }else{
          doc->cur_entry=doc_e->next;
          DocFormFwd(doc);
        }
        doc->flags&=~DOCF_FORM;
      }
      DocRecalc(doc);
      continue;
    }
""" + end)
        # There is one modal service loop. While it owns keyboard input
        # this editor is also the owner of all messages the macro emits.
        s = s.replace(
            "  origin=PortFormPaint(doc,-1);",
            """  origin=PortFormPaint(doc,-1);
  if(!(doc->flags&DOCF_FORM))macro_editor_doc=doc;""",
        )
        s = s.replace(
            "case SC_F3:",
            """case SC_F2:
            PortFormPaint(doc,origin,TRUE);
            """
            + strip
            + """
            if(sc&SCF_SHIFT)PlaySysMacro;
            else EdMacroUtil;
            break;
          case SC_F3:""",
        )
        s = s.replace(
            "  PortFormPaint(doc,origin,TRUE);\n  unlock=DocLock(doc);",
            """  if(macro_editor_doc==doc){
    if(Bt(&sys_semas[SEMA_RECORD_MACRO],0)){
      SysMacroStripKey(&sys_macro_head,ch,sc);
      LBtr(&sys_semas[SEMA_RECORD_MACRO],0);
    }
    macro_editor_doc=NULL;
  }
  PortFormPaint(doc,origin,TRUE);
  unlock=DocLock(doc);""",
        )
        # DocEd owns the modal viewport while the normal terminal is
        # suspended. Run the same score setup as DocRecalc and start
        # the same looping CurSongTask as WinMgr. Retain a private
        # copy across GetKey since an edit can delete the source entry.
        recalc = Path("T/Adam/DolDoc/DocRecalc.HC").read_text("latin1")
        wm = Path("T/Adam/WinMgr.HC").read_text("latin1")
        a = recalc.index("MusicSettingsRst;", recalc.index("case DOCT_SONG:"))
        setup = recalc[a:recalc.index(";", a + len("MusicSettingsRst;")) + 1]
        setup = setup.replace("doc_e->aux_str", "page_song")
        a = wm.index("music.cur_song_task=Spawn(&CurSongTask")
        spawn = wm[a:wm.index(";", a) + 1]
        # Task slots can be reused. Never stop a different worker, or
        # take ownership if another task was already playing music.
        stop = """
      if(song_task && TaskValidate(song_task) && song_task->task_num==song_serial)
        Kill(song_task);
      if(music.cur_song_task==song_task)music.cur_song_task=NULL;
      if(music.cur_song==editor_song)music.cur_song=NULL;
      Free(editor_song);
      editor_song=NULL;
      song_task=NULL;
"""
        s = s.replace("  origin=PortFormPaint(doc,-1);", """  U8 *page_song,*editor_song=NULL;
  CTask *song_task=NULL;
  I64 song_serial;
  origin=PortFormPaint(doc,-1);""")
        # Yield a playing page to nested Help, menu, file and link
        # views. The ordinary repaint starts its score on return.
        paint = "    PortFormPaint(doc,origin);\n    ch=GetKey(&sc,FALSE);"
        assert s.count(paint) == 1
        s = s.replace(paint, """
    page_song=PortFormPaint(doc,origin);
    if(editor_song && (!page_song || StrCmp(page_song,editor_song))){
""" + stop + """
    }
    if(page_song && !editor_song && !music.cur_song && !music.cur_song_task){
      """ + setup + """
      editor_song=music.cur_song;
      if(editor_song){
        """ + spawn + """
        song_task=music.cur_song_task;
        if(song_task)song_serial=song_task->task_num;
        else {Free(editor_song);editor_song=NULL;music.cur_song=NULL;}
      }
    }
    ch=GetKey(&sc,FALSE);
    if(editor_song && ((sc&255)==SC_F1 || (sc&255)==SC_F2 ||
        (sc&255)==SC_F6 || (sc&255)==SC_F8 || sc&SCF_CTRL && (ch==CH_CTRLD || ch==CH_CTRLM) ||
        (ch==CH_SPACE || ch=='\\n') && doc->cur_entry!=doc &&
        doc->cur_entry->de_flags&(DOCEF_LINK|DOCEF_POPUP))){
""" + stop + """
    }""")
        s = s.replace("  if(macro_editor_doc==doc){",
                      "  if(editor_song){" + stop + "  }\n  if(macro_editor_doc==doc){")
        # Shift-F2 while the macro popup itself is active selects PLAY
        # instead of recursively opening a second popup.
        s = s.replace(
            "    if(doc_e==doc)continue;",
            """    if(sys_macro_task==Fs && !ch && sc&SCF_SHIFT && (sc&255)==SC_F2){
      doc_e=doc->head.next;
      while(doc_e!=doc && !(doc_e->type_u8==DOCT_BTTN &&
            doc_e->de_flags&DOCEF_LEFT_EXP && doc_e->left_exp==SM_PLAY))
        doc_e=doc_e->next;
      if(doc_e!=doc){doc->cur_entry=doc_e;ch=CH_SPACE;}
    }
    if(doc_e==doc)continue;""",
        )
        return s
    if f.path != "Adam/DolDoc/DocMacro.HC":
        return s
    if f.name == "SysMacro2Str":
        # The next entry tests the type of its predecessor. Freeing the
        # previous node inside the traversal invalidates that read.
        s = s.replace("    Free(tmpmt);", "")
        return s.replace("  *ptr=0;", "  QueDel(&head);\n  *ptr=0;")
    if f.name == "PlaySysMacro":
        # The prompt's InStr queue is consumed after a command returns.
        # While DocEd owns input, run the same generated HolyC through a
        # nested input filter and queue its events before the next GetKey.
        s = s.replace(
            "  if (TaskValidate(task)) {",
            """  LBtr(&sys_semas[SEMA_RECORD_MACRO],0);
  if(n<1)return;
  macro_limit=FALSE;
  if(n>4096 || QueCnt(&sys_macro_head)>4096/n){macro_limit=TRUE;return;}
  if (TaskValidate(task)) {""",
        )
        return s.replace(
            'InStr("%s",m);',
            """{
        if(macro_editor_doc)PortMacroRun(macro_editor_doc,m);
        else InStr("%s",m);
      }""",
        )
    if f.name == "EdInsCapturedMacro":
        # The active editor uses its own document rather than the prompt's
        # put_doc. Insert the source's MA+LIS with both name and LM quoted.
        s = s.replace(
            "  U8 *st=", "  CDoc *d=macro_editor_doc;if(!d)d=DocPut;\n  U8 *st="
        )
        return s.replace("XTalk(sys_focus_task,", "DocPrint(d,").replace("%s", "%$$Q")
    if f.name == "PopUpMacroMenu":
        # Reuse original form fields, buttons and action constants. A
        # modal DocMenu call substitutes for the popup task and result job.
        s = s.replace("LEN=STR_LEN-1", f"LEN={STR_LEN-1}")
        return s[: s.index("  StrPrint(buf,")] + """  sys_macro_task=Fs;
  res=DocMenu(doc);
  sys_macro_task=NULL;
""" + s[s.index("  DocDel(doc);") :]
    if f.name == "MacroTask":
        # Return the editing task to its document after one menu action.
        # Keep the repeat count and name while the user edits the file.
        s = s.replace('  StrCpy(captured_macro_name,"Click Here");', "")
        s = s.replace("  sys_macro_repeat_n=1;", "")
        s = s.replace("    WinRefocus(sys_focus_task);", "    macro_limit=FALSE;")
        return s.replace("} while (i>=0);", "} while (FALSE);")
    if f.name == "EdMacroUtil":
        return s.replace('Spawn(&MacroTask,NULL,"Macro");', "MacroTask(0);")
    return s
