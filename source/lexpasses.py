"""The numeric subset of the original code-control and optimizer passes.

The parser emits a linked, postfix IC list. OptPass012 reconstructs operand
trees using the ISO argument/result-count table, then folds unary constants
and determines conversions. OptPass3 lowers immediate adds/subtracts. The
return-type walk and NOP removal come from OptPass4. Wasm needs neither a
register allocator nor the native final sizing passes.
"""


def lower_opt_helpers():
    text = ""
    for name in (
        "OptSetNOP1",
        "OptFree",
        "OptLag",
        "OptLag1",
        "OptFixSizeOf",
        "OptFixupBinaryOp2",
        "OptFixupUnaryOp",
    ):
        s = fn("Compiler/OptLib", name)
        if name == "OptSetNOP1":
            s = s[: s.index("  tmpi->arg1.type")] + "}"
        if name == "OptFree":
            s = s.replace(
                "  QueRem(tmpi);\n  Free(tmpi);",
                """  tmpi->last->next=tmpi->next;
  tmpi->next->last=tmpi->last; // reclaimed with the IC arena""",
            )
        if name == "OptFixupUnaryOp":
            text += segment(
                src("Compiler/OptLib"),
                "#define FBO1_NOT_CONST",
                "Bool OptFixupBinaryOp1",
            )
            s = s.replace("ic_data(F64)", "value")
        text += s + "\n"
    # Leave arithmetic on the Wasm operand stack. Preserve the ISO class
    # choice, including unsigned promotion, without folding a root expression
    # into a constant or evaluating a short-circuit right operand early.
    c = fn("Compiler/OptLib", "OptFixupBinaryOp1")
    text += (
        c[: c.index("    if (tmpi1->ic_code==IC_IMM_I64)")]
        + """
    if(tmpc1->raw_type!=RT_F64)tmpi1->ic_flags|=ICF_RES_TO_F64;
    if(tmpc2->raw_type!=RT_F64)tmpi2->ic_flags|=ICF_RES_TO_F64;
    return TRUE;
  }
"""
        + segment(
            c, "  *is_unsigned=tmpc1->raw_type", "  if (tmpi1->ic_code==IC_IMM_I64"
        )
        + "  return FALSE;\n}\n"
    )
    return text


