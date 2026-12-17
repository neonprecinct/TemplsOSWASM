U0 OptSetNOP1(CIntermediateCode *tmpi)
{
  tmpi->ic_code=IC_NOP1;
  tmpi->ic_flags=0;
}
CIntermediateCode *OptFree(CIntermediateCode *tmpi)
{//We might access freed entries in CICTreeLinks
  tmpi->last->next=tmpi->next;
  tmpi->next->last=tmpi->last; // reclaimed with the IC arena
  return NULL;
}
CIntermediateCode *OptLag(CIntermediateCode *tmpi)
{
  do {
    if (!tmpi->ic_code)
      return NULL;
    else
      tmpi=tmpi->last;
  } while (tmpi->ic_code<=IC_END_EXP);
  return tmpi;
}
CIntermediateCode *OptLag1(CIntermediateCode *tmpi)
{
  do {
    if (!tmpi->ic_code)
      return NULL;
    else
      tmpi=tmpi->last;
  } while (tmpi->ic_code==IC_NOP1||tmpi->ic_code==IC_NOP2);
  return tmpi;
}
U0 OptFixSizeOf(CIntermediateCode *tmpi1,
	CIntermediateCode *tmpi_push,CHashClass *tmpcc)
{
  if (tmpi1->ic_code==IC_MUL && tmpi1->t.arg2_tree->ic_code==IC_SIZEOF) {
    tmpi1->t.arg2_tree->ic_code=IC_IMM_I64;
    tmpi1->t.arg2_tree->ic_class=tmpcc;
    tmpi_push->ic_class=tmpcc;
    if (tmpcc->ptr_stars_cnt) {
      tmpcc--;
      if (tmpcc->size==1)
	goto here;
      tmpi1->t.arg2_tree->ic_data=tmpcc->size;
    } else {
here:
      if (tmpi_push==tmpi1)
	tmpi1->t.arg2_tree->ic_data=1;
      else {
	OptSetNOP1(tmpi1->t.arg2_tree);
	OptSetNOP1(tmpi1);
      }
    }
  }
}
Bool OptFixupBinaryOp2(CIntermediateCode **tmpi1,CIntermediateCode **tmpi2)
{
  CIntermediateCode *tmpii1=*tmpi1,
	*tmpii2=*tmpi2;
  if (tmpii1->ic_code==IC_IMM_I64 && !(tmpii1->ic_flags & ICF_RES_TO_F64))
    return TRUE;
  if (tmpii2->ic_code==IC_IMM_I64 && !(tmpii2->ic_flags & ICF_RES_TO_F64)) {
    *tmpi1=tmpii2;
    *tmpi2=tmpii1;
    return TRUE;
  }
  return FALSE;
}
#define FBO1_NOT_CONST	0
#define FBO1_INT	1
#define FBO1_F64	2

