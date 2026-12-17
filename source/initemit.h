// At IC_ENTER the source compiler has a variable list, not a contiguous
// physical stack. Materialize the configured bytes once per logical local.
static int packedFillCount;
API int packedLocalInitCount(void) {return packedFillCount;}
static int pfLocalInit(int size,int storage) {
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  putWorld(ic+OFF_meta_ic_ic_code,IC_ENTER,2);
  putWorld(ic+OFF_meta_ic_ic_data,size,8);
  putWorld(ic+OFF_meta_ic_arg1+LA_ARG_type,RT_I64|(storage ? 0 : LA_MDF_REG),2);
  putWorld(ic+OFF_meta_ic_arg1+LA_ARG_reg,PF_FRAME,2);
  int ok=pfGroup(ic,1,0,storage ? 8 : 2,12);
  Free(ic);
  if (!ok) return 0;
  packedFillCount++;
  return 1;
}
