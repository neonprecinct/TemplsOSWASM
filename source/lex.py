"""Source-specific lowering of the 5.03 plain-text compiler stream.

The browser loader owns each input buffer. The scanner has a bounded file
stack and feeds both the immediate-expression and statement backends.
"""


def lx(s):
    return re.sub(r"\bTK_", "LX_TK_", s)


def segment(source, begin, end):
    start = source.index(begin)
    return source[start : source.index(end, start)]


def bitmap(name):
    text = src("Kernel/StrA")
    item = re.search("char_bmp_" + name + r"\[16\]=\s*(\{[^}]*\})", text)[1]
    return f"static const U32 lx_{name}[16]={item};\n"


kernel = Path("T/Kernel/KernelA.HH").read_text("latin1")
out = lx("\n".join(re.findall(r"^#define TK_\w+\s+(?:0x\w+|\d+)", kernel, re.M))) + "\n"
out += "".join(
    bitmap(k)
    for k in [
        "alpha_numeric",
        "non_eol",
        "hex_numeric",
        "dec_numeric",
        "non_eol_white_space",
    ]
)
out += """
static int lexTestBit(const U32 *table,U32 bit){
  return bit<512 && (table[bit>>5]>>(bit&31)&1);
}
enum { LX_ERROR=511, LX_KEEP_LINES=16 };
#define LX_DIRECTIVES 64
#define LX_AOT 128
static int lexError(CCmpCtrl*cc){return cc->token=LX_ERROR;}
static int lexPutback(CCmpCtrl*cc){
 int use=cc->flags&CCF_USE_LAST_U16;
 cc->flags&=~CCF_USE_LAST_U16;
 return use;
}
"""
# Preserve the symbol and operator tables with the ISO token numbers.
s = fn("Compiler/CInit", "CmpFillTables")
s = s[s.index("  cmp.dual_U16_tokens1=") : s.index("  d['=']\t ")]
s = re.sub(r"cmp\.(\w+)=d=CAlloc\(sizeof\(U32\)\*TK_TKS_NUM\);", r"d=cmp.\1;", s)
s = s.replace("d=cmp.binary_ops;", "d=cmp.lex_ops;")
s = re.sub(r"=([^=\n]*?)<<16\+", r"=(\1<<16)+", s)
out += "static void CmpFillTables(){U32 *d;\n" + lx(s) + "}\n"
# Adapt the allocation and file ownership boundary to preallocated memory.
s = fn("Compiler/Lex", "LexFilePush")
s = s.replace(
    "CAlloc(sizeof(CLexFile))",
    "&cc->file[cc->lex_include_stk ? cc->lex_include_stk->depth+2 : 0]",
)
out += (
    s.replace("  if (res->next=", "  res->macro_origin=NULL;res->system_header=res->window_source=0;\n  if (res->next=") + "\n"
)
s = fn("Compiler/Lex", "LexFilePop")
out += (
    s[: s.index("    if ((")]
    + "    cc->lex_include_stk=tmpf->next;\n  }\n  return cc->lex_include_stk;\n}\n"
)
out += fn("Compiler/LexLib", "LexBackupLastChar") + "\n"
s = fn("Compiler/Lex", "LexIncludeStr")
out += (
    "static void LexIncludeStr(CCmpCtrl *cc,char *abs_filename,char *src){\n"
    + segment(s, "  LexBackupLastChar", "  if (actual_file)")
    + "  StrCpy(tmpf->full_name,abs_filename);\n"
    + s[s.index("  tmpf->line_num=1;") :]
    + "\n"
)
s = fn("Compiler/Lex", "CmpCtrlNew")
out += (
    "static CCmpCtrl *CmpCtrlNew(CCmpCtrl *cc,char *buf,I64 flags){\n  CLexFile *tmpf;\n  memset(cc,0,__builtin_offsetof(CCmpCtrl,arena));\n  cc->flags=flags;\n  tmpf=LexFilePush(cc);\n"
    + s[s.index("  tmpf->buf=tmpf->buf_ptr=") :]
    + "\n"
)
s = fn("Compiler/Lex", "CmpCtrlDel")
out += s[: s.index("  LinkedLstDel")] + "}\n"
s = fn("Compiler/Lex", "LexGetChar")
out += (
    lx(
        s[: s.index("  U8 *ptr,*src;")]
        + """  char *src;
  CLexFile *tmpf;
  if(!lexPutback(cc)){
lgc_start1:
    src=cc->cur_buf_ptr++;
    switch (cc->last_U16=(U8)*src++) {
      case 0:
"""
        + segment(s, "\t    if (src)\n", "\n\t  }\n\t}\n\tbreak;")
        + "\n        break;\n"
        + segment(s, "      case CH_CURSOR:", "      case 0xFF:")
        + """      default:break;
    }
"""
        + segment(s, "    if (cc->last_U16==CH_SHIFT_SPACE)", "    if (cc->opts")
        + "  }\n  return cc->last_U16;\n}\n"
    )
    .replace("if (!(tmpf->flags & LFSF_DOC)) {", "{")
    .replace("CH_CURSOR", "5")
    .replace("CH_SHIFT_SPACE", "31")
    .replace("CH_SPACE", "32")
)
out += fn("Compiler/Lex", "LexSkipEol").replace("$WW,0$", "") + "\n"
s = fn("Compiler/Lex", "LexInStr")
s = s.replace("if (!ch || ch==", "if (!ch) return -1;\n    if (ch==")
s = s.replace("while (i<size-1)", "while (i<size)").replace(
    "} else if (ch==", "} else if (i==size-1) break;\n    else if (ch==", 1
)
# LexDollar exposes a DolDoc command in a quoted string with its inner
# quotes escaped. For this contiguous stream LexInStr can keep the quotes
# directly. Use the mounted release's command names, including +LC, -X,
# and other flag suffixes, and leave escaped $$ as one literal dollar.
cmds = src("Adam/DolDoc/DocInit").split('DefineLstLoad("ST_DOC_CMDS",')[1].split(");")[0]
out += """static int lexDollarCmd(I64 first, const char *rest) {
 static const char names[] = """ + cmds + """;
 if (!*rest || !(rest[1]==',' || rest[1]=='+' || rest[1]=='-')) return 0;
 for (const char *name=names; *name; name+=3)
   if (name[0]==first && name[1]==rest[0]) {
     for(const char *p=rest+2; *p && *p!=10 && *p!=13; p++)
       if (*p=='$') return 1;
     break;
   }
 return 0;
}
"""
assert all(len(code)==2 for code in re.findall(r'(\w+)\\0',cmds))
s = s.replace("I64 i=0,j,k,ch;", "I64 i=0,j,k,ch; Bool link=FALSE;")
s = s.replace("    if (ch=='\"') {", "    if (!link && ch=='\"') {")
s = s.replace("if (cc->dollar_cnt)\n\tcc->dollar_cnt--;",
              "if (cc->dollar_cnt) {cc->dollar_cnt--;link=FALSE;}")
