// The packed emitter does not run the full machine-specific optimizer.
// Mirror the two pass-2 OptPass012 rewrites only when the complete operand
// range is known, no label can enter it and source lines are preserved.
static int packedPostLoads,packedPostStores;
API int packedPostLoadCount(void) { return packedPostLoads; }
API int packedPostStoreCount(void) { return packedPostStores; }
static int pfPostFold(PackedOp *p,int n,int ty,int slot,PackedSignature *fn,PackedLocal *storage) {
  if ((p->op!=IC__PP && p->op!=IC__MM) || ty<PTR || n<2 ||
      !pfType(ty-PTR) || p->line!=p[1].line) return 0;
  if (p[1].op==IC_DEREF) return 1;
  // PrsExpression turns the final lvalue dereference into IC_NOP1.
  // Its class still describes the addressed element.
  if (p[1].op!=IC_NOP1 || n<4 || p[2].line!=p->line) return 0;
  n--; p++;
  // Restrict stores to right operands that cannot have side effects or
  // observe the increment. Evaluate and narrow exactly once. Other forms
  // continue through the ordinary separate checked step and assignment.
  int step,kind;
  if (n>=3 && (p[1].op==IC_IMM_I64 || p[1].op==IC_IMM_F64) &&
      p[2].op==IC_ASSIGN && p[2].line==p->line) {
    if (p[1].cls==scalarClass(RT_F64)) kind=RT_F64;
    else if (p[1].cls==scalarClass(RT_I64)) kind=2;
    else if (p[1].cls==scalarClass(RT_U64)) kind=UINT64;
    else return 0;
    integer(p[1].data);
    step=2;
  } else if (n>=6 && p[1].op==IC_RBP && p[2].op==IC_IMM_I64 &&
             p[3].op==IC_ADD && p[4].op==IC_DEREF && p[5].op==IC_ASSIGN) {
    for (int k=2;k<=5;k++) if (p[k].line!=p->line) return 0;
    int j=0;
    while (j<fn->vars && fn->offset[j]!=(I64)p[2].data) j++;
    if (j==fn->vars || storage[j].bytes || j+1==slot || !pfType(fn->type[j])) return 0;
    kind=pfKind(fn->type[j]);
    pfGet(j+1);
    step=5;
  } else return 0;
  pfConvert(kind,ty-PTR);
  setlocal(PF_SOURCE);
  return 1+step;
}

static void pfFusedIC(U8 *ic,U32 cls,int ty,int fold,int op) {
  int store=fold>1;
  int size=signedWidth(ty);
  int raw=size==-1 ? RT_I8 : size==1 ? RT_U8 :
          size==-2 ? RT_I16 : size==2 ? RT_U16 :
          size==-4 ? RT_I32 : size==4 ? RT_U32 : RT_I64;
  int code=store ? (op==IC_ADD ? IC_ASSIGN_PP : IC_ASSIGN_MM)
                 : (op==IC_ADD ? IC_DEREF_PP : IC_DEREF_MM);
  putWorld(ic+OFF_meta_ic_ic_code,code,2);
  putWorld(ic+OFF_meta_ic_ic_class,cls-sizeof world.cmp_types[0][0],8);
  putWorld(ic+OFF_meta_ic_ic_class2,cls,8);
  putWorld(ic+OFF_meta_ic_arg1_type_pointed_to,raw,1);
  putWorld(ic+OFF_meta_ic_arg2+LA_ARG_reg,PF_SOURCE,2);
  putWorld(ic+OFF_meta_ic_arg2+LA_ARG_disp,store ? MEM_UPDATE : MEM_READ,8);
  putWorld(ic+OFF_meta_ic_res+LA_ARG_disp,PF_SAVED,8);
}
