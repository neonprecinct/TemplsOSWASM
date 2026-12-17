"""Lower the scalar symbol and intrinsic call paths from V5.03.

These symbols have no machine addresses. The compiler reads the IC opcode and
argument count directly from the declarations in KernelB.HH at build time.
"""


def lower_scalar_types():
    kernel = Path("T/Kernel/KernelA.HH").read_text("latin1")
    compiler = Path("T/Compiler/CompilerA.HH").read_text("latin1")
    table = src("Compiler/CInit")
    text = (
        "\n".join(
            re.findall(
                r"^#define (?:HTT_CLASS|HTT_KEYWORD|HTT_INTERNAL_TYPE|PTR_STARS_NUM|RT_[IU](?:0|8|16|32)|RT_PTR|RTF_UNSIGNED|KW_SIZEOF|KW_OFFSET|IS_\w+|IST_\w+)\s+(?:0x[\da-fA-F]+|\d+)",
                kernel + "\n" + compiler,
                re.M,
            )
        )
        + "\n"
    )
    text += segment(table, "#define INTERNAL_TYPES_NUM", "class CInternalType")
    text += "static struct {int type,size;const char *name;} " + segment(
        table, "internal_types_table[", "CIntermediateStruct"
    )
    text += "static const struct {U8 arg_cnt,res_cnt,type;} intermediate_code_table[IC_ICS_NUM]={\n"
    ids = re.findall(r"\{(IS_\w+),(\d+),(IST_\w+),", table)
    assert len(ids) == int(
        re.search(r"^#define IC_ICS_NUM\s+(\w+)", compiler, re.M)[1], 0
    )
    text += "".join("{%s,%s,%s},\n" % row for row in ids) + "};\n"
    # The compact type descriptors reserve all four levels of indirection.
    # sizeof(void*) in HolyC is eight, independent of the wasm32 ABI.
    text += """
static CHashClass scalarTypes[INTERNAL_TYPES_NUM][PTR_STARS_NUM+1];
static int typeCount;
static int scalarEqual(const char*a,const char*b){
 while(*a && *a==*b){a++;b++;}return *a==*b;
}
"""
    c = fn("Compiler/PrsLib", "PrsClassNew")
    text += (
        c.replace(
            "CAlloc(sizeof(CHashClass)*(PTR_STARS_NUM+1),Fs->code_heap)",
            "scalarTypes[typeCount++]",
        )
        .replace("  res->last_in_member_lst=&res->member_lst_and_root;", "")
        .replace("sizeof(U8 *)", "8")
        + "\n"
    )
    c = fn("Compiler/AsmInit", "AsmHashLoad")
    init = segment(
        c, "  for (i=0;i<INTERNAL_TYPES_NUM;i++)", "  adam_task->hash_table->next="
    )
    init = init.replace("tmpc=PrsClassNew;", "tmpc=PrsClassNew();").replace(
        "AStrNew(tmpit->name)", "tmpit->name"
    )
    init = init.replace("    Bts(&tmpc->flags,Cf_INTERNAL_TYPE);", "").replace(
        "    HashAdd(tmpc,cmp.asm_hash);", ""
    )
    text += (
        """static void initScalarTypes(){
  if(typeCount)return;
  I64 i; CHashClass*tmpc;
  __typeof__(internal_types_table[0])*tmpit;
"""
        + init
        + """}
static CHashClass* scalarType(const char*name){
 for(int i=0;i<typeCount;i++){
   CHashClass *c=scalarTypes[i];
   if(scalarEqual(name,c->str))return c;
   // I16, U16, I32, U32, I64 and U64 are the public aliases of the
   // built-in scalar storage types with the trailing i.
   if(c->size>=2&&StrLen(c->str)==4&&c->str[3]=='i'&&
      name[0]==c->str[0]&&name[1]==c->str[1]&&name[2]==c->str[2]&&!name[3])return c;
 }
 return NULL;
}
"""
    )
    text += lx(fn("Compiler/PrsLib", "PrsKeyWord")) + "\n"
    # COCPush snapshots a list. Its sentinel remains the address inside cc,
    # as in the ISO, so COCAppend can splice without walking the list.
    text += """
static CCodeCtrl cocArena[512];
static int coc_count;
"""
    for name in ("COCPush", "COCPopNoFree", "COCPop", "COCAppend"):
        c = fn("Compiler/PrsLib", name)
        c = c.replace("MAlloc(sizeof(CCodeCtrl))", "&cocArena[coc_count++]").replace(
            "MemCpy", "memcpy"
        )
        c = c.replace("CCmpCtrl *COCPopNoFree", "CCodeCtrl *COCPopNoFree")
        c = c.replace("Free(COCPopNoFree(cc));", "COCPopNoFree(cc);")
        if name == "COCAppend":
            c = c[: c.index("  if (tmpcbh->coc_next_misc")] + "}"
            c = c.replace("&cc->coc.coc_head.next", "&cc->coc.coc_head")
        text += c + "\n"
    # Prefix the ISO's RT_I0 since the desktop uses zero as its void sentinel.
    return text.replace("RT_I0", "LX_RT_I0")


