// V5.03 templates and real arithmetic working on the page's typed ABI.
// Count unary templates, linked pairs, powers, remainders, compound
// arithmetic, compound remainder and mixed integer destinations.
static int packedMathSites[7];
API int packedMathSiteCount(int i) {return (U32)i<7 ? packedMathSites[i] : 0;}

static int pfTemplate(const GuestInternalMeta *m,int temp,int follow) {
  int op=m->op,id=op>=IC_SIN ? pfInternalService(m) : 0;
  if (id==UNAVAILABLE) return 0;
  int count=follow ? 2 : 1;
  U8 *code=CAlloc(count*LA_IC_SIZE,Fs);
  if (!code) return 0;
  int length=0;
  for (int k=0;k<count;k++) {
    U8 *ic=code+k*LA_IC_SIZE;
    putWorld(ic+OFF_meta_ic_ic_code,k ? follow : op,2);
    putWorld(ic+OFF_meta_ic_arg1+LA_ARG_reg,temp,2);
    putWorld(ic+OFF_meta_ic_res+LA_ARG_type,LA_MDF_REG|RT_F64,2);
    putWorld(ic+OFF_meta_ic_res+LA_ARG_reg,temp,2);
    int expected=k ? (follow==IC_SQR ? 9 : 2) :
        op>=IC_SIN ? 14+!!follow : (op==IC_SQR ? 10 : 5)-!!follow;
    length+=expected;
  }
  if (id) integer(id);
  int ok=pfGroup(code,count,!!follow,length,length);
  Free(code);
  if (!ok) return 0;
  packedMathSites[0]+=count;
  if (follow) packedMathSites[1]++;
  return 1;
}

static void pfRealOperand(int temp,int type) {
  if (type!=RT_F64) {
    local(temp); pfConvert(type,REAL_T); setlocal(temp);
  }
}

static int pfRealMath(int op,int temp,int lhs,int rhs,int assign,int slot) {
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  U8 *a=ic+OFF_meta_ic_arg1,*b=ic+OFF_meta_ic_arg2;
  int power=op==IC_POWER,mod=op==IC_MOD,convert=assign && lhs!=RT_F64;
  int type=lhs==RT_F64 ? RT_F64 : lhs==UINT64 ? RT_U64 : RT_I64;
  int mode=assign ? mod ? 5 : 4 : power ? 2 : 3;
  putWorld(ic+OFF_meta_ic_ic_code,assign ? op+IC_MUL_EQU-IC_MUL : op,2);
  putWorld(ic+OFF_meta_ic_ic_flags,LA_ICF_USE_F64|(assign && slot>0 ? LA_ICF_BY_VAL : 0),8);
  if (assign) {
    putWorld(ic+OFF_meta_ic_arg1_type_pointed_to,type,1);
    putWorld(a+LA_ARG_type,LA_MDF_REG|type,2);
    putWorld(a+LA_ARG_reg,slot>0 ? slot+6 : temp,2);
    putWorld(a+LA_ARG_disp,PF_OLD,8);
    putWorld(b+LA_ARG_reg,temp+1,2);
    putWorld(ic+OFF_meta_ic_res+LA_ARG_reg,126,2);
  } else {
    // A postfix binary IC consumes the right operand first.
    putWorld(a+LA_ARG_reg,temp+1,2);
    putWorld(b+LA_ARG_reg,temp,2);
  }
  if (!assign) pfRealOperand(temp,lhs);
  pfRealOperand(temp+1,rhs);
  // Pow and FMod are services 800 and 801 in the existing math ABI.
  if (mod || power) integer(power ? 800 : 801);
  int n=(mode==4 ? 8 : 14)+29*convert;
  int ok=pfGroup(ic,1,0,n,n);
  Free(ic);
  if (!ok) return 0;
  packedMathSites[mode]++;
  if (convert) packedMathSites[6]++;
  J.kind=assign ? lhs : RT_F64;
  return 1;
}
