"""Map V5.03 Adam/God source constructs onto guest runtime facilities."""

from pathlib import Path
import re


def adapt(f, s):
    if f.name == "GodPick":
        # This source contains a live DolDoc link inside a string. The
        # text-only lexer needs the delimiters and quotes escaped.
        s = s.replace(
            '$LK+PU,"Holy Spirit",A="FI:::/Adam/God/HSNotes.DD"$',
            r"$$LK+PU,\"Holy Spirit\",A=\"FI:::/Adam/God/HSNotes.DD\"$$",
        )
    if f.name == "GodBits":
        s = s.replace(
            "  while (num_bits)",
            "  if(num_bits<0||num_bits>64)throw('NumBits');\n  while (num_bits)",
        )
    if f.name == "GodBiblePassage":
        # BibleInit publishes this macro via DefinePrint at run time.
        s = s.replace(
            "  I64 start=",
            """  I64 bible_lines=Str2I64(Define("ST_BIBLE_LINES"));
  if(num_lines<1 || num_lines>bible_lines)throw('NumLines');
  I64 start=""",
        ).replace("%(ST_BIBLE_LINES-", "%(bible_lines-")
    # DocEd borrows keyboard focus without replacing Fs->put_doc.
    # Only its owning task sends these DocPutKey actions to the live
    # caret. Outside the editor retain each original terminal path.
    if f.name in ("GodWord","GodBiblePassage","GodSong","GodDoodle"):
        active = "macro_editor_doc && macro_editor_doc->win_task==Fs"
        if f.name=="GodWord":
            line=next(t.strip() for t in s.splitlines() if '"%s ",god.words[' in t)
            s=s.replace(line,"{if("+active+")DocPrint(macro_editor_doc,"+line[:-1]+");else "+line+"}")
        if f.name=="GodBiblePassage":
            fmt=r'"%s\n\n",verse;'
            s=s.replace(fmt,"CDoc *out=NULL;if("+active+")out=macro_editor_doc;\n"
                "  if(out)DocPrint(out,"+fmt[:-1]+");else "+fmt)
            s=s.replace("BookLines(,start,num_lines);","BookLines(out,start,num_lines);")
        if f.name=="GodSong":
            s=s.replace("  if (st1 && st2)","  CDoc *out=DocPut;if("+active+")out=macro_editor_doc;\n  if (st1 && st2)")
            s=s.replace("DocPrint(DocPut,", "DocPrint(out,")
        if f.name=="GodDoodle":
            s=s.replace("    Sprite(elems);","    if("+active+")DocSprite(macro_editor_doc,elems);else Sprite(elems);")
    if f.name == "GodDoodleSmooth":
        # Keep the original DCExt/DCDel snapshot ownership. A digit
        # selects the radius in GodDoodleBits, and the default is 3.
        start=s.index("  I64 i,x,y,x1,y1,c,")
        end=s.index("  DCDel(dc);",start)
        s=s[:start]+"  if(!dc)return;\n  PortDoodleSmooth(god.doodle_dc,dc,num);\n"+s[end:]
    if f.name == "GodInit":
        # Shared words outlive an individual terminal. Reinitialization
        # must release every StrNew allocation as well as the pointer array.
        s = s.replace(
            "  Free(god.word_file_mask);",
            "  files_find_mask=AStrNew(files_find_mask);if(!files_find_mask)return 0;Free(god.word_file_mask);",
        )
        s = s.replace(
            "god.word_file_mask=StrNew(files_find_mask);",
            "god.word_file_mask=files_find_mask;",
        )
        s = s.replace(
            "  Free(god.words);",
            """  if(god.words)for(ch=0;ch<god.num_words;ch++)Free(god.words[ch]);
  Free(god.words);""",
        )
        s = s.replace(
            "god.words=MAlloc(i*sizeof(U8 *));",
            """god.words=AMAlloc(i*sizeof(U8 *));
  if(!god.words){DirTreeDel(tmpde1);god.num_words=0;return 0;}""",
        )
        s = s.replace("god.words[i++]=StrNew(ptr2);", "god.words[i++]=AStrNew(ptr2);")
    if f.name == "CtrlAltB":
        # A modal reader must retain the current task's input continuation.
        s = s.replace('PopUp("BibleView;");', "BibleView;")
    if f.name == "BibleDoc":
        make = Path("T/Adam/DolDoc/MakeDoc.HC").read_text("latin1")
        filename = re.search(r'(?m)^#define BIBLE_FILENAME\s+("[^"]+")', make)[1]
        s = s.replace(
            "DocRead(BIBLE_FILENAME);",
            "DocRead(" + filename + ");if(!res)return NULL;DocRecalc(res);",
        )
        s = (
            s[: s.index("  CDocEntry *doc_e")]
            + """  if(!PortBibleTrees(res)){DocDel(res);return NULL;}
  DocTop(res);
  DocRecalc(res);
  return res;
}"""
        )
    if f.name == "BibleView":
        # The web editor handles named files. Keep this temporary CDoc in
        # its owner task instead and page it using the linked GetKey.
        s = s[: s.index("  StrPrint(buf")] + """  if(!doc)return;
  I64 ch,sc,origin=PortFormPaint(doc,-1);
  while(TRUE){
    PortBiblePage(doc,origin);
    ch=GetKey(&sc,FALSE);
    if(ch==CH_ESC || ch==CH_SHIFT_ESC)break;
    if(ch==CH_SPACE)sc=SC_PAGE_DOWN;
    PortBibleMove(doc,sc&255);
  }
  PortFormPaint(doc,origin,TRUE);
""" + s[s.index("  DocDel(doc);") :]
    return s


