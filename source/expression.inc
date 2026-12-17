
static void initBinaryOps(void){
  for(int j=0;j<128;j++)cmp.binary_ops[j]=cmp.lex_ops[j];
  cmp.binary_ops[96]=0; // power is a floating result, outside the statement subset
}
// Only the offline linker needs operator tables before CInit is linked.
static void init_ops(void){
  CmpFillTables();
  initScalarTypes();
  initBinaryOps();
}
CHashClass *OptClassFwd(CHashClass *tmpc)
{//Class forwarding for unions and subclasses.
  CHashClass *tmpc1;
  while (tmpc1=tmpc->fwd_class)
    tmpc=tmpc1;
  return tmpc;
}
I64 CmpRawType(CHashClass *tmpc)
{
  if (tmpc) {
    tmpc=OptClassFwd(tmpc);
    return tmpc->raw_type;
  }
  return 0;
}

static Bool PrsExpression(CCmpCtrl*cc,CPrsStk*ps,int depth);

typedef struct {
 const char *name;
 int exe_addr, arg_cnt, raw_type;
 CHashClass *return_class;
} CIntrinsic;
static CIntrinsic scalarFunctions[]={
  {"Bsf",IC_BSF,1,RT_I64},
  {"Bsr",IC_BSR,1,RT_I64},
  {"Abs",IC_ABS,1,RT_F64},
  {"AbsI64",IC_ABS_I64,1,RT_I64},
  {"MaxI64",IC_MAX_I64,2,RT_I64},
  {"MaxU64",IC_MAX_U64,2,RT_U64},
  {"MinI64",IC_MIN_I64,2,RT_I64},
  {"MinU64",IC_MIN_U64,2,RT_U64},
  {"SignI64",IC_SIGN_I64,1,RT_I64},
  {"Sqr",IC_SQR,1,RT_F64},
  {"SqrI64",IC_SQR_I64,1,RT_I64},
  {"SqrU64",IC_SQR_U64,1,RT_U64},
  {"Sqrt",IC_SQRT,1,RT_F64},
  {"ToBool",IC_TO_BOOL,1,RT_I64},
  {"ToF64",IC_TO_F64,1,RT_F64},
  {"ToI64",IC_TO_I64,1,RT_I64},
  {NULL}
};
static const struct {const char *name;I64 value;int type;} scalarDefines[]={
 {"NULL",(I64)0x0ULL,RT_I64},
 {"TRUE",(I64)0x1ULL,RT_I64},
 {"FALSE",(I64)0x0ULL,RT_I64},
 {"ON",(I64)0x1ULL,RT_I64},
 {"OFF",(I64)0x0ULL,RT_I64},
 {"I8_MIN",(I64)0xffffffffffffff80ULL,RT_I64},
 {"I8_MAX",(I64)0x7fULL,RT_I64},
 {"U8_MIN",(I64)0x0ULL,RT_I64},
 {"U8_MAX",(I64)0xffULL,RT_I64},
 {"I16_MIN",(I64)0xffffffffffff8000ULL,RT_I64},
 {"I16_MAX",(I64)0x7fffULL,RT_I64},
 {"U16_MIN",(I64)0x0ULL,RT_I64},
 {"U16_MAX",(I64)0xffffULL,RT_I64},
 {"I32_MIN",(I64)0xffffffff80000000ULL,RT_I64},
 {"I32_MAX",(I64)0x7fffffffULL,RT_I64},
 {"U32_MIN",(I64)0x0ULL,RT_I64},
 {"U32_MAX",(I64)0xffffffffULL,RT_I64},
 {"I64_MIN",(I64)0x8000000000000000ULL,RT_I64},
 {"I64_MAX",(I64)0x7fffffffffffffffULL,RT_I64},
 {"U64_MIN",(I64)0x0ULL,RT_I64},
 {"U64_MAX",(I64)0xffffffffffffffffULL,RT_U64},
 {"U64_F64_MAX",(I64)0x43F0000000000000ULL,RT_F64},
 {"F64_MAX",(I64)0x7FEFFFFFFFFFFFFFULL,RT_F64},
 {"F64_MIN",(I64)0xFFEFFFFFFFFFFFFFULL,RT_F64},
 {"inf",(I64)0x7FF0000000000000ULL,RT_F64},
 {"pi",(I64)0x400921FB54442D18ULL,RT_F64},
 {"exp_1",(I64)0x4005BF0A8B145769ULL,RT_F64},
 {"log2_10",(I64)0x400A934F0979A371ULL,RT_F64},
 {"log2_e",(I64)0x3FF71547652B82FEULL,RT_F64},
 {"log10_2",(I64)0x3FD34413509F79FFULL,RT_F64},
 {"loge_2",(I64)0x3FE62E42FEFA39EFULL,RT_F64},
 {"sqrt2",(I64)0x3FF6A09E667F3BCDULL,RT_F64},
 {"eps",(I64)0x3CB0000000000000ULL,RT_F64},
 {NULL}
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
  if (cc->token=='*') {
    while (Lex(cc)=='*');
    i=8;
  }
  ICAdd(cc,IC_IMM_I64,i,cmp.internal_types[RT_I64]);
  return TRUE;
}
static Bool PrsOffsetOf(CCmpCtrl *cc){
  int tmpc,member,off,count;
  I64 i;
  if(cc->token!=LX_TK_IDENT || !(tmpc=layoutType(cc->ident)))return FALSE;
  if(Lex(cc)!='.')return FALSE;
  i=0;
  do {
    if (Lex(cc)!=LX_TK_IDENT || !(member=layoutMember(tmpc,cc->ident,&off,&count)))
      return FALSE;
    i+=off;
    tmpc=member;
  } while (Lex(cc)=='.');
  ICAdd(cc,IC_IMM_I64,i,cmp.internal_types[RT_I64]);
  return TRUE;
}
static Bool PrsFunCall(CCmpCtrl *cc,CPrsStk *ps,int depth,CIntrinsic*tmpf){
 if(cc->token!='(' || coc_count+tmpf->arg_cnt+1>512 || depth>100)return FALSE;
 cc->uses_intrinsic=1;
 tmpf->return_class=cmp.internal_types[tmpf->raw_type];
 Bool is_template_fun=tmpf->exe_addr>=IC_SQR && tmpf->exe_addr<=IC_ATAN;
 Bool is_first_arg=TRUE,needs_right_paren;
 I64 i,argc_cnt;
 CCodeCtrl *tmpcbh,*tmpcbh1;
  COCPush(cc);
  tmpcbh=cc->coc.coc_next;
  cc->coc.coc_next=NULL;
  i=tmpf->arg_cnt;

  argc_cnt=0;
  if (cc->token=='(') {
    Lex(cc);
    needs_right_paren=TRUE;
  } else
    needs_right_paren=FALSE;
  while (i--) {
    COCInit(cc);

    if (!is_first_arg) {
      if(cc->token!=',')return FALSE;
      Lex(cc);
    }
    if(!PrsExpression(cc,ps,depth+1))return FALSE;
    COCPush(cc);
    is_first_arg=FALSE;
  }
  if (needs_right_paren) {
    if (cc->token==')')
      Lex(cc);
    else
      return FALSE;
  }
  tmpcbh1=tmpcbh->coc_next;
  tmpcbh->coc_next=cc->coc.coc_next;
  cc->coc.coc_next=tmpcbh;
  COCPop(cc);
  tmpcbh=cc->coc.coc_next;
  cc->coc.coc_next=tmpcbh1;
  if (!is_template_fun)
    ICAdd(cc,IC_CALL_START,(U32)tmpf,0);
  while (tmpcbh) {
    tmpcbh1=tmpcbh->coc_next;
    COCAppend(cc,tmpcbh);
    tmpcbh=tmpcbh1;
  }
    ICAdd(cc,tmpf->exe_addr,0,tmpf->return_class);
  if (!is_template_fun)
    ICAdd(cc,IC_CALL_END,(U32)tmpf,tmpf->return_class);

 return TRUE;
}

