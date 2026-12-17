// PrsSwitch builds a CCodeMisc jump table containing references to
// IC_LABEL records. Consume it here, while V5.03 owns the allocation.
// The generated Wasm uses branch depths only, never source addresses.
typedef struct { U64 address; int resume; } PackedLabel;
// br_table uses unsigned LEB128 for every target, including its default.
static void pfBranchDepth(U32 depth) {
  while (depth>=128) {
    emit((depth&127)|128);
    depth>>=7;
  }
  emit(depth);
}
static int pfLabelIndex(PackedLabel *labels,int count,U64 key) {
  if (key)
    for (int i=0;i<count;i++)
      if (labels[i].address==key) return i;
  return -1;
}
static int packedSwitches;
API int packedSwitchCount(void) { return packedSwitches; }
static int pfSwitch(PackedLabel *labels,int num,int depth,U64 address,U64 range,int nobound) {
  if (!address || address>0xffffffffU || !range || range>0xffff) return 0;
  U8 *misc=(U8 *)(U32)address;
  if (MSize(misc)!=LA_CM_SIZE || getWorld(misc+LA_CM_type,4)!=LA_CMT_JMP_TABLE ||
      getWorld(misc+LA_CM_range,8)!=range) return 0;
  U64 addr=getWorld(misc+LA_CM_jmp_table,8);
  if (!addr || addr>0xffffffffU || MSize((U8 *)(U32)addr)<8*range) return 0;
  U8 *table=(U8 *)(U32)addr;
  // All table targets must be forward labels inside this function.
  int first=num-depth;
  int dft=pfLabelIndex(labels+first,depth,getWorld(misc+LA_CM_dft,8));
  if (dft<0) return 0;
  if (range<=2048) {
    // Resolve pointer identities to relative block depths before the
    // source selector scans the table. Never serialize a guest address.
    U16 *targets=(U16 *)CAlloc(2*(range+1),Fs);
    if (!targets) return 0;
    for (int i=0;i<range;i++) {
      int j=pfLabelIndex(labels+first,depth,getWorld(table+8*i,8));
      if (j<0) {Free((U8 *)targets);return 0;}
      targets[i]=j;
    }
    targets[range]=dft;
    U8 *ic=CAlloc(LA_IC_SIZE,Fs);
    // This private CCodeMisc refers only to relative depths. The
    // original parser's label pointers remain intact across passes.
    U8 *lb=CAlloc(LA_CM_SIZE,Fs);
    if (!ic || !lb) {Free((U8 *)targets);Free(ic);Free(lb);return 0;}
    putWorld(lb+LA_CM_type,LA_CMT_JMP_TABLE,4);
    putWorld(lb+LA_CM_range,range,8);
    putWorld(lb+LA_CM_jmp_table,(U32)targets,8);
    putWorld(ic+OFF_meta_ic_ic_code,nobound ? IC_NOBOUND_SWITCH : IC_SWITCH,2);
    putWorld(ic+OFF_meta_ic_ic_data,(U32)lb,8);
    putWorld(ic+OFF_meta_ic_arg1+LA_ARG_reg,PF_TEMP,2);
    putWorld(ic+OFF_meta_ic_arg2+LA_ARG_reg,PF_TEMP+1,2);
    putWorld(ic+OFF_meta_ic_arg2+LA_ARG_type,LA_MDF_IMM|RT_I64,2);
    putWorld(ic+OFF_meta_ic_arg2+LA_ARG_disp,range,8);
    putWorld(ic+OFF_meta_ic_res+LA_ARG_reg,dft,2);
    for (int start=0;start<=range;start+=48) {
      int end=start+48>range+1 ? range+1 : start+48;
      putWorld(ic+OFF_meta_ic_ic_flags,0,8);
      putWorld(ic+OFF_meta_ic_arg1+LA_ARG_disp,start,8);
      putWorld(ic+OFF_meta_ic_res+LA_ARG_disp,end,8);
      if (!pfGroup(ic,1,0,end-start,110)) {
        Free((U8 *)targets);Free(lb);Free(ic);return 0;
      }
    }
    Free((U8 *)targets);
    Free(lb);
    Free(ic);
    packedSwitches++;
  } else {
    // A sparse span can be larger than the entire function output
    // buffer. Emit one unsigned interval test per non-default run.
    for (int i=0;i<range;) {
      int start=i;
      U64 dest=getWorld(table+8*i,8);
      while (++i<range && getWorld(table+8*i,8)==dest) {}
      int j=pfLabelIndex(labels+first,depth,dest);
      if (j<0) return 0;
      if (j==dft) continue;
      local(PF_TEMP); integer(start); emit(0x7d);
      integer(i-start); emit(0x54); branch(13,j);
    }
    branch(12,dft);
  }
  return 1;
}
