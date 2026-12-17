// The typed operand stack carries one i64 word per HolyC value.
static int packedAddressSites[6];
API int packedAddressSiteCount(int i){return (U32)i<6 ? packedAddressSites[i] : 0;}

static int pfAdjust(int words) {
  if (!words) return 1;
  if (words< -6 || words>6) return 0;
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  putWorld(ic+OFF_meta_ic_ic_code,IC_ADD_RSP,2);
  putWorld(ic+OFF_meta_ic_ic_data,8*words,8);
  int n=words>0 ? words : -2*words;
  int ok=pfGroup(ic,1,0,n,n);
  Free(ic);
  if (!ok) return 0;
  packedAddressSites[words>0 ? 1 : 2]++;
  return 1;
}

static int pfAddress(int base,int size) {
  if (base<0 || base>=127 || size<=0) return 0;
  // The source pass dispatches IC_LEA using the IC's SIB local pair.
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  putWorld(ic+OFF_meta_ic_ic_code,IC_LEA,2);
  putWorld(ic+OFF_meta_ic_arg1+LA_ARG_disp,size,8);
  putWorld(ic+OFF_meta_ic_ic_data,MEM_INDEX,8);
  putWorld(ic+OFF_meta_ic_res+LA_ARG_type,LA_MDF_REG|RT_I64,2);
  putWorld(ic+OFF_meta_ic_res+LA_ARG_reg,base,2);
  putWorld(ic+OFF_meta_ic_arg1+LA_ARG_type,LA_MDF_SIB|RT_I64,2);
  putWorld(ic+OFF_meta_ic_arg1+LA_ARG_reg,base|((base+1)<<8),2);
  // ICModr2 bounds the unscaled local before adding it. Only the
  // signed LEB128 length of the extent can vary in this group.
  int ok=pfGroup(ic,1,0,19,23);
  Free(ic);
  if (!ok) return 0;
  packedAddressSites[0]++;
  return 1;
}

static int pfBuiltinReal(int dest,I64 data) {
  int op=isoRoutine("ICBuiltInFloatConst",data,0,0,0,0,0);
  switch (op) {
    case 0x42: integer(0); packedAddressSites[3]++; break;
    case 0xB9:
      integer(1); emit(op); emit(0xBD);
      packedAddressSites[4]++;
      break;
    case 0x44:
      // Preserve the original binary64 bits, including negative zero.
      emit(op);
      for(int i=0;i<8;i++) emit((U8)((U64)data>>(8*i)));
      emit(0xBD);
      packedAddressSites[5]++;
      break;
    default: return 0;
  }
  setlocal(dest);
  return 1;
}
