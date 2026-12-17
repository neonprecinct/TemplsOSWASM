// Run OptPass789A over a bounded queue of typed packed instructions.
// The module builder owns control labels, line maps and data segments.
// Each straight-line group has already been assigned Wasm local numbers.
static int packedPassVisits[11], packedPassSites[256];
API int packedPassCount(int pass) {return (U32)pass<11 ? packedPassVisits[pass] : 0;}
API int packedPassSiteCount(int op) {return (U32)op<256 ? packedPassSites[op] : 0;}

// A parser CCmpCtrl owns a complete module. Only an active backend
// CCmpCtrl may re-enter COCCompile on an already typed straight-line group.
static U8 *activePassGroup;
static int pfActiveGroup(I64 cc,I64 pass) {
  if (!activePassGroup || cc!=(U32)activePassGroup) return 0;
  if (pass>=6 && pass<=10 && getWorld(activePassGroup+LA_CC_pass,8)==pass)
    packedPassVisits[pass]++;
  return 1;
}

// The guarded divider and short-circuit emitters need the original byte
// sequence before inserting checked operations or argument code into it.
static int pfGroupOutput(U8 *code,int count,int link,int min,int max,U8 *dst) {
  if (count<1 || count>2 || (link && count!=2)) return 0;
  // OptPass6 resets both parse-stack cursors before use.
  U8 *cc=MAlloc(LA_CC_SIZE+LA_PS_SIZE+8,Fs),*out=NULL;
  if (!cc) return 0;
  memset(cc,0,LA_CC_SIZE);
  U8 *head=cc+LA_CC_coc+LA_COC_coc_head;
  putWorld(head+OFF_meta_ic_next,(U32)code,8);
  putWorld(head+OFF_meta_ic_last,(U32)(code+(count-1)*LA_IC_SIZE),8);
  for (int k=0;k<count;k++) {
    U8 *ic=code+k*LA_IC_SIZE;
    putWorld(ic+OFF_meta_ic_next,(U32)(k+1<count ? ic+LA_IC_SIZE : head),8);
    putWorld(ic+OFF_meta_ic_last,(U32)(k ? ic-LA_IC_SIZE : head),8);
    if (link && k)
      putWorld(ic+OFF_meta_ic_ic_flags,1ULL<<LA_ICf_DONT_PUSH_FLOAT0,8);
  }

  putWorld(cc+LA_CC_pass,6,8);
  putWorld(cc+LA_CC_flags,LA_CCF_AOT_COMPILE|LA_CCF_NO_REG_OPT,8);
  putWorld(cc+LA_CC_ps,(U32)(cc+LA_CC_SIZE),8);
  U8 *length=cc+LA_CC_SIZE+LA_PS_SIZE,*saved=activePassGroup;
  activePassGroup=cc;
  out=(U8 *)(U32)isoRoutine("COCCompile",(U32)cc,(U32)length,0,0,0,0);
  activePassGroup=saved;
  if (!out) goto failed;
  I64 size=getWorld(length,8);
  if (size<min || size>max || getWorld(cc+LA_CC_pass,8)!=10) goto failed;
  for (int k=0;k<count;k++) {
    U8 *ic=code+k*LA_IC_SIZE;
    int op=getWorld(ic+OFF_meta_ic_ic_code,2);
    // ICFPow asks for a fresh call-site emission even on the final pass.
    if (op>=256 || (op!=IC_POWER && !(getWorld(ic+OFF_meta_ic_ic_flags,8)&LA_ICF_CODE_FINAL))) goto failed;
    packedPassSites[op]++;
  }
  if (dst) memcpy(dst,out,size);
  else for(int k=0;k<size;k++) emit(out[k]);
  Free(out); Free(cc);
  return size;
failed:
  Free(out); Free(cc);
  return 0;
}

static int pfGroup(U8 *code,int count,int link,int min,int max) {
  return !!pfGroupOutput(code,count,link,min,max,NULL);
}

// The module emitter walks calls in postfix order alongside the short
// straight-line groups. Preserve outstanding argument bases in the
// original per-function CPrsStk, including nested and variadic calls.
typedef struct {
  U8 cc[LA_CC_SIZE], ps[LA_PS_SIZE], ic[LA_IC_SIZE];
  I64 depth,mask;
} PackedCallPass;

static int pfCallPass(PackedCallPass *p,int calls,int op,int depth) {
  if (!p || calls<0 || 2*calls+2>=255 ||
      getWorld(p->ps+LA_PS_ptr,8)!=2*calls) return -1;
  int start=op==IC_CALL_START;
  if (!start && !calls) return -1;
  U8 *head=p->cc+LA_CC_coc+LA_COC_coc_head;
  putWorld(p->cc+LA_CC_pass,6,8);
  putWorld(p->cc+LA_CC_ps,(U32)p->ps,8);
  putWorld(p->ic+OFF_meta_ic_last,(U32)head,8);
  putWorld(p->ic+OFF_meta_ic_ic_code,op,2);
  // Wasm calls preserve their caller's locals. No register mask or
  // native callee address belongs in the optimizer's ic_data field.
  putWorld(p->ic+OFF_meta_ic_ic_data,0,8);
  p->depth=depth;
  isoRoutine("OptPass6Lag",(U32)p->cc,(U32)p->ps,(U32)p->ic,
             (U32)&p->depth,0,(U32)&p->mask);
  if (getWorld(p->ps+LA_PS_ptr,8)!=2*(calls+(start ? 1 : -1)) ||
      p->depth<0 || p->depth>PF_VALUES || p->mask) return -1;
  packedPassSites[op]++;
  return p->depth;
}

static int pfCallBase(PackedCallPass *p,int calls) {
  if (!p || calls<=0 || getWorld(p->ps+LA_PS_ptr,8)!=2*calls) return -1;
  U64 depth=getWorld(p->ps+LA_PS_stk+8*(2*calls-1),8);
  return depth<=PF_VALUES ? (int)depth : -1;
}
