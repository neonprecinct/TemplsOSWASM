"""Lower DolDoc parser, entry queue, text attributes and link handling from V5.03.
The C adapter supplies a bounded arena and an identifier/punctuation lexer.
"""


def lower_docs():
    def doc(unit, name):
        return fn("Adam/DolDoc/" + unit, name)

    kh = Path("T/Kernel/KernelA.HH").read_text("latin1")
    defs = re.findall(
        r"^#define (?:DOCT_|DOCEf_|DOCEF_|ATTRf_)\w+\s+(?:0x[\da-fA-F]+|[0-9]+|ATTRf_\w+)\b",
        kh,
        re.M,
    )
    defs += re.findall(r"^#define LK_\w+\s+\d+", src("Adam/DolDoc/DocLink"), re.M)
    colors = re.findall(
        r"([A-Z]+)\\0",
        src("Kernel/KDefine").split('DefineLstLoad("ST_COLORS",')[1].split(");")[0],
    )
    defs += [
        f"#define DOC_COLOR_{a} {colors.index(b)}"
        for a, b in re.findall(r"^#define DOC_COLOR_(\w+)\s+(\w+)", kh, re.M)
    ]
    init = doc("DocInit", "DocInit")
    data = "\n".join(defs) + "\n"
    for name in ("ST_DOC_CMDS", "ST_DOC_FLAGS", "ST_LINK_TYPES", "ST_COLORS", "ST_RAW_TYPES"):
        st = init
        if name == "ST_COLORS":
            st = src("Kernel/KDefine")
        elif name == "ST_RAW_TYPES":
            st = src("Compiler/CInit")
        data += (
            "static char "
            + name
            + "[]="
            + st.split('DefineLstLoad("' + name + '",')[1].split(");")[0]
            + ";\n"
        )
    data += (
        "static char ddDefaults[]="
        + init.split("cc=CmpCtrlNew(")[1].split(",CCF_")[0]
        + ";\n"
    )
    save("docsdefs", data)
    s = doc("DocPlain", "PrsDocFlagSingle")
    s = (
        s.replace("  CHashGeneric *tmph;", "")
        .replace(
            "cc->token==TK_IDENT &&\n\t(tmph=HashFind(cc->cur_str,doldoc.hash,DHT_DOC_FLAG))",
            "cc->token==DD_ID && (res=ddLookup(cc->cur_str,ST_DOC_FLAGS))>=0",
        )
        .replace("    res=tmph->user_data0;", "")
    )
    s += doc("DocPlain", "PrsDocFlags")
    s = (
        s.replace("CCmpCtrl", "DdLex")
        .replace("Lex(cc)", "ddNext(cc)")
        .replace(
            "BEqu(_de_flags,res,turn_on);",
            "if(turn_on)*_de_flags|=1LL<<res;else *_de_flags&=~(1LL<<res);",
        )
        .replace(
            "BEqu(_type,res,turn_on);",
            "if(turn_on)*_type|=1U<<res;else *_type&=~(1U<<res);",
        )
    )
    s += "\nstatic void DocInit(){DdLex input={.p=ddDefaults},*cc=&input; I64 i; ddNext(cc);"
    r = init[
        init.index("  while (cc->token==TK_IDENT)") : init.index("  CmpCtrlDel(cc);")
    ]
    s += (
        r.replace("TK_IDENT", "DD_ID")
        .replace(
            "if (tmph=HashFind(cc->cur_str,doldoc.hash,DHT_DOC_CMD)) {\n      i=tmph->user_data0;",
            "if ((i=ddLookup(cc->cur_str,ST_DOC_CMDS))>=0) {",
        )
        .replace("Lex(cc)", "ddNext(cc)")
        .replace("if (cc->token==';')", "if (cc->token==';'||i<0)")
        + "}\n"
    )
    r = doc("DocNew", "DocEntryNewBase")
    r = (
        re.sub(r"=0(?=[,)])", "", r)
        .replace("CAlloc(sizeof(CDocEntryBase),doc->mem_task)", "ddAlloc(doc)")
        .replace("type.u8[0]", "type&255")
    )
    s += r
    r = doc("DocNew", "DocInsEntry")
    s += (
        "\nstatic void DocInsEntry(CDoc*doc,CDocEntry*doc_e){CDocEntry*doc_ce=doc->cur_entry;"
        + r[r.index("  doc_e->x=") : r.index("  MemCpy(")]
        + r[
            r.index("  if (doc_ce->type_u8==DOCT_TEXT && doc->cur_col>=") : r.index(
                "  DocRemSoftNewLines"
            )
        ].replace("QueIns", "ddInsert")
        + "}\n"
    )
    r = doc("DocPlain", "PrsDollarCmd")
    s += """static CDocEntry *PrsDollarCmd(CDoc *doc,char *st){
   I64 i,j,attr=DOC_DFT; CDocEntry*doc_e;
   DdLex input={.p=st},*cc=&input;
   if(ddNext(cc)!=DD_ID)return NULL;
   if((i=ddLookup(cc->cur_str,ST_DOC_CMDS))<0){
    if((attr=ddLookup(cc->cur_str,ST_COLORS))<0)return NULL;
    i=DOCT_FOREGROUND;
   }
 """
    s += (
        r[r.index("      Lex(cc); //skip cmd") : r.index("      doc_e->raw_type=")]
        .replace("Lex(cc)", "ddNext(cc)")
        .replace("CAlloc(sizeof(CDocEntry),doc->mem_task)", "ddAlloc(doc)")
    )
    s += "PrsDocFlags(cc,&doc_e->de_flags,&doc_e->type); switch(i){\n"
    s += (
        r[r.index("case DOCT_PAGE_LEN:") : r.index("#assert DOCT_ERROR")]
        .replace("Lex(cc)", "ddNext(cc)")
        .replace("LexExpressionI64(cc)", "ddNum(cc)")
    )
    s += """case DOCT_CURSOR_MOVEMENT:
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
"""
    # The short-lived parser stores the two DocPlain macro strings in its
    # arena. GDocPutS transfers independent copies to the guest task heap.
    for side in ("left", "right"):
        macro = f"doc_e->{side}_macro"
        begin = r.index(f"      {macro}=StrNew")
        end = r.index("} else", begin)
        fields = r[begin:end].replace(
            "StrNew(st2,doc->mem_task)", "ddCopy(doc,cc->cur_str,StrLen(cc->cur_str))"
        ).replace("Free(st2);", "").replace(f"StrNew({macro},doc->mem_task)", macro)
        s += f"       if((i==DOCT_MACRO || i==DOCT_SPRITE || i==DOCT_BTTN) && flag==DOCEf_{side.upper()}_MACRO){{" + fields + "}\n"
    s += """     }
     ddNext(cc);
   }
   return doc_e;
 }\n"""
    r = doc("DocPutS", "DocPutS")
    s += """static CDocEntry *DocPutS(CDoc *doc, char*st) {
 char *ptr=st,*ptr2,*ptr3,*ptr4,*st2;
 I64 ch,j;
 CDocEntry *doc_e=NULL,*res=NULL;
 int char_bmp=doc->plain;
 """
    a = r[r.index("  while (*ptr) {") : r.index("    if (!ch) {")]
    s += a.replace(
        "!Bt(char_bmp,ch) || ch==CH_CURSOR && doc->flags&DOCF_NO_CURSOR",
        "!ddStop(char_bmp,ch)",
    ).replace("while (*ptr) {", "while (*ptr && !doc->full) {")
    s += """if((j=ptr-ptr2)){
  doc_e=DocEntryNewBase(doc,DOCT_TEXT,0,0,0,0);
  doc_e->tag=ddCopy(doc,ptr2,j);doc_e->max_col=j;DocInsEntry(doc,doc_e);
 }
 if(!ch) break;
 """
    a = r[r.index("      switch (ch) {") : r.index("  if (unlock)")].rstrip()
    a = (
        a[: a.index("      if (doc->flags & DOCF_DBL_DOLLARS)")]
        + """      doc_e->tag="$";
 """
        + a[a.index("      DocInsEntry(doc,doc_e);\n\t    } else {") :]
    )
    a = (
        a.replace(
            "st2=MAlloc(ptr-ptr2+1);",
            "st2=ddTmp; if(ptr-ptr2>=sizeof(ddTmp)){*ptr++=36;break;}",
        )
        .replace("Free(st2);", "")
        .replace("'$$'", "'$'")
        .replace("CH_CURSOR", "5")
    )
    a = a.replace("|doc->settings_head.dft_text_attr<<8);", ",0,0,0,0);")
    # One trailing brace belongs to the original if(ch) branch.
    s += a[:-1] + "\n return res;}\n"
    r = doc("DocRecalc", "DocTmpAttr")
    a = r[r.index("    switch (doc_e->type_u8)") : r.index("  doc_e->type.u8[1]")]
    a = re.sub(r"tmp_u32_attr.u8\[1\]\|=(.*?);", r"tmp_u32_attr|=(\1)<<8;", a)
    s += (
        """static I64 DocTmpAttr(CDoc*doc, CDocEntry*doc_e,I64 cur_u8_attr){
   U32 tmp_u32_attr=(cur_u8_attr&0xf0)<<8;
 """
        + a
        + """return tmp_u32_attr|(doc_e->type&0xFFFF0000);
 }\n"""
    )
    # V5.03 resolves LX, CX and RX before applying the CM offset.
    # The terminal always uses its live width, with zero tag length.
    xy = doc("DocRecalc", "DocRecalcXY")
    start = xy.index("  } else {", xy.index("if (doc_e->de_flags & DOCEF_MARGIN_REL_X)"))
    x = xy[start + len("  } else {") : xy.index("  }", start + 4)]
    s += ("static int ddCursorX(int x,int width,U32 flags){int x0=0,k=0;"
          + x.replace("doc_e->de_flags", "flags") + "  return x;\n}\n")
    # A non-page-relative border callback uses the same window
    # anchors as the source's DocRecalcXY.
    start = xy.index("    if (doc_e->de_flags & DOCEF_TOP_Y)", xy.index("  } else {", xy.index("if (doc_e->de_flags & DOCEF_PAGE_REL_Y)")))
    y = xy[start : xy.index("  }", start)]
    s += ("static int ddCursorY(int y,int height,U32 flags){int y0=0;"
          + y.replace("doc_e->de_flags", "flags") + "  return y;\n}\n")
    r = doc("DocRecalc", "DocRecalc")
    a = r[r.index("      case DOCT_INDENT:") : r.index("      case DOCT_CURSOR_MOVEMENT:")]
    a = a.replace("goto rc_start_of_line;", "break;")
    s += """static void DocRecalc(CDoc*doc,CDocEntry*doc_e,DdSettings*s){
 I64 cur_u8_attr=s->cur_text_attr,i;
 switch(doc_e->type_u8){
 """ + a + "}}\n"
    # A menu viewer borrows the parsed queue for one paint. Carry over
    # DocRecalc's subtree walk, including nested absolute indent changes.
    first = r.index("      if (doc_e->de_flags & DOCEF_TREE) {", r.index("if (D<=best_d"))
    last = r.index("\n    }\n\n    doc_e2=doc_e->next;", first)
    tree = r[first:last].replace("doc_e2!=doc", "doc_e2!=&doc->head")
    s += """static void ddRecalcTree(CDoc*doc,CDocEntry*doc_e,DdSettings*s){
 CDocEntry *doc_e2;
 Bool tree_collapsed;
 I64 i,j;
 """ + tree + "\n}\n"
    # Use DocCollapse's entry walk before the viewer's normal layout
    # pass. Its compact list uses the embedded head as the sentinel.
    r = doc("DocRecalcLib", "DocCollapse")
    a = r[r.index("  doc_e=doc->head.next;"):r.index("  DocRecalc(doc);")]
    a = a.replace("doc_e!=doc", "doc_e!=&doc->head").replace(
        "BEqu(&doc_e->de_flags,DOCEf_CHECKED_COLLAPSED,collapse);",
        "doc_e->de_flags=(doc_e->de_flags&~DOCEF_CHECKED_COLLAPSED)|"
        "(collapse ? DOCEF_CHECKED_COLLAPSED : 0);",
    )
    s += "static void ddCollapse(CDoc*doc,Bool collapse){CDocEntry *doc_e;\n" + a + "}\n"
    r = doc("DocLink", "DocEntryLink")
    s += (
        r.replace("U8 *DocEntryLink", "char *DocEntryLink")
        .replace("StrNew(doc_e->aux_str,doc->mem_task)", "doc_e->aux_str")
        .replace("StrNew(doc_e->tag,doc->mem_task)", "doc_e->tag")
    )
    r = doc("DocLink", "EdLinkCvt")
    s += """static int EdLinkCvt(char *st,char**_filename,char**_needle_str,I64*_num){
 char *ptr,*needle_str=NULL,*filename2;I64 num=1,res;
 """ + r[r.index("  res=LK_FILE;") : r.index("      case LK_MAN_PAGE:")].replace(
        'DefineMatch(st,"ST_LINK_TYPES",LMF_IGNORE_CASE)', "ddLookup(st,ST_LINK_TYPES)"
    )
    s += (
        r[r.index("      case LK_FILE_LINE:") : r.index("  if (res>=0)")]
        .replace("Str2I64", "decimal")
        .replace("StrNew(ptr+1)", "ptr+1")
    )
    s += """*_filename=filename2;*_needle_str=needle_str;*_num=num; return res;}"""
    r = doc("DocFind", "DocFind")
    r = (
        r.replace("start_line_num=I64_MIN", "start_line_num")
        .replace("U8 *needle,I64 match=1", "char *needle,I64 match")
        .replace("U8 *ptr;", "char *ptr;")
    )
    r = (
        r[: r.index("    unlock=DocLock(")]
        + """    res=TRUE;doc_e=haystack_doc->head.next;
 """
        + r[r.index("    if (res) {") : r.index("    if (!res) DocBottom")]
        + """  }return res;}
 """
    )
    s += r.replace("doc_e!=haystack_doc", "doc_e!=&haystack_doc->head").replace(
        "StrIMatch", "ddFind"
    )
    r = doc("DocFind", "DocAnchorFind")
    s += (
        (
            r[: r.index("    unlock=DocLock")]
            + r[r.index("    doc_e=") : r.index("    if (!res) DocBottom")]
            + "} return res;}"
        )
        .replace("doc_e!=haystack_doc", "doc_e!=&haystack_doc->head")
        .replace("U8 *needle_str", "char *needle_str")
        .replace(
            "if (!StrCmp(needle_str,doc_e->aux_str))",
            "if (doc_e->aux_str && equal(needle_str,doc_e->aux_str))",
        )
    )
    s = (
        s.replace("CDoc *", "DdDoc *")
        .replace("CDoc*", "DdDoc*")
        .replace("CDocEntry", "DdEntry")
    )
    s = s.replace("}I64 PrsDocFlags", "}\nI64 PrsDocFlags").replace(
        "}Bool DocFind", "}\nBool DocFind"
    )
    s = re.sub(r"(?m)^ *(I64|U0|DdEntry \*|char \*|Bool)(?= *\w+\()", r"static \1", s)
    save("docscode", s + "\n")


