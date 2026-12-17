"""Compile save points, concatenation and textual object defines into Lex.

Executed by lex.py. LexOne scans a single raw token. Lex provides the stream
with directives and concatenation, retaining the compact statement ABI.
"""


def lex_lookahead():
    # A single raw-token lookahead never recurses or pops an #include. The
    # original save point keeps the current file and the one-character pushback.
    push = fn("Compiler/LexLib", "LexPush").replace(
        "tmpf=MAllocIdent(cc->lex_include_stk);",
        "tmpf=&cc->saved_file;\n  *tmpf=*cc->lex_include_stk;",
    )
    restore = fn("Compiler/LexLib", "LexPopRestore")
    restore = restore[: restore.index("  MemCpy(")] + """
  CLexFile *next = cc->lex_include_stk->next;
  *cc->lex_include_stk = *tmpf;
  cc->lex_include_stk->next = next;
""" + restore[restore.index("  cc->lex_prs_stk=") :]
    discard = fn("Compiler/LexLib", "LexPopNoRestore")
    return ("\n".join((push, restore, discard)) + "\n").replace("  Free(tmpf);\n", "")


def lex_strings():
    # New strings are scanned directly onto the preceding NUL terminator.
    # Save the file and restore the non-string token for the next Lex() caller.
    ext = fn("Compiler/LexLib", "LexExtStr")
    # KW_HELP_INDEX passes FALSE to LexExtStr. Preserve its explicit
    # backslash continuation and single-character pushback from V5.03.
    body = segment(ext, "  while (cc->token==TK_STR)", "    if (Lex(cc)==TK_STR)")
    body += """
    U64 lines=cmp.compiled_lines;
    int flags=cc->flags;
    LexPush(cc);
    cc->str_buf=st+len1-1;
    cc->str_cap=cap-len1+1;
    I64 token=LexOne(cc);
    if (token!=TK_STR) {
      LexPopRestore(cc);
      cmp.compiled_lines=lines;
      cc->flags=flags;
      if (!lex_next) {
        cc->str_buf=st;
        cc->str_cap=cap;
        return NULL;
      }
      break;
    }
    LexPopNoRestore(cc);
"""
    body += segment(ext, "      len2=cc->cur_str_len;", "      st2=cc->cur_str;")
    body += segment(ext, "      len=len1+len2-1;", "      st=MAlloc(len);")
    body += """
  }
  cc->str_buf=st;
  cc->str_cap=cap;
  cc->start=start;
  cc->last_line_num=line;
  cc->token=TK_STR;
  cc->cur_str_len=len;
"""
    body += ext[ext.index("  if (_size) *_size=len;") :]
    return lx("""static U8 *LexExtStr(CCmpCtrl *cc,I64 *_size,Bool lex_next){
  I64 len=cc->cur_str_len,len1,len2;
  U8 *st=cc->str_buf;
  char *start=cc->start;
  int cap=cc->str_cap,line=cc->last_line_num;
""" + body.replace("    st1=st;\n", "")) + "\n"


