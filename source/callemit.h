// The original parser binds each target to a signature before the
// optimizer sees it. Direct calls can use only known module indices.
// Imported calls always go through index zero, the checked service ABI.
static int pfInvokeIC(int op,int argc,int target,int limit,int base) {
  _Static_assert(PACKED_CALLBACK==3785 && PF_ARGS==5 && PF_DIRECT_ARGS==7 && PF_TEMP==56 &&
                 PF_VALUES==48 && ITEMS(unit.signature)==512,"passbackend.py call ABI");
  if ((U32)argc>(target ? PF_DIRECT_ARGS : 6)) return 0;
  int size;
  if (op==IC_CALL_INDIRECT) {
    if (target || limit || argc>PF_ARGS || base<PF_TEMP || base+argc>=PF_TEMP+PF_VALUES)
      return 0;
    size=argc>=4 ? 37 : argc ? 36 : 32;
  } else if (target) {
    if (op!=IC_CALL || base || argc>PF_DIRECT_ARGS || target<1 || target>limit ||
        limit>=ITEMS(unit.signature)) return 0;
    if (argc==7 && (!J.objectModule || !(base=unitDepthSlot()))) return 0;
    size=(argc==7 ? 9 : 7)+(target>=128);
  } else {
    if ((op!=IC_CALL_INDIRECT2 && op!=IC_CALL) || limit || base ||
        (op==IC_CALL && !argc)) return 0;
    size=2+2*(6-argc);
  }
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  putWorld(ic+OFF_meta_ic_ic_code,op,2);
  putWorld(ic+OFF_meta_ic_ic_data,op==IC_CALL_INDIRECT ? argc*8 : target,8);
  putWorld(ic+OFF_meta_ic_arg1+LA_ARG_reg,base,2);
  putWorld(ic+OFF_meta_ic_arg1+LA_ARG_disp,argc,8);
  putWorld(ic+OFF_meta_ic_arg2+LA_ARG_disp,limit,8);
  int ok=pfGroup(ic,1,0,size,size);
  Free(ic);
  return ok;
}
