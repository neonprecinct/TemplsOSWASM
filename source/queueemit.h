// V5.03 queue link selectors operate on packed guest pointers. The
// validation call leaves a Boolean and has no list mutation of its own.
enum { PACKED_QUEUE_CHECK=3845 };
static int packedQueue[4];
API int packedQueueCount(int i) {return (U32)i<4 ? packedQueue[i] : 0;}

static int pfQueue(int op,int a,int b,PackedValue first,PackedValue second) {
  static const int sizes[]={39,97,100,80};
  int index=op-IC_QUE_INIT, pair=op==IC_QUE_INS || op==IC_QUE_INS_REV;
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  putWorld(ic+OFF_meta_ic_ic_code,op,2);
  putWorld(ic+OFF_meta_ic_ic_data,MEM_READ,8);
  putWorld(ic+OFF_meta_ic_res+LA_ARG_reg,PF_INTR_OUT,2);
  putWorld(ic+OFF_meta_ic_res+LA_ARG_disp,MEM_UPDATE,8);
  int expected=sizes[index];
  for (int i=0;i<=pair;i++) {
    int entry=!pair || i, imm=(entry ? first : second).literal;
    U8 *arg=ic+(i ? OFF_meta_ic_arg2 : OFF_meta_ic_arg1);
    putWorld(arg+LA_ARG_type,RT_I64|(imm ? LA_MDF_IMM : LA_MDF_REG),2);
    putWorld(arg+LA_ARG_reg,entry ? a : b,2);
    putWorld(arg+LA_ARG_disp,i ? PF_INTR_B : PF_INTR_A,8);
    if (imm) expected+=4;
  }
  integer(PACKED_QUEUE_CHECK); integer(op); local(a);
  if (pair) local(b);
  service(pair ? 3 : 2);
  emit(0x50); emit(0x45); emit(4); emit(64);
  if (!pfGroup(ic,1,0,expected,expected)) {Free(ic);return 0;}
  emit(11); integer(0);
  Free(ic);
  packedQueue[index]++;
  return 1;
}
