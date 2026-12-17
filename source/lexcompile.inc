static void COCHeaderPut(CCmpCtrl*cc,I64 pass,Bool put){
  cc->pass=pass;
}

static U8 *COCCompile(CCmpCtrl*cc,I64 *_code_size,void *_dbg,I64 *_type){
  cc->pass=0;
  COCHeaderPut(cc,1,TRUE);
  if(!OptPass012(cc))return NULL;
  COCHeaderPut(cc,2,TRUE);
  if(!OptPass012(cc))return NULL;
  COCHeaderPut(cc,3,TRUE);
  OptPass3(cc);
  COCHeaderPut(cc,4,TRUE);
  OptPass4(cc,_type);
  return emitNumericModule(cc,_code_size,_dbg,_type);
}