def lex_define():
    # The scanner is taken from KW_DEFINE. Store the pieces directly into a
    # per-compile arena instead of allocating and joining STR_LEN blocks.
    src = fn("Compiler/Lex", "Lex")
    arm = src[src.index("case KW_DEFINE:") :]
    body = segment(arm, "      do ch=LexGetChar(cc); //skip space", "if (j>=STR_LEN-4)")
    body = body[: body.rfind("\n")] + "\n"
    body += segment(arm, "\t\t  }\n\t\t} while (ch==", "\t      buf3=MAlloc(i+j);")
    body = body.replace("i=j=0;", "j=0;").replace("buf2=NULL;", "")
    # Bound every write including the trailing terminator.
    body = re.sub(r"buf\[j\+\+\]=(.*?);", r"LX_APPEND(\1);", body)
    return (
        """
static int equal(const char*,const char*);
static U32 lexBucket(const char *s){
  U32 h=2166136261u;
  while(*s)h=(h^(U8)*s++)*16777619u;
  return h%LEX_BUCKETS;
}
// One-based links, newest definition first. The name and replacement
// both include their NUL. Neither is published until the complete
// replacement has fit in the bounded arena.
static char *lexReserve(CCmpCtrl *cc,char *name){
  int n=StrLen(name)+1;
  if(cc->def_count>=LEX_DEFINE_LIMIT ||
     n>=sizeof cc->arena.text-cc->def_size)return NULL;
  char *key=cc->arena.text+cc->def_size;
  memcpy(key,name,n);
  return key+n;
}
static const LexDefine *lexCommit(CCmpCtrl *cc,char *data,int length){
  LexDefineArena *a=&cc->arena;
  int i=cc->def_count,off=data-a->text;
  if(i>=LEX_DEFINE_LIMIT || length<1 || length>sizeof a->text-off)return NULL;
  if(!i)memset(a->bucket,0,sizeof a->bucket);
  char *key=a->text+cc->def_size;
  U32 bucket=lexBucket(key);
  a->defs[i].name=cc->def_size;
  a->defs[i].data=off;
  a->defs[i].length=length;
  a->defs[i].prev=a->bucket[bucket];
  a->bucket[bucket]=++cc->def_count;
  cc->def_size=off+length;
  cc->resolved=(LexDefine){key,data,length};
  return &cc->resolved;
}
static int lexLocal(LexDefineArena *a,int count,char *name,LexDefine *out){
  if(!count)return FALSE;
  for(int k=a->bucket[lexBucket(name)];k&&k<=count;k=a->defs[k-1].prev){
    int i=k-1;
    char *key=a->text+a->defs[i].name;
    if(equal(name,key)){
      *out=(LexDefine){key,a->text+a->defs[i].data,a->defs[i].length};
      return TRUE;
    }
  }
  return FALSE;
}
static int LexDefineRead(CCmpCtrl *cc) {
  if(cc->lex_include_stk->macro_origin)return FALSE;
  // V5.03 KW_DEFINE consumes the name token, adding an entry only
  // for an identifier. Quoted section headings do not define names.
  int token=LexOne(cc);
  if(token==LX_TK_STR)return TRUE;
  if(token!=LX_TK_IDENT)return FALSE;
  char *data=lexReserve(cc,cc->ident);
  if(!data)return FALSE;
  U32 cap=sizeof cc->arena.text-(data-cc->arena.text);
  I64 ch,j;
  Bool in_str;
#define LX_APPEND(byte) do { \\
    if(j>=cap)return FALSE; \\
    data[j++]=(byte); \\
} while(0)
"""
        + body
        + """
#undef LX_APPEND
  return lexCommit(cc,data,j)!=NULL;
}
"""
    )