Bool OptFixupUnaryOp(CIntermediateCode *tmpi, CIntermediateCode *tmpi1,
     Bool *is_unsigned)
{
  CHashClass *tmpc,*tmpc1;
  tmpc1=OptClassFwd(tmpi1->ic_class);
  tmpi->ic_class=tmpc1;
  tmpc=tmpi->ic_class;
  if (tmpc->raw_type==RT_F64) {
    if (tmpi1->ic_code==IC_IMM_I64) {
      tmpi1->value=tmpi1->ic_data;
      tmpi1->ic_class=cmp.internal_types[RT_F64];
      tmpi1->ic_code=IC_IMM_F64;
      tmpi1->ic_flags&=~ICF_RES_TO_F64;
    } else
      if (tmpc1->raw_type!=RT_F64)
	tmpi1->ic_flags|=ICF_RES_TO_F64;
    if (tmpi1->ic_code==IC_IMM_F64) {
      tmpi->ic_flags|=tmpi1->ic_flags;
      OptSetNOP1(tmpi1);
      return FBO1_F64;
    } else
      return FBO1_NOT_CONST;
  }
  *is_unsigned=tmpc1->raw_type&RTF_UNSIGNED;
  if (tmpi1->ic_code==IC_IMM_I64) {
    tmpi->ic_flags|=tmpi1->ic_flags;
    OptSetNOP1(tmpi1);
    return FBO1_INT;
  } else
    return FBO1_NOT_CONST;
}
Bool OptFixupBinaryOp1(CIntermediateCode *tmpi,
     CIntermediateCode *tmpi1,CIntermediateCode *tmpi2,
     Bool *is_unsigned)
{
  CIntermediateCode *tmpii;
  CHashClass *tmpc=tmpi->ic_class,*tmpc1,*tmpc2;

  if (tmpi1->ic_flags&ICF_RES_TO_INT)
    tmpc1=cmp.internal_types[RT_I64];
  else if (tmpi1->ic_flags&ICF_RES_TO_F64)
    tmpc1=cmp.internal_types[RT_F64];
  else {
    tmpc1=OptClassFwd(tmpi1->ic_class);
  }

  if (tmpi2->ic_flags&ICF_RES_TO_INT)
    tmpc2=cmp.internal_types[RT_I64];
  else if (tmpi2->ic_flags&ICF_RES_TO_F64)
    tmpc2=cmp.internal_types[RT_F64];
  else {
    tmpc2=OptClassFwd(tmpi2->ic_class);
  }

  if (tmpc1->raw_type>tmpc2->raw_type)
    tmpc=tmpi->ic_class=tmpc1;
  else
    tmpc=tmpi->ic_class=tmpc2;

  if (tmpc->raw_type==RT_F64) {

    if(tmpc1->raw_type!=RT_F64)tmpi1->ic_flags|=ICF_RES_TO_F64;
    if(tmpc2->raw_type!=RT_F64)tmpi2->ic_flags|=ICF_RES_TO_F64;
    return TRUE;
  }
  *is_unsigned=tmpc1->raw_type&RTF_UNSIGNED || tmpc2->raw_type&RTF_UNSIGNED;
  return FALSE;
}
static CIntermediateCode *OptPass012(CCmpCtrl*cc){
  CPrsStk storage,*ps=&storage;
  CIntermediateCode *tmpi,*tmpi1=NULL,*tmpi2=NULL,*tmpi_push,*last_with_class=NULL;
  CHashClass *tmpc,*tmpc1=NULL,*tmpc2=NULL;
  I64 code,i;
  Bool is_unsigned=FALSE;
  ps->ptr=0;
  ps->ptr2=0;
  tmpi=cc->coc.coc_head.next;
  while (code=tmpi->ic_code) {
    tmpc=tmpi->ic_class;
    tmpi->ic_class2=tmpc;
    tmpi_push=tmpi;

    tmpi->ic_flags&=ICF_PUSH_CMP|ICF_POP_CMP;
    int argc=intermediate_code_table[code].arg_cnt;
    if(argc>2 || ps->ptr<2*argc)return NULL;
    switch (argc) {
      case IS_V_ARG:
	ps->ptr-=tmpi->ic_data>>2;
	break;
      case IS_2_ARG:
	tmpi2=(CIntermediateCode*)(U32)PrsPop(ps);
	tmpc2=tmpi2->ic_class;
	tmpi->t.arg2_tree=tmpi2;
	tmpi->t.arg2_class=(CHashClass*)(U32)PrsPop(ps);
      case IS_1_ARG:
	tmpi1=(CIntermediateCode*)(U32)PrsPop(ps);
	tmpc1=tmpi1->ic_class;
	tmpi->t.arg1_tree=tmpi1;
	tmpi->t.arg1_class=(CHashClass*)(U32)PrsPop(ps);
	break;
      case IS_0_ARG: //nobound switch
	break;
    }

    switch(code){
    case IC_SIZEOF:case IC_NOP1:case IC_NOP2:case IC_IMM_I64:case IC_IMM_F64:case IC_CALL_START:
    case IC_CALL_END:case IC_RET:case IC_RETURN_VAL2:break;
    case IC_HOLYC_TYPECAST:
      // A postfix HolyC cast reinterprets the bits. Keep non-literal casts
      // in the list for the Wasm reinterpret instructions.
	if (tmpi1->ic_code==IC_IMM_I64 || tmpi1->ic_code==IC_IMM_F64) {
	  if (tmpi->ic_class->raw_type==RT_F64)
	    tmpi1->ic_code=IC_IMM_F64;
	  else
	    tmpi1->ic_code=IC_IMM_I64;
	  tmpi1->ic_class=tmpi->ic_class;
	  tmpi1->ic_flags|=tmpi->ic_flags;
	  tmpi_push=tmpi1;
	  OptSetNOP1(tmpi);
	}
      break;

    case IC_NOT:
      if(tmpc1->raw_type==RT_F64)tmpi->ic_flags|=ICF_DO_F64;
      tmpi->ic_class=cmp.internal_types[RT_I64];
      break;
    case IC_COM:
      if(tmpc1->raw_type==RT_F64)return NULL;
      tmpi->ic_class=tmpc1;
	if (tmpi1->ic_code==IC_IMM_I64) {
	  tmpi->ic_data=~tmpi1->ic_data;
	  tmpi->ic_code=IC_IMM_I64;
	  tmpi->ic_flags|=tmpi1->ic_flags;
	  OptSetNOP1(tmpi1);
	}
	tmpi_push->ic_class2=cmp.internal_types[RT_I64];
	break;
	case IC_UNARY_MINUS:
	  if (i=OptFixupUnaryOp(tmpi,tmpi1,&is_unsigned)) {
	    if (i==FBO1_INT) {
	      tmpi->bits=0ULL-tmpi1->bits;
	      tmpi->ic_code=IC_IMM_I64;
	    } else {
	      tmpi->value=-tmpi1->value;
	      tmpi->ic_code=IC_IMM_F64;
	    }
	  }
	  if (tmpc1->type&HTT_INTERNAL_TYPE && tmpc1->raw_type&RTF_UNSIGNED)
	    tmpi->ic_class=cmp.internal_types[tmpc1->raw_type-1];
	  if(tmpi->ic_class->raw_type==RT_F64)tmpi->ic_flags|=ICF_DO_F64;
	  break;
      case IC_PUSH_CMP:
	if (tmpi1=OptLag(tmpi)) {
	  if (tmpi1->ic_code==IC_AND_AND)
	    tmpi1=OptLag(tmpi1);

          if(!tmpi1 || !(tmpi1->ic_flags&ICF_PUSH_CMP))return NULL;
          tmpi->ic_class=tmpi1->t.arg2_class;
        }else return NULL;
        break;
      case IC_POWER:
	tmpc=tmpi->ic_class=cmp.internal_types[RT_F64];
	if (tmpc1->raw_type!=RT_F64)
	  tmpi1->ic_flags|=ICF_RES_TO_F64;
	if (tmpc2->raw_type!=RT_F64)
	  tmpi2->ic_flags|=ICF_RES_TO_F64;
	tmpi_push->ic_class2=cmp.internal_types[RT_F64];
	break;

    case IC_SQRT:case IC_SQR:case IC_ABS:
      if(tmpc1->raw_type!=RT_F64)tmpi1->ic_flags|=ICF_RES_TO_F64;
      break;
    case IC_TO_BOOL:case IC_TO_I64:case IC_TO_F64:
      break;
    case IC_MIN_I64:case IC_MAX_I64:case IC_MIN_U64:case IC_MAX_U64:
      if(tmpc2->raw_type==RT_F64)tmpi2->ic_flags|=ICF_RES_TO_INT;
    case IC_SQR_I64:case IC_SQR_U64:case IC_ABS_I64:case IC_SIGN_I64:
    case IC_BSF:case IC_BSR:
      if(tmpc1->raw_type==RT_F64)tmpi1->ic_flags|=ICF_RES_TO_INT;
      break;
    case IC_AND_AND:case IC_OR_OR:case IC_XOR_XOR:
      tmpi->ic_class=cmp.internal_types[RT_I64];
      break;
    default:{
      if(argc!=2)return NULL;
      int comparison=intermediate_code_table[code].type==IST_CMP;
      if(tmpi->ic_flags&ICF_PUSH_CMP)tmpi2->ic_flags|=ICF_KEEP_MIDDLE;
      if(OptFixupBinaryOp1(tmpi,tmpi1,tmpi2,&is_unsigned)){
        if(!comparison && code!=IC_ADD && code!=IC_SUB && code!=IC_MUL && code!=IC_DIV)return NULL;
        tmpi->ic_flags|=ICF_DO_F64;
      }
      if(comparison){
        if(tmpi->ic_class->raw_type==RT_U64)tmpi->ic_flags|=ICF_COMPARE_UNSIGNED;
        tmpi->ic_class=cmp.internal_types[RT_I64];
      }
      break;
    }
    }
    if(argc==2){
	OptFixSizeOf(tmpi1,tmpi_push,tmpi2->ic_class);
	OptFixSizeOf(tmpi2,tmpi_push,tmpi1->ic_class);

    }
    tmpi->ic_class2=tmpi_push->ic_class;
    if(ps->ptr>509)return NULL;
    if (intermediate_code_table[tmpi_push->ic_code].res_cnt) {
      PrsPush(ps,(U32)tmpi->ic_class2);
      PrsPush(ps,(U32)tmpi_push);
    }
    if (tmpi->ic_class) {
      if (tmpi->ic_class->raw_type==RT_F64)
	tmpi->ic_flags&=~ICF_RES_TO_F64;
      else
	tmpi->ic_flags&=~ICF_RES_TO_INT;
      if (code>IC_END_EXP)
	last_with_class=tmpi;
    }
    tmpi=tmpi->next;
  }
  if(ps->ptr!=2)return NULL;
  return last_with_class;
}

