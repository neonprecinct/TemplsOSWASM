"""Retarget the V5.03 final optimizer walk to packed Wasm IC groups."""

import re
from pathlib import Path


def selected(f):
    return f.path=="Compiler/OptPass789A.HC" and f.name=="OptPass789A"


def lower(s):
    # Packed operands already have Wasm local numbers and checked offsets.
    # Control flow, data segments and line maps are module-level operations.
    # Keep the source's queue walk, final-code bit, operand save/restore,
    # size computation, link flags and output-copy logic for these groups.
    s=s.expandtabs(8)
    def part(start,end):
        a=s.index(start)
        return s[a:s.index(end,a)]
    def case(start,end):
        return part("        case IC_"+start+":","        case IC_"+end+":")
    cases=case("COM","ADDR")+case("DEREF","LEA")+arithmetic(case)
    cases=cases.replace("SLASH_OP_INC","IC_ADD").replace("SLASH_OP_DEC","IC_SUB")
    cases=cases.replace("CMP_TEMPLATE_INC","IC_ADD").replace("CMP_TEMPLATE_DEC","IC_SUB")
    cases=cases.replace("SLASH_OP_NOT","IC_COM").replace("SLASH_OP_NEG","IC_UNARY_MINUS")
    # The SIB displacement field carries the checked parent size. The
    # actual byte offset is already in the second Wasm local.
    cases+=case("LEA","POWER").replace("tmpi->arg1.disp,cc,buf","0,cc,buf")
    # The port has logical automatic storage slots. IC_ENTER requests
    # one fill for each selected slot, with its byte count in ic_data.
    fill=part("if (sys_var_init_flag && i)","ICPushRegs(tmpi,cc->htc.fun")
    cases+="        case IC_ENTER:\n          "+fill.strip().replace(
        "sys_var_init_flag && i","sys_var_init_flag && tmpi->ic_data")+"\n          break;\n"
    cases+=case("ADD_RSP","CALL_INDIRECT")
    cases+=case("TOUPPER","ABS_I64")
    cases+=case("QUE_INIT","STRLEN")+case("PUSH_REGS","CALL_END")+case("POP_REGS","PUSH_CMP")
    cases+=branches(case)+bitops(case)+integer_intrinsics(case)
    cases+=transfers(case)+dispatch(case)+calls(case)
    # Each group carries a bounded slice of a relative Wasm jump table.
    tables=case("NOBOUND_SWITCH","NOP1")
    cases+=tables.replace("tmpi,rip,","tmpi,tmpi->arg1.disp,").replace(
        "cc,buf,rip2","cc,lb->jmp_table,tmpi->res.disp")
    body="""{
  CIntermediateCode *tmpi,*tmpi_next,*bit_result;
  I64 lock_offset,raw,width,offset,i;
  Bool short_jmp;
  I64 cnt,rip=0,rip2,limit=0,capacity,polarity;
  CCodeMisc *lb;
  U8 saved_arg1_arg2_r[3*sizeof(CICArg)];
  if (_dbg || reg_offsets || !cc || cc->pass<7 || cc->pass>10) throw('WasmArg');
  if (buf) capacity=MSize(buf);
"""+part("  cc->last_float_op_ic=NULL;","    if (tmpi->ic_flags&ICF_PASS_TRACE")+"""
    if (++limit>256) throw('WasmArg');
    rip2=rip;
    if (buf) rip2+=buf;
"""+part("    cc->cur_ic_float_op_num=0;","      if (tmpi->arg2.type.mode)")+"""
      if (tmpi->ic_code==IC_NOBOUND_SWITCH || tmpi->ic_code==IC_SWITCH) {
        lb=tmpi->ic_data;
        if (!lb || lb(U64)>U32_MAX || MSize(lb)!=sizeof(CCodeMisc) ||
            lb->type!=CMT_JMP_TABLE) throw('WasmArg');
      }
      if (tmpi->ic_code==IC_JMP || tmpi->ic_code==IC_SUB_CALL || tmpi->ic_code==IC_RET) {
        lb=tmpi->ic_data;
        if (!lb || lb(U64)>U32_MAX || MSize(lb)!=sizeof(CCodeMisc) ||
            lb->type!=CMT_LABEL || lb->fwd || lb->rip<0 || lb->rip>1536 ||
            tmpi->res.reg!=110 || tmpi->res.disp<0 || tmpi->res.disp>1536-lb->rip ||
            lb->addr(U64)>=lb->rip+tmpi->res.disp)
          throw('WasmArg');
        if (tmpi->ic_code!=IC_JMP &&
            (tmpi->arg1.reg<7 || tmpi->arg1.reg>=56 || lb->addr(U64)>=lb->rip ||
             (tmpi->ic_code==IC_SUB_CALL && !tmpi->res.disp)))
          throw('WasmArg');
      }
      if (IC_BR_ZERO<=tmpi->ic_code<=IC_BR_LESS_EQU2 ||
          tmpi->ic_code==IC_BR_MM_ZERO || tmpi->ic_code==IC_BR_MM_NOT_ZERO) {
        lb=tmpi->ic_data;
        if (!lb || lb(U64)>U32_MAX || MSize(lb)<sizeof(CCodeMisc) || lb->type!=CMT_LABEL || lb->fwd ||
            lb->rip<0 || lb->rip>1536 || lb->addr(U64)>=1536 ||
            tmpi->res.disp<0 || tmpi->res.disp>1536-lb->rip ||
            (lb->use_cnt || lb->rip+tmpi->res.disp>512 || lb->addr(U64)>=512) &&
            (lb->use_cnt!=lb->rip+tmpi->res.disp || lb->addr(U64)>=lb->use_cnt)) throw('WasmArg');
        polarity=tmpi->ic_precedence;
        if (!polarity) polarity=IC_BR_NOT_ZERO;
        if (polarity!=IC_BR_ZERO && polarity!=IC_BR_NOT_ZERO) throw('WasmArg');
      }
      if (tmpi->ic_code==IC_BR_MM_ZERO || tmpi->ic_code==IC_BR_MM_NOT_ZERO) {
        raw=tmpi->arg1.type.raw_type;
        if (!(tmpi->ic_flags&ICF_BY_VAL) || tmpi->arg1.reg<7 || tmpi->arg1.reg>=56 ||
            (tmpi->arg1.type&MDG_MASK)!=MDF_REG || tmpi->res.type.mode ||
            (raw!=RT_I64 && raw!=RT_U64) || !tmpi->ic_class ||
            tmpi->ic_class!=cmp.internal_types[raw] || tmpi->ic_class->ptr_stars_cnt ||
            tmpi->ic_class->raw_type!=raw || tmpi->res.reg!=110)
          throw('WasmArg');
      }
      // The packed groups use one-byte local indices. Direct BackLib callers
      // can declare larger frames, but these groups cannot reference them.
      if ((tmpi->ic_code==IC_RETURN_VAL || tmpi->ic_code==IC_LEA ||
           tmpi->ic_code==IC_DEREF) && tmpi->res.reg>=128) throw('WasmArg');
      if (tmpi->ic_code==IC_LEA || tmpi->ic_code==IC_DEREF) {
        if (tmpi->arg1.type&MDF_SIB) {
          if ((tmpi->arg1.reg&128) || (tmpi->arg1.reg>>8)>=128) throw('WasmArg');
        } else if (tmpi->arg1.reg>=128) throw('WasmArg');
      }
      if (tmpi->ic_code==IC_MOV || tmpi->ic_code==IC_ADDR ||
          tmpi->ic_code==IC_HOLYC_TYPECAST || tmpi->ic_code==IC_POP) {
        if (tmpi->res.reg>=128 || ((tmpi->res.type&MDG_MASK)!=MDF_REG &&
            (tmpi->ic_code!=IC_HOLYC_TYPECAST || (tmpi->res.type&MDG_MASK)!=MDF_STK)))
          throw('WasmArg');
      }
      if (tmpi->ic_code==IC_MOV || tmpi->ic_code==IC_ADDR ||
          tmpi->ic_code==IC_HOLYC_TYPECAST || tmpi->ic_code==IC_RETURN_VAL ||
          tmpi->ic_code==IC_PUSH || tmpi->ic_code==IC_STRLEN ||
          tmpi->ic_code==IC_BSF || tmpi->ic_code==IC_BSR ||
          tmpi->ic_code==IC_ABS_I64 || tmpi->ic_code==IC_SIGN_I64) {
        if (tmpi->arg1.reg>=128 || ((tmpi->arg1.type&MDG_MASK)!=MDF_REG &&
            (tmpi->arg1.type&MDG_MASK)!=MDF_IMM)) throw('WasmArg');
      }
      if (tmpi->ic_code==IC_MOD_U64 || IC_SWAP_U8<=tmpi->ic_code<=IC_SWAP_I64) {
        if (!(tmpi->ic_flags&ICF_BY_VAL) &&
            (tmpi->ic_data!=160 || tmpi->res.disp!=161)) throw('WasmArg');
      }
      if (IC_BT<=tmpi->ic_code<=IC_LBTC) {
        bit_result=tmpi->next;
        if (!bit_result->ic_code) bit_result=tmpi;
      }
      if (IC_BR_BT<=tmpi->ic_code<=IC_BR_NOT_BTC) {
        lock_offset=0;
        if (tmpi->ic_flags&ICF_LOCK) lock_offset=IC_LBTS-IC_BTS;
      }
      switch (tmpi->ic_code) {
"""+cases+"""        default: throw('WasmArg');
      }
    }
"""+part("\n    cnt=tmpi->ic_cnt;","    if (cnt && buf)")+"""    if (cnt<0 || cnt>=IC_BODY_SIZE || (buf && rip+cnt>capacity)) throw('ICSize');
"""+part("    if (cnt && buf)","op789A_skip_copy:")+part(
        "    if (!(tmpi->ic_flags&(ICF_CODE_FINAL|ICF_DONT_RESTORE)))",
        "    if (tmpi->ic_cnt>=IC_BODY_SIZE"
    )+"""    tmpi=tmpi_next;
  }
  return rip;
}"""
    # Reject source drift into native-only branches before AOT compilation.
    assert body.count("case IC_")==134
    assert "0x" not in body and "REG_" not in body and "SLASH_OP_" not in body
    return body


