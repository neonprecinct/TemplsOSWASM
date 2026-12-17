U8 *LexStmt2Bin(CCmpCtrl *cc,I64 *_type,I64 cmp_flags)
{//Compile one cc stmt to bin code.
  I64 size; U8 *res=NULL;
  CCodeCtrl *tmpcbh;
  if (_type) *_type=RT_I64;
  COCInit(cc);
  if (!PrsStmt(cc,cmp_flags)) {
    if (cc->coc.coc_head.next!=&cc->coc.coc_head) {
      cc->coc.coc_head.last->ic_flags&=~ICF_RES_NOT_USED;
      ICAdd(cc,IC_RETURN_VAL2,0,0);
      ICAdd(cc,IC_RET,0,0);
      res=COCCompile(cc,&size,NULL,_type);
    }
  }
  return res;
}
I64 ExeCmdLine(CCmpCtrl *cc){I64 type,res=0;double t0;U8*machine_code;  while (cc->token &&
	(cc->token!='}' || !(cc->flags & CCF_EXE_BLK)) ) {
    cc->flags&=~CCF_HAS_MISC_DATA;
    machine_code=LexStmt2Bin(cc,&type,0);
    if (machine_code!=NULL) {
      if (!(cc->flags&CCF_JUST_LOAD)) {
	t0=now();
	res=runScalar(machine_code,pos,numericFaultByte,&trap);
	Fs->answer=res;
	Fs->answer_type=type;
	Fs->answer_time=now()-t0;
	Fs->new_answer=TRUE;
	cc->pmt_line=0;
      }
}}return res;}