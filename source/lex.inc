#define LX_TK_EOF		0
#define LX_TK_SUPERSCRIPT	0x001
#define LX_TK_SUBSCRIPT	0x002
#define LX_TK_NORMALSCRIPT	0x003
#define LX_TK_IDENT	0x100
#define LX_TK_STR		0x101
#define LX_TK_I64		0x102
#define LX_TK_CHAR_CONST	0x103
#define LX_TK_F64		0x104
#define LX_TK_PLUS_PLUS	0x105
#define LX_TK_MINUS_MINUS	0x106
#define LX_TK_DEREFERENCE	0x107
#define LX_TK_DBL_COLON	0x108
#define LX_TK_SHL		0x109
#define LX_TK_SHR		0x10A
#define LX_TK_EQU_EQU	0x10B
#define LX_TK_NOT_EQU	0x10C
#define LX_TK_LESS_EQU	0x10D
#define LX_TK_GREATER_EQU	0x10E
#define LX_TK_AND_AND	0x10F
#define LX_TK_OR_OR	0x110
#define LX_TK_XOR_XOR	0x111
#define LX_TK_SHL_EQU	0x112
#define LX_TK_SHR_EQU	0x113
#define LX_TK_MUL_EQU	0x114
#define LX_TK_DIV_EQU	0x115
#define LX_TK_AND_EQU	0x116
#define LX_TK_OR_EQU	0x117
#define LX_TK_XOR_EQU	0x118
#define LX_TK_ADD_EQU	0x119
#define LX_TK_SUB_EQU	0x11A
#define LX_TK_IF		0x11B
#define LX_TK_IFDEF	0x11C
#define LX_TK_IFNDEF	0x11D
#define LX_TK_IFAOT	0x11E
#define LX_TK_IFJIT	0x11F
#define LX_TK_ENDIF	0x120
#define LX_TK_ELSE		0x121
#define LX_TK_MOD_EQU	0x122
#define LX_TK_DOT_DOT	0x123
#define LX_TK_ELLIPSIS	0x124
#define LX_TK_INS_BIN	0x125
#define LX_TK_INS_BIN_SIZE 0x126
#define LX_TK_TKS_NUM	0x127
static const U32 lx_alpha_numeric[16]={0x0000000,0x03FF0000,0x87FFFFFF,0x07FFFFFE,
  0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF,
  0,0,0,0,0,0,0,0};
static const U32 lx_non_eol[16]={0xFFFFDBFE,0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF,
  0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF,
  0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF,
  0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF,0xFFFFFFFF};