def operands(text,*values):
    values=iter(values)
    body,n=re.subn(r"0x[0-9A-F]+",lambda _:str(next(values)),text)
    assert n and next(values,None) is None
    return body


def arithmetic(case):
    # Select by the stock IC case labels, replacing machine-specific
    # selector arguments with Wasm operations or named HolyC IC values.
    # Retain the ISO integer/float decisions and CICArg triples.
    def shift(name,next_name,left):
        return operands(case(name,next_name),0x86,0x86) if left else operands(
            case(name,next_name),0x88,0x87)
    out=case("POWER","SHL")
    out+=shift("SHL","SHR",True)+shift("SHR","MUL",False)
    out+=case("MUL","AND")
    for op,nxt in (("AND","OR"),("OR","XOR"),("XOR","ADD")):
        # These operators share ICAddSubEctImm with ADD_CONST. In Wasm
        # a literal mask is materialized directly on the operand stack.
        register=operands(case(op,nxt),"IC_"+op)
        immediate=operands(case("ADD_CONST","SUB_CONST"),"IC_"+op)
        start=register.index("          ICAddEct(")
        out+=register[:start]+"          if (tmpi->arg2.type&MDF_IMM)\n  "
        out+=immediate[immediate.index("          ICAddSubEctImm("):immediate.index("          break;")]
        out+="          else\n  "+register[start:]
    out+=operands(case("ADD","SUB"),"IC_ADD")
    out+=case("SUB","EQU_EQU")
    # The equality cases must also honor IEEE NaNs and signed zero.
    # Apply the ISO integer/float split used for ordered comparisons.
    compare=[("EQU_EQU",0x51,0x61),("NOT_EQU",0x52,0x62),("LESS",0x53,0x63),
             ("GREATER_EQU",0x59,0x66),("GREATER",0x55,0x64),("LESS_EQU",0x57,0x65)]
    for i,(name,integer,real) in enumerate(compare):
        nxt=compare[i+1][0] if i+1<len(compare) else "AND_AND"
        arm=case(name,nxt)
        if i<2:
            arm=arm[:arm.index("          ICCmp(")]+case("LESS","GREATER_EQU").split("IC_LESS:\n")[1]
        arm=operands(arm,integer+(i>=2),integer)
        out+=re.sub(r"CMP_TEMPLATE_\w+",str(real),arm)
    out+=case("AND_AND","SHL_EQU")
    out+=shift("SHL_EQU","SHR_EQU",True)+shift("SHR_EQU","MUL_EQU",False)
    updates=case("MUL_EQU","ADD_EQU")+operands(case("ADD_EQU","SHL_CONST"),"IC_ADD","IC_SUB")
    out+=re.sub(r"SLASH_OP_F(ADD|SUB|MUL|DIV)",r"IC_\1",updates)
    out+=shift("SHL_CONST","SHR_CONST",True)+shift("SHR_CONST","ADD_CONST",False)
    out+=operands(case("ADD_CONST","SUB_CONST"),"IC_ADD")+operands(case("SUB_CONST","ENTER"),"IC_SUB")
    return out