static Bool prsIdentifier(CCmpCtrl*cc,CPrsStk*ps,int depth){
  static CHashGeneric sizeWord={HTT_KEYWORD,KW_SIZEOF};
  static CHashGeneric offsetWord={HTT_KEYWORD,KW_OFFSET};
  cc->hash_entry=scalarEqual(cc->ident,"sizeof")?&sizeWord:
                 scalarEqual(cc->ident,"offset")?&offsetWord:NULL;
  I64 j;
  switch(PrsKeyWord(cc)){
case KW_OFFSET:
case KW_SIZEOF:;
	      Bool isOffset=cc->hash_entry==&offsetWord; j=0;
	      while (Lex(cc)=='(')
		j++;
	      if(!(isOffset?PrsOffsetOf(cc):PrsSizeOf(cc)))return FALSE;
	      while (j--) {
		if (cc->token!=')')
		  return FALSE;
		Lex(cc);
	      }
	      return TRUE;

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
  if (!tmpc1 || !(tmpc1->type & (HTT_CLASS|HTT_INTERNAL_TYPE)))
    return NULL;

  ptr_stars_cnt=0;
  while (cc->token=='*') {
    Lex(cc);
    tmpc1++;
    if (++ptr_stars_cnt>PTR_STARS_NUM)
      return NULL;
  }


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
      ICAdd(cc,IC_HOLYC_TYPECAST,was_paren,tmpc);
      if (cc->token!=')')
	return FALSE;
      Lex(cc);

  }
  return TRUE;
}

