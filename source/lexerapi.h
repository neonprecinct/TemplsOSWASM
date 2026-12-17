// CCmpCtrl in the freestanding compiler contains Wasm32 pointers. Publish a
// packed HolyC view in the guest heap instead of leaking compiler internals.
#include "lexerapi.inc"
// Twelve independent cursors with eight save points. Ordinary cursors use
// 64 KiB. CmpBuf reserves a larger arena for complete project headers.
// Files and strings are copied so edits cannot redirect the internal parser.
typedef struct {
  U8 cc[LA_CC_SIZE], file[17][LA_LF_SIZE];
  char names[17][512], help[512], source[];
} LexView;
// A private prefix can restore the V5.03 spelling of signed integer
// macros. Retain the actual token sequence, including unary minus, so
// the parser never sees a folded, unsigned high-bit immediate.
typedef struct {
  char name[48];
  int tokens[4], count;
  U64 value;
} CompilerSigned;
typedef struct {
  CCmpCtrl cc;
  CompilerSigned defs[16], *expansion;
  int ndefs, cursor;
  LexView *view;
  U8 *controller, *rootFile;
  CTask *owner;
  U8 *owned, *curString;
  char small[65536], *source;
  int capacity;
  U8 text[8192];
  // Offsets are private to this compiler control and its source arena.
  struct { char *owner; int first,end; } bins[17];
  CLexFile saved[8];
  int end, sp, errors, streams, promptExpressions;
  U32 globals[128];
  int nglobals;
} LexSession;
// During a guest compiler rebuild, CmpCtrlNew owns the packed controller
// and root file. LexView owns only the checked source and binding storage.
// Ordinary prompt and saved-project sessions retain their original layouts.
static U8 *laCtrl(LexSession *s) {
  return s->controller ? s->controller : s->view->cc;
}
static LexSession lexSessions[12];
static char projectSources[2][1024*1024];
static int laBytes(LexSession *s) { return sizeof(LexView)+s->capacity; }
static void laStorage(LexSession *s,U64 flags) {
  s->source=s->small;
  s->capacity=sizeof s->small;
  if (!(flags&LA_CCF_AOT_COMPILE)) return;
  for(int n=0;n<ITEMS(projectSources);n++) {
    int i=0;
    while(i<ITEMS(lexSessions) &&
          (!lexSessions[i].view || lexSessions[i].source!=projectSources[n]))i++;
    if(i!=ITEMS(lexSessions)) continue;
    s->source=projectSources[n];
    s->capacity=sizeof projectSources[n];
    return;
  }
}
static U32 laSource(LexSession *s, char *p) {
  U32 off = (U32)p - (U32)s->source;
  return off < s->end ? (U32)s->view->source + off : 0;
}
static int laAppend(LexSession *s, char *name, char *data) {
  int len = StrLen(data) + 1;
  if (s->cc.lex_include_stk->depth >= 15 || StrLen(name) >= 512 ||
      len > s->capacity - s->end)
    return 0;
  char *p = s->source + s->end;
  memcpy(p, data, len);
  memcpy(s->view->source + s->end, p, len);
  s->end += len;
  LexIncludeStr(&s->cc, name, p);
  s->bins[s->cc.lex_include_stk->depth+1].owner=NULL;
  return 1;
}
static I64 symbolFor(I64);
// Only the checked primitive and pointer signatures in the ISO catalog
// can designate a Wasm intrinsic or service. Preserve local declarations.
#include "recordabi.h"
static int laIntrinsicType(U64 actual,int type,int stars) {
  if (type>=0 && !guestClassData[type].forward && !stars)
    return actual==(U32)guestClassAt(type,0);
  return laFieldType(actual,type,stars,1,0);
}
static int laVarargMembers(U64 *cursor,int fixed) {
  U64 link=*cursor;
  // PrsDotDotDot appends two synthetic members after the fixed
  // argument count. Require the exact packed argc, argv[127] pair.
  for (int j=0;j<2;j++) {
    U8 *m=(U8 *)(U32)link;
    char name[48];
    if (link>0xffffffffU || MSize(m)!=sizeof world.member_records[0] ||
        getWorld(m+OFF_meta_mm_fun_ptr,8) ||
        getWorld(m+OFF_meta_mm_flags,2)!=GUEST_ARGV_FLAG ||
        getWorld(m+OFF_meta_mm_member_class,8)!=guestClassLookup("I64i") ||
        getWorld(m+OFF_meta_mm_size,8)!=8 ||
        getWorld(m+OFF_meta_mm_offset,8)!=16+(j+fixed)*8 ||
        !packedName(name,getWorld(m+OFF_meta_mm_str,8)) ||
        !equal(name,j ? "argv" : "argc")) return 0;
    U64 next=getWorld(m+OFF_meta_mm_dim+OFF_meta_dim_next,8);
    if (j) {
      U8 *dim=(U8 *)(U32)next;
      if (next>0xffffffffU || MSize(dim)!=GUEST_DIM_SIZE ||
          getWorld(m+OFF_meta_mm_dim+OFF_meta_dim_total_cnt,8)!=127 ||
          getWorld(dim+OFF_meta_dim_cnt,8)!=127 ||
          getWorld(dim+OFF_meta_dim_total_cnt,8)!=1 ||
          getWorld(dim+OFF_meta_dim_next,8)) return 0;
    } else if (next) return 0;
    link=getWorld(m+OFF_meta_mm_next,8);
  }
  *cursor=link;
  return 1;
}
static int laPortableHeader(U32 address,int id) {
  const GuestInternalMeta *meta=guestInternalData+id;
  U8 *f=(U8 *)address;
  if (MSize(f)!=LA_FUN_SIZE*(PTR_STARS_NUM+1) ||
      !(getWorld(f+LA_FUN_type,4)&HTT_FUN) ||
      getWorld(f+LA_FUN_arg_cnt,4)!=meta->argc ||
      !laIntrinsicType(getWorld(f+LA_FUN_return_class,8),meta->result,meta->stars)) return 0;
  int flags=getWorld(f+LA_FUN_flags,2)&(GUEST_INTRINSIC_FLAG|GUEST_EXTERN_FLAG|GUEST_VARARGS_FLAG);
  if (meta->op>=0) {
    if (flags!=GUEST_INTRINSIC_FLAG || getWorld(f+LA_FUN_exe_addr,8)!=meta->op) return 0;
  } else {
    char symbol[48];
    int required=GUEST_EXTERN_FLAG|(meta->op==-2 ? GUEST_VARARGS_FLAG : 0);
    if ((meta->op!=-1 && meta->op!=-2) || flags!=required || !(getWorld(f+LA_FUN_type,4)&HTF_IMPORT) ||
        !packedName(symbol,getWorld(f+LA_FUN_import_name,8))) return 0;
    if (!equal(symbol,meta->name)) {
      int i=0;
      while (i<ITEMS(importMap) && !equal(symbol,importMap[i].symbol)) i++;
      if (i==ITEMS(importMap) || importMap[i].opcode!=-1 ||
          !equal(meta->name,importMap[i].target)) return 0;
    }
  }
  U64 link=getWorld(f+LA_FUN_member_lst_and_root,8);
  for (int j=0;j<meta->argc;j++) {
    U8 *m=(U8 *)(U32)link;
    const GuestArgumentMeta *a=guestArgumentData+meta->first+j;
    if (link>0xffffffffU || MSize(m)!=sizeof world.member_records[0] ||
        getWorld(m+OFF_meta_mm_fun_ptr,8) || getWorld(m+OFF_meta_mm_dim+OFF_meta_dim_next,8) ||
        (getWorld(m+OFF_meta_mm_flags,2)&LA_MLF_LASTCLASS) ||
        !!(getWorld(m+OFF_meta_mm_flags,2)&LA_MLF_DFT_AVAILABLE)!=a->optional ||
        (a->optional && getWorld(m+OFF_meta_mm_dft_val,8)!=a->value) ||
        !laIntrinsicType(getWorld(m+OFF_meta_mm_member_class,8),a->type,a->stars))return 0;
    link=getWorld(m+OFF_meta_mm_next,8);
  }
  if (meta->op==-2 && !laVarargMembers(&link,meta->argc)) return 0;
  return !link;
}
// Recognize declarations for other target selectors, but never emit
// their IC or give them an address. Dynamic record pointers need a
// separate layout check, so stay unresolved when they lack one.
static int laObjectIntrinsic(U32 address,char *name) {
  U8 *f=(U8 *)address;
  if (MSize(f)!=LA_FUN_SIZE*(PTR_STARS_NUM+1)) return -1;
  int id=internalByName(name);
  if (id>=0 && guestInternalData[id].op>=0) {
    const GuestInternalMeta *m=guestInternalData+id;
    if (laPortableHeader(address,id)) return 1;
    int record=m->result>=0 && !guestClassData[m->result].forward;
    for (int j=0;j<m->argc;j++) {
      int type=guestArgumentData[m->first+j].type;
      if (type>=0 && !guestClassData[type].forward) record=1;
    }
    if (!record) return -1;
  }
  for (int i=0;i<ITEMS(importMap);i++)
    if (importMap[i].opcode>=0 && equal(name,importMap[i].target) &&
        getWorld(f+LA_FUN_exe_addr,8)==importMap[i].opcode &&
        getWorld(f+LA_FUN_arg_cnt,4)==importMap[i].argc) return 0;
  return -1;
}
// Lex and the Print/PutChars shorthand resolve the same original
// declaration. A user-defined override must keep its own signature.
static U32 compilerHeader(U32 found,char *name) {
  int id=internalByName(name);
  // CmpJoin has a private hash table. PrsFunCall resolves shorthand
  // through HashFind, so give a missing core header the same immutable
  // signature as the explicit call in Lex. Respect local overrides.
  if (!found && id>=0 && (equal(name,"Print") || equal(name,"PutChars")))
    return (U32)world.internal_funs[id];
  if (id>=0 && found) {
    if (laPortableHeader(found,id))
      return (U32)world.internal_funs[id];
    int symbol=findNative(name);
    if (symbol>=0 && symbolFor(NATIVE_ID+symbol)==found)
      return (U32)world.internal_funs[id];
  }
  return found;
}
// MenuNew and other nested compiler users resolve integer definitions
// from the active source, including names used only inside strings.
static int laConstant(char *name, I64 *v) {
  return sourceAction(name,v) || findConstant(name,v);
}
static int laStream(LexSession *s);
// DolDoc attachments follow a file's terminating NUL. Preserve their
// declared bytes as an immutable Wasm literal, never a compiler pointer.
static int laAttachment(LexSession *s) {
  CCmpCtrl *cc=&s->cc;
  CLexFile *f=cc->lex_include_stk;
  while (f && f->macro_origin) f=f->next;
  if (!f || (U32)(f->depth+1)>=ITEMS(s->bins)) return LX_ERROR;
  int i=f->depth+1;
  if (s->bins[i].owner!=f->buf) return LX_ERROR;
  U64 key=0;
  for (char *q=cc->start+1;*q && *q!='$';q++)
    if (match(q,",BI=")) { key=graphicIndex(q+4); break; }
  if (!key) return LX_ERROR;
  int pos=s->bins[i].first,end=s->bins[i].end;
  U8 *payload=NULL;
  int len=0;
  while (pos<end) {
    GraphicRecord h;
    if (end-pos<sizeof h) return LX_ERROR;
    memcpy(&h,s->source+pos,sizeof h);
    pos+=sizeof h;
    if (!h.key || !h.length || h.length>end-pos) return LX_ERROR;
    if (h.key==key) {
      if (payload) return LX_ERROR;
      payload=(U8 *)s->source+pos;
      len=h.length;
    }
    pos+=h.length;
  }
  if (!payload) return LX_ERROR;
  if (cc->start[2]=='S') {
    cc->cur_i64=len;
    return cc->token=LX_TK_I64;
  }
  if (len>=cc->str_cap) return LX_ERROR;
  memcpy(cc->str_buf,payload,len);
  cc->str_buf[len]=0;
  cc->cur_str_len=len+1;
  return cc->token=LX_TK_STR;
}
// Tokenize a normalized compiler procedure in the installed compiler.
// Its packed cursor is authoritative during this call. Synchronize the
// offsets and token payload used by the target's private symbol binder.
static int laCompilerToken(LexSession *s) {
  LexView *v=s->view;
  CCmpCtrl *cc=&s->cc;
  if (s->expansion) {
    CompilerSigned *d=s->expansion;
    int k=d->tokens[s->cursor++];
    if (k==LX_TK_I64) cc->cur_i64=d->value;
    if (s->cursor==d->count) s->expansion=NULL;
    return cc->token=k;
  }
  CLexFile *f=cc->lex_include_stk;
  U8 *p=s->rootFile ? s->rootFile : v->file[0];
  I64 bmp;
  if (!f || f->next || !bitmapDefault("char_bmp_alpha_numeric",&bmp)) return LX_ERROR;
  U64 flags=getWorld(laCtrl(s)+LA_CC_flags,8);
  if (flags&LA_CCF_PMT) return LX_ERROR;
  putWorld(laCtrl(s)+LA_CC_char_bmp_alpha_numeric,bmp,8);
  cc->start=cc->ptr;
  if ((cc->flags&CCF_USE_LAST_U16) && cc->start>s->source && cc->last) cc->start--;
  // The private compiler hash contains no preprocessor keywords.
  // Preserve '#' for the target binder below.
  putWorld(laCtrl(s)+LA_CC_flags,flags|LA_CCF_KEEP_SIGN_NUM,8);
  int k=isoRoutine("Lex",(U32)laCtrl(s),0,0,0,0,0);
  putWorld(laCtrl(s)+LA_CC_flags,(getWorld(laCtrl(s)+LA_CC_flags,8)&~LA_CCF_KEEP_SIGN_NUM) |
           (flags&LA_CCF_KEEP_SIGN_NUM),8);
  if (trap || memoryFault || exceptionPending || getWorld(laCtrl(s)+LA_CC_lex_include_stk,8)!=(U32)p ||
      getWorld(laCtrl(s)+LA_CC_token,8)!=k) return LX_ERROR;
  U64 pos=getWorld(laCtrl(s)+LA_CC_cur_buf_ptr,8)-(U32)v->source;
  U64 line=getWorld(p+LA_LF_line_start,8)-(U32)v->source;
  if (pos>=s->end || line>=s->end) return LX_ERROR;
  cc->ptr=s->source+pos;
  f->line_start=s->source+line;
  f->line_num=getWorld(p+LA_LF_line_num,8);
  cc->last_line_num=getWorld(laCtrl(s)+LA_CC_last_line_num,8);
  cc->last=getWorld(laCtrl(s)+LA_CC_last_U16,8);
  cc->dollar_cnt=getWorld(laCtrl(s)+LA_CC_dollar_cnt,8);
  flags=getWorld(laCtrl(s)+LA_CC_flags,8);
  cc->flags=(cc->flags&~(CCF_USE_LAST_U16|CCF_LAST_WAS_DOT)) |
    (flags&LA_CCF_USE_LAST_U16?CCF_USE_LAST_U16:0) |
    (flags&LA_CCF_LAST_WAS_DOT?CCF_LAST_WAS_DOT:0);
  cc->cur_i64=getWorld(laCtrl(s)+(k==LX_TK_F64?LA_CC_cur_f64:LA_CC_cur_i64),8);
  if (k==LX_TK_IDENT || k==LX_TK_STR) {
    U64 len=getWorld(laCtrl(s)+LA_CC_cur_str_len,8);
    U64 ptr=getWorld(laCtrl(s)+LA_CC_cur_str,8);
    // Lex releases the previous string before installing a new one.
    // Track its allocation even on a rejected length, so CmpCtrlDel
    // releases it unless the parser took ownership by clearing cur_str.
    s->curString=NULL;
    if (!ptr || ptr>0xffffffffU || MHeapCtrl((U8 *)(U32)ptr)!=taskHeap(s->owner) ||
        !MSize((U8 *)(U32)ptr)) return LX_ERROR;
    s->curString=(U8 *)(U32)ptr;
    if (!len || len>(k==LX_TK_IDENT ? sizeof cc->ident : cc->str_cap) ||
        MSize(s->curString)<len || s->curString[len-1]) return LX_ERROR;
    cc->cur_str_len=len;
    memcpy(k==LX_TK_IDENT ? (U8 *)cc->ident:cc->str_buf,s->curString,len);
    // Resolve plain quoted system header definitions, guarding against
    // escapes and concatenation, which require full macro expansion.
    if (k==LX_TK_IDENT && !(flags&LA_CCF_NO_DEFINES) &&
        !getWorld(laCtrl(s)+LA_CC_local_var_entry,8) && !getWorld(laCtrl(s)+LA_CC_hash_entry,8)) {
      for (int j=s->ndefs-1;j>=0;j--) if (equal(s->defs[j].name,cc->ident)) {
        s->expansion=s->defs+j;
        s->cursor=1;
        return cc->token=s->expansion->tokens[0];
      }
      for (int j=0;j<ITEMS(lexHeaderStrings);j++) {
        const LexDefine *d=lexHeaderStrings+j;
        if (!equal(cc->ident,d->name)) continue;
        int n=d->length-1;
        if (n<2 || n>cc->str_cap || d->data[0]!='"' || d->data[n-1]!='"') return LX_ERROR;
        for(int z=1;z<n-1;z++)
          if (d->data[z]=='"' || d->data[z]=='\\' || d->data[z]=='$') return LX_ERROR;
        memcpy(cc->str_buf,d->data+1,n-2);
        cc->str_buf[n-2]=0;
        cc->cur_str_len=n-1;
        k=LX_TK_STR;
        break;
      }
    }
  }
  return cc->token=k;
}
static I64 callExpression(I64);
static void laSync(LexSession *, U64, int);
static int laToken(LexSession *s) {
  CCmpCtrl *cc = &s->cc;
  for (;;) {
    int k = (guestCompilerPass || compilerSealed) ? laCompilerToken(s) : Lex(cc);
    if (k==LX_TK_INS_BIN && s->view && getWorld(laCtrl(s)+LA_CC_aot_depth,8))
      return laAttachment(s);
    if (!k && cc->lex_include_stk->next) {
      CLexFile *p = LexFilePop(cc);
      cc->ptr = p->buf_ptr;
      cc->flags &= ~(CCF_USE_LAST_U16 | CCF_LAST_WAS_DOT);
      if ((cc->last = p->last))
        cc->flags |= CCF_USE_LAST_U16;
      continue;
    }
    // KernelA's numeric defines are already extracted from the ISO.
    // Respect CCF_NO_DEFINES, lookup masks and local variable shadowing.
    if (k==LX_TK_IDENT && (cc->flags & LX_DIRECTIVES) && s->view) {
      // Use the same ISO KernelA #exe definitions as the outer lexer.
      // The expansion belongs to this compiler control and source arena.
      if (!(guestCompilerPass || compilerSealed) && cc->ident[0]=='_') {
        int i=0;
        while (i<ITEMS(streamDefines) && !equal(cc->ident,streamDefines[i].name)) i++;
        if (i<ITEMS(streamDefines)) {
          if (!laAppend(s,(char *)streamDefines[i].name,streamDefines[i].data)) return LX_ERROR;
          cc->lex_include_stk->macro_origin=cc->start;
          continue;
        }
      }
      if (equal(cc->ident,"__DIR__") || equal(cc->ident,"__FILE__") ||
          equal(cc->ident,"__LINE__")) {
        CLexFile *f=cc->lex_include_stk;
        while (f->macro_origin && f->next) f=f->next;
        if (equal(cc->ident,"__LINE__")) {
          I64 line=1;
          for (char *p=f->buf; p<cc->start && *p; p++)
            if (*p=='\n') line++;
          cc->cur_i64=line;
          return cc->token=LX_TK_I64;
        }
        char *p=(char *)cc->str_buf;
        if (*f->full_name) StrCpy(p,f->full_name);
        else {
          StrCpy(p,Fs->dir);
          int n=StrLen(p);
          if (n && p[n-1]!='/') p[n++]='/';
          StrCpy(p+n,"CommandLine");
        }
        int n=StrLen(p);
        if (equal(cc->ident,"__DIR__")) {
          while (n>3 && p[n-1]!='/') n--;
          if (n>3) n--;
          p[n]=0;
        }
        cc->cur_str_len=n+1;
        return cc->token=LX_TK_STR;
      }
      U8 *htc=laCtrl(s)+LA_CC_htc;
      I64 value;
      int kind=0;
      if (getWorld(htc+LA_HTC_hash_mask,4)&HTT_DEFINE_STR) {
        // An IMPORT declaration and its DU64 operand require the symbol spelling.
        // sourceAction and numericDefinition can invoke LexOne on the
        // outer prompt's defines. Keep active project bindings separate.
        int project=guestCompilerPass || compilerSealed;
        if (!project && getWorld(laCtrl(s)+LA_CC_aotc,8) && dataExport(cc->ident,&value)) return k;
        if (project ? headerConstant(cc->ident,&value) : laConstant(cc->ident,&value)) kind=LX_TK_I64;
        else if (realConstant(cc->ident,&value)) kind=LX_TK_F64;
        else if (!project) {
          // CmpJoin keeps declarations in its private table. Source
          // definitions in this CCmpCtrl's arena have already won over
          // the invoking task's numeric constants.
          U64 table=getWorld(htc+LA_HTC_define_hash_table,8);
          if (table && (table==guestHashTable() ||
              (getWorld(laCtrl(s)+LA_CC_aotc,8) &&
               table==getWorld(htc+LA_HTC_glbl_hash_table,8))))
            kind=numericDefinition(cc->ident,&value);
        }
      }
      if (kind) {
        U64 scope=getWorld(htc+LA_HTC_local_var_lst,8);
        if (scope) {
          U8 *name=StrNew((U8 *)cc->ident,Fs);
          if (!name) return LX_ERROR;
          I64 local=isoRoutine("MemberFind",(U32)name,scope,0,0,0,0);
          Free(name);
          if (local) return k;
        }
        cc->cur_i64=value;
        return cc->token=kind;
      }
    }
    if (k != '#' || !(cc->flags & LX_DIRECTIVES))
      return k;
    if ((guestCompilerPass || compilerSealed)) {
      // Keep compile-time assertions live. The bound expression call
      // leaves the following token in this same controller.
      LexView *v=s->view;
      if (laCompilerToken(s)!=LX_TK_IDENT) return LX_ERROR;
      if (equal(cc->ident,"define")) {
        if (s->ndefs==ITEMS(s->defs) || laCompilerToken(s)!=LX_TK_IDENT) return LX_ERROR;
        CompilerSigned *d=s->defs+s->ndefs;
        if (cc->cur_str_len<2 || cc->cur_str_len>sizeof d->name ||
            cc->ident[cc->cur_str_len-1]) return LX_ERROR;
        memcpy(d->name,cc->ident,cc->cur_str_len);
        d->count=0;
        int sign=laCompilerToken(s), paren=sign=='(';
        if (paren) {
          d->tokens[d->count++]=sign;
          sign=laCompilerToken(s);
        }
        if (sign!='-' || laCompilerToken(s)!=LX_TK_I64) return LX_ERROR;
        d->tokens[d->count++]=sign;
        d->tokens[d->count++]=cc->token;
        d->value=cc->cur_i64;
        if (paren) {
          if (laCompilerToken(s)!=')') return LX_ERROR;
          d->tokens[d->count++]=cc->token;
        }
        s->ndefs++;
        continue;
      }
      if (!equal(cc->ident,"assert")) return LX_ERROR;
      int first=laToken(s);
      if (first<=0) return LX_ERROR;
      laSync(s,getWorld(laCtrl(s)+LA_CC_flags,8),first);
      I64 code=isoRoutine("LexExpression2Bin",(U32)laCtrl(s),0,0,0,0,0);
      if (!code) return LX_ERROR;
      I64 ok=callExpression(code);
      Free((U8 *)(U32)code);
      if (!ok) return LX_ERROR;
      return cc->token;
    }
    if (Lex(cc)!=LX_TK_IDENT) return LX_ERROR;
    if (equal(cc->ident,"exe")) return laStream(s);
    if (!equal(cc->ident, "include") || Lex(cc) != LX_TK_STR ||
        cc->cur_str_len > 490 || StrLen((char *)cc->str_buf) + 1 != cc->cur_str_len)
      return LX_ERROR;
    char ext[512], path[512];
    ExtDft(ext, (char *)cc->str_buf, "HC.Z");
    if (!fileNameAbs(ext, path))
      return LX_ERROR;
    for (CLexFile *f = cc->lex_include_stk; f; f = f->next)
      if (equal(f->full_name, path))
        return LX_ERROR;
    char *data = (char *)fileIO(path, NULL);
    char *original=data;
    int sourceSize=readSize;
    if (data && s->view && getWorld(laCtrl(s)+LA_CC_aot_depth,8)) {
      char *target=criticalSource(path,data,readSize,NULL);
      if (target) data=target;
    }
    if (!data || !laAppend(s, path, data))
      return LX_ERROR;
    if (data==original && s->view && getWorld(laCtrl(s)+LA_CC_aot_depth,8)) {
      CLexFile *file=cc->lex_include_stk;
      int skip=StrLen(data)+1, bytes=sourceSize-skip;
      if (bytes>0) {
        if (bytes>s->capacity-s->end) return LX_ERROR;
        int depth=file->depth+1;
        s->bins[depth].owner=file->buf;
        s->bins[depth].first=s->end;
        memcpy(s->source+s->end,data+skip,bytes);
        s->end+=bytes;
        s->bins[depth].end=s->end;
      }
    }
  }
}
#define LA_SET(field, x) putWorld(laCtrl(s) + LA_CC_##field, (x), 8)
// LexExtStr and the source parser take ownership by clearing cur_str.
// Keep token text in a separate task allocation so it survives Lex and
// CmpCtrlDel after that transfer. Never free an arbitrary guest pointer.
static I64 laStringSize(LexSession *s) {
  if (s->curString && getWorld(laCtrl(s) + LA_CC_cur_str, 8) == (U32)s->curString)
    return MSize2(s->curString);
  return 0;
}
static void laDropString(LexSession *s) {
  if (laStringSize(s))
    Free(s->curString);
  s->curString = NULL;
}
static void laSync(LexSession *s, U64 flags, int token) {
  CCmpCtrl *cc = &s->cc;
  LexView *v = s->view;
  flags &= ~(LA_CCF_USE_LAST_U16 | LA_CCF_LAST_WAS_DOT);
  if (cc->flags & CCF_USE_LAST_U16)
    flags |= LA_CCF_USE_LAST_U16;
  if (cc->flags & CCF_LAST_WAS_DOT)
    flags |= LA_CCF_LAST_WAS_DOT;
  LA_SET(flags, flags);
  LA_SET(last_U16, cc->last);
  LA_SET(error_cnt, s->errors);
  LA_SET(warning_cnt, cc->warning_count);
  StrCpy(v->help, cc->help_index);
  if (!s->controller) LA_SET(cur_help_idx, (U32)v->help);
  LA_SET(last_line_num, cc->last_line_num);
  LA_SET(dollar_cnt, cc->dollar_cnt);
  LA_SET(cur_buf_ptr, laSource(s, cc->ptr));
  if (token >= 0) {
    LA_SET(token, token);
    if (token == LX_TK_I64 || token == LX_TK_CHAR_CONST)
      LA_SET(cur_i64, cc->cur_i64);
    if (token == LX_TK_F64)
      LA_SET(cur_f64, cc->cur_i64);
    int len = token == LX_TK_IDENT ? StrLen(cc->ident) + 1
              : token == LX_TK_STR ? cc->cur_str_len
                                   : 0;
    if (len) {
      laDropString(s);
      s->curString = MAlloc(len, NULL);
      if (s->curString)
        memcpy(s->curString, token == LX_TK_IDENT ? cc->ident : (char *)cc->str_buf, len);
      else
        memoryFault = 1;
      LA_SET(cur_str, (U32)s->curString);
      LA_SET(cur_str_len, len);
      if (token == LX_TK_IDENT) {
        // As in Lex, local variables shadow global type names.
        I64 scope = getWorld(laCtrl(s) + LA_CC_htc + LA_HTC_local_var_lst, 8);
        I64 entry = scope && s->curString ?
            isoRoutine("MemberFind", (U32)s->curString, scope, 0, 0, 0, 0) : 0;
        LA_SET(local_var_entry, entry);
        U64 table = getWorld(laCtrl(s) + LA_CC_htc + LA_HTC_hash_table_lst, 8);
        U32 found = 0;
        if (!entry && table) {
          U32 mask = getWorld(laCtrl(s) + LA_CC_htc + LA_HTC_hash_mask, 8);
          GHash *hash = guestHashLookup((U8 *)cc->ident, hashTableChecked(table), mask,
                                        1, FALSE, NULL);
          if (hash) {
            found = (U32)hash;
            // PrsUnaryTerm emits global addresses as IC_IMM_I64. Remember
            // the symbol identity separately from untyped numeric literals.
            if (hash->type&HTT_GLBL_VAR) {
              int i=0;
              while (i<s->nglobals && s->globals[i]!=found) i++;
              if (i==s->nglobals && i<ITEMS(s->globals))
                s->globals[s->nglobals++]=found;
            }
            // Only the core's own help symbol lacks parser metadata.
            // Preserve shadowing by task procedures and CmpBuf records.
            if (hash->type&HTT_FUN)
              found=compilerHeader(found,cc->ident);
          } else {
            // ISO builtins are immutable compiler metadata, outside the
            // task's chains. Honor the same active lookup mask for them.
            U32 meta = guestIdentLookup(cc->ident);
            if (meta && (getWorld((U8 *)meta + OFF_meta_cc_type, 4) & mask))
              found = meta;
          }
        }
        LA_SET(hash_entry, found);
      }
    }
  }
  for (CLexFile *f = cc->lex_include_stk; f; f = f->next) {
    int i = f->depth + 1;
    U8 *p = !i && s->rootFile ? s->rootFile : v->file[i];
    if (f == cc->lex_include_stk)
      LA_SET(lex_include_stk, (U32)p);
    StrCpy(v->names[i], f->full_name);
    putWorld(p + LA_LF_next, i==1 && s->rootFile ? (U32)s->rootFile : i ? (U32)v->file[i - 1] : 0, 8);
    // Expose V5.03 LFSF_DEFINE to diagnostics walking the include stack.
    // An expansion's name is a macro, not a file that Fix can open.
    putWorld(p + LA_LF_flags, f->macro_origin ? 2 : 0, 8);
    putWorld(p + LA_LF_buf, laSource(s, f->buf), 8);
    putWorld(p + LA_LF_buf_ptr, laSource(s, f->buf_ptr), 8);
    putWorld(p + LA_LF_line_start, laSource(s, f->line_start), 8);
    putWorld(p + LA_LF_line_num, f->line_num, 8);
    if (p!=s->rootFile) putWorld(p + LA_LF_full_name, (U32)v->names[i], 8);
    putWorld(p + LA_LF_depth, f->depth, 4);
    putWorld(p + LA_LF_last_U16, f->last, 1);
  }
}
// The API lexer already owns a packed CCmpCtrl, unlike the bootstrap
// compiler's separate outer cursor. Use the original PrsStreamBlk loop
// on that controller. It saves and restores the active COC and lexical
// context and pushes StreamPrint's body with LexIncludeStr.
static int laStream(LexSession *s) {
  CCmpCtrl *cc=&s->cc;
  if (!Fs || Fs!=s->owner || !env || aotActive || s->streams>=8 ||
      ++cc->evaluated>256 || jitDepth+1>=COMPILER_LEVELS || Lex(cc)!='{') return LX_ERROR;
  // Reject incomplete blocks before running any of their statements.
  int flags=cc->flags, braces=1;
  U64 lines=cmp.compiled_lines;
  LexPush(cc);
  while (braces) {
    int k=LexOne(cc);
    if (k==LX_ERROR || !k) break;
    if (k=='{') braces++;
    if (k=='}') braces--;
  }
  LexPopRestore(cc);
  cmp.compiled_lines=lines;
  cc->flags=flags;
  cc->token='{';
  if (braces) return LX_ERROR;
  U8 *ctrl=laCtrl(s),*task=guestTask();
  U64 old=getWorld(task+OFF_tasks_last_cc,8);
  laSync(s,getWorld(ctrl+LA_CC_flags,8),'{');
  putWorld(task+OFF_tasks_last_cc,(U32)ctrl,8);
  s->streams++;
  isoRoutine("PrsStreamBlk",(U32)ctrl,0,0,0,0,0);
  s->streams--;
  putWorld(task+OFF_tasks_last_cc,old,8);
  if (s->errors || memoryFault || exceptionPending || trap ||
      getWorld(ctrl+LA_CC_error_cnt,8)) return LX_ERROR;
  return cc->token;
}
#include "expressionapi.h"
#include "psalmmerge.h"
// A mounted Lex.HC creates the original packed control and file on the
// task heap. When a linked parser requests another token there is no
// compact LexView to resume. Use the linked V5.03 lexer on that same
// record, including its current character and put-back flag. Only the
// ordinary, single-buffer case can run on this synchronous service stack.
static int mountedLexer(I64 a) {
  if ((U64)a>0xffffffffU) return 0;
  U8 *cc=(U8 *)(U32)a;
  CHeapCtrl *owner=taskHeap(Fs);
  if (!owner || MSize(cc)!=LA_CC_SIZE || MHeapCtrl(cc)!=owner ||
      getWorld(cc+LA_CC_next,8)!=a || getWorld(cc+LA_CC_last,8)!=a ||
      (getWorld(cc+LA_CC_flags,8)&LA_CCF_PMT)) return 0;
  U64 ptr=getWorld(cc+LA_CC_lex_include_stk,8);
  if (ptr>0xffffffffU) return 0;
  U8 *file=(U8 *)(U32)ptr;
  if (MSize(file)!=LA_LF_SIZE || MHeapCtrl(file)!=owner ||
      getWorld(file+LA_LF_next,8) || getWorld(file+LA_LF_flags,8) ||
      getWorld(file+LA_LF_depth,4)!=0xffffffffU) return 0;
  U64 base=getWorld(file+LA_LF_buf,8), cursor=getWorld(cc+LA_CC_cur_buf_ptr,8);
  I64 length=available(base,0);
  return base && length>0 && cursor-base<(U64)length;
}
static I64 packedLexRead(int id,I64 a) {
  if (id<1452 || id>1454 || !mountedLexer(a)) return 0;
  // Lex.HC delegates // comments to LexSkipEol. The packed cursor
  // supplied by a mounted frontend needs the original implementation.
  if (id==1454) return isoRoutine("LexSkipEol",a,0,0,0,0,0);
  return isoRoutine(id==1452 ? "Lex" : "LexGetChar",a,0,0,0,0,0);
}
static I64 lexerService(int id, I64 a, I64 b, I64 c, I64 d) {
  LexSession *s = NULL;
  for (int i = 0; i < ITEMS(lexSessions); i++) {
    LexSession *p = &lexSessions[i];
    if (p->view && MSize((U8 *)p->view) != laBytes(p))
      p->view = NULL;
    if (id == 1450 ? !p->view : p->view && (U32)laCtrl(p) == a) {
      s = p;
      break;
    }
  }
  if (!s) {
    // A linked IsLexExpression2Bin can also be called by a mounted
    // data directive on a single-buffer V5.03 control. Its parser uses
    // the same record and returns a checked numeric Wasm module.
    if (id==1461 && mountedLexer(a) && (!b || checked(b,8,1)))
      return isoRoutine("LexExpression2Bin",a,b,0,0,0,0);
    return packedLexRead(id,a);
  }
  CCmpCtrl *cc = &s->cc;
  LexView *v = s->view;
  if (id == 1450) {
    char *src = literal(a), path[512] = "";
    int len = StrLen(src) + 1;
    laStorage(s,b);
    if (len > s->capacity || (c && !fileNameAbs(literal(c), path)) || memoryFault)
      return 0;
    v = s->view = (LexView *)CAlloc(laBytes(s), NULL);
    if (!v)
      return 0;
    s->owner = Fs;
    s->ndefs=0;
    s->expansion=NULL;
    memset(s->bins,0,sizeof s->bins);
    memcpy(s->source, src, len);
    memcpy(v->source, src, len);
    s->end = len;
    s->curString = NULL;
    s->sp = s->errors = s->nglobals = s->streams = s->promptExpressions = 0;
    s->owned = MSize((U8 *)src) ? (U8 *)src : NULL;
    s->controller=s->rootFile=NULL;
    if ((guestCompilerPass || compilerSealed) && (b&LA_CCF_AOT_COMPILE) && (b&LA_CCF_DONT_FREE_BUF)) {
      U64 ptr=isoRoutine("CmpCtrlNew",(U32)v->source,b,c,0,0,0);
      U64 file=ptr && ptr<=0xffffffffU && MSize((U8 *)(U32)ptr)==LA_CC_SIZE ?
               getWorld((U8 *)(U32)ptr+LA_CC_lex_include_stk,8) : 0;
      if (!file || file>0xffffffffU || MSize((U8 *)(U32)file)!=LA_LF_SIZE) {
        Free((U8 *)v);
        s->view=NULL;
        memoryFault=1;
        return 0;
      }
      s->controller=(U8 *)(U32)ptr;
      s->rootFile=(U8 *)(U32)file;
      // Mirror the guest's original cursor for checked source offsets,
      // diagnostics and binding. The guest owns both file and controller.
      if (getWorld(s->controller+LA_CC_cur_buf_ptr,8)!=(U32)v->source ||
          getWorld(s->rootFile+LA_LF_buf,8)!=(U32)v->source ||
          getWorld(s->rootFile+LA_LF_depth,4)!=0xffffffffU ||
          getWorld(s->rootFile+LA_LF_line_num,8)!=1) {
        // A failed guest invariant invalidates this session. Release only
        // the known view, never follow invalid guest links during cleanup.
        Free((U8 *)v);
        s->view=NULL;
        s->controller=s->rootFile=NULL;
        memoryFault=1;
        return 0;
      }
      memset(cc,0,__builtin_offsetof(CCmpCtrl,arena));
      CLexFile *f=cc->lex_include_stk=cc->file;
      f->buf=f->buf_ptr=f->line_start=cc->ptr=s->source;
      f->line_num=1;
      f->depth=-1;
    } else {
      CmpCtrlNew(cc, s->source, 0);
      LA_SET(next, (U32)v);
      LA_SET(last, (U32)v);
      LA_SET(next_stream_blk, (U32)(laCtrl(s) + LA_CC_next_stream_blk));
      LA_SET(last_stream_blk, (U32)(laCtrl(s) + LA_CC_next_stream_blk));
      // CLexHashTableContext from Compiler/Lex.HC CmpCtrlNew. New classes
      // live in this task's table across parser calls and CCmpCtrl lifetimes.
      U8 *htc = laCtrl(s) + LA_CC_htc;
      U32 table = guestHashTable();
      putWorld(htc + LA_HTC_hash_mask, HTG_TYPE_MASK - HTT_IMPORT_SYS_SYM, 8);
      putWorld(htc + LA_HTC_hash_table_lst, table, 8);
      putWorld(htc + LA_HTC_glbl_hash_table, table, 8);
      putWorld(htc + LA_HTC_local_hash_table, table, 8);
      putWorld(htc + LA_HTC_define_hash_table, table, 8);
    }
    cc->str_buf=s->text;
    cc->str_cap=sizeof s->text;
    StrCpy(cc->lex_include_stk->full_name,path);
    laSync(s, b, 0);
    return (U32)laCtrl(s);
  }
  if ((guestCompilerPass || compilerSealed) && (id==1453 || id==1454))
    return isoRoutine(id==1453 ? "LexGetChar" : "LexSkipEol",a,0,0,0,0,0);
  U64 flags = getWorld(laCtrl(s) + LA_CC_flags, 8);
  cc->class_dol_offset=getWorld(laCtrl(s)+LA_CC_class_dol_offset,8);
  cc->flags = (flags & LA_CCF_NO_DEFINES ? 0 : LX_DIRECTIVES) |
              (flags & LA_CCF_CLASS_DOL_OFFSET ? LX_CLASS_OFFSET : 0) |
              ((flags & LA_CCF_AOT_COMPILE || getWorld(laCtrl(s)+LA_CC_aotc,8)) &&
               !(flags & LA_CCF_EXE_BLK) ? LX_OBJECT : 0) |
              (flags & LA_CCF_KEEP_NEW_LINES ? LX_KEEP_LINES : 0) |
              (flags & LA_CCF_USE_LAST_U16 ? CCF_USE_LAST_U16 : 0) |
              (flags & LA_CCF_LAST_WAS_DOT ? CCF_LAST_WAS_DOT : 0);
  I64 res = 0, len = 0;
  int token = -1;
  switch (id) {
  case 1451: {
    if (s->streams) { s->errors++; return 0; }
    if (s->controller) {
      if (!(guestCompilerPass || compilerSealed) || getWorld(s->controller+LA_CC_lex_include_stk,8)!=(U32)s->rootFile ||
          !(flags&LA_CCF_DONT_FREE_BUF)) {
        memoryFault=1;
        return 0;
      }
      isoRoutine("CmpCtrlDel",a,0,0,0,0,0);
      s->controller=s->rootFile=s->curString=NULL;
      cc->lex_include_stk=NULL;
      Free((U8 *)v);
      s->view=NULL;
      return 0;
    }
    U64 ps = getWorld(laCtrl(s) + LA_CC_ps, 8);
    if (ps && ps <= 0xffffffffU && MSize((U8 *)(U32)ps) == LA_PS_SIZE)
      Free((U8 *)(U32)ps);
    CmpCtrlDel(cc);
    laDropString(s);
    if (!(flags & LA_CCF_DONT_FREE_BUF) && MSize(s->owned))
      Free(s->owned);
    Free((U8 *)v);
    s->view = NULL;
    return 0;
  }
  case 1452:
    token = s->errors ? 0 : laToken(s);
    if (token == LX_ERROR) {
      s->errors++;
      token = 0;
    }
    res = token;
    break;
  case 1453:
    res = LexGetChar(cc);
    break;
  case 1454:
    LexSkipEol(cc);
    break;
  case 1455:
    res = (U32)laFirstRem(cc, literal(b), &len);
    if (c)
      memoryAccess(MEM_UPDATE, c, 8, len, '=', 0);
    break;
  case 1456: {
    char *name = d ? literal(b) : "", *src = literal(c);
    if (memoryFault || src == (char *)v || !laAppend(s, name, src))
      s->errors++;
    else if (src != (char *)s->owned && MSize((U8 *)src)) {
      if (src == (char *)s->curString) {
        s->curString = NULL;
        LA_SET(cur_str, 0);
        LA_SET(cur_str_len, 0);
      }
      Free((U8 *)src);
    }
  } break;
  case 1457:
    if (s->sp == ITEMS(s->saved)) {
      s->errors++;
      break;
    }
    LexPush(cc);
    s->saved[s->sp++] = cc->saved_file;
    LexPopNoRestore(cc);
    break;
  case 1458:
  case 1459:
    if (!s->sp) {
      s->errors++;
      break;
    }
    cc->saved_file = s->saved[--s->sp];
    cc->lex_prs_stk = &cc->saved_file;
    if (id == 1458 && cc->lex_include_stk->buf == cc->saved_file.buf)
      LexPopRestore(cc);
    else {
      LexPopNoRestore(cc);
      if (id == 1458)
        s->errors++;
    }
    break;
  case 1461:
    if ((guestCompilerPass || compilerSealed) && (!b || checked(b,8,1)))
      return isoRoutine("LexExpression2Bin",a,b,0,0,0,0);
    res = compileExpression(s, b, &token);
    break;
  case 1460:
    return MSize2((U8 *)v) + laStringSize(s) +
           (flags & LA_CCF_DONT_FREE_BUF ? 0 : MSize2(s->owned));
  }
  laSync(s, flags, token);
  return res;
}
#undef LA_SET