def emit():
    """Run the ISO tree-building pass once after validating the queue.

    Calling each public DocPrint and DocEntryDel separately would recheck
    the ~180,000 entries thousands of times. This pass owns the document
    exclusively and performs only the same internal insert/delete calls.
    """
    raw = Path("T/Adam/God/GodBible.HC").read_text("latin1")
    start = raw.index("  for (book=0;", raw.index("public CDoc *BibleDoc"))
    loop = raw[start : raw.index("  return res;", start)]
    loop = loop.replace(
        "while (doc_e->y+1<line)", "while (doc_e!=GE(res) && doc_e->y+1<line)"
    )
    loop = loop.replace("while (doc_e!=res)", "while (doc_e!=GE(res))")
    loop = loop.replace("doc_e1=doc_e->next", "doc_e1=GE(doc_e->next)")
    loop = loop.replace("res->cur_entry=doc_e", "res->cur_entry=(U32)doc_e")
    loop = loop.replace("DocEntryDel(", "GDocEntryDel(")
    loop = loop.replace(
        'StrMatch(":1\x1f",doc_e->tag)', 'StrMatch((U8*)":1 ",(U8*)literal(doc_e->tag))'
    )
    loop = loop.replace(
        "line=Str2I64(ptr,,&ptr);\n    ptr++;", "line=bookStart(book+1);"
    )
    loop = loop.replace(
        r'DocPrint(res,"$$TR,\"%Z\"$$\n$$ID,2$$",book,"ST_BIBLE_BOOKS");',
        r'GDocPrint(res,(U8*)"$TR,\"%s\"$\n$ID,2$",1,(I64[]){(U32)DefineSub(book,(U8*)"ST_BIBLE_BOOKS")});',
    )
    loop = loop.replace(
        r'DocPrint(res,"$$TR,\"%d\"$$\n$$ID,2$$",chapter++);',
        r'GDocPrint(res,(U8*)"$TR,\"%d\"$\n$ID,2$",1,(I64[]){chapter++});',
    )
    loop = loop.replace('DocPrint(res,"$$ID,-2$$");', 'GDocPutS(res,"$ID,-2$");')
    Path("godtree.inc").write_text(loop)
