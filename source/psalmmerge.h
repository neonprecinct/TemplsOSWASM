// Preserve source around a literal score when saving an existing Psalmody
// file. The same unexpanded HolyC lexer reads both buffers. No directives,
// includes, expressions or callbacks are evaluated here.
typedef struct {
  char *begin,*end;
} PsmSpan;
enum { PSM_PLAY, PSM_TEMPO, PSM_STAC, PSM_HEADER, PSM_SPANS };

static Bool psmSpace(char c) {
  return c==' ' || c==31 || c=='\t' || c=='\r' || c=='\n';
}
static Bool psmSpans(CCmpCtrl *cc,char *src,int len,PsmSpan parts[]) {
  int token,prev=';',parens=0,braces=0;
  char *end=src+len;
  PsmSpan *play=parts+PSM_PLAY;
  // The leading rating belongs to the user. Update only Psalmody's
  // standard generated status, never arbitrary header comments.
  if (len>=16 && src[0]=='/' && src[1]=='/' && src[2]>='0' && src[2]<='9') {
    char *p=src+3;
    while (p<end && *p!='\r' && *p!='\n')p++;
    if (match(p,"\nU0 Song()") && (match(src+3," no nothing\n") ||
        match(src+3," has words\n") || match(src+3," incomplete\n")))
      parts[PSM_HEADER]=(PsmSpan){src+3,p};
  }
  while ((token=Lex(cc))) {
    if (token==LX_ERROR || cc->start<src || cc->start>=end)return FALSE;
    Bool statement=!parens && (prev==';' || prev=='{' || prev=='}');
    if (token=='#') {
      // A separate literal include can be left byte-for-byte in place.
      // Macros, conditionals and source generation make ownership unclear.
      if (!statement || Lex(cc)!=LX_TK_IDENT || !equal(cc->ident,"include") ||
          Lex(cc)!=LX_TK_STR)return FALSE;
      prev=';';
      continue;
    }
    if (token==LX_TK_IDENT && equal(cc->ident,"Play")) {
      if (!statement)return FALSE;
      char *start=cc->start;
      if (play->begin) {
        // Never remove comments or intervening executable statements
        // when a change in meter regroups several calls into one.
        for (char *p=play->end;p<start;p++)if (!psmSpace(*p))return FALSE;
      } else play->begin=start;
      if (Lex(cc)!='(' || Lex(cc)!=LX_TK_STR)return FALSE;
      token=Lex(cc);
      if (token==',') {
        if (Lex(cc)!=LX_TK_STR)return FALSE;
        token=Lex(cc);
      }
      if (token!=')' || Lex(cc)!=';' || cc->start>=end || *cc->start!=';')return FALSE;
      play->end=cc->start+1;
      for (char *p=start;p+1<play->end;p++)
        if ((*p=='/' && (p[1]=='/' || p[1]=='*')) || *p=='$')return FALSE;
      prev=';';
      continue;
    }
    if (token==LX_TK_IDENT && equal(cc->ident,"music")) {
      if (!statement || Lex(cc)!='.' || Lex(cc)!=LX_TK_IDENT)return FALSE;
      int id=equal(cc->ident,"tempo")?PSM_TEMPO:
             equal(cc->ident,"stacatto_factor")?PSM_STAC:-1;
      if (id<0 || parts[id].begin || Lex(cc)!='=' || Lex(cc)!=LX_TK_F64)return FALSE;
      char *start=cc->start, *stop=cc->ptr-!!((cc->flags&CCF_USE_LAST_U16)&&cc->last);
      if (start<src || start>=stop || stop>end || Lex(cc)!=';')return FALSE;
      for (char *p=start;p<stop;p++)
        if ((*p<'0'||*p>'9') && *p!='.' && *p!='+' && *p!='-' && *p!='e' && *p!='E')
          return FALSE;
      parts[id]=(PsmSpan){start,stop};
      prev=';';
      continue;
    }
    if (token=='(')parens++;
    if (token==')' && --parens<0)return FALSE;
    if (token=='{')braces++;
    if (token=='}' && --braces<0)return FALSE;
    prev=token;
  }
  return play->begin && !parens && !braces;
}

static U8 *psmMerge(I64 src,I64 size,I64 fresh,I64 length,Bool tempo,Bool stac) {
  U32 id=heapCaller(0);
  if (!id || id>ITEMS(nativeDecls) || !equal(nativeDecls[id-1].name,"PsmSaveSong") ||
      size<1 || size>=65536 || length<1 || length>=65536 ||
      available(src,0)<=size || available(fresh,0)<=length)return NULL;
  char *text[2]={(char*)(U32)src,(char*)(U32)fresh};
  int n[2]={size,length};
  PsmSpan spans[2][PSM_SPANS]={0};
  // The compiler cursor owns a large bounded arena. This pass invokes no
  // user code, yields or nested lexer, so use one private scratch cursor.
  static CCmpCtrl cc;
  static U8 buf[8192];
  for (int i=0;i<2;i++) {
    if (text[i][n[i]] || StrLen(text[i])!=n[i])return NULL;
    CmpCtrlNew(&cc,text[i],0);
    cc.str_buf=buf;
    cc.str_cap=sizeof buf;
    Bool ok=psmSpans(&cc,text[i],n[i],spans[i]);
    CmpCtrlDel(&cc);
    if (!ok)return NULL;
  }
  // The editor quantizes controls. Preserve original numeric spellings
  // unless the corresponding slider moved. An absent assignment has no
  // safe insertion point in an arbitrary program.
  if (!tempo)spans[0][PSM_TEMPO].begin=NULL;
  else if (!spans[0][PSM_TEMPO].begin)return NULL;
  if (!stac)spans[0][PSM_STAC].begin=NULL;
  else if (!spans[0][PSM_STAC].begin)return NULL;
  int total=size;
  for (int k=0;k<PSM_SPANS;k++)if (spans[0][k].begin) {
    if (!spans[1][k].begin)return NULL;
    total+=spans[1][k].end-spans[1][k].begin-(spans[0][k].end-spans[0][k].begin);
  }
  if (total<1 || total>=65536)return NULL;
  U8 *out=MAlloc(total+1,NULL);
  if (!out)return NULL;
  U8 *dst=out;
  char *p=text[0];
  for (;;) {
    int next=-1;
    for (int k=0;k<PSM_SPANS;k++)
      if (spans[0][k].begin && (next<0 || spans[0][k].begin<spans[0][next].begin))next=k;
    if (next<0)break;
    PsmSpan *old=&spans[0][next], *replacement=&spans[1][next];
    if (old->begin<p){Free(out);return NULL;}
    memcpy(dst,p,old->begin-p);
    dst+=old->begin-p;
    memcpy(dst,replacement->begin,replacement->end-replacement->begin);
    dst+=replacement->end-replacement->begin;
    p=old->end;
    old->begin=NULL;
  }
  memcpy(dst,p,text[0]+size+1-p);
  return out;
}