static const U32 lx_hex_numeric[16]={0x0000000,0x03FF0000,0x7E,0x7E,0,0,0,0,0,0,0,0,0,0,0,0};
static const U32 lx_dec_numeric[16]={0x0000000,0x03FF0000,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static const U32 lx_non_eol_white_space[16]={0x80000200,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0};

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
static void CmpFillTables(){U32 *d;
  d=cmp.dual_U16_tokens1;
  d['!']=(LX_TK_NOT_EQU<<16)+'=';
  d['&']=(LX_TK_AND_AND<<16)+'&';
  d['*']=(LX_TK_MUL_EQU<<16)+'=';
  d['+']=(LX_TK_PLUS_PLUS<<16)+'+';
  d['-']=(LX_TK_DEREFERENCE<<16)+'>';
  d['/']='*';
  d[':']=(LX_TK_DBL_COLON<<16)+':';
  d['<']=(LX_TK_LESS_EQU<<16)+'=';
  d['=']=(LX_TK_EQU_EQU<<16)+'=';
  d['>']=(LX_TK_GREATER_EQU<<16)+'=';
  d['^']=(LX_TK_XOR_EQU<<16)+'=';
  d['|']=(LX_TK_OR_OR<<16)+'|';
  d['%']=(LX_TK_MOD_EQU<<16)+'=';

  d=cmp.dual_U16_tokens2;
  d['&']=(LX_TK_AND_EQU<<16)+'=';
  d['+']=(LX_TK_ADD_EQU<<16)+'=';
  d['-']=(LX_TK_MINUS_MINUS<<16)+'-';
  d['/']='/';
  d['<']=(LX_TK_SHL<<16)+'<';
  d['>']=(LX_TK_SHR<<16)+'>';
  d['^']=(LX_TK_XOR_XOR<<16)+'^';
  d['|']=(LX_TK_OR_EQU<<16)+'=';

  d=cmp.dual_U16_tokens3;
  d['-']=(LX_TK_SUB_EQU<<16)+'=';
  d['/']=(LX_TK_DIV_EQU<<16)+'=';

  d=cmp.lex_ops;
  d['`']   =((PREC_EXP+ASSOCF_RIGHT)<<16)+IC_POWER;
  d[LX_TK_SHL]=((PREC_EXP+ASSOCF_LEFT)<<16)+IC_SHL;
  d[LX_TK_SHR]=((PREC_EXP+ASSOCF_LEFT)<<16)+IC_SHR;

  d['*']=(PREC_MUL<<16)+IC_MUL;
  d['/']=((PREC_MUL+ASSOCF_LEFT)<<16)+IC_DIV;
  d['%']=((PREC_MUL+ASSOCF_LEFT)<<16)+IC_MOD;

  d['&']=(PREC_AND<<16)+IC_AND;

  d['^']=(PREC_XOR<<16)+IC_XOR;

  d['|']=(PREC_OR<<16)+IC_OR;

  d['+']=(PREC_ADD<<16)+IC_ADD;
  d['-']=((PREC_ADD+ASSOCF_LEFT)<<16)+IC_SUB;

  d['<']		=(PREC_CMP<<16)+IC_LESS;
  d['>']		=(PREC_CMP<<16)+IC_GREATER;
  d[LX_TK_LESS_EQU]	=(PREC_CMP<<16)+IC_LESS_EQU;
  d[LX_TK_GREATER_EQU]	=(PREC_CMP<<16)+IC_GREATER_EQU;

  d[LX_TK_EQU_EQU]	=(PREC_CMP2<<16)+IC_EQU_EQU;
  d[LX_TK_NOT_EQU]	=(PREC_CMP2<<16)+IC_NOT_EQU;

  d[LX_TK_AND_AND]	=(PREC_AND_AND<<16)+IC_AND_AND;

  d[LX_TK_XOR_XOR]	=(PREC_XOR_XOR<<16)+IC_XOR_XOR;

  d[LX_TK_OR_OR]	=(PREC_OR_OR<<16)+IC_OR_OR;

}
CLexFile *LexFilePush(CCmpCtrl *cc)
{//#include file push.
  CLexFile *res=&cc->file[cc->lex_include_stk ? cc->lex_include_stk->depth+2 : 0];
  res->macro_origin=NULL;res->system_header=res->window_source=0;
  if (res->next=cc->lex_include_stk)
    res->depth=res->next->depth+1;
  else
    res->depth=-1; //Include depth starts with -1.
  return cc->lex_include_stk=res;
}
CLexFile *LexFilePop(CCmpCtrl *cc)
{//#include file pop.
  CLexFile *tmpf;
  if (tmpf=cc->lex_include_stk) {
    cc->lex_include_stk=tmpf->next;
  }
  return cc->lex_include_stk;
}
U0 LexBackupLastChar(CCmpCtrl *cc)
{
  CLexFile *tmpf=cc->lex_include_stk;
  tmpf->buf_ptr=cc->ptr;
  if (cc->flags & CCF_USE_LAST_U16) {
    tmpf->last=cc->last;
    cc->flags&=~CCF_USE_LAST_U16;
  } else
    tmpf->last=0;
}
static void LexIncludeStr(CCmpCtrl *cc,char *abs_filename,char *src){
  LexBackupLastChar(cc);
  CLexFile *tmpf=LexFilePush(cc);
  StrCpy(tmpf->full_name,abs_filename);
  tmpf->line_num=1;
  tmpf->buf=tmpf->buf_ptr=tmpf->line_start=cc->ptr=src;
}
static CCmpCtrl *CmpCtrlNew(CCmpCtrl *cc,char *buf,I64 flags){
  CLexFile *tmpf;
  memset(cc,0,__builtin_offsetof(CCmpCtrl,arena));
  cc->flags=flags;
  tmpf=LexFilePush(cc);
  tmpf->buf=tmpf->buf_ptr=tmpf->line_start=cc->ptr=buf;
  tmpf->line_num=1;
  return cc;
}
U0 CmpCtrlDel(CCmpCtrl *cc)
{//Free CCmpCtrl.
  while (LexFilePop(cc));
}
I64 LexGetChar(CCmpCtrl *cc)
{//Get one char from stream. Allow put-back one.
  char *src;
  CLexFile *tmpf;
  if(!lexPutback(cc)){
lgc_start1:
    src=cc->ptr++;
    switch (cc->last=(U8)*src++) {
      case 0:
	    if (src)
	      cc->ptr=src-1;
	    cc->last=LX_TK_EOF;
        break;
      case 5:
	goto lgc_start1;
      case '\n':
	tmpf=cc->lex_include_stk;
	{
	  tmpf->line_num++;
	  cmp.compiled_lines++;
	  tmpf->line_start=src;
	}
	break;
      default:break;
    }
    if (cc->last==31)
      cc->last=32;
  }
  return cc->last;
}
U0 LexSkipEol(CCmpCtrl *cc)
{//$LK,"LexGetChar",A="MN:LexGetChar"$ to NULL until end-of-line.
  I64 ch;
  do ch=LexGetChar(cc);
  while (lexTestBit(lx_non_eol,ch));
}
static int lexDollarCmd(I64 first, const char *rest) {
 static const char names[] = 
	"TX\0CR\0SR\0TB\0PB\0CU\0MK\0PT\0CL\0PL\0LM\0RM\0HD\0FO\0ID\0FG\0"
	"BG\0FD\0BD\0WW\0HL\0BK\0IV\0UL\0SX\0SY\0CM\0AN\0LK\0BT\0"
	"DA\0CB\0LS\0MA\0MU\0HX\0TR\0SP\0IB\0IS\0SO\0HC\0ER\0";
 if (!*rest || !(rest[1]==',' || rest[1]=='+' || rest[1]=='-')) return 0;
 for (const char *name=names; *name; name+=3)
   if (name[0]==first && name[1]==rest[0]) {
     for(const char *p=rest+2; *p && *p!=10 && *p!=13; p++)
       if (*p=='$') return 1;
     break;
   }
 return 0;
}
I64 LexInStr(CCmpCtrl *cc,U8 *buf,I64 size,Bool *done)
{
  I64 i=0,j,k,ch; Bool link=FALSE;
  *done=TRUE;
  while (i<size) {
    ch=LexGetChar(cc);
    if (!ch) return -1;
    if (!link && ch=='"') {
      buf[i++]=0;
      return i;
    } else if (i==size-1) break;
    else if (ch=='\\') {
      switch (ch=LexGetChar(cc)) {
	case '0':
	  buf[i++]=0;
	  break;
	case '\'':
	  buf[i++]='\'';
	  break;
	case '`':
	  buf[i++]='`';
	  break;
	case '\\':
	  buf[i++]='\\';
	  break;
	case '"':
	  buf[i++]='"';
	  break;
	case 'd':
	  buf[i++]='$';
	  break;
	case 'n':
	  buf[i++]='\n';
	  break;
	case 'r':
	  buf[i++]='\r';
	  break;
	case 't':
	  buf[i++]='\t';
	  break;
	case 'x':
	case 'X':
	  j=0;
	  for (k=0;k<2;k++) {
	    ch=ToUpper(LexGetChar(cc));
	    if (lexTestBit(lx_hex_numeric,ch)) {
	      if (ch<='9')
		j=(j<<4)+ch-'0';
	      else
		j=(j<<4)+ch-'A'+10;
	    } else {
	      cc->flags|=CCF_USE_LAST_U16;
	      break;
	    }
	  }
	  buf[i++]=j;
	  break;
	default:
	  cc->flags|=CCF_USE_LAST_U16;
	  buf[i++]='\\';
      }
    } else if (ch=='$') {
      buf[i++]='$';
      if (cc->dollar_cnt) {cc->dollar_cnt--;link=FALSE;}
      else if (LexGetChar(cc)!='$') {
	cc->dollar_cnt=1;link=lexDollarCmd(cc->last,cc->ptr);
	cc->flags|=CCF_USE_LAST_U16;
      }
    } else
      buf[i++]=ch;
  }
  *done=FALSE;
  return i;
}
static const F64 pow10_I64[]={0.0,1e-308,1e-307,1e-306,1e-305,1e-304,1e-303,1e-302,1e-301,1e-300,1e-299,1e-298,1e-297,1e-296,1e-295,1e-294,1e-293,1e-292,1e-291,1e-290,1e-289,1e-288,1e-287,1e-286,1e-285,1e-284,1e-283,1e-282,1e-281,1e-280,1e-279,1e-278,1e-277,1e-276,1e-275,1e-274,1e-273,1e-272,1e-271,1e-270,1e-269,1e-268,1e-267,1e-266,1e-265,1e-264,1e-263,1e-262,1e-261,1e-260,1e-259,1e-258,1e-257,1e-256,1e-255,1e-254,1e-253,1e-252,1e-251,1e-250,1e-249,1e-248,1e-247,1e-246,1e-245,1e-244,1e-243,1e-242,1e-241,1e-240,1e-239,1e-238,1e-237,1e-236,1e-235,1e-234,1e-233,1e-232,1e-231,1e-230,1e-229,1e-228,1e-227,1e-226,1e-225,1e-224,1e-223,1e-222,1e-221,1e-220,1e-219,1e-218,1e-217,1e-216,1e-215,1e-214,1e-213,1e-212,1e-211,1e-210,1e-209,1e-208,1e-207,1e-206,1e-205,1e-204,1e-203,1e-202,1e-201,1e-200,1e-199,1e-198,1e-197,1e-196,1e-195,1e-194,1e-193,1e-192,1e-191,1e-190,1e-189,1e-188,1e-187,1e-186,1e-185,1e-184,1e-183,1e-182,1e-181,1e-180,1e-179,1e-178,1e-177,1e-176,1e-175,1e-174,1e-173,1e-172,1e-171,1e-170,1e-169,1e-168,1e-167,1e-166,1e-165,1e-164,1e-163,1e-162,1e-161,1e-160,1e-159,1e-158,1e-157,1e-156,1e-155,1e-154,1e-153,1e-152,1e-151,1e-150,1e-149,1e-148,1e-147,1e-146,1e-145,1e-144,1e-143,1e-142,1e-141,1e-140,1e-139,1e-138,1e-137,1e-136,1e-135,1e-134,1e-133,1e-132,1e-131,1e-130,1e-129,1e-128,1e-127,1e-126,1e-125,1e-124,1e-123,1e-122,1e-121,1e-120,1e-119,1e-118,1e-117,1e-116,1e-115,1e-114,1e-113,1e-112,1e-111,1e-110,1e-109,1e-108,1e-107,1e-106,1e-105,1e-104,1e-103,1e-102,1e-101,1e-100,1e-99,1e-98,1e-97,1e-96,1e-95,1e-94,1e-93,1e-92,1e-91,1e-90,1e-89,1e-88,1e-87,1e-86,1e-85,1e-84,1e-83,1e-82,1e-81,1e-80,1e-79,1e-78,1e-77,1e-76,1e-75,1e-74,1e-73,1e-72,1e-71,1e-70,1e-69,1e-68,1e-67,1e-66,1e-65,1e-64,1e-63,1e-62,1e-61,1e-60,1e-59,1e-58,1e-57,1e-56,1e-55,1e-54,1e-53,1e-52,1e-51,1e-50,1e-49,1e-48,1e-47,1e-46,1e-45,1e-44,1e-43,1e-42,1e-41,1e-40,1e-39,1e-38,1e-37,1e-36,1e-35,1e-34,1e-33,1e-32,1e-31,1e-30,1e-29,1e-28,1e-27,1e-26,1e-25,1e-24,1e-23,1e-22,1e-21,1e-20,1e-19,1e-18,1e-17,1e-16,1e-15,1e-14,1e-13,1e-12,1e-11,1e-10,1e-9,1e-8,1e-7,1e-6,1e-5,1e-4,1e-3,1e-2,1e-1,1e0,1e1,1e2,1e3,1e4,1e5,1e6,1e7,1e8,1e9,1e10,1e11,1e12,1e13,1e14,1e15,1e16,1e17,1e18,1e19,1e20,1e21,1e22,1e23,1e24,1e25,1e26,1e27,1e28,1e29,1e30,1e31,1e32,1e33,1e34,1e35,1e36,1e37,1e38,1e39,1e40,1e41,1e42,1e43,1e44,1e45,1e46,1e47,1e48,1e49,1e50,1e51,1e52,1e53,1e54,1e55,1e56,1e57,1e58,1e59,1e60,1e61,1e62,1e63,1e64,1e65,1e66,1e67,1e68,1e69,1e70,1e71,1e72,1e73,1e74,1e75,1e76,1e77,1e78,1e79,1e80,1e81,1e82,1e83,1e84,1e85,1e86,1e87,1e88,1e89,1e90,1e91,1e92,1e93,1e94,1e95,1e96,1e97,1e98,1e99,1e100,1e101,1e102,1e103,1e104,1e105,1e106,1e107,1e108,1e109,1e110,1e111,1e112,1e113,1e114,1e115,1e116,1e117,1e118,1e119,1e120,1e121,1e122,1e123,1e124,1e125,1e126,1e127,1e128,1e129,1e130,1e131,1e132,1e133,1e134,1e135,1e136,1e137,1e138,1e139,1e140,1e141,1e142,1e143,1e144,1e145,1e146,1e147,1e148,1e149,1e150,1e151,1e152,1e153,1e154,1e155,1e156,1e157,1e158,1e159,1e160,1e161,1e162,1e163,1e164,1e165,1e166,1e167,1e168,1e169,1e170,1e171,1e172,1e173,1e174,1e175,1e176,1e177,1e178,1e179,1e180,1e181,1e182,1e183,1e184,1e185,1e186,1e187,1e188,1e189,1e190,1e191,1e192,1e193,1e194,1e195,1e196,1e197,1e198,1e199,1e200,1e201,1e202,1e203,1e204,1e205,1e206,1e207,1e208,1e209,1e210,1e211,1e212,1e213,1e214,1e215,1e216,1e217,1e218,1e219,1e220,1e221,1e222,1e223,1e224,1e225,1e226,1e227,1e228,1e229,1e230,1e231,1e232,1e233,1e234,1e235,1e236,1e237,1e238,1e239,1e240,1e241,1e242,1e243,1e244,1e245,1e246,1e247,1e248,1e249,1e250,1e251,1e252,1e253,1e254,1e255,1e256,1e257,1e258,1e259,1e260,1e261,1e262,1e263,1e264,1e265,1e266,1e267,1e268,1e269,1e270,1e271,1e272,1e273,1e274,1e275,1e276,1e277,1e278,1e279,1e280,1e281,1e282,1e283,1e284,1e285,1e286,1e287,1e288,1e289,1e290,1e291,1e292,1e293,1e294,1e295,1e296,1e297,1e298,1e299,1e300,1e301,1e302,1e303,1e304,1e305,1e306,1e307,1e308};
F64 Pow10I64(I64 i)
{//F64 int powers of ten.
  if(i>308)return __builtin_inf();
  else if (i<-308)
    return 0.0;
  else
    return pow10_I64[i+309];
}
static I64 lexScript(CCmpCtrl *cc,I64 ch){
  if(ch!='$')return ch;
  char *s=cc->ptr;
  if(s[0]!='S'||s[1]!='Y'||s[2]!=',')return ch;
  s+=3;
  int negative=*s=='-',nonzero=0;
  if(negative||*s=='+')s++;
  if(*s<'0'||*s>'9')return ch;
  while(*s>='0'&&*s<='9')nonzero|=*s++!='0';
  if(*s!='$')return ch;
  cc->ptr=s+1;
  return !nonzero?LX_TK_NORMALSCRIPT:negative?LX_TK_SUPERSCRIPT:LX_TK_SUBSCRIPT;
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
  if((cc->flags&CCF_USE_LAST_U16) && cc->last=='\r' && *cc->ptr=='\n')
    cc->last_line_num++;
  while(TRUE){
lex_cont:
    cc->start=cc->ptr-!!((cc->flags&CCF_USE_LAST_U16)&&cc->last);
    switch (ch=lexScript(cc,LexGetChar(cc))) {
      case 0:return cc->token=LX_TK_EOF;
      case LX_TK_SUPERSCRIPT:
	ch='>';
	goto lex_ident;
      case LX_TK_SUBSCRIPT:
	ch='<';
	goto lex_ident;
      case LX_TK_NORMALSCRIPT:
	ch='=';
	goto lex_ident;
      case '@':
      case 'A'...'Z':
      case 'a'...'z':
      case '_':
      case 128 ... 255:
lex_ident:
	i=0;
	buf[i++]=ch;
	while (TRUE) {
	  if (i>=sizeof(cc->ident))
	    return lexError(cc);
	  else if (!(ch=lexScript(cc,LexGetChar(cc))))
	    break;
	  else if (lexTestBit(lx_alpha_numeric,ch))
	    buf[i++]=ch;
	  else if (ch==LX_TK_SUPERSCRIPT)
	    buf[i++]='>';
	  else if (ch==LX_TK_SUBSCRIPT)
	    buf[i++]='<';
	  else if (ch==LX_TK_NORMALSCRIPT)
	    buf[i++]='=';
	  else {
	    cc->flags|=CCF_USE_LAST_U16;
	    break;
	  }
	}
	buf[i++]=0;
        cc->token=LX_TK_IDENT;
        goto lex_end;
      case '0'...'9':
	i=ch-'0';
	ch=ToUpper(LexGetChar(cc));
	if (ch=='X') {
	  while (TRUE) {
	    ch=ToUpper(LexGetChar(cc));
	    if (lexTestBit(lx_hex_numeric,ch)) {
	      if (ch<='9')
		i=(i<<4)+ch-'0';
	      else
		i=(i<<4)+ch-'A'+10;
	    } else {
	      cc->cur_i64=i;
	      cc->flags|=CCF_USE_LAST_U16;
	      cc->token=LX_TK_I64;
	      goto lex_end;
	    }
	  }
	} else if (ch=='B') {
	  while (TRUE) {
	    ch=LexGetChar(cc);
	    if (ch=='0')
	      i=i<<1;
	    else if (ch=='1')
	      i=(i<<1)+1;
	    else {
	      cc->cur_i64=i;
	      cc->flags|=CCF_USE_LAST_U16;
	      cc->token=LX_TK_I64;
	      goto lex_end;
	    }
	  }
	}
	while (TRUE) {
	  if (lexTestBit(lx_dec_numeric,ch))
	    i=i*10+ch-'0';
	  else {
	    if (ch=='.' || ch=='e' || ch=='E') break;
lex_is_int:
	    cc->cur_i64=i;
	    cc->flags|=CCF_USE_LAST_U16;
	    cc->token=LX_TK_I64;
	    goto lex_end;
	  }
	  ch=LexGetChar(cc);
	}
	if (ch=='.') {
	  ch=LexGetChar(cc);
	  if (ch=='.') {
	    cc->flags|=CCF_LAST_WAS_DOT;
	    goto lex_is_int;
	  }
	}
lex_float_start:
	k=0;
	while (TRUE) {
	  if (lexTestBit(lx_dec_numeric,ch)) {
	    i=i*10+ch-'0';
	    k++;
	  } else {
	    if (ch=='e' || ch=='E')
	      break;
	    cc->cur_f64=i*Pow10I64(-k);
	    cc->flags|=CCF_USE_LAST_U16;
	    cc->token=LX_TK_F64;
	    goto lex_end;
	  }
	  ch=LexGetChar(cc);
	}
	ch=LexGetChar(cc);
	neg_e=FALSE;
	if (ch=='+') ch=LexGetChar(cc);
	else
	if (ch=='-') {
	  neg_e=TRUE;
	  ch=LexGetChar(cc);
	}
	if(!lexTestBit(lx_dec_numeric,ch))return lexError(cc);
	j=0;
	while (TRUE) {
	  if (lexTestBit(lx_dec_numeric,ch))
	    j=j>=100000?100000:j*10+ch-'0';
	  else {
	    if (neg_e)
	      cc->cur_f64=i*Pow10I64(-j-k);
	    else
	      cc->cur_f64=i*Pow10I64(j-k);
	    cc->flags|=CCF_USE_LAST_U16;
	    cc->token=LX_TK_F64;
	    goto lex_end;
	  }
	  ch=LexGetChar(cc);
	}
	break;
      case '"':
        if(!cc->str_buf||cc->str_cap<1)return lexError(cc);
        cc->dollar_cnt=0;
        i=LexInStr(cc,cc->str_buf,cc->str_cap,&str_done);
        if(!str_done||i<1||i>(U64)cc->str_cap)return lexError(cc);
        cc->cur_str_len=i;
        cc->token=LX_TK_STR;
        goto lex_end;
      case '\'':
	
	k=0;
	for (j=0;j<8;j++) {
	  if (!(ch=LexGetChar(cc)) || ch=='\'')
	    break;
	  if (ch=='\\') {
	    switch (ch=LexGetChar(cc)) {
	      case '0':		((U8*)&k)[j]=0;	break;
	      case '\'':	((U8*)&k)[j]='\'';	break;
	      case '`':	((U8*)&k)[j]='`';	break;
	      case '"':		((U8*)&k)[j]='"';	break;
	      case '\\':	((U8*)&k)[j]='\\';	break;
	      case 'd':		((U8*)&k)[j]='$';	break;
	      case 'n':		((U8*)&k)[j]='\n';	break;
	      case 'r':		((U8*)&k)[j]='\r';	break;
	      case 't':		((U8*)&k)[j]='\t';	break;
	      case 'x':
	      case 'X':
		i=0;
		for (l=0;l<2;l++) {
		  ch=ToUpper(LexGetChar(cc));
		  if (lexTestBit(lx_hex_numeric,ch)) {
		    if (ch<='9')
		      i=(i<<4)+ch-'0';
		    else
		      i=(i<<4)+ch-'A'+10;
		  } else {
		    cc->flags|=CCF_USE_LAST_U16;
		    break;
		  }
		}
		((U8*)&k)[j]=i;
		break;
	      default:
		((U8*)&k)[j]='\\';
		cc->flags|=CCF_USE_LAST_U16;
	    }
	  } else if (ch=='$') {
	    ch=LexGetChar(cc);
	    ((U8*)&k)[j]='$';
	    if (ch!='$')
	      cc->flags|=CCF_USE_LAST_U16;
	  } else
	    ((U8*)&k)[j]=ch;
	}
	if ((j==8 ? LexGetChar(cc) : ch)!='\'')
	  return lexError(cc);
	cc->cur_i64=k;
	cc->token=LX_TK_CHAR_CONST;
	goto lex_end;
      case '#':cc->token=ch;goto lex_end;
      case '\n':
	if (!(cc->flags&LX_KEEP_LINES))
	  break; //else fall through
	cc->token=ch;
	goto lex_end;
      case '.':
	if (cc->flags&CCF_LAST_WAS_DOT) {
	  cc->flags&=~CCF_LAST_WAS_DOT;
	  goto lex_dot_dot;
	}
	ch=LexGetChar(cc);
	if ('0'<=ch && ch<='9') {
	  i=0;
	  goto lex_float_start;
	} else if (ch=='.') {
lex_dot_dot:
	  cc->token=LX_TK_DOT_DOT;
	  if (LexGetChar(cc)=='.')
	    cc->token=LX_TK_ELLIPSIS;
	  else
	    cc->flags|=CCF_USE_LAST_U16;
	  goto lex_end;
	}
	cc->flags|=CCF_USE_LAST_U16;
	cc->token='.';
	goto lex_end;
      case '!':
      case '$'...'&':
      case '('...'-':
      case '/':
      case ':'...'?':
      case '[':
      case ']'...'^':
      case '{'...'~':
      case '`':

        if(ch=='$' && cc->ptr[0]=='I' && (cc->ptr[1]=='B'||cc->ptr[1]=='S') && cc->ptr[2]==','){
          do ch=LexGetChar(cc);while(ch&&ch!='$');
          if(!ch)return lexError(cc);
          cc->token=LX_TK_INS_BIN;
          goto lex_end;
        }
	if (!(i=cmp.dual_U16_tokens1[ch])) {
	  if (ch=='$') {
	    ch=LexGetChar(cc);
	    if (ch=='$') {
	      cc->token='$';
	      goto lex_end;
	    } else if (ch) {
	      do ch=LexGetChar(cc);
	      while (ch && ch!='$');
	      if (!ch) {
		return lexError(cc);
	      } else
		goto lex_cont;
	    } else {
	      cc->flags|=CCF_USE_LAST_U16;
	      cc->token='$';
	      goto lex_end;
	    }
	  } else {
	    cc->token=ch;
	    goto lex_end;
	  }
	} else {
	  j=LexGetChar(cc);
	  if ((i&65535)==j) {
	    i>>=16;
	    if (!i) {// "/*"
	      j=1;
	      do {
		if (!(ch=LexGetChar(cc)))
		  return lexError(cc);
lex_check_comment:
		if (ch=='*') {
		  if (!(ch=LexGetChar(cc)))
		    return lexError(cc);
		  if (ch=='/')
		    j--;
		  else
		    goto lex_check_comment;
		} else if (ch=='/') {
		  if (!(ch=LexGetChar(cc)))
		    return lexError(cc);
		  if (ch=='*')
		    j++;
		  else
		    goto lex_check_comment;
		}
	      } while (j);
	      goto lex_cont;
	    } else {
	      cc->token=i;
	      goto lex_end;
	    }
	  }
	  if (i=cmp.dual_U16_tokens2[ch]) {
	    if ((i&65535)==j) {
	      i>>=16;
	      if (!i) {// "//"
		LexSkipEol(cc);
		if (cc->flags&LX_KEEP_LINES) {
		  cc->token='\n';
		  goto lex_end;
		} else
		  goto lex_cont;
	      } else {
		if (i==LX_TK_SHL || i==LX_TK_SHR) {
		  j=LexGetChar(cc);
		  if (j=='=') {
		    if (i==LX_TK_SHL)
		      i=LX_TK_SHL_EQU;
		    else
		      i=LX_TK_SHR_EQU;
		  } else
		    cc->flags|=CCF_USE_LAST_U16;
		}
		cc->token=i;
		goto lex_end;
	      }
	    }
	    if (i=cmp.dual_U16_tokens3[ch]) {
	      if ((i&65535)==j) {
		cc->token=(i>>16);
		goto lex_end;
	      }
	    }
	  }
	  cc->flags|=CCF_USE_LAST_U16;
	  cc->token=ch;
	  goto lex_end;
	}
      default:
	break;
    }
  }
lex_end:
  LexGetChar(cc); //Do this so WAS_NEW_LINE is right
  cc->flags|=CCF_USE_LAST_U16;
  return cc->token;
}
U0 LexPush(CCmpCtrl *cc)
{//Create token-stream save point.
  CLexFile *tmpf;
  LexBackupLastChar(cc);
  if (cc->lex_include_stk->last)
    cc->flags|=CCF_USE_LAST_U16;
  tmpf=&cc->saved_file;
  *tmpf=*cc->lex_include_stk;
  tmpf->next=cc->lex_prs_stk;
  cc->lex_prs_stk=tmpf;
}
U0 LexPopRestore(CCmpCtrl *cc)
{//Restore token-stream saved-point.
//Bad things can happen if you cross an #include file boundary.
  CLexFile *tmpf=cc->lex_prs_stk;
  cc->ptr=tmpf->buf_ptr;
  if (cc->last=tmpf->last)
    cc->flags|=CCF_USE_LAST_U16;
  else
    cc->flags&=~CCF_USE_LAST_U16;

  CLexFile *next = cc->lex_include_stk->next;
  *cc->lex_include_stk = *tmpf;
  cc->lex_include_stk->next = next;
  cc->lex_prs_stk=tmpf->next;
}
U0 LexPopNoRestore(CCmpCtrl *cc)
{//Don't restore token-stream saved-point.
  CLexFile *tmpf=cc->lex_prs_stk;
  cc->lex_prs_stk=tmpf->next;
}
static U8 *LexExtStr(CCmpCtrl *cc,I64 *_size,Bool lex_next){
  I64 len=cc->cur_str_len,len1,len2;
  U8 *st=cc->str_buf;
  char *start=cc->start;
  int cap=cc->str_cap,line=cc->last_line_num;
  while (cc->token==LX_TK_STR) {
    len1=len;
    if (!lex_next && LexGetChar(cc)!='\\') {
      cc->flags|=CCF_USE_LAST_U16;
      break;
    }

    U64 lines=cmp.compiled_lines;
    int flags=cc->flags;
    LexPush(cc);
    cc->str_buf=st+len1-1;
    cc->str_cap=cap-len1+1;
    I64 token=LexOne(cc);
    if (token!=LX_TK_STR) {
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
      len2=cc->cur_str_len;
      len=len1+len2-1;

  }
  cc->str_buf=st;
  cc->str_cap=cap;
  cc->start=start;
  cc->last_line_num=line;
  cc->token=LX_TK_STR;
  cc->cur_str_len=len;
  if (_size) *_size=len;
  return st;
}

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
#define LX_APPEND(byte) do { \
    if(j>=cap)return FALSE; \
    data[j++]=(byte); \
} while(0)
      do ch=LexGetChar(cc); //skip space between define name and start
	      while (lexTestBit(lx_non_eol_white_space,ch));

	      j=0;
	      
	      if (ch) {
		in_str=FALSE;
		do {
		  if (ch=='\\') {
		    if (ch=LexGetChar(cc)) {
		      if (ch!='\r' && ch!='\n') {
			LX_APPEND('\\');
			LX_APPEND(ch);
		      } else if (ch=='\r' && LexGetChar(cc)!='\n')
			cc->flags|=CCF_USE_LAST_U16;
		    } else {
		      LX_APPEND('\\');
		      break;
		    }
		  } else if (ch!='\n') {
		    if (ch=='\"')
		      in_str=!in_str;
		    LX_APPEND(ch);
		  } else
		    break;
		  while (ch=LexGetChar(cc)) {
		    if (ch=='/') {
		      ch=LexGetChar(cc);
		      if (ch=='/' && !in_str) {
			do ch=LexGetChar(cc);
			while (lexTestBit(lx_non_eol,ch));
			break;
		      } else {
			LX_APPEND('/');
			cc->flags|=CCF_USE_LAST_U16;
		      }
		    } else if (ch=='\\') {
		      if (ch=LexGetChar(cc)) {
			if (ch=='\"') {
			  LX_APPEND('\\');
			  LX_APPEND(ch);
			} else {
			  cc->flags|=CCF_USE_LAST_U16;
			  ch='\\';
			  break;
			}
		      }
		    } else if (lexTestBit(lx_non_eol,ch)) {
		      if (ch=='\"')
			in_str=!in_str;
		      LX_APPEND(ch);
		    } else
		      break;
		  }
		} while (ch=='\\');
	      }
	      LX_APPEND(0);

#undef LX_APPEND
  return lexCommit(cc,data,j)!=NULL;
}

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
        CLexFile *tmpf;
	  tmpf=LexFilePop(cc);
	  cc->ptr=tmpf->buf_ptr;
	  cc->flags&=~CCF_USE_LAST_U16;

        cc->flags&=~CCF_LAST_WAS_DOT;
        if((cc->last=tmpf->last))cc->flags|=CCF_USE_LAST_U16;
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