def branches(case):
    # The branch's private CCodeMisc identifies the first live Wasm block
    # and the destination block. Keep predicate reversal independent from
    # operand exchange. In particular, !(a<b) includes an unordered pair.
    def select(text,*values):
        arm=operands(text,*values)
        return arm.replace(",rip,",",lb->rip,").replace("  rip,", "  lb->rip,")
    out=select(case("BR_ZERO","BR_MM_ZERO"),"IC_BR_ZERO","IC_BR_NOT_ZERO")
    # Wasm does not expose condition flags. Test the updated local once
    # after the stock pre-decrement, immediately before ICFlagBranch.
    dec=select(case("BR_MM_ZERO","BR_EQU_EQU"),"IC_BR_ZERO","IC_BR_NOT_ZERO")
    out+=dec.replace("SLASH_OP_DEC","IC_SUB").replace(
        "ICFlagBranch(","ICTest(tmpi,tmpi->arg1.reg);\n            ICFlagBranch(")
    names=("EQU_EQU","NOT_EQU","LESS","GREATER_EQU","GREATER","LESS_EQU")
    opposite=(0,1,4,5,2,3)
    signed=(0x51,0x52,0x53,0x59,0x55,0x57)
    real=(0x61,0x62,0x63,0x66,0x64,0x65)
    for i,name in enumerate(names):
        label="BR_"+name
        nxt="BR_"+names[i+1] if i+1<len(names) else "BR_BT"
        j=opposite[i]
        args=(signed[i]+(i>=2),signed[i],signed[j]+(j>=2),signed[j])
        regular=case(label,label+"2")
        if i<2:
            # Ordered comparisons already distinguish real operands. Apply
            # that same source test for F64 equality and inequality.
            regular=regular[:regular.index("ICCmpAndBranch(")]
            regular+=case("BR_LESS","BR_LESS2").split("IC_BR_LESS:\n")[1].lstrip()
        out+=select(regular,real[j],real[i],*args)
        out+=select(case(label+"2",nxt),*args)
    return out.replace(",buf,rip2);",",buf,polarity);")


