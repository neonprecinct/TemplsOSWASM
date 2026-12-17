"""Retain the V5.03 packed undo queue and bind it to the modal key loop."""


def adapt(f, s):
    if f.name == "DocCaptureUndo":
        # Bound history by both entry count and bytes in the page heap.
        s = s.replace("  CDocUndo *u;", "  CDocUndo *u,*old;I64 bytes;")
        s = s.replace("      u->time_stamp=", """      if(!u){if(unlock)DocUnlock(doc);return FALSE;}
      u->time_stamp=""")
        s = s.replace("u->body=DocSave(doc,&u->size);", "u->body=PortUndoSave(doc,&u->size);")
        s = s.replace("      QueIns(u,", """      if(!u->body){Free(u);if(unlock)DocUnlock(doc);return FALSE;}
      QueIns(u,""")
        s = s.replace("      res=TRUE;", """      bytes=0;
      old=doc->undo_head.next;
      while(old!=&doc->undo_head){bytes+=old->size;old=old->next;}
      while(doc->undo_cnt>32 || bytes>8*1024*1024){
        old=doc->undo_head.next;
        bytes-=old->size;
        QueRem(old);
        DocUndoDel(doc,old);
        doc->undo_cnt--;
      }
      res=TRUE;""")
    if f.name == "DocUndoRestore":
        # Load and validate the replacement first. Keep the document and
        # put the old queue back if the serialized image is not readable.
        s = s[:s.index("    DocRst(doc,TRUE);")] + """    if(!PortUndoLoad(doc,u)){
      doc->undo_head.next=u_next;
      doc->undo_head.last=u_last;
      QueIns(u,doc->undo_head.last);
      if(unlock)DocUnlock(doc);
      return;
    }
""" + s[s.index("    DocUndoDel(doc,u);"):]
    if f.name == "DocPutKey":
        # Nonmodal callers also get the original Alt-Backspace action.
        # The modal owner handles grouping and its optional redo below.
        a = s.index("  if (doc->user_put_key")
        s = s[:a] + r"""  if (doc!=macro_editor_doc && doc->flags&DOCF_ALLOW_UNDO) {
    if (ch==CH_BACKSPACE && sc&SCF_ALT && !(sc&(SCF_CTRL|SCF_SHIFT))) {
      DocUndoRestore(doc);
      return;
    }
    if (ch>=0 && ch<256 && !(sc&(SCF_ALT|SCF_CTRL|SCF_KEY_DESC)) &&
        (ch==CH_BACKSPACE || ch=='\n' || (sc&255)==SC_DELETE || Bt(char_bmp_printable,ch))) {
      doc->flags|=DOCF_UNDO_DIRTY;
      DocCaptureUndo(doc,!doc->undo_cnt);
    }
  }
""" + s[a:]
    if f.name == "DocEd":
        # The ISO has undo, but no redo binding. Keep a separate local
        # queue of displaced CDocUndo records until this edit ends or
        # a new change branches away from it. Navigating starts a new
        # group. Adjacent typing still obeys DocCaptureUndo's clock.
        s = s.replace("  origin=PortFormPaint(doc,-1);", """  CDocUndo redo,*item,*saved;
  I64 group=0,kind=0;
  QueInit(&redo);
  origin=PortFormPaint(doc,-1);""")
        a = s.index("      if(!ch && !(sc&(SCF_ALT|SCF_KEY_DESC)))")
        s = s[:a] + r"""      if(doc->flags&DOCF_ALLOW_UNDO) {
        if(sc&SCF_ALT && !(sc&SCF_CTRL) && ((sc&255)==SC_BACKSPACE || ch==CH_BACKSPACE)) {
          group=0;
          if(sc&SCF_SHIFT) {
            if(redo.last!=&redo && DocCaptureUndo(doc,TRUE)){
              item=redo.last;
              QueRem(item);
              QueIns(item,doc->undo_head.last);
              DocUndoRestore(doc);
              if(doc->undo_head.last==item){
                QueRem(item);
                QueIns(item,redo.last);
                saved=doc->undo_head.last;
                QueRem(saved);
                DocUndoDel(doc,saved);
                DocUndoCntSet(doc);
              }
            }
          } else if(doc->undo_cnt) {
            item=doc->undo_head.last;
            QueRem(item);
            doc->undo_cnt--;
            if(DocCaptureUndo(doc,TRUE)){
              saved=doc->undo_head.last;
              QueRem(saved);
              QueIns(item,doc->undo_head.last);
              DocUndoRestore(doc);
              if(doc->undo_head.last==item)DocUndoDel(doc,saved);
              else QueIns(saved,redo.last);
            } else QueIns(item,doc->undo_head.last);
            DocUndoCntSet(doc);
          }
          DocRecalc(doc);
          continue;
        }
        kind=0;
        if(!(sc&SCF_ALT)) {
          if(sc&SCF_CTRL) {
            if(ch==CH_CTRLX || ch==CH_CTRLY || ch==CH_CTRLV || ch==CH_CTRLR ||
               (ch==CH_CTRLI && (sc&255)!=SC_TAB) || ch==CH_CTRLP || ch==CH_CTRLF || ch==CH_CTRLU ||
               ch==CH_CTRLK || ch==CH_CTRLW || ch==CH_CTRLZ)
              kind=3;
            if(ch==CH_CTRLL){if(sc&SCF_SHIFT)kind=4;else kind=3;}
          } else if(!ch && ((sc&255)==SC_F4 || (sc&255)==SC_F7 ||
                          (sc&255)==SC_F6))kind=3;
          else if(ch==CH_BACKSPACE || (sc&255)==SC_DELETE)kind=2;
          else if(ch=='\n' || ch=='\t' || (ch==CH_SPACE && (sc&255) && doc_e!=doc &&
              doc_e->de_flags&DOCEF_CHECK_COLLAPSABLE))kind=3;
          else if(ch && ch<256 && Bt(char_bmp_printable,ch))kind=1;
        }
        if(kind) {
          while(redo.last!=&redo) {
            item=redo.last;
            QueRem(item);
            DocUndoDel(doc,item);
          }
          if(kind!=4 && !(doc->flags&DOCF_IN_DOLLAR)){
            doc->flags|=DOCF_UNDO_DIRTY;
            DocCaptureUndo(doc,kind!=group || kind==3);
          }
        }
        group=kind;
      }
""" + s[a:]
        s = s.replace("  if(macro_editor_doc==doc){", """  while(redo.last!=&redo){
    item=redo.last;
    QueRem(item);
    DocUndoDel(doc,item);
  }
  if(macro_editor_doc==doc){""")
    return s