out += lex_lookahead() + lex_strings() + lex_define()
out += """
#define LX_IN_CONDITION 256
#define LX_LAYOUT_ASSERT 510
#define LX_DECL_ASSERT 509
#define LX_SOURCE_LAYOUT 512
#define LX_CLASS_OFFSET 1024
#define LX_OBJECT 2048
static int match(char *,const char *);
static I64 Lex(CCmpCtrl*);
static I64 LexExpression(CCmpCtrl*, Bool*);
static int findConstant(char*,I64*);
static int numericDefinition(char*,I64*);
static int findNative(char*);
static int nativeType(char*);
static CHashClass *scalarType(const char*);
static int StrCmp(U8*,U8*);
static const LexDefine lexHeaderStrings[]={
#include "sysstrings.inc"
};
static const LexDefine *lexPublished(CCmpCtrl*,char*);
static const LexDefine *lexDefineFind(CCmpCtrl *cc,char *name){
  if(lexLocal(&cc->arena,cc->def_count,name,&cc->resolved))return &cc->resolved;
  // User definitions shadow the original header macros, without copying
  // header text into each compiler control's bounded definition arena.
  int low=0, high=sizeof lexHeaderStrings/sizeof *lexHeaderStrings;
  while(low<high){
    int mid=(low+high)/2;
    int diff=StrCmp((U8*)name,(U8*)lexHeaderStrings[mid].name);
    if(!diff)return &lexHeaderStrings[mid];
    if(diff>0)low=mid+1;
    else high=mid;
  }
  return cc->flags&LX_AOT ? NULL : lexPublished(cc,name);
}
static int lexDefined(CCmpCtrl *cc,char *name){
  I64 value;
  return lexDefineFind(cc,name)||findConstant(name,&value)||
    scalarType(name)||nativeType(name)||findNative(name)>=0||
    (!(cc->flags&LX_AOT)&&numericDefinition(name,&value));
}
// Adapt V5.03's KW_IFDEF/IFNDEF, KW_IFAOT/IFJIT, KW_ELSE and KW_ENDIF
// to a bounded stack. LexOne skips nested comments and quoted directives.
static int lexDirective(CCmpCtrl *cc){
  char *start=cc->start;
  LexPush(cc);
  int flags=cc->flags;
  U64 lines=cmp.compiled_lines;
  int named=LexOne(cc)==LX_TK_IDENT;
  char *name=cc->ident;
  int define=named&&equal(name,"define");
  int ifdef=named&&equal(name,"ifdef"),ifndef=named&&equal(name,"ifndef");
  int ifaot=named&&equal(name,"ifaot"),ifjit=named&&equal(name,"ifjit");
  int otherwise=named&&equal(name,"else"),end=named&&equal(name,"endif");
  int assertion=named&&equal(name,"assert");
  int helpIndex=named&&equal(name,"help_index"),helpFile=named&&equal(name,"help_file");
  if(helpIndex||helpFile){
    // Only an explicit continuation joins another index fragment.
    // A subsequent executable string must remain in the token stream.
    LexPopNoRestore(cc);
    if(cc->inactive)return 0;
    if(LexOne(cc)!=LX_TK_STR||(helpIndex&&!LexExtStr(cc,NULL,FALSE))||
        cc->cur_str_len>512||
        StrLen(cc->str_buf)+1!=cc->cur_str_len)return LX_ERROR;
    StrCpy(helpIndex?cc->help_index:cc->help_file,(char*)cc->str_buf);
    return 0;
  }
  int ifexpr=named&&(equal(name,"if")||assertion);
  if(!define&&!ifdef&&!ifndef&&!ifaot&&!ifjit&&!otherwise&&!end&&!ifexpr){
    LexPopRestore(cc);
    cmp.compiled_lines=lines;
    cc->flags=flags;
    cc->start=start;
    cc->token='#';
    return '#';
  }
  LexPopNoRestore(cc);
  if(define){
    if(cc->inactive){ LexSkipEol(cc);return 0; }
    return LexDefineRead(cc)?0:LX_ERROR;
  }
  if(otherwise||end){
    if(!cc->condition_depth)return LX_ERROR;
    int *top=&cc->condition[cc->condition_depth-1];
    if(!(*top&1))cc->inactive--;
    if(end)cc->condition_depth--;
    else {
      if(*top&2)return LX_ERROR;
      *top=(*top^1)|2;
      if(!(*top&1))cc->inactive++;
    }
    return 0;
  }
  if(assertion&&cc->inactive)return 0;
  if(!assertion&&cc->condition_depth>=64)return LX_ERROR;
  // Build-time linking may never instantiate source expressions. Leave
  // its assertions to the statement compiler's constant expression pass.
  if(assertion && (cc->flags&LX_AOT))return LX_LAYOUT_ASSERT;
  // Defer only assertions beginning with a layout operand. Ordinary
  // directive expressions continue through LexExpression and Wasm.
  if(assertion && (cc->flags&LX_SOURCE_LAYOUT)){
    char *p=cc->ptr-!!((cc->flags&CCF_USE_LAST_U16)&&cc->last);
    while(*p==' '||*p==9||*p=='('||*p=='!')p++;
    if(*p=='$' || ((match(p,"offset")||match(p,"sizeof"))&&
        (p[6]=='('||p[6]==' '||p[6]==9)))return LX_DECL_ASSERT;
  }
  int take=0;
  if(ifexpr&&!cc->inactive){
    // LexExpression consumes the first token after the expression. Deliver
    // it to the selected branch, including another # directive, exactly once.
    if((cc->flags&LX_AOT)||++cc->evaluated>256)return LX_ERROR;
    Bool ok=FALSE;
    cc->flags=(cc->flags&~LX_DIRECTIVES)|LX_IN_CONDITION;
    if(Lex(cc))take=!!LexExpression(cc,&ok);
    cc->flags=(cc->flags&~LX_IN_CONDITION)|LX_DIRECTIVES;
    if(!ok||cc->token==LX_ERROR)return LX_ERROR;
    cc->pending_token=TRUE;
    // Lex.HC KW_ASSERT issues a warning and passes the lookahead to the
    // enclosing parser. The expression has already executed as Wasm.
    if(assertion){
      if(!take)cc->warning_count++;
      return 0;
    }
  } else if(ifdef||ifndef){
    if(LexOne(cc)!=LX_TK_IDENT)return LX_ERROR;
    if(!cc->inactive)take=(lexDefined(cc,cc->ident)!=ifndef);
  } else if(!cc->inactive)take=!!(cc->flags&(LX_AOT|LX_OBJECT))==ifaot;
  cc->condition[cc->condition_depth++]=take;
  if(!take)cc->inactive++;
  return 0;
}
static I64 Lex(CCmpCtrl *cc){
  if (compilerSealed) __builtin_trap();
  compilerLex++;
  for(;;){
    int token=cc->pending_token?cc->token:LexOne(cc);
    cc->pending_token=FALSE;
    CLexFile *file=cc->lex_include_stk;
    if(file->macro_origin)cc->start=file->macro_origin;
    if(token==LX_ERROR)return token;
    if(!token){
      if(file->macro_origin){
"""
# Restore the caller's one-character pushback exactly as LexGetChar does.
pop = fn("Compiler/Lex", "LexGetChar")
out += "        CLexFile *tmpf;\n" + segment(
    pop, "\t  tmpf=LexFilePop(cc);", "\t  if (!(cc->last_U16=tmpf->last_U16))"
)
out += """
        cc->flags&=~CCF_LAST_WAS_DOT;
        if((cc->last_U16=tmpf->last_U16))cc->flags|=CCF_USE_LAST_U16;
        continue;
      }
      if(!file->next&&cc->condition_depth)return lexError(cc);
      return token;
    }
    if((cc->flags&LX_DIRECTIVES)&&token=='#'){
      token=lexDirective(cc);
      if(token==LX_ERROR)return lexError(cc);
      if(!token)continue;
    }
    if(cc->inactive)continue;
    // In a class directive PrsVarLst has already computed the byte
    // offset. The ordinary '$' token outside the expression still
    // belongs to declarations and IC_RIP.
    if(token=='$' && (cc->flags&(LX_CLASS_OFFSET|LX_IN_CONDITION))==
                               (LX_CLASS_OFFSET|LX_IN_CONDITION)){
      cc->cur_i64=cc->class_dol_offset;
      return cc->token=LX_TK_I64;
    }
    if(token==LX_TK_IDENT && (cc->flags&(LX_DIRECTIVES|LX_IN_CONDITION))){
      const LexDefine *def=lexDefineFind(cc,cc->ident);
      if(def){
        if(file->depth>=15||++cc->expansions>16384||
           (cc->expanded_bytes+=def->length)>1048576)return lexError(cc);
        for(CLexFile*f=file;f;f=f->next)if(f->buf==def->data)return lexError(cc);
        LexIncludeStr(cc,(char *)def->name,def->data);
        cc->lex_include_stk->macro_origin=cc->start;
        continue;
      }
      // An active #if consumes its operand now. Ordinary statements
      // defer resolution until preceding DefinePrint calls have run.
      if(cc->flags&LX_IN_CONDITION){
        I64 value;
        int k=numericDefinition(cc->ident,&value);
        if(k){cc->cur_i64=value;return cc->token=k;}
      }
    }
    if(token==LX_TK_STR)LexExtStr(cc,NULL,TRUE);
    return token;
  }
}
"""

