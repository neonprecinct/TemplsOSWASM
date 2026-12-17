"""Retarget the V5.03 instruction matcher to the same Wasm table as Ui.

Opcode modifiers use NO, INDEX, SLEB, RESULT, VECTOR in that order.
An explicit width belongs to an integer operand. The VECTOR descriptor
is useful for listing br_table but that variable-length operand cannot
be supplied in this single-immediate grammar.
"""

# The declarative input to AsmPrsInsFlags is in opcode order. CInst is
# zero-filled, so the numerous zero-immediate operators need no entry.
OPERANDS = ('2 RESULT;3 RESULT;4 RESULT;12 INDEX 32;13 INDEX 32;14 VECTOR;'
            '16 INDEX 32;32 INDEX 32;33 INDEX 32;34 INDEX 32;35 INDEX 32;'
            '36 INDEX 32;65 SLEB 32;66 SLEB 64;')


def flags(s):
    # Retain the original token loop, modifier handling and Lex ownership.
    # The new target's integer widths replace the PC operand-size prefixes.
    original = s[s.index('  I64 i;'):s.index('      case TK_I64:')]
    start = original.index('"NO')
    end = original.index('"))', start)
    return ("{\n  if(!cc || !tmpins)throw('WasmArg');\n"
        + original[:start] + r'"NO\0INDEX\0SLEB\0RESULT\0VECTOR\0' + original[end:]
        + """      case TK_I64:
        if (cc->cur_i64!=32 && cc->cur_i64!=64)return;
        tmpins->size1=cc->cur_i64;
        break;
""" + s[s.index('      default:'):])


def instruction(s):
    # V5.03 checks argument classes, finds the shortest candidate, then
    # writes to the segmented output. Wasm has a unique encoding for each
    # typed mnemonic. Compute the exact LEB length before touching output.
    top = s[s.index('  CAOTCtrl *aotc='):s.index('  I64 i,j,')]
    match = s[s.index('  best.U8_cnt=255;'):s.index('  if (argcnt>1)')]
    loop = s[s.index('  for (i=0;i<tmpo->inst_entry_cnt;'):s.index('    if (tmpins->arg1==ARGT_REL8')]
    setup = s[s.index('      MemSet(&cur,'):s.index('      ModrM_complete=FALSE;')]
    choose = s[s.index('      cur.U8_cnt=tmpins->opcode_cnt'):s.index('      if (cur.has_ModrM)')]
    best = s[s.index('MemCpy(&best,&cur,'):s.index('    seg=REG_NONE;',s.index('  if (best.U8_cnt<255)'))]
    emit = s[s.index('    for (j=0;j<tmpins->opcode_cnt-1;'):s.index('    if (best.has_ModrM)')]
    return """{
  if(!cc || !tmpo || argcnt<0 || argcnt>1 || tmpo->inst_entry_cnt!=1)return FALSE;
""" + top + """  I64 i,j,om,arg1mask,n=0,q,b,rem;
  CInst *tmpins;
  CAsmIns cur,best;
  U8 encoded[10];
  if(!aotc || !aotc->bin || aotc->rip<0 || aotc->rip>=262144)return FALSE;
""" + match + loop + """    om=tmpins->opcode_modifier;
    if (tmpins->opcode_cnt==1 && arg1mask && om<=3 &&
        ((!om && !argcnt) || (om && argcnt))) {
""" + setup + """      cur.last_opcode_U8=tmpins->opcode[0];
      if(om){
        n=aotc->arg1.num.i;
        if(om==3){
          if(n!=0x40 && n!=0x7F && n!=0x7E && n!=0x7C)return FALSE;
          encoded[cur.imm.U8_cnt++]=n;
        }else{
          if(om==1){
            if(tmpins->size1!=32 || n<0 || n>U32_MAX)return FALSE;
          }else if(tmpins->size1==32){
            if(n<I32_MIN || n>U32_MAX)return FALSE;
            n=n.i32[0];
          }else if(tmpins->size1!=64)return FALSE;
          while(TRUE){
            if(cur.imm.U8_cnt>=10)return FALSE;
            b=n&127;
            q=n>>7;
            if(om==1)rem=q!=0;
            else rem=!((!q && !(b&64)) || (q==-1 && b&64));
            if(rem)b|=128;
            encoded[cur.imm.U8_cnt++]=b;
            if(!rem)break;
            n=q;
          }
        }
      }
""" + choose + """      if(cur.U8_cnt<best.U8_cnt)
        """ + best + """    if(best.U8_cnt>262144-aotc->rip)return FALSE;
""" + emit + """    for(j=0;j<best.imm.U8_cnt;j++)
      AOTStoreCodeU8(cc,encoded[j]);
    return TRUE;
  }
  return FALSE;
}"""


def block(s):
    # Keep data labels and their outstanding-reference budget unchanged
    # across a mnemonic. A malformed operand never reserves output bytes.
    start=s.index('    if (cc->token==TK_IDENT) {')
    return s[:start].replace("  I64 i;","""  I64 i,argcnt,value;
  CHashOpcode *tmpo;
  CAsmArg saved_arg;
  Bool emitted;""",1) + """    if(cc->token==TK_IDENT && !StrCmp(cc->cur_str,"WASM")){
      if(Lex(cc)!=TK_STR || cc->cur_str_len!=StrLen(cc->cur_str)+1)
        LexExcept(cc,"Expected Wasm mnemonic at ");
      tmpo=HashFind(cc->cur_str,cmp.asm_hash,HTT_OPCODE);
      if(!tmpo)LexExcept(cc,"Unknown Wasm mnemonic at ");
      argcnt=0;
      if(Lex(cc)==','){
        Lex(cc);
        value=AsmLexExpression(cc);
        argcnt++;
      }
      if(cc->token!=';')LexExcept(cc,"Expected ';' at ");
      if(argcnt){
        MemCpy(&saved_arg,&aotc->arg1,sizeof(CAsmArg));
        MemSet(&aotc->arg1,0,sizeof(CAsmArg));
        aotc->arg1.num.i=value;
        aotc->arg1.scale=1;
        aotc->arg1.seg=aotc->arg1.reg1=aotc->arg1.reg2=REG_NONE;
        aotc->arg1.imm_or_off_present=TRUE;
      }
      emitted=PrsAsmInst(cc,tmpo,argcnt);
      if(argcnt)MemCpy(&aotc->arg1,&saved_arg,sizeof(CAsmArg));
      if(!emitted)LexExcept(cc,"Invalid Wasm operand at ");
      Lex(cc);
    }else """ + s[start:].lstrip()
