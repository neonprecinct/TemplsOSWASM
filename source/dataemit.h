// BackLib transfers use the WebAssembly value stack. Parameters are
// mutable copies in locals 7 onward. Expression slots start at PF_TEMP.
static int packedDataSites[4];
API int packedDataSiteCount(int i){return (U32)i<4 ? packedDataSites[i] : 0;}
enum {PF_LITERAL,PF_COPY,PF_LOAD,PF_ARG_COPY,PF_ADDRESS,PF_CAST,PF_RETURN_SLOT,PF_LENGTH};
_Static_assert(GET==1 && GLOBAL_SELF==3000 && GLOBAL_CPU==3004 && MEM_READ==160 && STRLEN==21,
               "active task, field and string services in passbackend.py");

static int pfTransferRaw(int ty) {
  int width=signedWidth(ty);
  return width==-1 ? RT_I8 : width==1 ? RT_U8 :
            width==-2 ? RT_I16 : width==2 ? RT_U16 :
            width==-4 ? RT_I32 : width==4 ? RT_U32 :
            ty==REAL_T ? RT_F64 : ty==UINT64 ? RT_U64 : RT_I64;
}

static int pfTransfer(int site,int dest,I64 value,int ty) {
  int count=site==PF_ARG_COPY || site==PF_LITERAL ? 2 : 1;
  U8 *ic=CAlloc(count*LA_IC_SIZE,Fs);
  if (!ic) return 0;
  int min=4,max=4;
  if (site==PF_ARG_COPY) {
    // Preserve argument order by popping the live mask in reverse.
    // The receiving locals are distinct from the ABI parameter slots.
    U64 mask=(1ULL<<dest)-1;
    putWorld(ic+OFF_meta_ic_ic_code,IC_PUSH_REGS,2);
    putWorld(ic+OFF_meta_ic_ic_data,mask,8);
    putWorld(ic+LA_IC_SIZE+OFF_meta_ic_ic_code,IC_POP_REGS,2);
    putWorld(ic+LA_IC_SIZE+OFF_meta_ic_ic_data,mask<<7,8);
    min=max=4*dest;
  } else if (site==PF_LOAD) {
    // The pointer is a checked byte offset already computed by the
    // address path. ICMov selects signed extension using its raw type.
    int raw=pfTransferRaw(ty);
    U8 *src=ic+OFF_meta_ic_arg1,*result=ic+OFF_meta_ic_res;
    putWorld(ic+OFF_meta_ic_ic_code,IC_DEREF,2);
    putWorld(ic+OFF_meta_ic_ic_data,MEM_READ,8);
    putWorld(ic+OFF_meta_ic_arg1_type_pointed_to,raw,1);
    putWorld(src+LA_ARG_type,LA_MDF_REG|RT_I64,2);
    putWorld(src+LA_ARG_reg,value,2);
    putWorld(result+LA_ARG_type,LA_MDF_REG|raw,2);
    putWorld(result+LA_ARG_reg,dest,2);
    min=max=19;
  } else {
    U8 *arg=ic+OFF_meta_ic_arg1;
    int imm=site==PF_LITERAL;
    int code=imm ? IC_PUSH : site==PF_ADDRESS ? IC_ADDR :
             site==PF_CAST ? IC_HOLYC_TYPECAST : site==PF_RETURN_SLOT ? IC_RETURN_VAL :
             site==PF_LENGTH ? IC_STRLEN : IC_MOV;
    putWorld(ic+OFF_meta_ic_ic_code,code,2);
    putWorld(arg+LA_ARG_type,(imm ? LA_MDF_IMM : LA_MDF_REG)|RT_I64,2);
    putWorld(arg+LA_ARG_reg,imm ? 0 : value,2);
    if (imm) {
      putWorld(arg+LA_ARG_disp,value,8);
      putWorld(ic+LA_IC_SIZE+OFF_meta_ic_ic_code,IC_POP,2);
      max=13;
    } else if (site==PF_CAST) min=max=2;
    else if (site==PF_LENGTH) min=max=16;
    U8 *res=ic+imm*LA_IC_SIZE+OFF_meta_ic_res;
    putWorld(res+LA_ARG_type,(site==PF_CAST ? LA_MDF_STK : LA_MDF_REG)|RT_I64,2);
    putWorld(res+LA_ARG_reg,dest,2);
  }
  int ok=pfGroup(ic,count,0,min,max);
  Free(ic);
  if (!ok) return 0;
  if (site==PF_ADDRESS) site=PF_COPY;
  if (site<ITEMS(packedDataSites)) packedDataSites[site]++;
  return 1;
}

// Resolve the live task or processor and, for the fused form, read only a member
// whose complete range matches a field in its immutable layout.
static int pfContextAccess(int op,int dest,int ty,U64 offset) {
  int cpu=op==IC_GS || op==IC_MOV_GS;
  if (op!=(cpu ? (ty ? IC_MOV_GS : IC_GS) : (ty ? IC_MOV_FS : IC_FS))) return 0;
  if (ty && (pfMetaField(nativeType(cpu ? "CCPU" : "CTask"),ty,offset)!=1 ||
             !width(ty) || width(ty)>8)) return 0;
  U8 *ic=CAlloc(LA_IC_SIZE,Fs);
  if (!ic) return 0;
  putWorld(ic+OFF_meta_ic_ic_code,op,2);
  if (ty) {
    int raw=pfTransferRaw(ty);
    putWorld(ic+OFF_meta_ic_ic_data,offset,8);
    putWorld(ic+OFF_meta_ic_ic_class,scalarClass(raw),8);
    putWorld(ic+OFF_meta_ic_arg1_type_pointed_to,raw,1);
    putWorld(ic+OFF_meta_ic_res+LA_ARG_type,LA_MDF_REG|raw,2);
    putWorld(ic+OFF_meta_ic_res+LA_ARG_reg,dest,2);
  }
  // Emit the current task or processor. A field adds a local.set
  // and typed load, with a checked byte offset for a nonzero member.
  int n=ty ? 38 : 17;
  if (ty && offset) {
    n+=15;
    for (U64 d=offset; d>63; d>>=7) n++;
  }
  int ok=pfGroup(ic,1,0,n,n);
  Free(ic);
  return ok;
}