def bitops(case):
    # Use symbolic bit operations throughout. A locked update shares its
    # branch case with the unlocked form; ICF_LOCK distinguishes the two.
    names=("BT","BTS","BTR","BTC")
    out=""
    for prefix,polarity,last in (("BR_","IC_BR_NOT_ZERO","BR_NOT_BT"),
                                  ("BR_NOT_","IC_BR_ZERO","BR_AND_ZERO")):
        for i,name in enumerate(names):
            nxt=prefix+names[i+1] if i+1<len(names) else last
            arg="IC_"+name
            if i:
                arg+="+lock_offset"
            out+=operands(case(prefix+name,nxt),arg,arg,polarity)
    out+=operands(case("BR_AND_ZERO","SUB_CALL"),"IC_BR_ZERO","IC_BR_NOT_ZERO")
    # The queue head is CIntermediateCodeBase, which has no ic_flags.
    # The last member of a group carries its own unused-result bit.
    bits=case("BT","BSF").replace("tmpi->next,","bit_result,")
    out+=operands(bits,*(["tmpi->ic_code"]*8))
    # Keep the source ICMov operand transfer, now to the Wasm stack.
    # Bsf(0) selects -1; Bsr(x) is 63 - clz(x), also -1 at zero.
    for name,nxt in (("BSF","BSR"),("BSR","SIGN_I64")):
        arm=case(name,nxt)
        a=arm.index("          ICMov(")
        b=arm.index("          ICU32(",a)
        move=arm[a:b].replace("MDF_REG+RT_I64,REG_RAX","MDF_STK+RT_I64,0")
        if name=="BSF":
            out+=arm[:a]+f"          ICU16(tmpi,{0x7F42});\n"+move
            out+=f"          ICU8(tmpi,{0x7A});\n"+move+f"          ICU16(tmpi,{0x1B50});\n"
        else:
            out+=arm[:a]+f"          ICU16(tmpi,{0x3F42});\n"+move
            out+=f"          ICU16(tmpi,{0x7D79});\n"
        out+=arm[arm.index("          break;"):]
    return out