s = s.replace("cc->dollar_cnt=1;",
              "cc->dollar_cnt=1;link=lexDollarCmd(cc->last_U16,cc->cur_buf_ptr);")
out += s + "\n"
# Materialize KMain's decimal powers at build time. Keep the original
# Pow10I64 index base, including the unused entry at index zero.
out += (
    "static const F64 pow10_I64[]={0.0,"
    + ",".join("1e" + str(i) for i in range(-308, 309))
    + "};\n"
)
out += (
    re.sub(
        r"if \(i>308\)\s+return .;",
        "if(i>308)return __builtin_inf();",
        fn("Kernel/KMathB", "Pow10I64"),
    )
    + "\n"
)
s = fn("Compiler/Lex", "Lex")
# A source file on the guest volume contains raw DolDoc commands. Convert
# signed vertical shifts at identifier boundaries to the same token numbers
# LexGetChar produces for DOCT_SHIFTED_Y. Leave strings and comments intact.
lex = """static I64 lexScript(CCmpCtrl *cc,I64 ch){
  if(ch!='$$')return ch;
  char *s=cc->cur_buf_ptr;
  if(s[0]!='S'||s[1]!='Y'||s[2]!=',')return ch;
  s+=3;
  int negative=*s=='-',nonzero=0;
  if(negative||*s=='+')s++;
  if(*s<'0'||*s>'9')return ch;
  while(*s>='0'&&*s<='9')nonzero|=*s++!='0';
  if(*s!='$$')return ch;
  cc->cur_buf_ptr=s+1;
  return !nonzero?TK_NORMALSCRIPT:negative?TK_SUPERSCRIPT:TK_SUBSCRIPT;
}
static I64 LexOne(CCmpCtrl *cc){
  if (compilerSealed) __builtin_trap();
  U64 i;
  I64 j,k,l,ch;
  Bool str_done,neg_e;
  U8 *buf=(U8*)cc->ident;
  if(!cc->lex_include_stk)CmpCtrlNew(cc,cc->ptr,0);
  cc->last_line_num=cc->lex_include_stk->line_num;
  // A single-character lookahead that stops on CR has not consumed
  // the LF yet. Keep ICAdd's source line identical to an LF-only file.
  if((cc->flags&CCF_USE_LAST_U16) && cc->last_U16=='\\r' && *cc->cur_buf_ptr=='\\n')
    cc->last_line_num++;
  while(TRUE){
lex_cont:
    cc->start=cc->cur_buf_ptr-!!((cc->flags&CCF_USE_LAST_U16)&&cc->last_U16);
    switch (ch=lexScript(cc,LexGetChar(cc))) {
      case 0:return cc->token=TK_EOF;
"""
lex += segment(s, "      case TK_SUPERSCRIPT:", "      case '@':")
lex += "      case '@':\n"
lex += segment(s, "      case 'A'...", "\ttmph=NULL;").replace(
    "ch=LexGetChar(cc)", "ch=lexScript(cc,LexGetChar(cc))")
