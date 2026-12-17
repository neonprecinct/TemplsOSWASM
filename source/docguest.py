"""Lower DolDoc text documents using the ISO layouts and the existing dollar parser.
The renderer uses ephemeral entries. HolyC callers need persistent i64 pointers
and the actual packed field offsets, including the embedded queue sentinel.
"""


def lower_guest_documents():
    from layouts import extract_layouts
    import json

    layouts, values = extract_layouts()
    schema = []
    for (
        cls
    ) in "CDocSettings CDocEntryBase CDocEntry CEdFileName CEdFindText CDocBin CDocUndo CDoc".split():
        record = layouts[cls]
        schema.append("typedef struct __attribute__((packed)) {")
        for field, f in record["fields"].items():
            typ = f["type"]
            if typ == "U0" or field in (
                "type_u8",
                "cursor_x_offset",
                "left_cb",
                "right_cb",
                "left_exp",
                "right_exp",
            ):
                continue
            typ = (
                "I64"
                if typ.endswith("*")
                else (
                    "G" + typ[1:]
                    if typ.startswith("C")
                    else "U8" if typ == "Bool" else typ
                )
            )
            if field == "type":
                schema.append("union {U8 type_u8; U32 type;};")
            else:
                schema.append(
                    f"{typ} {field}" + (f'[{f["count"]}]' if f["count"] else "") + ";"
                )
        schema.append("} G" + cls[1:] + ";")
        schema.append(f'_Static_assert(sizeof(G{cls[1:]})=={record["size"]},"{cls}");')
        for field, f in record["fields"].items():
            if f["type"] != "U0" and field not in (
                "cursor_x_offset",
                "left_cb",
                "right_cb",
                "left_exp",
                "right_exp",
            ):
                schema.append(
                    f'_Static_assert(__builtin_offsetof(G{cls[1:]},{field})=={f["offset"]},"{cls}.{field}");'
                )
    for (
        k
    ) in "DOC_SIGNATURE_VAL DOClf_LOCKED RECALCF_HAS_CURSOR DOCSS_NORMAL DOCSS_CPP_Z_COMMENT DOC_ATTR_DFT_TEXT I64_MAX CH_SPACE DOCF_BREAK_UNLOCKED DOCF_ALLOW_UNDO DOCF_FORM DOCF_PLAIN_TEXT DOCF_PLAIN_TEXT_TABS DOCF_DBL_DOLLARS DOCF_IN_DOLLAR DOCF_CARRIAGE_RETURN DOCF_NO_CURSOR DOCF_COLOR_NAMES DOCEG_DONT_EDIT DOCF_HIDE_CURSOR DOCF_DONT_HIGHLIGHT_CURSOR DOCF_NO_SCROLL_BARS".split():
        schema.append(f"#ifndef {k}\n#define {k} {values[k]}LL\n#endif")
    save("docguestabi", "\n".join(schema) + "\n")
    code = []
    ports = {}

    def hc(file, name):
        path = "Adam/DolDoc/" + file
        ports.setdefault(path, []).append(name)
        return fn(path, name)

    def add(sig, s):
        code.append("static " + sig + " {\n" + s + "\n}\n")

    def part(s, start, end):
        return s[s.index(start) : s.index(end, s.index(start) + len(start))]

    def top(name):
        s = hc("DocRecalcLib", name)
        advance = ""
        if name == "DocTop":
            # The native entry point also serves DocLoad. At the head, an
            # unsuccessful forward form search has no previous field to
            # recover, so its destination is the document sentinel.
            from docmasks import cursor_masks

            form, _ = cursor_masks()
            advance = f"""
  GDocEntry *e=GE(doc->cur_entry);
  if(doc->flags&DOCF_FORM)
    while(e!=GE(doc) && ((!(0x{form:X}ULL&(1ULL<<e->type_u8)) &&
          !(e->de_flags&DOCEF_LINK)) || (e->de_flags&DOCEF_SKIP_IN_FORM)))
      e=GE(e->next);
  while(e->type_u8==DOCT_INDENT)
    e=GE(e->next);
  doc->cur_entry=(U32)e;
  doc->cur_col=e->min_col;
"""
        add(
            "void G" + name + "(GDoc *doc)",
            part(
                s,
                "  doc->cur_entry=",
                "  DocFormFwd" if name == "DocTop" else "  DocRecalc",
            )
            .replace("doc->cur_entry->min_col", "GE(doc->cur_entry)->min_col")
            .replace("cur_entry=doc;", "cur_entry=(U32)doc;")
            + advance
            + "  GDocRecalc(doc,0);",
        )

    code.append("static Bool GDocRecalc(GDoc *doc,I64 flags);")
    top("DocTop")
    top("DocBottom")
    s = hc("DocNew", "IsEditableText")
    add("Bool GIsEditableText(GDocEntry *doc_e)", s.split("{", 1)[1].rsplit("}", 1)[0])
    s = hc("DocNew", "DocEntryNewBase")
    s = (
        part(s, "  CDocEntry *res=", "\n}")
        .replace(
            "CDocEntry *res=CAlloc(sizeof(CDocEntryBase),doc->mem_task);",
            "I64 size=(doc==dgPlainInput || (suiteUser==Fs && Fs && Fs->task_num==suiteId && (type&255)==DOCT_NEW_LINE)) && dgSeparator(type&255,de_flags|doldoc.dft_de_flags[type&255])?"
            "sizeof(GDocEntryBase):sizeof(GDocEntry);"
            "GDocEntry *res=(GDocEntry*)CAlloc(size,dgOwner(doc)); if(!res)return NULL;",
        )
        .replace("type.u8[0]", "type&255")
    )
    add(
        "GDocEntry *GDocEntryNewBase(GDoc *doc,I64 type,I64 de_flags,I64 x,I64 y,I64 page_line_num)",
        "if((type&255)>=DOCT_TYPES_NUM)return NULL;\n" + s,
    )
    s = hc("DocNew", "DocEntryNewTag")
    s = (
        part(s, "  I64 l=", "\n}")
        .replace("CDocEntry *res=DocEntryNewBase", "GDocEntry *res=GDocEntryNewBase")
        .replace("res->de_flags=", "if(!res)return NULL; res->de_flags=")
        .replace(
            "res->tag=MAlloc(l+1,doc->mem_task);",
            "res->tag=(U32)MAlloc(l+1,dgOwner(doc));if(!res->tag){Free((U8*)res);return NULL;}",
        )
        .replace("MemCpy(res->tag", "memcpy(GP(res->tag)")
        .replace("MemCpy", "memcpy")
        .replace("CDocSettings", "GDocSettings")
    )
    add("GDocEntry *GDocEntryNewTag(GDoc *doc,GDocEntry *doc_ce,char *tag)", s)
    s = hc("DocNew", "DocInsEntry")
    s = (
        part(s, "  doc_e->x=", "  DocRemSoftNewLines")
        .replace("MemCpy", "memcpy")
        .replace("CDocSettings", "GDocSettings")
        .replace(
            "dst=doc_ce->tag+doc->cur_col;",
            """if(!checked(doc_ce->tag,doc->cur_col+1,1)||StrLen(literal(doc_ce->tag))<doc->cur_col)return;
    dst=(char*)GP(doc_ce->tag)+doc->cur_col;""",
        )
        .replace(
            "doc_ne=DocEntryNewTag(doc,doc_ce,dst);",
            "doc_ne=GDocEntryNewTag(doc,doc_ce,dst); if(!doc_ne)return;",
        )
        .replace("QueIns(doc_e,doc_ce->last)", "dgInsert(doc_e,GE(doc_ce->last))")
        .replace("QueIns", "dgInsert")
        .replace("doc->cur_entry=doc_ce;", "doc->cur_entry=(U32)doc_ce;")
        .replace("doc->cur_entry->min_col", "GE(doc->cur_entry)->min_col")
    )
    add(
        "void GDocInsEntry(GDoc *doc,GDocEntry *doc_e)",
        "char *dst; GDocEntry *doc_ce=GE(doc->cur_entry),*doc_ne;\n" + s,
    )
    s = hc("DocNew", "DocEntrySize")
    s = part(s, "  I64 res;", "\n}").replace("MSize2(doc_e);", "MSize2((U8*)doc_e);")
    s = re.sub(r"MSize2\((doc_e->\w+)\)", r"dgSize(\1)", s)
    add("I64 GDocEntrySize(GDocEntry *doc_e)", s)
    s = hc("DocBin", "DocBinsValidate")
    # Resolve references before mutating the queue. A bad reference must
    # reject the input instead of deleting another binary on save.
    v = part(s, "  CDocBin *b,*b1;", "  if (unlock)")
    v = v.replace("CDocBin", "GDocBin").replace("CDocEntry", "GDocEntry")
    v = v.replace("  b=doc->bin_head.next;", "  b=GB(doc->bin_head.next);")
    v = v.replace("=b->next;", "=GB(b->next);")
    v = v.replace("doc_e=doc->head.next;", "doc_e=GE(doc->head.next);")
    v = v.replace("doc_e!=doc", "doc_e!=GE(doc)").replace(
        "doc_e2=doc_e->next;", "doc_e2=GE(doc_e->next);"
    )
    v = v.replace("Free(b->tag);", "dgFree(b->tag);").replace(
        "b->tag=NULL;", "b->tag=0;"
    )
    v = v.replace(
        "b=doc_e->bin_data=DocBinFindNum(doc,doc_e->bin_num)", "b=index[doc_e->bin_num]"
    )
    v = v.replace(
        "if (doc_e->de_flags & DOCEF_BIN_PTR_LINK)",
        "doc_e->bin_data=(U32)b; if (doc_e->de_flags & DOCEF_BIN_PTR_LINK)",
    )
    v = v.replace("I32_MAX", "2147483647").replace(
        "*doc_e->tag", "*literal(doc_e->tag)"
    )
    v = v.replace(
        "b->tag=StrNew(doc_e->tag,doc->mem_task);",
        "b->tag=(U32)StrNew(GP(doc_e->tag),dgOwner(doc));",
    )
    v = (
        v[: v.index("RawPrint(")]
        + "return FALSE;"
        + v[v.index("}", v.index("RawPrint(")) :]
    )
    v = (
        v[: v.index("QueRem(b);")]
        + "dgBinRemove(b);"
        + v[v.index("}", v.index("QueRem(b);")) :]
    )
    add(
        "Bool GDocBinsValidate(GDoc *doc,Bool loading)",
        """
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
""" + v + "return !memoryFault;",
    )
    s = hc("DocNew", "DocEntryDel")
    s = (
        part(s, "    if (doc->cur_entry", "    Free(doc_e);")
        .replace("doc->cur_entry==doc_e", "doc->cur_entry==(U32)doc_e")
        .replace("QueRem(doc_e);", "dgRemove(doc_e);")
    )
    s = s.replace("DocBinDel(doc,doc_e->bin_data);", "dgBinDel(doc,doc_e->bin_data);")
    add(
        "void GDocEntryDel(GDoc *doc,GDocEntry *doc_e)",
        s.replace("Free(", "dgFree(") + "Free((U8*)doc_e);",
    )
    s = hc("DocNew", "DocRst")
    init = (
        part(s, "  doc->flags&=", "  if (unlock)")
        .replace("doc->head.last=doc;", "doc->head.last=(U32)doc;")
        .replace(
            "QueInit(&doc->bin_head);",
            "doc->bin_head.next=doc->bin_head.last=(U32)&doc->bin_head;",
        )
        .replace(
            "QueInit(&doc->undo_head);",
            "doc->undo_head.next=doc->undo_head.last=(U32)&doc->undo_head;",
        )
        .replace("MemCpy", "memcpy")
        .replace("CDocSettings", "GDocSettings")
        .replace("DocTop(doc)", "GDocTop(doc)")
        .replace("=DOC_DFT;", "=(I16)DOC_DFT;")
    )
    delete = (
        part(s, "    doc_e=doc->head.next;", "    u=doc->undo_head.next;")
        .replace("doc_e=doc->head.next", "doc_e=GE(doc->head.next)")
        .replace("doc_e!=doc", "doc_e!=GE(doc)")
        .replace("doc_e2=doc_e->next", "doc_e2=GE(doc_e->next)")
        .replace("DocEntryDel", "GDocEntryDel")
    )
    add(
        "void GDocRst(GDoc *doc,Bool is_old)",
        "GDocSettings *s; GDocEntryBase *doc_e; if(is_old){ GDocEntry *doc_e,*doc_e2;\n"
        + delete
        + part(s, "    u=doc->undo_head.next;", "    b=doc->bin_head.next;")
        .replace("u=doc->undo_head.next;", "GDocUndo *u=GU(doc->undo_head.next),*u8;")
        .replace("u8=u->next;", "u8=GU(u->next);")
        .replace("DocUndoDel(doc,u);", "dgFree(u->body);Free((U8*)u);")
        + "dgBinReset(doc); }\n"
        + init,
    )
    s = hc("DocNew", "DocNew")
    s = (
        part(s, "  CDoc *doc;", "\n}")
        .replace("CDoc *doc;", "GDoc *doc;")
        .replace(
            "if (!task) task=Fs;",
            "if(!task)task=(U32)guestTask(); CTask *owner=dgTask(task); if(!owner)return NULL;",
        )
        .replace(
            "doc=CAlloc(sizeof(CDoc),task);",
            "doc=(GDoc*)CAlloc(sizeof(GDoc),owner);if(!doc)return NULL;",
        )
        .replace("StrCpy(doc->filename.name,", "StrCpy((char*)doc->filename.name,")
        .replace("blkdev.tmp_filename", '"~/Tmp.DD.Z"')
        .replace(
            "doc->find_replace=CAlloc(sizeof(CEdFindText),task);",
            "GEdFindText *find=(GEdFindText*)CAlloc(sizeof(GEdFindText),owner); if(!find){Free((U8*)doc);return NULL;} doc->find_replace=(U32)find;",
        )
        .replace("doc->find_replace->", "find->")
        .replace("doc->left_click_link=&EdLeftClickLink;", "")
        .replace(
            "doc->dollar_buf=MAlloc(doc->dollar_buf_size,task);",
            "doc->dollar_buf=(U32)MAlloc(doc->dollar_buf_size,owner);if(!doc->dollar_buf){Free((U8*)find);Free((U8*)doc);return NULL;}",
        )
        .replace("DocRst(doc", "GDocRst(doc")
    )
    add(
        "GDoc *GDocNew(char *filename,I64 task)",
        "if(filename&&StrLen(filename)>=256)return NULL;\n" + s,
    )
    s = hc("DocNew", "DocDel")
    add(
        "void GDocDel(GDoc *doc)",
        part(s, "  if (!doc", "\n}")
        .replace("DocLock(doc);", "")
        .replace("DocUnlock(doc);", "")
        .replace("DocRst(doc", "GDocRst(doc")
        .replace("Free(doc->", "dgFree(doc->")
        .replace("Free(doc);", "Free((U8*)doc);"),
    )
    s = hc("DocNew", "DocSize")
    s = part(s, "  I64 res=0;", "  b=doc->bin_head.next;") + part(
        s, "  res+=MSize2(doc->find_replace);", "  if (unlock)"
    )
    s = (
        s.replace("unlock=DocLock(doc);", "GDocEntry *doc_e;")
        .replace("doc_e=doc->head.next", "doc_e=GE(doc->head.next)")
        .replace("doc_e!=doc", "doc_e!=GE(doc)")
        .replace("doc_e=doc_e->next", "doc_e=GE(doc_e->next)")
        .replace("DocEntrySize(doc,doc_e)", "GDocEntrySize(doc_e)")
        .replace("u=doc->undo_head.next;", "GDocUndo *u=GU(doc->undo_head.next);")
        .replace("u=u->next;", "u=GU(u->next);")
        .replace("MSize2(u->body)", "dgSize(u->body)")
        .replace("MSize2(u)", "MSize2((U8*)u)")
        .replace("MSize2(doc->", "dgSize(doc->")
        .replace("MSize2(doc)", "MSize2((U8*)doc)")
    )
    add(
        "I64 GDocSize(GDoc *doc)",
        s + """
      for(GDocBin *b=GB(doc->bin_head.next);b!=&doc->bin_head;b=GB(b->next))
        res+=dgSize((U32)b)+dgSize(b->tag)+dgSize(b->data);
      return res;""",
    )
    for name in ["DocPut", "DocDisplay", "DocBorder"]:
        s = hc("DocDblBuf", name)
        field = re.search(r"res=task->(\w+)", s)[1]
        add(
            "GDoc *G" + name + "(I64 task)",
            "if(!task)task=(U32)guestTask(); if(!dgTask(task))return NULL; GDoc *res=dgTaskDoc(task,OFF_tasks_"
            + field
            + ");\n"
            + part(s, "  if ((res=task", "\n}").replace(
                "(res=task->" + field + ")", "res"
            ),
        )
    s = hc("DocPutS", "DocPrint")
    add(
        "GDocEntry *GDocPrint(GDoc *doc,U8 *fmt,I64 argc,I64 *argv)",
        part(s, "  U8 *buf=", "\n}").replace(
            "CDocEntry *res=DocPutS(doc,buf);",
            "GDocEntry *res=buf?GDocPutS(doc,(char*)buf):NULL;",
        ),
    )
    s = hc("DocPutS", "DocPrintAtomic")
    add(
        "void GDocPrintAtomic(GDoc *doc,U8 *fmt,I64 argc,I64 *argv)",
        "I64 old_flags;\n"
        + part(s, "  old_flags=", "  if (unlock)")
        .replace('DocPrint(doc,"%s",buf);', "GDocPrint(doc,fmt,argc,argv);")
        .replace("DocRecalc(doc);", ""),
    )
    s = hc("DocGet", "DocScanLine")
    s = (
        part(s, "  CDocEntry *doc_e2=", "  if (unlock)")
        .replace("CDocEntry", "GDocEntry")
        .replace("Bool unlock=DocLock(doc);", "")
        .replace("doc_e2!=doc", "doc_e2!=GE(doc)")
        .replace("doc_e!=doc", "doc_e!=GE(doc)")
        .replace("doc_e=doc_e->next", "doc_e=GE(doc_e->next)")
        .replace("doc_e2=doc_e2->next", "doc_e2=GE(doc_e2->next)")
        .replace("src=doc_e->tag", "src=(U8*)literal(doc_e->tag)")
        .replace("src=doc_e2->tag", "src=(U8*)literal(doc_e2->tag)")
        .replace(
            "res=MAlloc(i+1);",
            "if(memoryFault)return NULL; res=MAlloc(i+1,NULL);if(!res)return NULL;",
        )
        .replace("*dst(U32 *)++='$$SY,';", 'memcpy(dst,"$SY,",4); dst+=4;')
        .replace("*dst(U32 *)++='$$SX,';", 'memcpy(dst,"$SX,",4); dst+=4;')
        .replace("'$$'", "'$'")
        .replace("doc_e==doc->cur_entry", "(U32)doc_e==doc->cur_entry")
        .replace("AbsI64(doc_e->attr)", "AbsI64((I8)doc_e->attr)")
    )
    add(
        "U8 *GDocScanLine(GDoc *doc,GDocEntry *doc_e,I64 *cur_col,GDocEntry **_do_e_end)",
        s + "return res;",
    )
    s = hc("DocPutS", "DocDump")
    s = (
        part(s, "  U8 *st;", "  if (unlock)")
        .replace("CDocEntry", "GDocEntry")
        .replace("Bool unlock=DocLock(doc);", "")
        .replace("doc_e=doc->head.next", "doc_e=GE(doc->head.next)")
        .replace("doc_e!=doc", "doc_e!=GE(doc)")
        .replace("doc_e=doc_e->next", "doc_e=GE(doc_e->next)")
        .replace("st=DocScanLine", "st=GDocScanLine")
        .replace('"%s",st;', "if(!st)return;puts1((char*)st);")
        .replace("'\\n';", "RawPutChar(10);")
        .replace("Busy(uS_delay);", "")
    )
    add("void GDocDump(GDoc *doc)", s)
    for name, args in [
        ("DocDelToNum", "I64 num"),
        ("DocDelToEntry", "GDocEntry *clear_entry,Bool clear_holds"),
    ]:
        s = hc("DocRecalcLib", name)
        body = (
            part(s, "  CDocEntry *doc_e=", "\n}")
            .replace("CDocEntry", "GDocEntry")
            .replace("doc_e=doc->head.next", "doc_e=GE(doc->head.next)")
            .replace("doc_e!=doc", "doc_e!=GE(doc)")
            .replace("doc_e2=doc_e->next", "doc_e2=GE(doc_e->next)")
            .replace("doc_e==doc->cur_entry", "(U32)doc_e==doc->cur_entry")
            .replace("doc->cur_entry=doc_e2", "doc->cur_entry=(U32)doc_e2")
            .replace("DocEntryDel(doc,", "GDocEntryDel(doc,")
            .replace("num-->0", "num>0&&num--")
        )
        add(f"void G{name}(GDoc *doc,{args})", body)
    for name in ("DocCursor", "DocHighlightCursor", "DocScroll"):
        s = hc("DocRecalcLib", name)
        flag = re.search(r"DOCf_(\w+)", s)[1]
        add(
            f"Bool G{name}(Bool show,GDoc *doc)",
            f"Bool old=!(doc->flags&DOCF_{flag});if(show)doc->flags&=~DOCF_{flag};else doc->flags|=DOCF_{flag};return old;",
        )
    s = hc("DocRecalcLib", "DocCharDist")
    add(
        "I64 GDocCharDist(GDoc *doc,I64 x,I64 y)",
        part(s, "  return", "\n}")
        .replace("SqrI64", "dgSquare")
        .replace("FONT_WIDTH", "8")
        .replace("doc->x-x", "(U64)doc->x-x")
        .replace("doc->y-y", "(U64)doc->y-y"),
    )
    # Lower the non-display pass of V5.03 DocRecalc. The guest queue is
    # packed and uses 64-bit addresses. Layout includes the embedded EOF
    # header, so a caret can land on the empty line after a final newline.
    r = hc("DocRecalc", "DocRecalc")
    recalc = """
      if (!doc || (flags!=0 && flags!=1)) return FALSE;
      CTask *win = dgTask(doc->win_task);
      I64 width=win?win->win_width:80, height=win?win->win_height:60;
      I64 x,y,k,i,col,col2,best_d=I64_MAX,best_col=0,D,d2;
      GDocSettings settings=doc->settings_head,*s=&settings;
      GDocEntry *best_doc_e=GE(doc), *doc_e;
      Bool find_cursor=flags==1;
      I64 cur_u8_attr=s->cur_text_attr;
    """ + part(r, "  x=y=0;", "  if (full_refresh && !find_cursor)")
    recalc += (
        part(r, "    doc->min_x=I32_MAX;", "\n  }")
        .replace("I32_MAX", "2147483647")
        .replace("I32_MIN", "(-2147483647-1)")
    )
    recalc += """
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
    """ + (part(r,"\t  if (tmph=HashFind(doc_e->define_str,", "\n\t}")
           .replace("HashFind(doc_e->define_str,", "taskFind((U8*)literal(doc_e->define_str),")
           .replace("win_task->hash_table,HTT_DEFINE_STR", "table,HTT_DEFINE_STR,sizeof(GHash)")
           .replace("doc_e->tag=", "tag=")
           .replace("StrNew(tmph->data,", "StrNew((U8*)literal(tmph->data),")) + """
          if(!tag || memoryFault){Free(tag);return FALSE;}
          if(doc_e->de_flags&DOCEF_TAG)dgFree(doc_e->tag);
          doc_e->tag=(U32)tag;
          doc_e->de_flags|=DOCEF_TAG;
    """ + (part(r,"\tdoc_e->max_col=StrLen(doc_e->tag);","\n      }")
           .replace("StrLen(doc_e->tag)","StrLen(tag)")
           .replace("doc->cur_entry==doc_e","doc->cur_entry==(U32)doc_e")) + """
        }
        col=col2=0;
        D=I64_MAX;
    """ + part(r, "      doc_e->x=x;", "\n    }\n    col2=0;")
    recalc += """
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
    """ + part(r, "\ty++;\n\tdoc->page_line_num++;", "rc_adjust_xy:")
    recalc += """
              if(s->page_len) doc->page_line_num%=s->page_len;
              break;
    """ + part(r, "      case DOCT_TAB:", "\n\tif (doc_e->de_flags & DOCEF_BORDER_PLOT")
    recalc += """
              x=k;
              break;
    """ + part(r, "      case DOCT_INDENT:", "      case DOCT_SHIFTED_X:").replace(
        "goto rc_start_of_line;", "break;"
    )
    recalc += """
            default:
              if(doc_e->tag) {
                char *ptr=literal(doc_e->tag);
                if(memoryFault) return FALSE;
                while(*ptr++) {
                  if(find_cursor) {
                    d2=DocCharDist(doc,x,y);
                    if(d2<D){D=d2;col=col2;}
                  }
                  col2++;x++;
                }
              }
          }
    """ + part(
        r,
        "      switch (doc_e->type_u8) {\n\tcase DOCT_CHECK_BOX:",
        "      if (x>doc->max_x)",
    )
    recalc += """
        }
    """ + part(r, "      if (x>doc->max_x)", "      if (doc_e->de_flags & DOCEF_TREE)")
    recalc += """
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
    """ + part(r, "      doc->y=doc->cur_entry->y;", "\n    } else").replace(
        "doc->cur_entry->", "cursor->"
    )
    recalc += (
        part(r, "    doc->line=doc->y+1;", "    doc->col=doc->x+1;")
        + "doc->col=doc->x+1;"
    )
    recalc += "x=y=0;" + part(r, "      if (doc->top_line_num-y+height-1>", "\n    }")
    recalc += "return TRUE;"
    add(
        "Bool GDocRecalc(GDoc *doc,I64 flags)",
        recalc.replace("DocCharDist(", "GDocCharDist(")
        .replace("s->left_margin==DOC_DFT", "s->left_margin==(I16)DOC_DFT")
        .replace("rc_start_of_line:", ""),
    )
    import dollarjobs
    s = hc("DocNew", "DocEntryCopy")
    copy_bin = dollarjobs.binary_copy(s)
    s = part(
        s, "  doc_ne=MAllocIdent", "  if (doc_e->de_flags & DOCEF_HAS_BIN) {"
    ) + part(s, "  if (doc_e->de_flags & DOCEF_REMALLOC_DATA)", "\n}")
    s = (
        s.replace(
            "doc_ne=MAllocIdent(doc_e,task);",
            "GDocEntry *doc_ne=(GDocEntry*)MAllocIdent((U8*)doc_e,task);if(!doc_ne)return NULL;",
        )
        .replace("doc_ne->next=doc_ne;", "doc_ne->next=(U32)doc_ne;")
        .replace("doc_ne->last=doc_ne;", "doc_ne->last=(U32)doc_ne;")
    )
    s = re.sub(r"MAllocIdent\((doc_e->\w+),task\)", r"(U32)dgClone(\1,task)", s)
    add(
        "GDocEntry *GDocEntryCopy(GDoc *doc,GDocEntry *doc_e)",
        "CTask *task=dgOwner(doc);if(!doc_e||!dgCopyableBin(doc,doc_e))return NULL;\n"
        + s.replace("  return doc_ne;", copy_bin + """  return doc_ne;
no_copy:
  doc_ne->bin_data=0;
  GDocEntryDel(doc,doc_ne);
  return NULL;"""),
    )
    s = hc("DocFile", "DocInsDoc")
    s = (
        part(s, "  while (doc_e!=doc2)", "  DocRecalc(doc);")
        .replace("doc_e!=doc2", "doc_e!=GE(doc2)")
        .replace("doc_e=doc_e->next", "doc_e=GE(doc_e->next)")
        .replace("DocEntryCopy(", "GDocEntryCopy(")
        .replace(
            "QueIns(doc_ne,doc->cur_entry->last);",
            "if(!doc_ne){memoryFault=1;return;}GDocInsEntry(doc,doc_ne);",
        )
    )
    add(
        "void GDocInsDoc(GDoc *doc,GDoc *doc2)",
        "if(!doc2||doc2==doc)return;GDocEntry *doc_ne,*doc_e=GE(doc2->head.next);\n"
        + s,
    )
    import docfilter
    code.append(docfilter.code(fn,values))
    save("docguestcode", "\n".join(code))
    return ports