def integer_intrinsics(case):
    # ICMov transfers a local or signed literal to the operand stack.
    # SignI64 retains the normal off-the-record ICCopyTemplate path.
    sign=case("SIGN_I64","TOUPPER").replace("MDF_REG+RT_I64,REG_RAX","MDF_STK+RT_I64,0")
    pos=re.search(r"#define CN_INST\s+(\d+)",
                  Path("T/Compiler/BackFA.HC").read_text("latin1"))[1]
    out=sign.replace("CN_INST",pos)
    # Absolute value selects either 0-x or x with an i64 signed test.
    # Subtraction wraps for the most negative signed value.
    arm=case("ABS_I64","MIN_I64")
    a=arm.index("          ICMov(")
    b=arm.index("          ICU24(",a)
    move=arm[a:b].replace("MDF_REG+RT_I64,REG_RAX","MDF_STK+RT_I64,0")
    out+=arm[:a]+f"          ICU16(tmpi,{0x0042});\n"+move
    out+=f"          ICU8(tmpi,{0x7D});\n"+move+move
    out+=f"          ICU32(tmpi,{0x1B530042});\n"+arm[arm.index("          break;"):]
    out+=operands(case("MIN_I64","MOD_U64"),*(["tmpi->ic_code"]*4))
    # The ABI's pair validator replaces the relocation argument for every
    # two-address update. Protect it from arbitrary guest service numbers.
    tail=case("MOD_U64","QUE_INIT")
    tail=tail.replace("ICModU64(tmpi,rip2)","ICModU64(tmpi,3841)")
    tail=tail.replace("ICSwap(tmpi,rip2)","ICSwap(tmpi,3841)")
    assert tail.count("3841")==2
    return out+re.sub(r"SLASH_OP_I?MUL","tmpi->ic_code",tail)


