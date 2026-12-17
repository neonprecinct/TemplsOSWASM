"""Bind V5.03 HomeKeyPlugIns to the modal editor and its guest CDoc."""

import re

ACCOUNT_KEYS = "Demo/AcctExample/HomeKeyPlugIns.HC"


def adapt(f, s, bible):
    if f.path in ("HomeKeyPlugIns.HC", ACCOUNT_KEYS) and f.name in ("MyPutKey", "TimeIns"):
        if f.path == ACCOUNT_KEYS:
            s = s.replace("DocHiddenDel;", "DocHiddenDel(target);")
        # The modal editor receives GetKey directly. Its CDoc owns the
        # edits even while a popup or status bar is using the terminal.
        s = s.replace("DocPut->", "target->")
        # The mounted release exposes an expanded Bible.TXT. Resolve the
        # matching spelling before comparing against the editor's path.
        s = s.replace("BIBLE_FILENAME", bible + ",FUF_Z_OR_NOT_Z")
        s = s.replace('%s', '%$$Q')
        a = s.index("  I64 i;" if f.name == "MyPutKey" else "  CDate cdt;")
        s = s[:a] + "  CDoc *target=macro_editor_doc;if(!target)target=DocPut;\n" + s[a:]
        s = re.sub(r'(?m)^(\s*)("\$\$[^;]+);', r'\1DocPrint(target,\2);', s)
        s = re.sub(r"(?m)^(\s*)('.*');", r'\1DocPrint(target,"%c",\2);', s)
        # A missing or renamed Bible cannot provide a verse string.
        s = s.replace('    DocPrint(sys_clip_doc,"$$LK,\\"BF:',
                      '    if(st1)DocPrint(sys_clip_doc,"$$LK,\\"BF:')
    if f.path == "Adam/God/GodBible.HC" and f.name == "BibleLine2Verse":
        # A second 100,000-line CDoc cannot fit alongside the active Bible.
        # Use the matching row already in memory without moving the caret.
        # The ISO terminates the verse prefix in place on its disposable
        # document. Copy that prefix before terminating it in the editor.
        s = s.replace("  CDoc *doc;", """  CDoc *doc;
  U8 *path,*prefix=NULL;
  Bool borrowed=FALSE;""")
        a = s.index("    doc=DocRead(BIBLE_FILENAME")
        b = s.index("    while (doc_e!=doc",a)
        s = s[:a] + """    if(macro_editor_doc && macro_editor_doc->cur_entry!=macro_editor_doc &&
       macro_editor_doc->cur_entry->y+1==line){
      path=FileNameAbs(BIBLE_FILENAME,FUF_Z_OR_NOT_Z);
      if(path && !StrCmp(path,macro_editor_doc->filename.name))borrowed=TRUE;
      Free(path);
    }
    if(borrowed) {
      doc=macro_editor_doc;
      doc_e=doc->cur_entry;
      while(doc_e->last!=doc && doc_e->last->y+1==line)doc_e=doc_e->last;
    } else {
""" + s[a:b] + """    }
""" + s[b:]
        assert s.count("*ptr2=0;")==2
        s = s.replace("*ptr2=0;", """if(borrowed){
        prefix=StrNew(ptr);
        if(!prefix)return NULL;
        prefix[ptr2-ptr]=0;
        ptr=prefix;
      }else *ptr2=0;""")
        s = s.replace("    DocDel(doc);", "    if(!borrowed)DocDel(doc);\n    Free(prefix);")
    if f.path == ACCOUNT_KEYS and f.name in ("FileLinkIns", "DirLinksIns"):
        # FileMgr can return an empty string on Shift-Esc. The example's
        # st[0]=':' in that case would overwrite the only allocated byte.
        s = s.replace("  U8 *st=PopUp", "  CDoc *target=macro_editor_doc;\n  U8 *st=PopUp")
        s = s.replace("  st[0]=':';", """  if(!st || StrLen(st)<3){Free(st);return;}
  if(!target)target=DocPut;
  st[0]=':';""")
        # Only successful picks change either the document or its history.
        if f.name == "FileLinkIns":
            a = s.index('  "$$LK,')
            s = s[:a] + "  DocCaptureUndo(target,TRUE);\n" + s[a:]
        else:
            s = s.replace("  while (tmpde)", "  if(tmpde)DocCaptureUndo(target,TRUE);\n  while (tmpde)")
        s = re.sub(r'(?m)^(\s*)("\$\$LK,[^;]+);',
                   lambda m: m[1] + 'DocPrint(target,' + m[2].replace('%s','%$$Q') + ');',s)
    if f.path == "Adam/DolDoc/DocEd.HC" and f.name == "DocEd":
        # Keep the ISO's optional AcctExample picker shortcuts alongside
        # the main Home keys. A file opened from the picker can itself own
        # a nested editor. Restore the caller on the modal return path.
        s = s.replace("  CDocUndo redo,", "  CDoc *outer_editor=macro_editor_doc;\n  CDocUndo redo,")
        s = s.replace("    macro_editor_doc=NULL;", "    macro_editor_doc=outer_editor;")
        a1 = s.index("      if(doc->flags&DOCF_ALLOW_UNDO) {")
        # AcctExample has its own MyPutKey. Delegate these two shortcuts
        # to that procedure, keeping HomeKeyPlugIns for the stock bindings.
        # Limit Alt-Shift-H to an active line filter. Keep a restorable
        # snapshot before the hidden entries are removed.
        s = s[:a1] + """      if(sc&SCF_ALT && !(sc&(SCF_CTRL|SCF_KEY_DESC)) &&
         (!ch && (sc&255)==SC_F8 || ch=='H' && doc->find_replace->filter_lines)){
        saved=doc->undo_head.last;
        if(ch=='H' && (!(doc->flags&DOCF_ALLOW_UNDO) || !DocCaptureUndo(doc,TRUE)))
          continue;
        PortFormPaint(doc,origin,TRUE);
        PortAccountKey(ch,sc);
        if(ch=='H')EdUndoFilter(doc);
        if(saved!=doc->undo_head.last){
          while(redo.last!=&redo){
            item=redo.last;
            QueRem(item);
            DocUndoDel(doc,item);
          }
        }
        group=0;
        DocRecalc(doc);
        continue;
      }
""" + s[a1:]
        # Capture one undo record for a mutating Home plug-in command,
        # never for the read-only Alt-L copy or a desktop action.
        a = s.index("        if(kind) {")
        s = s[:a] + """        if(sc&SCF_ALT && !(sc&(SCF_CTRL|SCF_KEY_DESC)) &&
           (ch=='L' || ch>='1' && ch<='4' || ch=='9' || ch=='0' ||
            !ch && ((sc&255)>=SC_F1 && (sc&255)<=SC_F4 ||
                    (sc&255)==SC_F7 && !(sc&SCF_SHIFT))))kind=3;
""" + s[a:]
        a = s.index("      if(!ch && !(sc&(SCF_ALT|SCF_KEY_DESC)))")
        s = s[:a] + """      if(sc&SCF_ALT && MyPutKey(ch,sc)){
        DocRecalc(doc);
        continue;
      }
""" + s[a:]
    return s