def lower_intrinsics():
    kernel = Path("T/Kernel/KernelA.HH").read_text("latin1")
    hdr = Path("T/Kernel/KernelB.HH").read_text("latin1")
    text = """
typedef struct {
 const char *name;
 int exe_addr, arg_cnt, raw_type;
 CHashClass *return_class;
} CIntrinsic;
static CIntrinsic scalarFunctions[]={
"""
    allowed = {
        "Sqr",
        "Sqrt",
        "Abs",
        "SqrI64",
        "SqrU64",
        "AbsI64",
        "SignI64",
        "MinI64",
        "MaxI64",
        "MinU64",
        "MaxU64",
        "ToF64",
        "ToI64",
        "ToBool",
        "Bsf",
        "Bsr",
    }
    for op, ty, name, args in re.findall(
        r"^public _intern\s+(IC_\w+)\s+(\w+)\s+(\w+)\(([^)]*)\);", hdr, re.M
    ):
        if name in allowed:
            if ty == "Bool":
                ty = "I64"
            text += f'  {{"{name}",{op},{1+args.count(",")},RT_{ty}}},\n'
            allowed.remove(name)
    assert not allowed, allowed
    text += """  {NULL}
};
static const struct {const char *name;I64 value;int type;} scalarDefines[]={
"""
    for name, value in re.findall(
        r"^#define (TRUE|FALSE|ON|OFF|NULL|[IU](?:8|16|32|64)_(?:MIN|MAX))\s+(\S+)",
        kernel,
        re.M,
    ):
        # Convert the textual value as a signed mathematical integer first.
        # C treats -0x80000000 as an unsigned 32-bit expression.
        value = int(value.strip("()"), 0)
        ty = "RT_U64" if value >= 2**63 else "RT_I64"
        text += f' {{"{name}",(I64){hex(value%(1<<64))}ULL,{ty}}},\n'
    for name, value in re.findall(
        r"^#define ([a-zA-Z_0-9]+)\s+\((0x[0-9A-F]+)\(F64\)\)", kernel, re.M
    ):
        text += f' {{"{name}",(I64){value}ULL,RT_F64}},\n'
    text += """ {NULL}
};

static int layoutType(char*);
static int layoutMember(int,char*,int*,int*);
static int layoutWidth(int);
static int width(int);
// Resolve the same packed ISO record and member descriptors as the
// statement compiler. User declarations still use its local symbol table.
static Bool PrsSizeOf(CCmpCtrl*cc){
 CHashClass *tmpc;
 I64 i;
 if(cc->token!=LX_TK_IDENT)return FALSE;
 int ty=layoutType(cc->ident);
 if(!ty && (tmpc=scalarType(cc->ident))){
   i=tmpc->size;
   Lex(cc);
 }else{
   int off,count=0;
   if(!ty)return FALSE;
   while(Lex(cc)=='.'){
     if(Lex(cc)!=LX_TK_IDENT ||
        !(ty=layoutMember(ty,cc->ident,&off,&count)))return FALSE;
   }
   i=(I64)layoutWidth(ty)*(count?count:1);
   if(!i && ty!=1 && cc->token!='*')return FALSE;
 }
"""
    c = fn("Compiler/PrsExp", "PrsSizeOf")
    text += (
        c[c.index("  if (cc->token=='*')") :]
        .replace("sizeof(U8 *)", "8")
        .replace("\n}", "\n  return TRUE;\n}")
    )
    # Keep the source member loop, using the native field index in place
    # of a pointer to CMemberLst. The scalar path has no task-local bindings.
    offset = fn("Compiler/PrsExp", "PrsOffsetOf")
    text += """
static Bool PrsOffsetOf(CCmpCtrl *cc){
  int tmpc,member,off,count;
  I64 i;
  if(cc->token!=LX_TK_IDENT || !(tmpc=layoutType(cc->ident)))return FALSE;
  if(Lex(cc)!='.')return FALSE;
"""
    text += lx(offset[offset.index("  i=0;"):].replace(
        "tmpm=MemberFind(cc->cur_str,tmpc)", "member=layoutMember(tmpc,cc->ident,&off,&count)"
    ).replace('LexExcept(cc,"Invalid member at ");', "return FALSE;").replace(
        "    else if (cc->local_var_entry)\n      cc->local_var_entry->use_cnt--;\n", ""
    ).replace("tmpm->offset","off").replace("tmpm->member_class","member").replace(
        "\n}", "\n  return TRUE;\n}"
    ))
    c = fn("Compiler/PrsExp", "PrsFunCall")
    text += """
static Bool PrsFunCall(CCmpCtrl *cc,CPrsStk *ps,int depth,CIntrinsic*tmpf){
 if(cc->token!='(' || coc_count+tmpf->arg_cnt+1>512 || depth>100)return FALSE;
 cc->uses_intrinsic=1;
 tmpf->return_class=cmp.internal_types[tmpf->raw_type];
 Bool is_template_fun=tmpf->exe_addr>=IC_SQR && tmpf->exe_addr<=IC_ATAN;
 Bool is_first_arg=TRUE,needs_right_paren;
 I64 i,argc_cnt;
 CCodeCtrl *tmpcbh,*tmpcbh1;
"""
    text += segment(c, "  COCPush(cc);", "    if (!is_first_arg) {").replace(
        "  tmpm=tmpf->member_lst_and_root;", ""
    )
    text += """
    if (!is_first_arg) {
      if(cc->token!=',')return FALSE;
      Lex(cc);
    }
    if(!PrsExpression(cc,ps,depth+1))return FALSE;
    COCPush(cc);
    is_first_arg=FALSE;
  }
"""
    # Only fixed-arity internal functions reach this path. Conversions are
    # resolved in OptPass012 when it builds the argument tree.
    text += (
        segment(
            c,
            "  if (needs_right_paren) {\n    if (cc->token==')')",
            "  if (indirect)\n    ICAdd(cc,IC_PUSH_REGS",
        )
        .replace("LexExcept(cc,\"Missing ')' at \");", "return FALSE;")
        .replace("IC_CALL_START,tmpf", "IC_CALL_START,(U32)tmpf")
    )
    text += segment(c, "  while (tmpcbh) {", "    if (!Bt(&tmpf->flags,Ff_INTERNAL))")
    text += "    tmpcbh=tmpcbh1;\n  }\n"
    text += segment(c, "    ICAdd(cc,tmpf->exe_addr,", "  else {\n    if (indirect)")
    text += segment(
        c,
        "  if (!is_template_fun)\n    ICAdd(cc,IC_CALL_END",
        "  if (is_print||is_putchars)",
    ).replace("IC_CALL_END,tmpf", "IC_CALL_END,(U32)tmpf")
    text += """
 return TRUE;
}

static Bool prsIdentifier(CCmpCtrl*cc,CPrsStk*ps,int depth){
  static CHashGeneric sizeWord={HTT_KEYWORD,KW_SIZEOF};
  static CHashGeneric offsetWord={HTT_KEYWORD,KW_OFFSET};
  cc->hash_entry=scalarEqual(cc->ident,"sizeof")?&sizeWord:
                 scalarEqual(cc->ident,"offset")?&offsetWord:NULL;
  I64 j;
  switch(PrsKeyWord(cc)){
"""
    c = fn("Compiler/PrsExp", "PrsUnaryTerm")
    text += "case KW_OFFSET:\ncase KW_SIZEOF:;\n" + segment(
        c,
        "\t      j=0;\n\t      while (Lex(cc)=='(')\n\t\tj++;\n\t      PrsSizeOf(cc);",
        "\t    case KW_OFFSET:",
    ).replace("j=0;", "Bool isOffset=cc->hash_entry==&offsetWord; j=0;").replace(
        "PrsSizeOf(cc);", "if(!(isOffset?PrsOffsetOf(cc):PrsSizeOf(cc)))return FALSE;"
    ).replace(
        "LexExcept(cc,\"Missing ')' at \");", "return FALSE;"
    ).replace(
        "return PE_MAYBE_MODIFIERS;", "return TRUE;"
    )
    text += """
  }
  for(int i=0;scalarDefines[i].name;i++){
    if(scalarEqual(cc->ident,scalarDefines[i].name)){
      int type=scalarDefines[i].type;
      ICAdd(cc,type==RT_F64 ? IC_IMM_F64 : IC_IMM_I64,scalarDefines[i].value,cmp.internal_types[type]);
      Lex(cc);
      return TRUE;
    }
  }
  if(cc->flags&LX_IN_CONDITION){
    I64 value;
    // KernelA.HH defines __CMD_LINE__ in terms of CCF_CMD_LINE and the
    // current include depth. AOT input never executes a #if expression.
    Bool cmd=scalarEqual(cc->ident,"__CMD_LINE__");
    if(cmd||findConstant(cc->ident,&value)){
      if(cmd)value=cc->lex_include_stk->depth<1;
      ICAdd(cc,IC_IMM_I64,value,cmp.internal_types[RT_I64]);
      Lex(cc);
      return TRUE;
    }
  }
  for(CIntrinsic*f=scalarFunctions;f->name;f++)
    if(scalarEqual(cc->ident,f->name)){
      Lex(cc);
      return PrsFunCall(cc,ps,depth,f);
    }
  return FALSE;
}
static CHashClass*PrsType(CCmpCtrl*cc,CHashClass*tmpc1){
  I64 ptr_stars_cnt;
"""
    c = fn("Compiler/PrsVar", "PrsType")
    decl = segment(c, "  if (!tmpc1 || !(tmpc1->type", "    if (mode.u8[1])")
    decl += segment(c, "    Lex(cc);\n    tmpc1++;", "  k=PrsKeyWord(cc);")
    text += re.sub(r'LexExcept\(cc,"[^"]+"\);', "return NULL;", decl)
    text += """
  return tmpc1;
}
static Bool PrsUnaryModifier(CCmpCtrl*cc){
  CHashClass*tmpc;
  Bool was_paren=TRUE;
  while(cc->token=='('){
    if(Lex(cc)!=LX_TK_IDENT||!(tmpc=scalarType(cc->ident)))return FALSE;
    Lex(cc);
    tmpc=PrsType(cc,tmpc);
    if(!tmpc || tmpc->size!=8)return FALSE;
    if(tmpc->ptr_stars_cnt && !(tmpc-1)->size)return FALSE;
"""
    c = fn("Compiler/PrsExp", "PrsUnaryModifier")
    text += segment(
        c, "      ICAdd(cc,IC_HOLYC_TYPECAST", "      return PE_UNARY_MODIFIERS;"
    ).replace("LexExcept(cc,\"Missing ')' at \");", "return FALSE;")
    return text + """
  }
  return TRUE;
}
"""


save("lexic", lower_scalar_types())