def transfers(case):
    # Typed loads and stores at the stack/local boundary keep the stock
    # ICMov and ICPush calls. A Wasm local.set replaces the implicit POP
    # destination. Function returns target the local chosen by pfEmit.
    out=case("HOLYC_TYPECAST","COM")+case("ADDR","DEREF")
    out+=case("PUSH","POP")+case("POP","INVLPG").split("          ICU8(",1)[0]
    out+="""          ICPop(tmpi,tmpi->res.type,tmpi->res.reg,tmpi->res.disp,rip2);
          break;
"""
    ret=case("RETURN_VAL","RETURN_VAL2").replace("        case IC_SET_RAX:\n","")
    out+=ret.replace("MDF_REG+RT_I64,REG_RAX","MDF_REG+RT_I64,tmpi->res.reg")

    # A task pointer is resolved when the generated function runs. Issue
    # GET(GLOBAL_SELF), using the same fixed ABI as the other task reads.
    # No task address is captured at module construction.
    current="""          ICPush(tmpi,MDF_IMM+RT_I64,0,1,rip2);
          ICPush(tmpi,MDF_IMM+RT_I64,0,3000,rip2);
"""+f"""          ICU32(tmpi,{0x00420042});
          ICU32(tmpi,{0x00420042});
          ICU16(tmpi,{0x0042});
          ICU16(tmpi,{0x0010});
"""
    for pointer,after_pointer,field,after_field,record,service_id in (
        ("FS","GS","MOV_FS","MOV_GS","CTask",3000),
        ("GS","MOV_FS","MOV_GS","HOLYC_TYPECAST","CCPU",3004)
    ):
        context=current.replace(",3000,rip2)",f",{service_id},rip2)")
        task=case(pointer,after_pointer)
        out+=task[:task.index("          ICZero(")]+context+task[task.index("          break;"):]
        # OptPass012 has already fused the field offset and result class.
        # The module builder checked the member against the task or CPU catalog.
        # Bound the raw guest IC again. Pass the current base and the
        # original displacement to ICMov for a checked member read.
        load=case(field,after_field)
        out+=load[:load.index("          ICZero(")]+"""          raw=tmpi->arg1_type_pointed_to;
          if (raw<RT_I8 || raw>=RT_RTS_NUM || raw==RT_F32 || raw==RT_UF32 ||
              raw==RT_UF64 || !tmpi->ic_class || tmpi->ic_class!=cmp.internal_types[raw] ||
              tmpi->ic_class->fwd_class || tmpi->ic_class->raw_type!=raw ||
              tmpi->res.reg>=128 || (tmpi->res.type&MDG_MASK)!=MDF_REG)
            throw('WasmArg');
          width=8;
          if (raw<=RT_U8) width=1;
          else if (raw<=RT_U16) width=2;
          else if (raw<=RT_U32) width=4;
          offset=tmpi->ic_data;
          if (offset<0 || offset>sizeof("""+record+""")-width) throw('WasmArg');
"""+context+"""          ICPop(tmpi,MDF_REG+RT_I64,tmpi->res.reg,0,rip2);
          tmpi->ic_data=160;
"""
        move=load[load.index("          ICMov("):].replace("REG_RAX,tmpi->ic_data","tmpi->res.reg,offset")
        out+=move.replace("          break;","          tmpi->ic_data=offset;\n          break;")
    # Keep V5.03's off-the-record StrLen template selection. The Wasm
    # template calls the checked string service on the evaluated pointer.
    length=case("STRLEN","IN_U32")
    pos=re.search(r"#define CN_INST\s+(\d+)",
                  Path("T/Compiler/BackFA.HC").read_text("latin1"))[1]
    length=length.replace("MDF_REG+RT_I64,REG_RAX","MDF_STK+RT_I64,0")
    length=length.replace("          ICMov(","          ICPush(tmpi,MDF_IMM+RT_I64,0,21,rip2);\n          ICMov(")
    return out+length.replace("CN_INST",pos)


def dispatch(case):
    # V5.03 chooses short vs long after following the label. Structured
    # forward edges use a one- or two-byte Wasm br depth. A back edge
    # instead stores the destination index and re-enters the guarded loop.
    jump=case("JMP","LABEL")
    start=jump[:jump.index("            if (!buf")]
    short=jump[jump.index("              short_jmp=TRUE;"):jump.index("              i=lb->addr-")]
    br="""            i=tmpi->res.disp;
            if (i<128) ICU16(tmpi,12+(i<<8));
            else ICU24(tmpi,32780+((i&127)<<8)+((i>>7)<<16));
"""
    save="""            ICPop(tmpi,MDF_REG+RT_I64,tmpi->res.reg,0,rip2);
"""+br
    # The ISO address field holds a Wasm label index here. Cast before
    # arithmetic so a zero label is not treated as a null pointer.
    target="""            ICPush(tmpi,MDF_IMM+RT_I64,0,lb->addr(I64)+1,rip2);
"""+save
    out=start+"""            i=lb->addr(I64)-lb->rip;
            if (!buf && lb->addr!=INVALID_PTR && i>=0 && i<=I8_MAX)
"""+short+"""              if (i<0 || i>127) throw('WasmArg');
              ICU16(tmpi,12+(i<<8));
            } else if (i>=0) {
              if (i<128) throw('WasmArg');
              ICU24(tmpi,32780+((i&127)<<8)+((i>>7)<<16));
            } else {
"""+re.sub(r"^","  ",target,flags=re.M).rstrip()+"\n            }\n            break;\n"
    # A switch start block has a private continuation local. No caller
    # address is exposed. The saved index names its lexical continuation.
    call=case("SUB_CALL","JMP")
    out+=call[:call.index("            ICU8(")]+"""            ICPush(tmpi,MDF_IMM+RT_I64,0,lb->rip+1,rip2);
            ICPop(tmpi,MDF_REG+RT_I64,tmpi->arg1.reg,0,rip2);
"""+target+"            break;\n"
    ret=case("RET","FS")
    return out+ret[:ret.index("          ICU8(")]+"""          ICPush(tmpi,MDF_REG+RT_I64,tmpi->arg1.reg,0,rip2);
"""+save+"          break;\n"