static Bool PrsUnaryTerm(CCmpCtrl*cc,CPrsStk*ps,int depth){
  I64 i;
  while(TRUE){
    if(ps->ptr>=508||count>=4080)return FALSE;
    switch(cc->token){
      case LX_TK_IDENT:return prsIdentifier(cc,ps,depth);
case '~': i=IC_COM;		break;
	case '!': i=IC_NOT;		break;
	case '-': i=IC_UNARY_MINUS;	break;
	case '+': Lex(cc);continue;
      case LX_TK_I64:
      case LX_TK_CHAR_CONST:

	if ((I64)cc->cur_i64<0)
	  ICAdd(cc,IC_IMM_I64,cc->cur_i64,cmp.internal_types[RT_U64]);
	else
	  ICAdd(cc,IC_IMM_I64,cc->cur_i64,cmp.internal_types[RT_I64]);
	Lex(cc);
	return TRUE;
      case LX_TK_F64: cc->uses_float=1;
	ICAdd(cc,IC_IMM_F64,cc->cur_i64,cmp.internal_types[RT_F64]);
	Lex(cc);
	return TRUE;
      case '(':
        Lex(cc);
        if(!PrsExpression(cc,ps,depth+1)||cc->token!=')')return FALSE;
        Lex(cc);
        return TRUE;
      default:return FALSE;
    }
    Lex(cc);
    PrsPush(ps,(U32)cmp.internal_types[RT_I64]);
    PrsPush(ps,(PREC_UNARY_PRE<<16)+i);
  }
}

