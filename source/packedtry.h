// PrsTryBlk emits three ordinary labels and two compiler-generated calls.
// Verify the controller's exact sequence before treating those calls as
// structured branches. The original label records never become code pointers.
typedef struct {int begin,untry,handler,done,depth;} PackedTry;
static int pfTrySymbol(PackedOp op,char *name,int argc) {
  if (op.op!=IC_CALL_INDIRECT2 || op.data<LA_FUN_exe_addr || op.data>0xffffffffU) return 0;
  U8 *f=(U8 *)(U32)(op.data-LA_FUN_exe_addr);
  char tag[48];
  return MSize(f)==LA_FUN_SIZE*(PTR_STARS_NUM+1) &&
         (getWorld(f+LA_FUN_type,4)&HTT_FUN) &&
         (getWorld(f+LA_FUN_flags,2)&GUEST_EXTERN_FLAG) &&
         getWorld(f+LA_FUN_arg_cnt,4)==argc &&
         packedName(tag,getWorld(f+LA_FUN_str,8)) && equal(tag,name);
}
static int pfTryPattern(PackedOp *ops,int n,int i,PackedTry *region) {
  PackedOp *p=ops+i;
  if (i+7>=n || p[2].op!=IC_GET_LABEL || !pfTrySymbol(p[3],"SysTry",2) ||
      (p[4].op!=IC_ADD_RSP1 && p[4].op!=IC_ADD_RSP) || p[4].data!=16 ||
      p[5].op!=IC_CALL_END || p[5].data || p[6].op!=IC_END_EXP) return 0;
  int j=i+7;
  while (j<n && !(ops[j].op==IC_LABEL && ops[j].data==p[1].data)) j++;
  if (j+7>=n || ops[j+1].op!=IC_CALL_START || ops[j+1].data ||
      !pfTrySymbol(ops[j+2],"SysUntry",0) || ops[j+3].op!=IC_CALL_END ||
      ops[j+3].data || ops[j+4].op!=IC_END_EXP || ops[j+5].op!=IC_JMP ||
      ops[j+6].op!=IC_LABEL || ops[j+6].data!=p[2].data) return 0;
  int end=j+7;
  while (end<n && !(ops[end].op==IC_LABEL && ops[end].data==ops[j+5].data)) end++;
  if (end>=n || ops[end-1].op!=IC_RET) return 0;
  *region=(PackedTry){i,j,j+6,end,0};
  return 1;
}
static void pfUnwind(int count) {
  if (!count) return;
  integer(EXCEPT_UNWIND); integer(count); rawService(1); drop();
}
// Use the normal packed-frame release on an exception escaping this function.
static void pfPropagate(int frame) {
  if (J.handlerDepth || !frame) {propagateException();return;}
  integer(EXCEPT_PENDING); service(0); emit(0xa7); emit(4); emit(64);
  pfRelease(frame); integer(0); emit(15); emit(11);
}