def calls(case):
    # The module builder binds CHashFun records to indices. Only index
    # zero is an import (h.svc). All other indices name an existing
    # function or this function itself. Use the last slot for guard depth
    # unless all seven carry values, then use a private depth global. Keep PrsFunCall's distinction between direct,
    # externally resolved and pointer calls.
    direct=case("CALL","CALL_EXTERN")
    external=case("CALL_INDIRECT2","CALL_IMPORT")
    indirect=case("CALL_INDIRECT","PUSH")
    service="""            for (i=tmpi->arg1.disp;i<6;i++)
              ICPush(tmpi,MDF_IMM+RT_I64,0,0,rip2);
            ICU16(tmpi,16);
"""
    out=direct[:direct.index("            i=")]+"""            i=tmpi->ic_data;
            if (!(1<=i<=511)) {
              if (i || tmpi->arg2.disp || tmpi->arg1.disp<1 ||
                  tmpi->arg1.disp>6) throw('WasmArg');
"""+re.sub(r"^","  ",service,flags=re.M).rstrip()+"""
            } else {
              if (tmpi->arg2.disp<i || tmpi->arg2.disp>511 ||
                  tmpi->arg1.disp<0 || tmpi->arg1.disp>7) throw('WasmArg');
              if (tmpi->arg1.disp==7 && !(1<=tmpi->arg1.reg<=96)) throw('WasmArg');
              ICPush(tmpi,MDF_REG+RT_I64,6,0,rip2);
              ICPush(tmpi,MDF_IMM+RT_I64,0,1,rip2);
              ICU8(tmpi,124);
              if (tmpi->arg1.disp==7)
                ICU16(tmpi,36+((tmpi->arg1.reg-1)<<8));
              if (i<128) ICU16(tmpi,16+(i<<8));
              else ICU24(tmpi,32784+((i&127)<<8)+((i>>7)<<16));
            }
            break;
"""
    # An external symbol is bound by the checked signature catalog. The
    # resolved service identifier and evaluated arguments are already on
    # the operand stack. Emit the fixed-width Wasm import call.
    out+=external[:external.index("            ICU16(")]+"""            if (tmpi->ic_data || tmpi->arg2.disp || tmpi->arg1.disp<0 ||
                tmpi->arg1.disp>6) throw('WasmArg');
"""+service+"            break;\n"
    # Preserve the source byte displacement test, bounded to the 5 user
    # arguments accepted by our callback ABI. Check the full 64-bit value
    # before tagging it. A forged high half must never change arity.
    head=indirect[:indirect.index("            ICU24(")]
    head=head.replace("I8_MIN<=tmpi->ic_data<=I8_MAX","0<=tmpi->ic_data<=40")
    return out+head+"""            width=tmpi->ic_data>>3;
            offset=tmpi->arg1.reg;
            if ((tmpi->ic_data&7) || width!=tmpi->arg1.disp ||
                offset<56 || offset+width>=104) throw('WasmArg');
            ICPush(tmpi,MDF_IMM+RT_I64,0,3785,rip2);
            ICPush(tmpi,MDF_REG+RT_I64,offset,0,rip2);
            ICPush(tmpi,MDF_IMM+RT_I64,0,0,rip2);
            ICPush(tmpi,MDF_REG+RT_I64,offset,0,rip2);
            ICPush(tmpi,MDF_IMM+RT_I64,0,4294967296,rip2);
            ICU16(tmpi,6996);
            ICPush(tmpi,MDF_IMM+RT_I64,0,width<<32,rip2);
            ICU8(tmpi,132);
            for (i=width;i>0;i--)
              ICPush(tmpi,MDF_REG+RT_I64,offset+i,0,rip2);
            for (i=width;i<5;i++)
              ICPush(tmpi,MDF_IMM+RT_I64,0,0,rip2);
            ICU16(tmpi,16);
          } else throw('WasmArg');
          break;
"""