def opt_operand_tree():
    c = fn("Compiler/OptPass012", "OptPass012")
    text = """static CIntermediateCode *OptPass012(CCmpCtrl*cc){
  CPrsStk storage,*ps=&storage;
  CIntermediateCode *tmpi,*tmpi1=NULL,*tmpi2=NULL,*tmpi_push,*last_with_class=NULL;
  CHashClass *tmpc,*tmpc1=NULL,*tmpc2=NULL;
  I64 code,i;
  Bool is_unsigned=FALSE;
"""
    text += segment(c, "  ps->ptr=0;", "    MemSet(&tmpi->arg1")
    text += """
    tmpi->ic_flags&=ICF_PUSH_CMP|ICF_POP_CMP;
    int argc=intermediate_code_table[code].arg_cnt;
    if(argc>2 || ps->ptr<2*argc)return NULL;
"""
    operands = segment(
        c,
        "    switch [intermediate_code_table[code].arg_cnt]",
        "    if (intermediate_code_table[code].not_const)",
    )
    operands = operands.replace(
        "switch [intermediate_code_table[code].arg_cnt]", "switch (argc)"
    )
    operands = re.sub(
        r"(tmpi[12])=PrsPop", r"\1=(CIntermediateCode*)(U32)PrsPop", operands
    )
    operands = operands.replace("_class=PrsPop", "_class=(CHashClass*)(U32)PrsPop")
    text += operands
    text += """
    switch(code){
    case IC_SIZEOF:case IC_NOP1:case IC_NOP2:case IC_IMM_I64:case IC_IMM_F64:case IC_CALL_START:
    case IC_CALL_END:case IC_RET:case IC_RETURN_VAL2:break;
    case IC_HOLYC_TYPECAST:
      // A postfix HolyC cast reinterprets the bits. Keep non-literal casts
      // in the list for the Wasm reinterpret instructions.
"""
    cast = segment(
        c,
        "\tif (tmpi1->ic_code==IC_IMM_I64 || tmpi1->ic_code==IC_IMM_F64)",
        "\t} else {",
    )
    text += cast + "\t}\n      break;\n"
    text += """
    case IC_NOT:
      if(tmpc1->raw_type==RT_F64)tmpi->ic_flags|=ICF_DO_F64;
      tmpi->ic_class=cmp.internal_types[RT_I64];
      break;
    case IC_COM:
      if(tmpc1->raw_type==RT_F64)return NULL;
      tmpi->ic_class=tmpc1;
"""
    text += segment(
        c,
        "\tif (tmpi1->ic_code==IC_IMM_I64) {\n\t  tmpi->ic_data=~tmpi1->ic_data;",
        "      start:",
    )
    unary = segment(c, "\tcase IC_UNARY_MINUS:", "\tcase IC_SHL_CONST:")
    unary = unary.replace(
        "tmpi->ic_data=-tmpi1->ic_data(I64);", "tmpi->bits=0ULL-tmpi1->bits;"
    ).replace("ic_data(F64)", "value")
    unary = unary.replace(
        "\t  break;",
        "\t  if(tmpi->ic_class->raw_type==RT_F64)tmpi->ic_flags|=ICF_DO_F64;\n\t  break;",
    )
    text += unary
    # A chained comparison has a distinct result type. Recover the retained
    # middle operand from the comparison, even after an intervening &&.
    cmp = segment(c, "      case IC_PUSH_CMP:", "      case IC_COM:")
    cmp = cmp[: cmp.index("\t  if (tmpi1)")] + """
          if(!tmpi1 || !(tmpi1->ic_flags&ICF_PUSH_CMP))return NULL;
          tmpi->ic_class=tmpi1->t.arg2_class;
        }else return NULL;
        break;
"""
    text += cmp
    text += segment(c, "      case IC_POWER:", "      start:")
    text += """
    case IC_SQRT:case IC_SQR:case IC_ABS:
      if(tmpc1->raw_type!=RT_F64)tmpi1->ic_flags|=ICF_RES_TO_F64;
      break;
    case IC_TO_BOOL:case IC_TO_I64:case IC_TO_F64:
      break;
    case IC_MIN_I64:case IC_MAX_I64:case IC_MIN_U64:case IC_MAX_U64:
      if(tmpc2->raw_type==RT_F64)tmpi2->ic_flags|=ICF_RES_TO_INT;
    case IC_SQR_I64:case IC_SQR_U64:case IC_ABS_I64:case IC_SIGN_I64:
    case IC_BSF:case IC_BSR:
      if(tmpc1->raw_type==RT_F64)tmpi1->ic_flags|=ICF_RES_TO_INT;
      break;
    case IC_AND_AND:case IC_OR_OR:case IC_XOR_XOR:
      tmpi->ic_class=cmp.internal_types[RT_I64];
      break;
    default:{
      if(argc!=2)return NULL;
      int comparison=intermediate_code_table[code].type==IST_CMP;
      if(tmpi->ic_flags&ICF_PUSH_CMP)tmpi2->ic_flags|=ICF_KEEP_MIDDLE;
      if(OptFixupBinaryOp1(tmpi,tmpi1,tmpi2,&is_unsigned)){
        if(!comparison && code!=IC_ADD && code!=IC_SUB && code!=IC_MUL && code!=IC_DIV)return NULL;
        tmpi->ic_flags|=ICF_DO_F64;
      }
      if(comparison){
        if(tmpi->ic_class->raw_type==RT_U64)tmpi->ic_flags|=ICF_COMPARE_UNSIGNED;
        tmpi->ic_class=cmp.internal_types[RT_I64];
      }
      break;
    }
    }
    if(argc==2){
"""
    text += segment(
        c,
        "\tOptFixSizeOf(tmpi1,tmpi_push,tmpi2->ic_class);",
        "      }\n    }\n    if (intermediate_code_table[tmpi_push->ic_code].res_cnt)",
    )
    text += """
    }
    tmpi->ic_class2=tmpi_push->ic_class;
    if(ps->ptr>509)return NULL;
"""
    tail = segment(
        c,
        "    if (intermediate_code_table[tmpi_push->ic_code].res_cnt)",
        "  if (ps->ptr>2)",
    )
    tail = tail.replace("PrsPush(ps,tmpi", "PrsPush(ps,(U32)tmpi")
    text += tail
    text += """  if(ps->ptr!=2)return NULL;
  return last_with_class;
}
"""
    return text