lex += """        cc->token=TK_IDENT;
        goto lex_end;
"""
lex += segment(s, "      case '0'...", """      case '"':""")
# Accept an explicit positive exponent and reject a missing exponent.
lex = lex.replace(
    "neg_e=FALSE;", "neg_e=FALSE;\n\tif (ch=='+') ch=LexGetChar(cc);\n\telse"
)
lex = lex.replace(
    "\tj=0;\n\twhile (TRUE) {\n\t  if (Bt(char_bmp_dec_numeric,ch))",
    "\tif(!Bt(char_bmp_dec_numeric,ch))return lexError(cc);\n\tj=0;\n\twhile (TRUE) {\n\t  if (Bt(char_bmp_dec_numeric,ch))",
)
lex = lex.replace("j=j*10+ch-'0';", "j=j>=100000?100000:j*10+ch-'0';")
lex += """      case '"':
        if(!cc->str_buf||cc->str_cap<1)return lexError(cc);
        cc->dollar_cnt=0;
        i=LexInStr(cc,cc->str_buf,cc->str_cap,&str_done);
        if(!str_done||i<1||i>(U64)cc->str_cap)return lexError(cc);
        cc->cur_str_len=i;
        cc->token=TK_STR;
        goto lex_end;
"""
lex += segment(
    s, "      case '\\'':\n\tif (cc->flags&CCF_NO_CHAR_CONST)", "      case '#':"
)
lex = lex.replace("if (cc->flags&CCF_NO_CHAR_CONST)\n\t  break;", "")
lex = lex.replace("k.u8[j]", "((U8*)&k)[j]")
# Check the closing delimiter even when the last byte was an escaped quote.
lex = lex.replace(
    "if (ch!='\\'' && (ch=LexGetChar(cc)) && ch!='\\'')",
    "if ((j==8 ? LexGetChar(cc) : ch)!='\\'')",
)
lex += "      case '#':cc->token=ch;goto lex_end;\n"
# CCF_KEEP_NEW_LINES matters to DocCodeTools' paired lookahead lexers.
lex += segment(s, "      case '\\n':\n\tif (!(cc->flags&CCF_KEEP_NEW_LINES))", "      case '.':").replace(
    "      case TK_INS_BIN:\n      case TK_INS_BIN_SIZE:\n", ""
)
lex += "      case '.':\n"
lex += segment(s, "\tif (cc->flags&CCF_LAST_WAS_DOT)", "lex_dot_dot:").replace(
    "'0'<=ch<='9'", "'0'<=ch && ch<='9'"
)
lex += segment(s, "lex_dot_dot:", "\tif (!(i=cmp.dual_U16_tokens1[ch]))")
lex += """
        if(ch=='$$' && cc->cur_buf_ptr[0]=='I' && (cc->cur_buf_ptr[1]=='B'||cc->cur_buf_ptr[1]=='S') && cc->cur_buf_ptr[2]==','){
          do ch=LexGetChar(cc);while(ch&&ch!='$$');
          if(!ch)return lexError(cc);
          cc->token=TK_INS_BIN;
          goto lex_end;
        }
"""
lex += s[s.index("\tif (!(i=cmp.dual_U16_tokens1[ch]))") :]
lex = lex.replace("cc->flags&CCF_KEEP_NEW_LINES", "cc->flags&LX_KEEP_LINES")
lex = lex.replace("cc->char_bmp_alpha_numeric", "char_bmp_alpha_numeric")
lex = lex.replace("i>=STR_LEN", "i>=sizeof(cc->ident)")
lex = re.sub(r'LexExcept\(cc,"[^"]*"\);', "return lexError(cc);", lex)
lex = lex.replace("i.u16[0]", "(i&65535)").replace("i.u16[1]", "(i>>16)")
lex = lex.replace("128...255", "128 ... 255").replace("case TK_TKS_NUM:", "default:")
lex = lex.replace("return cc->token=TK_EOF;", "return lexError(cc);").replace(
    "case 0:return lexError(cc);", "case 0:return cc->token=TK_EOF;"
)
lex = lex.replace("cc->token=TK_EOF;\n\t\tgoto lex_end;", "return lexError(cc);")
out += lx(lex) + "\n"
exec(Path("lexstream.py").read_text())
out = out.replace("cur_buf_ptr", "ptr").replace("last_U16", "last")
out = out.replace("'$$'", "'$'").replace("<<4+", "<<4)+").replace("<<1+", "<<1)+")
out = re.sub(r"([ij])=([ij])<<(1|4)\)\+", r"\1=(\2<<\3)+", out)
out = out.replace("Bt(char_bmp_", "lexTestBit(lx_")
save("lex", out.replace(chr(92) + chr(96), chr(96)))