static void OptPass3(CCmpCtrl*cc){
 for(CIntermediateCode*tmpi=OptLead1(&cc->coc.coc_head);tmpi;tmpi=OptLead1(tmpi)){
   CIntermediateCode *tmpi1=tmpi->t.arg1_tree,*tmpi2=tmpi->t.arg2_tree;
   switch(tmpi->ic_code){
     case IC_AND_AND:tmpi1->ic_flags|=ICF_START_AND;break;
     case IC_OR_OR:tmpi1->ic_flags|=ICF_START_OR;break;
     case IC_XOR_XOR:tmpi1->ic_flags|=ICF_START_XOR;break;
     case IC_ADD:
       if(tmpi->ic_flags&ICF_DO_F64)break;
	  if (OptFixupBinaryOp2(&tmpi1,&tmpi2)) {
	    tmpi->ic_flags|=tmpi1->ic_flags;
	    if (tmpi->t.arg1_tree!=tmpi2)
	      tmpi->t.arg1_class=tmpi->t.arg2_class;
	    tmpi->ic_data=tmpi1->ic_data;
	    tmpi->ic_code=IC_ADD_CONST;
	    OptFree(tmpi1);
	  }
	  break;
     case IC_SUB:
       if(tmpi->ic_flags&ICF_DO_F64)break;
	  if (tmpi2->ic_code==IC_IMM_I64) {
	    tmpi->ic_flags|=tmpi2->ic_flags;
	    tmpi->ic_data=tmpi2->ic_data;
	    tmpi->ic_code=IC_SUB_CONST;

	    OptFree(tmpi2);
	  }
	  break;

   }
 }
}
static void OptPass4(CCmpCtrl*cc,I64 *_type){
 CIntermediateCode*tmpi,*tmpi_next,*tmpil1;
  if (_type)
    *_type=RT_I64;


 for(tmpi=cc->coc.coc_head.next;tmpi->ic_code;tmpi=tmpi_next){
   tmpi_next=tmpi->next;
   switch(tmpi->ic_code){
	case IC_RETURN_VAL2:
	  if (!tmpi->ic_class) {
	    if (_type) {
	      tmpil1=tmpi;
	      while (tmpil1=OptLag1(tmpil1))
		if (tmpil1->ic_class) {
		  if (tmpil1->ic_flags & ICF_RES_TO_F64)
		    *_type=RT_F64;
		  else if (tmpil1->ic_flags & ICF_RES_TO_INT)
		    *_type=RT_I64;
		  else
		    *_type=tmpil1->ic_class->raw_type;
		  break;
		}
	    }
	    tmpi->ic_class=cmp.internal_types[RT_I64];
	  } else if (_type)
	    *_type=tmpi->ic_class->raw_type;
	  break;
	case IC_NOP1:
	  tmpi=OptFree(tmpi);
	  break;
   }
 }
}