dg_ports = lower_guest_documents()


def emit_dg():
    import json

    # Apply the same source lowering as the desktop's parser to guest documents.
    p = Path("docscode.inc").read_text("latin1")
    p = p[p.index("static DdEntry *DocPutS(") :]
    p = p[: p.index("return res;}") + 12]
    p = (
        p.replace(
            "DocPutS(DdDoc *doc, char*st)",
            "dgParse(DdDoc *doc, char*st,GDoc *persistent)",
        )
        .replace("ddStop(char_bmp,ch)", "dgStop(persistent,ch)")
        .replace(
            "res=doc_e;",
            "res=doc_e;doc_e->command=ddCopy(doc,st2,StrLen(st2));",
        )
    )
    save("docguestparse", p)

    def load(name):
        path = "Adam/DolDoc/DocFile"
        dg_ports.setdefault(path, []).append(name)
        return fn(path, name)

    s = load("DocLoad")
    out = (
        "static void dgLoadText(GDoc *doc,U8 *src2,I64 size){\n"
        + s[s.index("  if (src2) {") : s.index("    src=src2+")].replace(
            "DocPutS(doc,src2);",
            "if(StrLen((char*)src2)>size)return; GDocPutS(doc,(char*)src2);",
        )
        + """}
}
// Detached readers inspect serialized bytes. Only live loads may apply
// editing operations such as DOCT_CLEAR and DOCT_CURSOR.
static void GDocLoad(GDoc *doc, U8 *src, I64 size) {
  dgLoadText(doc, src, size);
  GDocTop(doc);
}
static void dgLoadLive(GDoc *doc, U8 *src, I64 size, Bool binary) {
  if (!dgTask(doc->win_task) ||
      ((doc->locked_flags & (1LL << DOClf_LOCKED)) && doc->owning_task != (U32)guestTask()))
    return;
  if (binary) {
    if (!dgLoadBinary(doc, src, size))
      return;
  } else
    dgLoadText(doc, src, size);
  if (!memoryFault)
    isoRoutine("DocTop", (U32)doc, 0, 0, 0, 0, 0);
}
"""
    )
    s = load("DocRead")
    out += (
        "static GDoc *GDocRead(char *name,I64 flags,Bool live){\n"
        + s[s.index("  CDoc *doc=") : s.index("  if (src=FileRead")]
        .replace("CDoc *doc=DocNew;", "GDoc *doc=GDocNew(NULL,0);if(!doc)return NULL;")
        .replace("U8 *src,*name2;", "U8 *src;char name2[512];")
        .replace("CDirContext *dirc;", "")
        .replace("blkdev.tmp_filename", '"~/Tmp.DD.Z"')
        .replace(
            "name2=FileNameAbs(name);",
            "if(!fileNameAbs(name,name2)||StrLen(name2)>=256){GDocDel(doc);return NULL;}",
        )
        .replace("StrCpy(doc->filename.name,", "StrCpy((char*)doc->filename.name,")
        + """
 if((src=fileIO(name2,NULL))){
    size=readSize;
    if(StrLen((char*)src)!=size){
      if(!dgLoadBinary(doc,src,size)){GDocDel(doc);return NULL;}
    }else if(size>=sizeof(ddBuffer)){
      if(!dgReadPlain(doc,src,size)){GDocDel(doc);return NULL;}
    }else {
      dgLoadText(doc,src,size);
      for(GDocEntry *e=GE(doc->head.next);e!=GE(doc);e=GE(e->next))
        if(e->de_flags&DOCEF_HAS_BIN){GDocDel(doc);return NULL;}
    }
    if (live && !memoryFault) {
      // Plain, cursor-free search indexes and large batched text contain
      // no executable markup. Keep these bulk scans linear in source bytes.
      if (size >= sizeof(ddBuffer) ||
          ((flags & DOCF_NO_CURSOR) && (flags & (DOCF_PLAIN_TEXT | DOCF_PLAIN_TEXT_TABS))))
        GDocTop(doc);
      else
        isoRoutine("DocTop", (U32)doc, 0, 0, 0, 0, 0);
    }
    if(memoryFault){GDocDel(doc);return NULL;}
 }
 return doc;
}
"""
    )
    s = load("DocWrite")
    out += (
        "static Bool GDocWrite(GDoc *doc,Bool prompt){\n"
        + s[s.index("  I64 size;") : s.index("  if (prompt")]
        + """if(prompt||doc->filename.name[255]||!doc->filename.name[0])return FALSE;
 buf=GuestDocSave((U32)doc,&size);if(!buf)return FALSE;
 Bool ok=accessSized((char*)doc->filename.name,(char*)buf,0,size)!=NULL;
 Free(buf); return ok;
}
"""
    )
    save("docguestfile", out)
    # Share the source's output pass between sizing and emitting. Cursor
    # records are retained because there is no intervening DocRecalc pass.
    s = load("DocSave")
    s = s[s.rindex("switch (doc_e->type_u8)") :]
    s = s[: s.index("default:")]
    s = (
        s[: s.index("  if (!(doc_e->de_flags")]
        + "{"
        + s[s.index("    src=doc_e->tag;") :]
    )
    s = s.replace("DocEntryDel(doc,doc_e);", "if (!(doc->flags&DOCF_NO_CURSOR))")
    s = s.replace("CH_CURSOR", "5").replace("'$$'", "'$'")
    s = s.replace("src=doc_e->tag;", "src=literal(doc_e->tag);")
    s = re.sub(r"\*dst\+\+=(.*?);", r"DG_BYTE(\1);", s)
    # Match RECALCF_ADD_CURSOR at byte boundaries, including escaped dollars.
    s = s.replace("src=literal(doc_e->tag);", "src=literal(doc_e->tag);char *base=src;")
    end = s.index("}", s.index("while (ch=*src++) {"))
    s = s[:end] + "if(mark && src-base==doc->cur_col)DG_BYTE(5);\n" + s[end:]
    save(
        "docguestsave",
        "GDocEntry *doc_e=e;char *src;I64 ch;\n" + s + "default:return -1;}\n",
    )
    # Text and entry operations use the task's guest record for default arguments.
    service = [
        ("DocPrint", 2, 6, "return (U32)GDocPrint(doc,(U8*)literal(b),4,args+1);"),
        (
            "DocPrintAtomic",
            2,
            6,
            "GDocPrintAtomic(doc,(U8*)literal(b),4,args+1);return 0;",
        ),
        ("DocNew", 0, 2, "return (U32)GDocNew(a?literal(a):NULL,b);"),
        ("DocDel", 1, 1, "dgForget(doc);GDocDel(doc);return 0;"),
        ("DocPutS", 2, 2, "return (U32)GDocPutS(doc,literal(b));"),
        ("DocPut", 0, 1, "return (U32)(a?GDocPut(a):dgAppendTarget(0));"),
        ("DocDisplay", 0, 1, "return (U32)GDocDisplay(a);"),
        ("DocBorder", 0, 1, "return (U32)GDocBorder(a);"),
        ("DocSize", 1, 1, "return GDocSize(doc);"),
        ("DocEntrySize", 2, 2, "return GDocEntrySize(dgEntry(b));"),
        ("DocTop", 0, 1,
         'if(dgSyncLayout(doc))return isoRoutine("DocTop",a,0,0,0,0,0);GDocTop(doc);return 0;'),
        ("DocBottom", 0, 1,
         'if(dgSyncLayout(doc))return isoRoutine("DocBottom",a,0,0,0,0,0);'
         'if(dgOutput(doc))Fs->page=0;GDocBottom(doc);return 0;'),
        (
            "DocClear",
            0,
            2,
            "if(dgOutput(doc))clearDocOutput(doc);GDocBottom(doc);GDocDelToEntry(doc,NULL,b);return 0;",
        ),
        ("DocRst", 2, 2, "GDocRst(doc,TRUE);return 0;"),
        (
            "DocScanLine",
            2,
            4,
            "I64 column=0;GDocEntry *end=NULL;U8 *res=GDocScanLine(doc,(GDocEntry*)(U32)b,&column,&end);if(c)memoryAccess(MEM_UPDATE,c,8,column,'=',0);if(d)memoryAccess(MEM_UPDATE,d,8,(U32)end,'=',0);return (U32)res;",
        ),
        ("DocDump", 1, 2, "GDocDump(doc);return 0;"),
        (
            "DocSave",
            1,
            2,
            "I64 size=0;U8 *s=GuestDocSave(a,&size);if(b)memoryAccess(MEM_UPDATE,b,8,size,'=',0);return (U32)s;",
        ),
        ("DocRead", 0, 2, "return (U32)GDocRead(a?literal(a):NULL,b,TRUE);"),
        ("DocWrite", 1, 2, "return GDocWrite(doc,b);"),
        (
            "DocLoad",
            3,
            3,
            "U8 *src=checked(b,c,0);if(!src)return 0;I64 n=StrLen(literal(b));if(memoryFault||n>c)return 0;dgLoadLive(doc,src,c,n<c);return 0;",
        ),
        ("DocEntryDel", 2, 2, "if(a!=b)GDocEntryDel(doc,(GDocEntry*)(U32)b);return 0;"),
        (
            "DocInsEntry",
            2,
            2,
            "GDocEntry *p=dgEntry(b);if(p&&(!p->next||p->next==b)&&(!p->last||p->last==b))GDocInsEntry(doc,p);return 0;",
        ),
        ("DocEntryNewBase", 2, 6, "return (U32)GDocEntryNewBase(doc,b,c,d,e,f);"),
        (
            "DocEntryNewTag",
            3,
            3,
            "GDocEntry *p=dgEntry(b);return p?(U32)GDocEntryNewTag(doc,p,literal(c)):0;",
        ),
        ("DocDelToNum", 2, 2, "GDocDelToNum(doc,b);return 0;"),
        ("DocDelToEntry", 3, 3, "GDocDelToEntry(doc,(GDocEntry*)(U32)b,c);return 0;"),
        ("DocCursor", 0, 2, "return GDocCursor(a,doc);"),
        ("DocHighlightCursor", 0, 2, "return GDocHighlightCursor(a,doc);"),
        ("DocScroll", 0, 2, "return GDocScroll(a,doc);"),
        ("DocCharDist", 3, 3, "return GDocCharDist(doc,b,c);"),
        ("DocEntryCopy", 2, 2, "return (U32)GDocEntryCopy(doc,dgEntry(b));"),
        (
            "DocInsDoc",
            2,
            2,
            "GDoc *src=dgCheck(b,0);if(src&&src!=doc&&GDocBinsValidate(src,FALSE)){GDocInsDoc(doc,src);if(dgOutput(doc)){U8 *s=GuestDocSave(b,NULL);if(s){terminalDocCopy(src,(char*)s);Free(s);}}}return 0;",
        ),
        (
            "IsEditableText",
            1,
            1,
            "GDocEntry *p=dgEntry(a);return p&&GIsEditableText(p);",
        ),
        ("DocRecalc", 1, 2,
         'if(!(b&~RECALCF_HAS_CURSOR) && dgSyncLayout(doc))'
         'return isoRoutine("DocRecalc",a,b,0,0,0,0);return GDocRecalc(doc,b);'),
        ("DocBinsValidate", 1, 1, "GDocBinsValidate(doc,FALSE);return 0;"),
    ]
    service.extend(
        [
            ("PortFormClass", 2, 3, "return (U32)formClass(a,literal(b),c);"),
            ("PortFormScan", 2, 2, "return formScan(doc,dgEntry(b));"),
            ("PortFormBind", 4, 4, "return formBind(doc,dgEntry(b),c,d);"),
            ("PortFormEdit", 3, 3, "return formEdit(doc,b,c);"),
            ("PortFormPaint", 2, 3, "return formPaint(doc,b,c);"),
        ]
    )
    import godjobs

    godjobs.emit()
    service.extend(
        [
            ("PortBibleTrees", 1, 1, "return bookTrees(doc);"),
            ("PortBiblePage", 2, 2, "bookPage(doc,b);return 0;"),
            ("PortBibleMove", 2, 2, "bookMove(doc,b);return 0;"),
            ("PortMacroRun", 2, 3, "return runMacro(doc,b,c);"),
            ("PortCodeCheck", 1, 1, "return checkEdSource(doc);"),
            ("PortUndoSave", 2, 2, "return dgUndoSave(doc,b);"),
            ("PortUndoLoad", 2, 2, "return dgUndoLoad(doc,b);"),
            ("PortDocFilter", 3, 3, "return GDocFilter(doc,b,c);"),
            ("PortDocBulkLayout", 1, 2, "return dgBulkLayout(doc,b);"),
        ]
    )
    names = []
    calls = []
    for id, (name, n, m, body) in enumerate(service, 1150):
        if name == "PortDocFilter": id=3890
        if name == "PortDocBulkLayout": id=3894
        if name in ("PortUndoSave", "PortUndoLoad"):
            id = 3805 if name == "PortUndoSave" else 3806
        void = int(
            name
            in "DocPrint DocPrintAtomic DocPutS DocDel DocTop DocBottom DocClear DocRst DocDump DocLoad DocBinsValidate DocEntryDel DocInsEntry DocDelToNum DocDelToEntry DocInsDoc".split()
        )
        names.append(f'{{"{name}",{id},{n},{m},{void}}},')
        pre = ""
        if name == "DocEntryDel":
            pre = "GDoc *doc=dgCheckQueue(a,b,0);if(!doc||!b)return 0;"
        elif name == "DocScanLine":
            pre = "GDoc *doc=dgCheck(a,b);if(!doc||!b)return 0;"
        elif name in ["DocCursor", "DocHighlightCursor", "DocScroll"]:
            pre = "GDoc *doc=b?dgCheck(b,0):GDocPut(0);if(!doc)return 0;"
        elif name in ["DocInsEntry", "DocEntryNewBase"]:
            pre = "GDoc *doc=dgInsertionTarget(a);if(!doc)return 0;"
        elif name in ["DocPrint", "DocPrintAtomic", "DocPutS"]:
            pre = "GDoc *doc=dgAppendTarget(a);if(!doc)return 0;"
        elif name in ["DocInsDoc", "DocTop", "DocBottom", "DocClear"]:
            pre = "GDoc *doc=a?dgCheck(a,0):GDocPut(0);if(!doc)return 0;"
        elif name not in [
            "DocNew",
            "DocRead",
            "DocSave",
            "DocDisplay",
            "DocBorder",
            "DocPut",
            "IsEditableText",
            "PortFormClass",
        ]:
            pre = "GDoc *doc=dgCheck(a,0);if(!doc)return 0;"
        calls.append(f"case {id}:{{{pre}{body}}}")
    save("docguestlib", "\n".join(names) + "\n")
    save("docguestcalls", "\n".join(calls) + "\n")
    Path("docguest-ports.json").write_text(
        json.dumps({k: " ".join(v) for k, v in dg_ports.items()}, indent=2) + "\n"
    )


emit_dg()