static Bool PrsExpression2(CCmpCtrl *cc,CPrsStk *ps,int depth) {
  I64 cur_op,stk_op;
  CIntermediateCode *tmpi;
  CHashClass *tmpc;
pe_unary_term1:
  if(!PrsUnaryTerm(cc,ps,depth))return FALSE;
  if(!PrsUnaryModifier(cc))return FALSE;
  cur_op=cmp.lex_ops[cc->token];
  switch(cur_op&65535){
    case IC_POWER:cc->uses_float=cc->uses_power=1;break;
  }
pe_check_binary_ops2:
  stk_op=PrsPop(ps);
  tmpc=(CHashClass*)(U32)PrsPop(ps);
  if(stk_op && ((stk_op>>16)&255)<=PREC_UNARY_PRE+ASSOC_MASK){
	if ((cur_op&65535)==IC_POWER &&
	      (stk_op&65535)==IC_UNARY_MINUS) {
	  Lex(cc); //skip ` op
	  
	  PrsPush(ps,(U32)tmpc);
	  PrsPush(ps,stk_op);
	  PrsPush(ps,(U32)cc->coc.coc_head.last->ic_class);
	  PrsPush(ps,cur_op);
	  goto pe_unary_term1;
}
	  tmpc=OptClassFwd(tmpc);
	  if (stk_op)
	    ICAdd(cc,stk_op,0,tmpc);
	  goto pe_check_binary_ops2;}
pe_do_binary_op:
	PrsPush(ps,(U32)tmpc);
	PrsPush(ps,stk_op);
	if (!cur_op)
	  goto pe_pop_all2;

	switch ((cur_op&65535)) {
	  case IC_ADD:
	  case IC_SUB:
	    tmpi=cc->coc.coc_head.last;
	    if (!tmpi->ic_class->ptr_stars_cnt &&
		  tmpi->ic_class->raw_type!=RT_F64) {
	      ICAdd(cc,IC_SIZEOF,1,cmp.internal_types[RT_I64]);
	      ICAdd(cc,IC_MUL,0,cmp.internal_types[RT_I64]);
	    }
	    break;
	  case IC_AND_AND:
	  case IC_OR_OR:
	    ICAdd(cc,IC_NOP1,0,cmp.internal_types[RT_I64]);
	    break;
	}
  Lex(cc);
pe_pop_higher:
	stk_op=PrsPop(ps); //pop ops of higher prec
	tmpc=(CHashClass*)(U32)PrsPop(ps);
	if (!stk_op)
	  goto pe_push_lower;
	else if ((((cur_op>>16)&255)&~ASSOC_MASK)==(((stk_op>>16)&255)&~ASSOC_MASK)) {
	  if (((cur_op>>16)&255)&ASSOCF_RIGHT)
	    goto pe_push_lower;
	} else if ((((cur_op>>16)&255)&~ASSOC_MASK)<=(((stk_op>>16)&255)&~ASSOC_MASK))
	  goto pe_push_lower;

	tmpi=PrsAddOp(cc,stk_op,tmpc);

	if ((((cur_op&65535)>=IC_LESS)&&((cur_op&65535)<=IC_LESS_EQU)) &&
	      (((stk_op&65535)>=IC_LESS)&&((stk_op&65535)<=IC_LESS_EQU))) {
	  tmpi->ic_flags|=ICF_PUSH_CMP;
	  ICAdd(cc,IC_NOP1,0,cmp.internal_types[RT_I64]);
	  ICAdd(cc,IC_PUSH_CMP,0,tmpc);
	  cur_op|=ECF_HAS_PUSH_CMP<<24;cc->chain=1;
	} else if ((cur_op&65535)==IC_AND_AND || (cur_op&65535)==IC_OR_OR)
	  ICAdd(cc,IC_NOP1,0,cmp.internal_types[RT_I64]);
	goto pe_pop_higher;

pe_push_lower:
	PrsPush(ps,(U32)tmpc);
	PrsPush(ps,stk_op);
	PrsPush(ps,(U32)cc->coc.coc_head.last->ic_class);
	PrsPush(ps,cur_op);
	goto pe_unary_term1;

pe_pop_all2:
	stk_op=PrsPop(ps);
	tmpc=(CHashClass*)(U32)PrsPop(ps);
	if (!(stk_op&65535))
	  goto pe_done;
	PrsAddOp(cc,stk_op,tmpc);
	goto pe_pop_all2;
pe_done:return TRUE;
}

static Bool PrsExpression(CCmpCtrl *cc,CPrsStk *ps,int depth) {
  if(depth>100||ps->ptr>=508)return FALSE;
  I64 mark=ps->ptr;
  PrsPush(ps,0); //terminate
  PrsPush(ps,0); //terminate
  return PrsExpression2(cc,ps,depth)&&ps->ptr==mark;
}

static Bool PrsStmt(CCmpCtrl*cc,int flags){
  CPrsStk ps={0};
  coc_count=0;
  count=0;
  Bool failed=TRUE;
sm_prs_exp:
	  if (!PrsExpression(cc,&ps,0))
	    goto sm_done;
sm_semicolon:
	   {
	    if (cc->token==';')
	      Lex(cc);
	    else
	      goto sm_done;
	  }

  failed=cc->token!=LX_TK_EOF;
sm_done:
  cc->token=0;
  return failed;
}
