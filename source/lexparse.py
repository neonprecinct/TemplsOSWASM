"""AOT lowering of the numeric expression path in PrsExp and PrsStmt.

For unary operators, grouping, shifts and comparison chains, retain the
original parser stack and IC sequence. The compiler's service-call backend
handles expressions requiring general program symbols or services.
"""


def prs_cast(s):
    s = s.replace("tmpc=PrsPop(ps)", "tmpc=(CHashClass*)(U32)PrsPop(ps)")
    s = s.replace("ps,tmpc", "ps,(U32)tmpc").replace("ps,cc->", "ps,(U32)cc->")
    for op in ("cur_op", "stk_op"):
        s = s.replace(op + ".u8[2]&~ASSOC_MASK", f"((({op}>>16)&255)&~ASSOC_MASK)")
        s = s.replace(op + ".u8[2]", f"(({op}>>16)&255)")
        s = s.replace(op + ".u16[0]", f"({op}&65535)")
    return lx(s)


out = """
static void initBinaryOps(void){
  for(int j=0;j<128;j++)cmp.binary_ops[j]=cmp.lex_ops[j];
  cmp.binary_ops[96]=0; // power is a floating result, outside the statement subset
}
// Only the offline linker needs operator tables before CInit is linked.
static void init_ops(void){
  CmpFillTables();
  initScalarTypes();
  initBinaryOps();
}
"""
out += fn("Compiler/OptLib", "OptClassFwd") + "\n"
out += fn("Compiler/OptLib", "CmpRawType") + "\n"
exec(Path("lexic.py").read_text())
out += """
static Bool PrsExpression(CCmpCtrl*cc,CPrsStk*ps,int depth);
"""
out += lower_intrinsics()
out += """
static Bool PrsUnaryTerm(CCmpCtrl*cc,CPrsStk*ps,int depth){
  I64 i;
  while(TRUE){
    if(ps->ptr>=508||count>=4080)return FALSE;
    switch(cc->token){
      case LX_TK_IDENT:return prsIdentifier(cc,ps,depth);
"""
u = fn("Compiler/PrsExp", "PrsUnaryTerm")
out += segment(u, "case '~':", "case '*':")
out += "case '+': Lex(cc);continue;\n"
out += (
    prs_cast(segment(u, "      case TK_I64:", "      case TK_STR:"))
    .replace("cc->cur_f64(I64)", "cc->cur_i64")
    .replace("case LX_TK_F64:", "case LX_TK_F64: cc->uses_float=1;")
    .replace("      case LX_TK_INS_BIN_SIZE:", "")
    .replace("cc->cur_i64<0", "(I64)cc->cur_i64<0")
    .replace("\tbreak;", "\treturn TRUE;")
)
out += """      case '(':
        Lex(cc);
        if(!PrsExpression(cc,ps,depth+1)||cc->token!=')')return FALSE;
        Lex(cc);
        return TRUE;
      default:return FALSE;
    }
    Lex(cc);
    PrsPush(ps,(U32)cmp.internal_types[RT_I64]);
    PrsPush(ps,(PREC_UNARY_PRE<<16)+i);
  }
}
"""
e = fn("Compiler/PrsExp", "PrsExpression2")
out += """
static Bool PrsExpression2(CCmpCtrl *cc,CPrsStk *ps,int depth) {
  I64 cur_op,stk_op;
  CIntermediateCode *tmpi;
  CHashClass *tmpc;
pe_unary_term1:
  if(!PrsUnaryTerm(cc,ps,depth))return FALSE;
  if(!PrsUnaryModifier(cc))return FALSE;
  cur_op=cmp.lex_ops[cc->token];
  switch(cur_op&65535){
    case IC_POWER:cc->uses_float=cc->uses_power=1;break;
  }
pe_check_binary_ops2:
  stk_op=PrsPop(ps);
  tmpc=(CHashClass*)(U32)PrsPop(ps);
  if(stk_op && ((stk_op>>16)&255)<=PREC_UNARY_PRE+ASSOC_MASK){
"""
# In HolyC the minus in -x^y (written with a grave accent) acts on the result.
power = segment(e, "\tif (cur_op.u16[0]==IC_POWER", "\t} else {")
out += prs_cast(power.replace("left_prec=cur_op.i8[2];", "")) + "}\n"
out += segment(e, "\t  tmpc=OptClassFwd(tmpc);\n\t  if (stk_op)", "\n\t}")
out += "}\n"
out += prs_cast(segment(e, "pe_do_binary_op:", "\tswitch (cur_op.u16[0])")).replace(
    "pe_pop_all1", "pe_pop_all2"
)
# Restore the implicit element-size multiplier and logic placeholders.
# OptFixSizeOf removes integer-only multipliers and fills in pointer sizes.
out += prs_cast(
    segment(e, "\tswitch (cur_op.u16[0])", "\tif (cc->flags & CCF_FUN_EXP)")
)
out += "  Lex(cc);\n"
pop = prs_cast(segment(e, "pe_pop_higher:", "      case PE_PUSH_LOWER:"))
for op in ("cur_op", "stk_op"):
    pop = pop.replace(
        f"intermediate_code_table[({op}&65535)].type==IST_CMP",
        f"((({op}&65535)>=IC_LESS)&&(({op}&65535)<=IC_LESS_EQU))",
    )
pop = pop.replace(
    "cur_op.u8[3]|=ECF_HAS_PUSH_CMP;", "cur_op|=ECF_HAS_PUSH_CMP<<24;cc->chain=1;"
)
out += pop
out += prs_cast(segment(e, "pe_push_lower:", "      case PE_POP_ALL1:"))
out += prs_cast(segment(e, "pe_pop_all2:", "    }\n  }\npe_done:"))
out += "pe_done:return TRUE;\n}\n"
r = fn("Compiler/PrsExp", "PrsExpression")
out += """
static Bool PrsExpression(CCmpCtrl *cc,CPrsStk *ps,int depth) {
  if(depth>100||ps->ptr>=508)return FALSE;
  I64 mark=ps->ptr;
"""
out += segment(r, "  PrsPush(ps,0); //terminate", "  try")
out += """  return PrsExpression2(cc,ps,depth)&&ps->ptr==mark;
}
"""
r = fn("Compiler/PrsStmt", "PrsStmt")
out += """
static Bool PrsStmt(CCmpCtrl*cc,int flags){
  CPrsStk ps={0};
  coc_count=0;
  count=0;
  Bool failed=TRUE;
"""
stmt = segment(
    r,
    "sm_prs_exp:",
    "\t  if (cc->token!=',') goto sm_done;\n\t} else\n\t  goto sm_done;",
)
stmt = stmt.replace("if (cmp_flags&CMPF_PRS_SEMICOLON)", "")
stmt = stmt.replace("PrsExpression(cc,NULL,TRUE)", "PrsExpression(cc,&ps,0)")
stmt = (
    stmt.replace("throw('Compiler');", "goto sm_done;")
    .replace("else if (cc->token!=',')", "else")
    .replace("LexExcept(cc,\"Missing ';' at\");", "goto sm_done;")
)
out += stmt + """
  failed=cc->token!=LX_TK_EOF;
sm_done:
  cc->token=0;
  return failed;
}
"""
save("expression", out)
exec(Path("lexpasses.py").read_text())