def lower_late_passes():
    text = """
static void OptPass3(CCmpCtrl*cc){
 for(CIntermediateCode*tmpi=OptLead1(&cc->coc.coc_head);tmpi;tmpi=OptLead1(tmpi)){
   CIntermediateCode *tmpi1=tmpi->t.arg1_tree,*tmpi2=tmpi->t.arg2_tree;
   switch(tmpi->ic_code){
     case IC_AND_AND:tmpi1->ic_flags|=ICF_START_AND;break;
     case IC_OR_OR:tmpi1->ic_flags|=ICF_START_OR;break;
     case IC_XOR_XOR:tmpi1->ic_flags|=ICF_START_XOR;break;
     case IC_ADD:
       if(tmpi->ic_flags&ICF_DO_F64)break;
"""
    c = fn("Compiler/OptPass3", "OptPass3")
    add = segment(
        c,
        "\t  if (OptFixupBinaryOp2(&tmpi1,&tmpi2))",
        "\t    if (tmpil2->ic_code==IC_REG",
    )
    add = (
        add[: add.index("\t    tmpi->arg1_type_pointed_to")]
        + "\t    OptFree(tmpi1);\n\t  }\n\t  break;\n"
    )
    sub = c[c.index("\tcase IC_SUB:") :]
    sub = segment(sub, "\t  if (tmpi2->ic_code==IC_IMM_I64) {", "\tcase IC_LESS:")
    sub = sub.replace("\t    tmpi->arg2.type=MDF_NULL;", "")
    text += (
        add
        + "     case IC_SUB:\n       if(tmpi->ic_flags&ICF_DO_F64)break;\n"
        + sub
        + """
   }
 }
}
static void OptPass4(CCmpCtrl*cc,I64 *_type){
 CIntermediateCode*tmpi,*tmpi_next,*tmpil1;
"""
    )
    c = fn("Compiler/OptPass4", "OptPass4")
    text += segment(
        c, "  if (_type)\n    *_type=RT_I64;", "  tmpi=cc->coc.coc_head.next;"
    )
    text += """
 for(tmpi=cc->coc.coc_head.next;tmpi->ic_code;tmpi=tmpi_next){
   tmpi_next=tmpi->next;
   switch(tmpi->ic_code){
"""
    text += segment(c, "\tcase IC_RETURN_VAL2:", "\tcase IC_BR_BT:")
    text += """   }
 }
}
"""
    return text


def lower_compile():
    # Retain the ISO pass order through return-type resolution. Omit trace
    # output, native-register allocation, relocation and binary sizing.
    text = """static void COCHeaderPut(CCmpCtrl*cc,I64 pass,Bool put){
"""
    hdr = fn("Compiler/PrsLib", "COCHeaderPut")
    text += hdr[hdr.index("  cc->pass=pass;") :] + "\n"
    c = fn("Compiler/PrsLib", "COCCompile")
    body = segment(c, "  cc->pass=0;", "  COCHeaderPut(cc,5,TRUE);")
    body = body.replace("  OptPass012(cc);", "  if(!OptPass012(cc))return NULL;")
    body = body.replace(",reg_offsets", "")
    text += """
static U8 *COCCompile(CCmpCtrl*cc,I64 *_code_size,void *_dbg,I64 *_type){
"""
    return text + body + "  return emitNumericModule(cc,_code_size,_dbg,_type);\n}\n"


save("lexpasses", lower_opt_helpers() + opt_operand_tree() + lower_late_passes())
save("lexcompile", lower_compile())
