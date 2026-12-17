// CmpBuf in a saved compiler owns a V5.03 CCmpCtrl and CLexFile. The
// browser compiler owns a larger LexView. Keep the former's queue and
// source cursor in HolyC and provide only the metadata needed by the
// Wasm writer. Never cast a short task allocation to a full LexView.
static struct {
  LexSession session;
  U32 address, aot, aotc, globals;
} savedUnit;
static LexView savedUnitView;

static U8 *savedRecord(U64 pointer,U32 size) {
  if (!pointer || pointer>0xffffffffU) return NULL;
  U8 *p=(U8 *)(U32)pointer;
  return size && MSize(p)==size && MHeapCtrl(p)==taskHeap(Fs) ? p : NULL;
}
static U32 savedClassSize(char *name) {
  U32 c=guestClassLookup(name);
  return c ? getWorld((U8 *)c+OFF_meta_cc_size,8) : 0;
}
static LexSession *savedProjectSession(U64 address,I64 phase) {
  if (!address || (phase==0 ? unit.cc || unit.output :
      ((unit.cc!=address && unit.output!=address) ||
       savedUnit.address!=address || savedUnit.session.owner!=Fs))) return NULL;
  U8 *cc=savedRecord(address,LA_CC_SIZE), *task=guestTask();
  if (!cc || !task || getWorld(task+OFF_tasks_last_cc,8)!=address ||
      getWorld(cc+LA_CC_next,8)!=(U32)(task+OFF_tasks_next_cc) ||
      getWorld(cc+LA_CC_aot_depth,8)!=1) return NULL;
  U64 aot=getWorld(cc+LA_CC_aot,8),aotc=getWorld(cc+LA_CC_aotc,8);
  if (!savedRecord(aot,savedClassSize("CAOT")) || !savedRecord(aotc,savedClassSize("CAOTCtrl"))) return NULL;
  LexSession *s=&savedUnit.session;
  U8 *htc=cc+LA_CC_htc;
  if (!phase) {
    U64 flags=getWorld(cc+LA_CC_flags,8);
    U8 *file=savedRecord(getWorld(cc+LA_CC_lex_include_stk,8),LA_LF_SIZE);
    if ((flags&(LA_CCF_AOT_COMPILE|LA_CCF_PMT))!=LA_CCF_AOT_COMPILE ||
        !file || getWorld(file+LA_LF_next,8) || getWorld(file+LA_LF_flags,8) ||
        getWorld(file+LA_LF_depth,4)!=0xffffffffU) return NULL;
    U64 buf=getWorld(file+LA_LF_buf,8),cursor=getWorld(cc+LA_CC_cur_buf_ptr,8);
    I64 bytes=available(buf,0);
    if (!buf || bytes<=0 || cursor-buf>=(U64)bytes) return NULL;
    savedUnit.address=address;
    savedUnit.aot=aot;
    savedUnit.aotc=aotc;
    savedUnit.globals=0;
    s->view=&savedUnitView;
    s->owner=Fs;
    s->nglobals=0;
  } else {
    if (aot!=savedUnit.aot || aotc!=savedUnit.aotc) return NULL;
    U64 root=getWorld(htc+LA_HTC_glbl_hash_table,8);
    if (!root || root==(U32)guestHashTable() || (savedUnit.globals && root!=savedUnit.globals) ||
        !savedRecord(root,sizeof(GTable))) return NULL;
    GTable *table=hashTableChecked(root);
    if (!table || table->next || (table->mask!=1023 && table->mask!=127)) return NULL;
    savedUnit.globals=root;
    // Lex.HC resolves identifiers itself. Recover global identities from
    // its private hash before lowering pointer-valued IC or typed imports.
    if (phase==7 || phase==8) {
      s->nglobals=0;
      for (int i=0;i<=table->mask;i++) {
        U64 entry=((U64 *)(U32)table->body)[i];
        ChainWalk walk={0};
        while (entry) {
          GHash *h=checkedHash(entry,HASH_BASE);
          if (!h || !stepChain(&walk,entry)) return NULL;
          if (h->type&HTT_GLBL_VAR) {
            if (s->nglobals==ITEMS(s->globals) || !savedRecord(entry,GUEST_GLOBAL_SIZE)) return NULL;
            s->globals[s->nglobals++]=entry;
          }
          entry=h->next;
        }
      }
    }
  }
  memcpy(s->view->cc,cc,LA_CC_SIZE);
  return s;
}