# The browser instantiates the same import-free scalar module used at the
# prompt. COCCompile's IC_RETURN_VAL2 emits an i64 with the raw bits of either
# numeric type. Preserving bit patterns is essential for LexExpression().
exp = fn("Compiler/PrsExp", "LexExpression2Bin")
exp = exp.replace("I64 *_type=NULL", "I64 *_type")
exp = exp.replace(
    "Bool old_trace=Btr(&cc->flags,CCf_PASS_TRACE_PRESENT);",
    """CPrsStk ps={0};
  count=coc_count=0;
  cc->uses_float=cc->uses_power=cc->uses_intrinsic=cc->chain=0;""",
)
exp = exp.replace(
    "  COCPush(cc);", "  COCPush(cc);\n  CCodeCtrl *saved=cc->coc.coc_next;"
)
exp = exp.replace(
    "PrsExpression(cc,NULL,FALSE)", "PrsExpression(cc,&ps,0) && cc->token!=LX_ERROR"
)
exp = exp.replace("IC_RETURN_VAL,", "IC_RETURN_VAL2,")
# An invalid intrinsic argument can abandon its own COCPush. Restore the
# correct outer snapshot even on such a parse failure.
exp = exp.replace("  COCPop(cc);", "  cc->coc.coc_next=saved;\n  COCPop(cc);")
exp = exp.replace("  BEqu(&cc->flags,CCf_PASS_TRACE_PRESENT,old_trace);\n", "")
expr = fn("Compiler/PrsExp", "LexExpression")
expr = expr.replace("CCmpCtrl *cc)", "CCmpCtrl *cc,Bool *ok)")
expr = expr.replace("I64 res;", "I64 res,type;")
expr = expr.replace("LexExpression2Bin(cc)", "LexExpression2Bin(cc,&type)")
expr = expr.replace(
    "    res=Call(machine_code);\n    Free(machine_code);",
    """    int previous=trap;
    trap=0;
    res=execute(machine_code,pos);
    *ok=!trap && !(numericFaultByte && res==2);
    trap=previous;""",
)
save("lexcondition", "static int trap;\nstatic " + exp + "\nstatic " + expr + "\n")
