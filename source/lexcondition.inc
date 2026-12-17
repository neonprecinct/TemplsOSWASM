static int trap;
static U8 *LexExpression2Bin(CCmpCtrl *cc,I64 *_type)
{//Compile cc expression. You call the code.
  U8 *res;
  I64 size;
  CPrsStk ps={0};
  count=coc_count=0;
  cc->uses_float=cc->uses_power=cc->uses_intrinsic=cc->chain=0;
  COCPush(cc);
  CCodeCtrl *saved=cc->coc.coc_next;
  COCInit(cc);
  if (PrsExpression(cc,&ps,0) && cc->token!=LX_ERROR) {
    ICAdd(cc,IC_RETURN_VAL2,0,0);
    ICAdd(cc,IC_RET,0,0);
    res=COCCompile(cc,&size,NULL,_type);
  } else
    res=NULL;
  cc->coc.coc_next=saved;
  COCPop(cc);
  return res;
}
static I64 LexExpression(CCmpCtrl *cc,Bool *ok)
{//Compile cc expression and eval.  Might be I64 or F64.
  U8 *machine_code;
  I64 res,type;
  if (machine_code=LexExpression2Bin(cc,&type)) {
    int previous=trap;
    trap=0;
    res=execute(machine_code,pos);
    *ok=!trap && !(numericFaultByte && res==2);
    trap=previous;
  } else
    res=0;
  return res;
}
