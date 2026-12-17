CIntermediateCode *ICAdd(CCmpCtrl *cc,
   I64 opcode_and_precedence,I64 arg, CHashClass *c,...)
{
  CIntermediateCode *tmpi=&ir[count++];
  tmpi->ic_code=opcode_and_precedence&65535;
  tmpi->ic_precedence=opcode_and_precedence>>16;
  tmpi->ic_data=arg;
  tmpi->ic_class=c;
  I64 flags=0;
  tmpi->ic_flags=flags;
  tmpi->ic_line=cc->last_line_num;
  QueIns(tmpi,cc->coc.coc_head.last);
  return tmpi;
}U0 COCInit(CCmpCtrl *cc)
{
  CCodeCtrl *tmpcbh=&cc->coc;
  QueInit(&tmpcbh->coc_head);
  
  tmpcbh->coc_head.ic_code=IC_END;
}CIntermediateCode *OptLead1(CIntermediateCode *tmpi)
{
  do {
    tmpi=tmpi->next;
    if (!tmpi->ic_code)
      return NULL;
  } while (tmpi->ic_code==IC_NOP1||tmpi->ic_code==IC_NOP2);
  return tmpi;
}