lower_docs()


def lower_directory():
    """Produce an in-memory linked list of 64-byte RedSea records for Dir."""

    def disk(unit, function):
        return fn("Kernel/BlkDev/" + unit, function)

    def dir_a(name):
        return disk("DskDirA", name).replace("CDirEntry", "DdFile")

    s = """// V5.03 DskDirA, DskDirB, DskFind, DskStrA, FileSysRedSea and list sorting.
typedef struct DdFile {
  struct DdFile *next,*sub;
  char *full_name;
  union { CDirEntry record; struct { U16 attr; char name[38]; U64 clus,size,date; }; };
} DdFile;
_Static_assert(sizeof(CDirEntry)==64, "RedSea on-disk directory record");
static void Free(U8*);
static U8 *MAlloc(I64, CTask*);
"""
    s += dir_a("DirEntryDel").replace("Free(tmpde", "Free((U8*)tmpde")
    s += dir_a("DirTreeDel")
    s += (
        dir_a("DirEntryCompareName")
        .replace("U8 buf", "char buf")
        .replace("CDIR_FILENAME_LEN", "38")
        .replace("StrCmp(buf", "StrCmp((U8*)buf")
        .replace(",buf4))", ",(U8*)buf4))")
        .replace(",buf2);", ",(U8*)buf2);")
    )
    s += (
        fn("Kernel/KDataTypes", "LinkedLstCnt")
        .replace("U8 **_lst", "DdFile *_lst")
        .replace("_lst=*_lst;", "_lst=_lst->next;")
        .replace("LinkedLstCnt", "ddLinkedLstCnt")
    )
    # Wasm32 uses four-byte pointers in the sort array. Keep the original
    # partitioner and comparator. A spare leading slot covers --right.
    r = fn("Kernel/QSort", "QSortI64")
    s += """static void ddSwap(DdFile**a,DdFile**b){DdFile*tmp=*a;*a=*b;*b=tmp;}
"""
    r = r.replace("I64 *base", "DdFile **base").replace(
        "I64 e1,I64 e2", "DdFile *e1,DdFile *e2"
    )
    s += (
        r.replace("I64 i,*left,*right,pivot;", "I64 i;DdFile **left,**right,*pivot;")
        .replace("SwapI64", "ddSwap")
        .replace("1<i<num", "1<i && i<num")
        .replace("QSortI64", "ddQuickSort")
    )
    r = dir_a("DirFilesSort")
    r = (
        r[: r.index("      switch [key]")]
        + "      ddQuickSort(sort_buf,cnt,&DirEntryCompareName);\n"
        + r[r.index("      tmpde=sort_buf[0];") :]
    )
    r = (
        r.replace("LinkedLstCnt", "ddLinkedLstCnt")
        .replace(
            "sort_buf=MAlloc(cnt*sizeof(U8 *));",
            "sort_buf=(DdFile**)MAlloc((cnt+1)*sizeof(DdFile*),NULL);if(!sort_buf)return;sort_buf++;",
        )
        .replace("Free(sort_buf);", "Free((U8*)(sort_buf-1));")
    )
    s += r
    r = disk("DskStrA", "FilesFindMatch")
    r = (
        r[: r.index("  U8 *mask1")]
        + """  char mask1[512],mask2[512],*ptr,*test_name1,*test_name2;
    char first[512],second[512];
    if (tn_len>=512||mask_len>=512)return FALSE;
"""
        + r[r.index("  Bool res=FALSE;") : r.index("\t  if (Bt(&fuf_flags")]
        + r[
            r.index("\t    res=TRUE;\n\t}\n      }\n    } else") : r.index(
                "  Free(test_name1);"
            )
        ]
        + " return res;}"
    )
    r = (
        r.replace("fuf_flags=0", "fuf_flags")
        .replace("U8 *", "char *")
        .replace("test_name1=MAlloc(tn_len+1);", "test_name1=first;")
        .replace("test_name2=MAlloc(tn_len+1);", "test_name2=second;")
    )
    s += r.replace("WildMatch(ptr,mask2", "ddWild(ptr,mask2")
    # The ISO files have already been expanded. Allow original .Z masks as
    # well as their uncompressed equivalents.
    r = disk("FileSysRedSea", "RedSeaFilesFind")
    s += (
        """
static DdFile *RedSeaFilesFind(char *files_find_mask,I64 fuf_flags,char *dir){
  int b=readDirectory(dir); if(!b)return NULL;
  CDrv *volume=pathDrive(dir);
  CDirEntry *base=volume==&fatDrive?fatEntries(b):(CDirEntry*)(driveBytes(volume)+b*512);
  if(!base)return NULL;
  CDirEntry *ptr=base,*end=ptr+ptr->size/64;
  DdFile *tmpde,*res=NULL;
  I64 ch;
"""
        + r[r.index("    while (TRUE) {") : r.index("\ttmpde=CAlloc(")].replace(
            "while (TRUE)", "while (ptr<end)"
        )
        + """
    tmpde=(DdFile*)MAlloc(sizeof(DdFile),NULL);
    if(!tmpde)goto failed;
    tmpde->record=*ptr;tmpde->sub=NULL;
    char *path=(char*)MAlloc(StrLen(dir)+StrLen(tmpde->name)+5,NULL);
    if(!path){Free((U8*)tmpde);goto failed;}
    StrCpy(path,pathDrive(dir)==&drive?"T:":"");StrCpy(path+StrLen(path),dir);
    pathAppendSlash(path);
    StrCpy(path+StrLen(path),tmpde->name);
    tmpde->full_name=path;
    if(tmpde->name[0]=='.'&&tmpde->attr&RS_ATTR_DIR){tmpde->size=0;tmpde->date=base->date;}
    if("""
        + r[r.index("FilesFindMatch(tmpde->full_name") : r.index("    Free(buf);")]
        .replace("ptr(U8 *)+=CDIR_SIZE;", "ptr++;")
        .replace("\t}\n      }\n      ptr++;", "      }\n      ptr++;")
        + """
  return res;
failed: DirTreeDel(res);message("Directory allocation failed");return NULL;
}
"""
    )
    r = disk("DskFind", "FilesFind2")
    r = (
        r[: r.index("    case FSt_FAT32:")]
        + r[r.index("    default:") : r.index("    if (fuf_flags&(")]
        + "  }return res;}"
    )
    s += (
        r.replace("CDirEntry", "DdFile")
        .replace(
            "U8 *files_find_mask,I64 fuf_flags",
            "char *files_find_mask,I64 fuf_flags,char*dir",
        )
        .replace("Fs->cur_dv", "&drive")
        .replace("  DrvChk(dv);", "")
        .replace("files_find_mask,fuf_flags);", "files_find_mask,fuf_flags,dir);")
        .replace("SK_NAME", "0")
        .replace(
            'PrintErr("File System Not Supported\\n");',
            'message("File system not supported");',
        )
    )
    r = disk("DskFind", "FilesFind")
    s += """
static DdFile* FilesFind(char *files_find_mask){
 DdFile*res;char dir[512],mask[512];I64 fuf_flags=0;
 char abs[512];
 if(fileNameAbs(files_find_mask,abs) && readContext(abs,dir,mask)>=0){
   if(!*mask)StrCpy(mask,"*");
""" + r[r.index("    res=FilesFind2(dirc->mask") :].replace(
        "dirc->mask,fuf_flags", "mask,fuf_flags,dir"
    ).replace("    DirContextDel(dirc);", "")
    # Reduce the full_name path of the output primitives. Use typed
    # directory targets rather than interpreting arbitrary document macros.
    for op, arg in [("PutFileLink", "filename"), ("PutDirLink", "dirname")]:
        r = dir_a(op)
        text = r[r.index("  if (!" + arg + ")") : r.index("  if (IsRaw)")]
        # The labels in Dir always use an explicit full name, no line suffix.
        s += f"\nstatic void {op}(char*{arg},char *full_name){{" + text
        if op == "PutFileLink":
            assert 'A=\\"FI:%s\\"' in r
            s += "ddDirectoryLink(filename,full_name,0);}"
        else:
            assert "Dir;\\n" in r
            s += "ddDirectoryLink(dirname,full_name,1);}"
    r = disk("DskDirB", "Dir")
    body = (
        r[r.index("  CDirEntry *tmpde1") : r.index("  if (!(st=DirCur))")]
        .replace("CDirEntry", "DdFile")
        .replace("U8 *st;", "char st[512];")
    )
    body += """  if(tmpde1){
      StrCpy(st,tmpde1->full_name);
""" + r[r.index('      StrLastRem(st,"/");') : r.index('      "$$MA,T=')].replace(
        'StrLastRem(st,"/");', 'StrLastRem(st,"/",NULL);'
    )
    body += """  ddDirectoryHead(st,full,csize,c);
""" + r[r.index("      while (tmpde1) {") : r.index("\tif (full)\n\t  ")]
    body += """
    ddDirectoryRow(tmpde1->date,tmpde1->size,tmpde1->clus,full,csize,c);
""" + r[
        r.index("\tif (tmpde1->attr") : r.index("    Free(st);\n  }\n  return res;")
    ].replace(
        "'\\n';", "RawPutChar(10);"
    ).replace(
        '"No matching entries\\n";', 'puts1("No matching entries\\n");'
    )
    s += "\nstatic I64 DirList(char*files_find_mask,int full){" + body + "return res;}"
    s = (
        s.replace("}U0", "}\nU0")
        .replace("}I64", "}\nI64")
        .replace("}Bool", "}\nBool")
        .replace("}DdFile", "}\nDdFile")
    )
    s = re.sub(r"(?m)^(U0|Bool|I64|DdFile \*)", r"static \1", s)
    save("docsdir", s + "\n")


lower_directory()
