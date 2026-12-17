"""Adapt the 5.03 collections. Guest link fields are packed 64-bit offsets.

KDataTypes uses compiler intrinsics to splice queues. KHashA is assembly.
Their Wasm equivalents are in containers.h and excluded from the HolyC ledger.
"""

import json


def lower_containers():
    kd, kh, dk = "Kernel/KDataTypes", "Kernel/KHashB", "Kernel/KDefine"
    ports, defs, calls, defaults = {}, {}, [], []
    body = []

    def source(unit, name):
        ports.setdefault(unit, []).append(name)
        return "static " + unlocked(fn(unit, name))

    def add(s):
        body.append(s)

    def expose(name, n, expression, optional=(), void=False):
        idx = 950 + len(defs)
        defs[name] = f'{{"{name}",{idx},{n},{n+len(optional)},{int(void)}}},'
        body = (
            expression if expression.startswith("{") else "return " + expression + ";"
        )
        calls.append(f"case {idx}: " + body)
        for j, x in enumerate(optional, n):
            if x:
                defaults.append(
                    f"if(built[j].id=={idx} && n=={j}){{integer({x});n++;}}"
                )

    header = Path("T/Kernel/KernelA.HH").read_text("latin1")
    constants = re.findall(
        r"^#define\s+(HT[TtfFG]_\w+|QUE_VECT_U8_CNT|TASK_HASH_TABLE_SIZE)\s+(-?\d+\b|0x[\da-fA-F]+\b|\(1<<10\))",
        header,
        re.M,
    )
    save(
        "containersconstants",
        "\n".join(f"#ifndef {k}\nenum {{ {k}={v} }};\n#endif" for k, v in constants)
        + "\n",
    )
    save("containersnames", "\n".join(f'{{"{k}",{v}}},' for k, v in constants) + "\n")
    # Checked links can be narrowed to C pointers once during each traversal.
    for action in ["Del", "Copy", "Cnt", "Size"]:
        name = "LinkedLst" + action
        s = (
            source(kd, name)
            .replace("U8 **_lst", "GLink *_lst")
            .replace("mem_task=NULL", "mem_task")
        )
        s = s.replace("U8 **tmpl;", "GLink *tmpl;").replace(
            "=*_lst;", "=(GLink*)(U32)_lst->next;"
        )
        s = s.replace("Free(_lst)", "Free((U8*)_lst)").replace(
            "MSize2(_lst)", "MSize2((U8*)_lst)"
        )
        if action == "Copy":
            s = s.replace("U8 *res=NULL,**tmpl=&res;", "GLink res={0},*tmpl=&res;")
            s = s.replace(
                "tmpl=*tmpl=MAllocIdent(_lst,mem_task);",
                """tmpl->next=(U32)MAllocIdent((U8*)_lst,mem_task);
    if(!tmpl->next){LinkedLstDel((GLink*)(U32)res.next);return NULL;}
    tmpl=(GLink*)(U32)tmpl->next;
    tmpl->next=0;""",
            ).replace("return res;", "return (U8*)(U32)res.next;")
        add(s)
        if action == "Del":
            expose(name, 1, "{LinkedLstDel(checkedChain(a,TRUE));return 0;}", void=True)
        elif action == "Copy":
            expose(name, 1, "b?0:(U32)LinkedLstCopy(checkedChain(a,TRUE),NULL)", (0,))
        else:
            expose(name, 1, f"{name}(checkedChain(a,FALSE))")

    expose(
        "QueInit", 1, "{GQueue *q=queueNode(a);if(q)queueInit(q);return 0;}", void=True
    )
    expose("QueIns", 2, "queueInsert(a,b,FALSE)", void=True)
    expose("QueInsRev", 2, "queueInsert(a,b,TRUE)", void=True)
    expose(
        "QueRem",
        1,
        "{GQueue *q=queueNeighbors(a);if(q)queueRem(q);return 0;}",
        void=True,
    )
    for action in ["Del", "Copy", "Cnt", "Size"]:
        name = "Que" + action
        s = (
            source(kd, name)
            .replace("CQue", "GQueue")
            .replace("querem=FALSE", "querem")
            .replace("mem_task=NULL", "mem_task")
        )
        s = re.sub(r"=(\w+->next)", r"=(GQueue*)(U32)\1", s)
        s = s.replace("Free(tmpq)", "Free((U8*)tmpq)").replace(
            "MSize2(tmpq)", "MSize2((U8*)tmpq)"
        )
        s = s.replace("QueRem(tmpq)", "queueRem(tmpq)").replace(
            "QueInit(res);", "if(!res)return NULL;\n  queueInit(res);"
        )
        s = re.sub(r"=MAllocIdent\((head|tmpq),", r"=(GQueue*)MAllocIdent((U8*)\1,", s)
        s = s.replace(
            "QueIns(tmpq1,res->last);",
            """if(!tmpq1){QueDel(res,FALSE);Free((U8*)res);return NULL;}
    queueIns(tmpq1,(GQueue*)(U32)res->last);""",
        )
        add(s)
        if action == "Del":
            expose(
                name,
                1,
                "{GQueue *q=queueChecked(a,TRUE,FALSE);if(q)QueDel(q,b);return 0;}",
                (0,),
                True,
            )
        elif action == "Copy":
            expose(
                name,
                1,
                "{GQueue*q=queueChecked(a,TRUE,TRUE);return !b&&q?(U32)QueCopy(q,NULL):0;}",
                (0,),
            )
        else:
            expose(
                name,
                1,
                "{GQueue*q=queueChecked(a,FALSE,FALSE);return q?" + name + "(q):0;}",
            )
    for action in ["New", "Put", "Del", "Get"]:
        name = "QueVectU8" + action
        s = (
            source(kd, name)
            .replace("CQueVectU8", "GVector")
            .replace("min_idx=0", "min_idx")
        )
        s = s.replace(
            "MAlloc(sizeof(GVector))", "(GVector*)MAlloc(sizeof(GVector),NULL)"
        )
        s = s.replace("QueInit(res);", "if(!res)return NULL;\n  queueInit(res);")
        s = s.replace("QueDel(v);", "QueDel((GQueue*)v,FALSE);").replace(
            "Free(v);", "Free((U8*)v);"
        )
        s = s.replace("idx-=v->min_idx;", "idx=(U64)idx-(U64)v->min_idx;")
        s = s.replace(
            "if (idx<0) return;", "if (idx<0 || (U64)idx>=sizeof region.arena) return;"
        )
        s = s.replace("if (!(0<=idx<v->total_cnt))", "if (idx<0||idx>=v->total_cnt)")
        fail = "return 0;" if action == "Get" else "return;"
        s = s.replace(
            "tmpv=tmpv->next;",
            f"""if(tmpv->node_cnt!=QUE_VECT_U8_CNT){{memoryFault=1;{fail}}}
      tmpv=vectorNode(tmpv->next);
      if(!tmpv){fail}""",
        )
        if action == "Put":
            s = s.replace(
                "} while (tmpv!=v);", "} while (tmpv!=v);\n    memoryFault=1;return;"
            )
            s = s.replace("tmpv=v->last;", "tmpv=(GVector*)(U32)v->last;")
            s = s.replace(
                "tmpv->node_cnt=0;",
                "if(!tmpv){memoryFault=1;return;}\n      tmpv->node_cnt=0;",
            )
            s = s.replace(
                "QueIns(tmpv,v->last);", "queueIns(tmpv,(GVector*)(U32)v->last);"
            )
        add(s)
    expose("QueVectU8New", 0, "(U32)QueVectU8New(a)", (0,))
    expose(
        "QueVectU8Put",
        3,
        "{GVector*v=vectorChecked(a);if(v)QueVectU8Put(v,b,c);return 0;}",
        void=True,
    )
    expose(
        "QueVectU8Del",
        1,
        "{if(a && queueChecked(a,TRUE,TRUE))QueVectU8Del((GVector*)(U32)a);return 0;}",
        void=True,
    )
    expose(
        "QueVectU8Get", 2, "{GVector*v=vectorChecked(a);return v?QueVectU8Get(v,b):0;}"
    )
    for kind, w, out in [("U8", 1, "b"), ("I64", 8, "q")]:
        for action in ["New", "Del", "Ins", "Rem", "Peek", "Flush", "Cnt"]:
            name = "Fifo" + kind + action
            s = (
                source(kd, name)
                .replace("CFifo" + kind, "GFifo")
                .replace("mem_task=NULL", "mem_task")
            )
            s = s.replace("  f=MAlloc(", "  f=(GFifo*)MAlloc(").replace(
                "f->buf=MAlloc(", "if(!f)return NULL;\n  f->buf=(U32)MAlloc("
            )
            s = s.replace(
                "f->mask=size-1;",
                "if(!f->buf){Free((U8*)f);return NULL;}\n  f->mask=size-1;",
            )
            s = s.replace("Free(f->buf);", "Free((U8*)(U32)f->buf);").replace(
                "Free(f);", "Free((U8*)f);"
            )
            s = s.replace("f->buf[", f"(({kind}*)(U32)f->buf)[")
            add(s)
            pre = "{GFifo *x=fifoChecked(a," + str(w) + ");if(!x)return 0;"
            if action == "New":
                expose(
                    name, 1, f"(!b||b==taskPtr(adam_task))&&powerOfTwoSize(a,{w})?"
                    f"(U32){name}(a,b?adam_task:NULL):0", (0,)
                )
            elif action in ("Del", "Flush"):
                expose(name, 1, pre + name + "(x);return 0;}", void=True)
            elif action in ("Peek", "Rem"):
                expose(
                    name,
                    2,
                    pre + f"""{kind} value;U8*p=checked(b,{w},1);
    if(!p||!{name}(x,&value))return 0;
    memcpy(p,&value,{w});return 1;""" + "}",
                )
            elif action == "Ins":
                expose(name, 2, pre + "return " + name + "(x,b);}")
            else:
                expose(name, 1, pre + "return " + name + "(x);}")
    save("containers", "\n".join(body) + "\n")
    body = []

    def hashunit(name, unit=kh):
        s = source(unit, name)
        s = re.sub("CHash(?:SrcSym|Generic|DefineStr)?\\b", "GHash", s).replace(
            "CHashTable", "GTable"
        )
        s = s.replace("task=NULL", "task")
        if name == "HashGenericAdd":
            s = s.replace("=0,", ",")
        s = s.replace("task->hash_table", "currentTable()").replace(
            "Fs->hash_table", "currentTable()"
        )
        s = s.replace(
            "HashFind(dname,currentTable(),HTT_DEFINE_STR)",
            "taskFind(dname,currentTable(),HTT_DEFINE_STR,sizeof(GHash))",
        )
        s = s.replace(
            "HashFind(name,currentTable(),HTT_FRAME_PTR)",
            "taskFind(name,currentTable(),HTT_FRAME_PTR,HASH_GENERIC)",
        )
        return s

    s = hashunit("HashTypeNum")
    add(
        s.replace("if (tmph)", "if (tmph && (tmph->type&HTG_TYPE_MASK))").replace(
            "Bsf(", "__builtin_ctz("
        )
    )
    s = hashunit("HashVal").replace(
        "switch [HashTypeNum(tmph)]", "switch (HashTypeNum(tmph))"
    )
    # Linked functions have a Wasm callable id in exe_addr. External
    # placeholders and shorter, untyped user records keep their own address.
    s = (
        s[: s.index("      return tmph(CHashExport")]
        + "      return MSize((U8*)tmph)>=__builtin_offsetof(GHash,sub_idx)?tmph->data:(U32)tmph;\n"
        + s[
            s.index("    case HTt_IMPORT_SYS_SYM:") : s.index(
                "      return tmph(CHashImport"
            )
        ]
        + s[s.index("    case HTt_DEFINE_STR:") :]
    )
    s = s[: s.index("      return tmph;")] + """    case HTt_GLBL_VAR:
      return (U32)tmph;
    case HTt_FUN:
      if(MSize((U8*)tmph)>=SYMBOL_SIZE &&
         !(((U8*)tmph)[SYMBOL_flags] & (1<<SYMBOL_EXTERN)))
        return getWorld((U8*)tmph+SYMBOL_exe_addr,8);
      return (U32)tmph;
    case HTt_REG:
      if(MSize((U8*)tmph)<HASH_BASE+2)return 0;
      return ((U8*)tmph)[24]|(((U8*)tmph)[25]<<8);
""" + s[s.index("    case HTt_KEYWORD:") :]
    add(
        s.replace(
            "tmph(GHash *)->user_data0",
            "MSize((U8*)tmph)>=HASH_GENERIC?tmph->user_data0:0",
        )
    )
    s = hashunit("HashTableNew").replace(
        "table=CAlloc",
        "if(!powerOfTwoSize(size,8))return NULL;\n  table=(GTable*)CAlloc",
    )
    s = s.replace(
        "table->body=CAlloc", "if(!table)return NULL;\n  table->body=(U32)CAlloc"
    ).replace(
        "table->mask=size-1;",
        "if(!table->body){Free((U8*)table);return NULL;}\n  table->mask=size-1;",
    )
    add(s)
    s = hashunit("HashDel")
    # Snapshot fields before freeing owned allocations. Only definitions
    # created in this module have source-symbol data, index and count.
    add(s[: s.index("  if (!(tmph->type")] + """
  U32 type=tmph->type;
  U64 str=tmph->str,data=0,index=0;
  I64 size=MSize((U8*)tmph);
  if ((type&HTT_DEFINE_STR) && size>=sizeof(GHash)) {
    data=tmph->data;
    index=tmph->sub_idx;
  } else if ((type&HTT_FILE) && size>=HASH_GENERIC)
    data=tmph->user_data0;
  if (!(type&HTT_DICT_WORD))guestFree(str);
  guestFree(index);
  guestFree(data);
  Free((U8*)tmph);
}""")
    s = hashunit("HashTableDel")
    s = s.replace("*tmph,*tmph1;", "*tmph;").replace(
        "tmph=table->body[i];",
        "if(!hashTableChecked((U32)table))return;\n    tmph=checkedHash(((U64*)(U32)table->body)[i],HASH_BASE);",
    )
    s = s.replace("tmph1=tmph->next;", "U64 following=tmph->next;").replace(
        "tmph=tmph1;", "tmph=checkedHash(following,HASH_BASE);"
    )
    s = s.replace("Free(table->body);", "guestFree(table->body);").replace(
        "Free(table);", "Free((U8*)table);"
    )
    add(s)
    s = hashunit("HashTablePurge").replace("CLI\t //Precaution", "")
    s = s.replace(
        "tmph=table->body[i];",
        "ChainWalk bucket={0};\n    tmph=checkedHash(((U64*)(U32)table->body)[i],HASH_BASE);",
    )
    s = s.replace("while (tmph) {", "while(tmph&&stepChain(&bucket,(U32)tmph)) {")
    s = s.replace(
        "tmph1=tmph->next;", "tmph1=checkedHash(tmph->next,HASH_BASE);"
    ).replace("tmph2=tmph->next;", "ChainWalk older={0};tmph2=tmph1;")
    s = s.replace("while (tmph2) {", "while(tmph2&&stepChain(&older,(U32)tmph2)) {")
    s = s.replace("tmph2=tmph2->next;", "tmph2=checkedHash(tmph2->next,HASH_BASE);")
    s = s.replace(
        "tmph2->type&HTG_TYPE_MASK==HTT_INVALID",
        "(tmph2->type&HTG_TYPE_MASK)==HTT_INVALID",
    )
    s = s.replace(
        "StrCmp(tmph2->str,tmph->str)",
        "StrCmp((U8*)literal(tmph2->str),(U8*)literal(tmph->str))",
    )
    s = s.replace(
        "HashRemDel(tmph2,table);\n\t    res++;",
        """if(HashRemDel(tmph2,table,1)){
              res++;
              if(!hashTableChecked((U32)table)||!checkedHash((U32)tmph,HASH_BASE))return res;
              tmph1=checkedHash(tmph->next,HASH_BASE);
            }""",
    )
    add(s)
    s = hashunit("HashGenericAdd").replace(
        "res=CAlloc(sizeof(GHash),task);",
        "res=(GHash*)CAlloc(HASH_GENERIC,task);if(!res)return NULL;",
    )
    s = s.replace("res->str=StrNew(", "res->str=(U32)StrNew(")
    add(
        s.replace(
            "HashAdd(res,currentTable());",
            "if(!res->str||!guestHashAdd(res,NULL,currentTable())){guestFree(res->str);Free((U8*)res);return NULL;}",
        )
    )
    s = (
        hashunit("HashPublic")
        .replace("val=TRUE", "val")
        .replace(
            "HashFind(st,currentTable(),mask)",
            "taskFind(st,currentTable(),mask,HASH_BASE)",
        )
    )
    add(
        s[: s.index("    if (res->type&HTG_SRC_SYM)")] + s[s.index("    return res;") :]
    )
    s = (
        hashunit("HashLstAdd")
        .replace(
            "tmph=CAlloc(sizeof(GHash));",
            "tmph=(GHash*)CAlloc(HASH_GENERIC,NULL);if(!tmph)return i;",
        )
        .replace("=StrNew(lst);", "=(U32)StrNew(lst,NULL);")
    )
    add(
        s.replace(
            "HashAdd(tmph,table);",
            "if(!tmph->str||!guestHashAdd(tmph,NULL,table)){guestFree(tmph->str);Free((U8*)tmph);return i;}",
        )
    )
    # A caller may supply a list stored in its own hash bucket area.
    # Snapshot it first so inserting entries cannot move the terminator.
    add("""static I64 hashListFromGuest(U64 addr,I64 type,GTable *table) {
  U8 *lst=checkedList(addr);
  if(!lst||!table)return 0;
  I64 n=0;
  while(lst[n])n+=StrLen(lst+n)+1;
  U8 *buf=MAlloc(n+1,NULL);
  if(!buf)return 0;
  memcpy(buf,lst,n+1);
  I64 count=HashLstAdd(buf,type,table);
  Free(buf);
  return count;
}""")
    add(
        hashunit("HashDefineLstAdd").replace(
            "HashLstAdd(tmph->data", "hashListFromGuest(tmph->data"
        )
    )
    for name in ("FramePtr", "FramePtrAdd", "FramePtrSet", "FramePtrDel"):
        s = (
            hashunit(name)
            .replace("val=0,", "val,")
            .replace(
                "HashRemDel(tmph,currentTable());", "HashRemDel(tmph,currentTable(),1);"
            )
        )
        add(
            s.replace(
                "LXchgI64(&tmph->user_data0,val)",
                "typedExchange((U32)tmph+HASH_BASE,val,8,FALSE)",
            )
        )

    # Track bucket presence at the real DefineLoad publication site,
    # including system definitions created before the first prompt.
    add("static U8 dynamicBuckets[256];")
    for name in ("DefineLoad", "DefineLstLoad"):
        s = hashunit(name, dk).replace(
            "tmph=CAlloc(sizeof(GHash));",
            "tmph=(GHash*)CAlloc(sizeof(GHash),NULL);if(!tmph)return NULL;",
        )
        s = re.sub(r"  tmph->src_link=.*\n", "", s)
        s = s.replace("=StrNew(dname);", "=(U32)StrNew(dname,NULL);").replace(
            "=StrNew(st);", "=(U32)StrNew(st,NULL);"
        )
        s = s.replace("U8 *ptr,**idx;", "U8 *ptr;U64 *idx;").replace(
            "=MAlloc(ptr+1-lst);",
            "=(U32)MAlloc(ptr+1-lst,NULL);if(!tmph->data){HashDel(tmph);return NULL;}",
        )
        s = s.replace("MemCpy(tmph->data", "memcpy((U8*)(U32)tmph->data")
        s = s.replace(
            "idx=tmph->sub_idx=MAlloc(cnt*sizeof(U8 *));\n  ptr=lst;",
            """tmph->sub_idx=(U32)MAlloc(cnt*8,NULL);
  if(!tmph->sub_idx){HashDel(tmph);return NULL;}
  idx=(U64*)(U32)tmph->sub_idx;
  ptr=(U8*)(U32)tmph->data;""",
        )
        s = s.replace("*idx++=ptr;", "*idx++=(U32)ptr;")
        if name == "DefineLoad":
            s = s.replace("return tmph;", "dynamicBuckets[HashStr(dname)&255]=1;return tmph;")
        add(
            s.replace(
                "HashAdd(tmph,currentTable());",
                "if(!tmph->data||!tmph->str||!guestHashAdd(tmph,NULL,currentTable())){HashDel(tmph);return NULL;}",
            )
        )
    for name in ["Define", "DefineSub", "DefineCnt", "DefineMatch"]:
        s = hashunit(name, dk).replace("flags=0", "flags")
        s = s.replace("return tmph->data;", "return (U8*)literal(tmph->data);")
        s = s.replace(
            "0<=sub<tmph->cnt",
            "sub>=0&&sub<tmph->cnt&&sub<sizeof region.arena/8&&checked(tmph->sub_idx,(sub+1)*8,0)",
        )
        s = s.replace(
            "return tmph->sub_idx[sub];",
            "return (U8*)literal(((U64*)(U32)tmph->sub_idx)[sub]);",
        )
        s = s.replace("else if (dname)\n    UndefinedDefine(dname);\n", "")
        s = s.replace(
            "LstMatch(needle,Define(haystack_lst_dname),flags)",
            "LstMatch(needle,checkedList((U32)Define(haystack_lst_dname)),flags)",
        )
        add(s)
    s = hashunit("SysDefinesLoad", dk).replace("$$", "$")
    s = s.replace("DefineLstLoad(", "DefineLstLoad((U8*)").replace('",', '",(U8*)')
    # The DolDoc lists are installed in DocInit after the kernel lists.
    decl = fn("Adam/DolDoc/DocInit", "DocInit")
    lists = decl[
        decl.index('  DefineLstLoad("ST_DOC_CMDS"') : decl.index(
            "  doldoc.hash=HashTableNew"
        )
    ]
    # The numeric resistor colors and their names are separate V5.03
    # objects. %Z and DefineSub use the zero-delimited list in GrPalette.
    palette = Path("T/Adam/Gr/GrPalette.HC").read_text("latin1")
    lists += re.search(r'DefineLstLoad\("ST_RAINBOW_10".*?;', palette, re.S)[0] + "\n"
    # Install the two V5.03 BibleInit lists in the same guest hash table.
    books = fn("Adam/God/GodBible", "BibleInit")
    lists += books[books.index("  DefineLstLoad(") : books.index("  DefinePrint(")]
    songs = Path("T/Adam/God/GodSong.HC").read_text("latin1")
    lists += re.search(r'DefineLstLoad\("ST_RHYTHM_COMPLEXITY".*?;', songs)[0] + "\n"
    # Install the source's OS and VM choice lists for CInsReg forms.
    reg = Path("T/Adam/InsReg.HC").read_text("latin1")
    lists += reg[reg.index('DefineLstLoad("ST_HOST_OSES"'):reg.index("#define RR_UNREGISTER")]
    # Preserve BibleInit's final expression over the installed lists.
    # Its single variadic argument uses the same StrPrintJoin ABI as guest
    # DefinePrint, after resolving DefineCnt and DefineSub in this task.
    add("static U8 *StrPrintJoin(U8 *,U8 *,I64,I64 *);")
    publish = hashunit("DefinePrint", dk).replace(
        "DefinePrint(U8 *dname,U8 *src,...)",
        "bootDefinePrint(U8 *dname,U8 *src,I64 value)",
    ).replace("NULL,src,argc,argv", "NULL,src,1,&value").replace(
        "  DefineLoad(dname,buf);", "  if(buf) DefineLoad(dname,buf);"
    )
    add(publish)
    boot_scalar = books[books.index("  DefinePrint("):books.rindex("}")].strip()
    match = re.fullmatch(
        r'DefinePrint\("([A-Z_]+)","(%d)",\s*Str2I64\(DefineSub\(DefineCnt\("([A-Z_]+)"\)(-\d+),\s*"\3"\)\)(-\d+)\);',
        boot_scalar,
    )
    assert match
    name, fmt, table, index_offset, adjust = match.groups()
    lists = lists.replace("DefineLstLoad(", "DefineLstLoad((U8*)").replace(
        '",', '",(U8*)'
    )
    lists += f'''  U8 *last=DefineSub(DefineCnt((U8*)"{table}"){index_offset},(U8*)"{table}");
  if(last)bootDefinePrint((U8*)"{name}",(U8*)"{fmt}",Str2I64(last,10,NULL){adjust});
'''
    s = s[: s.rindex("}")] + lists + "}"
    add(s)
    save("containershash", "\n".join(body) + "\n")

    expose("HashStr", 1, "HashStr((U8*)literal(a))")
    expose("HashTableNew", 1, "{CTask *owner=b?gdTask(b):NULL;return b&&!owner?0:(U32)HashTableNew(a,owner);}", (0,))
    expose(
        "HashTableDel",
        1,
        "{if(a)HashTableDel(hashTableChecked(a));return 0;}",
        void=True,
    )
    expose("HashTablePurge", 1, "a?HashTablePurge(hashTableChecked(a)):0")
    expose("HashBucketFind", 2, "(U32)HashBucketFind((U8*)literal(a),guestTable(b))")
    for name, single in [("HashFind", 0), ("HashSingleTableFind", 1)]:
        expose(
            name,
            3,
            f"(U32)guestHashLookup((U8*)literal(a),guestTable(b),c,d,{single},NULL)",
            (1,),
        )
    expose(
        "HashAdd",
        2,
        "guestHashAdd(checkedHash(a,HASH_BASE),NULL,guestTable(b))",
        void=True,
    )
    expose(
        "HashAddAfter",
        3,
        "guestHashAdd(checkedHash(a,HASH_BASE),checkedHash(b,HASH_BASE),guestTable(c))",
        void=True,
    )
    expose("HashDel", 1, "{HashDel(checkedHash(a,HASH_BASE));return 0;}", void=True)
    expose(
        "HashRemDel", 2, "HashRemDel(checkedHash(a,HASH_BASE),guestTable(b),c)", (1,)
    )
    expose("HashTypeNum", 1, "HashTypeNum(checkedHash(a,HASH_BASE))")
    expose("HashVal", 1, "HashVal(checkedHash(a,HASH_BASE))")
    expose("HashPublic", 2, "(U32)publishHash((U8*)literal(a),b,c)", (1,))
    expose(
        "HashGenericAdd",
        2,
        "f?0:(U32)HashGenericAdd((U8*)literal(a),b,c,d,e,NULL)",
        (0, 0, 0, 0),
    )
    expose("HashLstAdd", 3, "hashListFromGuest(a,b,guestTable(c))")
    expose("HashDefineLstAdd", 3, "HashDefineLstAdd((U8*)literal(a),b,guestTable(c))")
    expose("FramePtr", 1, "b?0:FramePtr((U8*)literal(a),NULL)", (0,))
    expose("FramePtrAdd", 1, "c?0:(U32)FramePtrAdd((U8*)literal(a),b,NULL)", (0, 0))
    expose("FramePtrSet", 2, "c?0:FramePtrSet((U8*)literal(a),b,NULL)", (0,))
    expose("FramePtrDel", 1, "b?0:FramePtrDel((U8*)literal(a),NULL)", (0,))
    expose("DefineLoad", 2, "(U32)DefineLoad((U8*)literal(a),(U8*)literal(b))")
    expose(
        "DefineLstLoad",
        2,
        "{U8*p=checkedList(b);return p?(U32)DefineLstLoad((U8*)literal(a),p):0;}",
    )
    expose("Define", 1, "(U32)Define((U8*)literal(a))")
    expose("DefineSub", 2, "(U32)DefineSub(a,(U8*)literal(b))")
    expose("DefineCnt", 1, "DefineCnt((U8*)literal(a))")
    expose("DefineMatch", 2, "DefineMatch((U8*)literal(a),(U8*)literal(b),c)", (0,))
    assert len(defs) <= 150
    for name, lines in [
        ("calls", calls),
        ("defs", defs.values()),
        ("defaults", defaults),
    ]:
        save("containers" + name, "\n".join(lines) + "\n")
    Path("container-ports.json").write_text(
        json.dumps({k: " ".join(v) for k, v in ports.items()}, indent=2) + "\n"
    )


lower_containers()
