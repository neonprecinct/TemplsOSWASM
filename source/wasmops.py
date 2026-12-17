"""Specialize V5.03's opcode table and binary search for the Wasm emitter.

Every opcode currently produced by our instruction lister has a single
byte key. Branch depths, block types and immediates are separate operands.
No CPU modes, prefix bytes or machine register interpretations are needed.
"""

import wasmoperand


def adapt(f, s):
    if f.path=="Compiler/AsmInit.HC" and f.name=="AsmPrsInsFlags":
        return wasmoperand.flags(s)
    if f.path == "Compiler/AsmInit.HC" and f.name == "AsmHashLoad":
        # Replace the lexer over the PC OpCodes file with a walk of the
        # Wasm backend's metadata. Preserve CInst and CHashOpcode ownership.
        return (
            "{\n  I64 i; CCmpCtrl *cc; U8 *name; CHashOpcode *tmpo_max; CInst *tmpins;\n"
            "  if (cmp.asm_hash) return;\n"
            + s[s.index("  cmp.size_arg_mask[0]"):s.index("  size_max=")]
            + '  cc=CmpCtrlNew("'+wasmoperand.OPERANDS+'",CCF_DONT_FREE_BUF);\n  Lex(cc);\n'
            + "  for (i=0;i<256;i++) {\n    if (name=PortWasmName(i)) {\n"
            "      tmpo_max=CAlloc(sizeof(CHashOpcode));\n"
            + s[s.index("\ttmpo_max->type="):s.index("\tcc->cur_str=0;",s.index("\ttmpo_max->type="))]
              .replace("cc->cur_str;", "name;")
            + s[s.index("\t  tmpins=&tmpo_max"):s.index("\t  tmpins->slash_val=")]
            + "      tmpins->opcode[tmpins->opcode_cnt++]=i;\n"
            + """      if(cc->token==TK_I64 && cc->cur_i64==i){
        Lex(cc);
        AsmPrsInsFlags(cc,tmpins);
        if(cc->token!=';')throw('WasmFlag');
        Lex(cc);
      }
"""
            + s[s.index("\tHashAdd(tmpo,cmp.asm_hash);"):s.index("\t//Parse aliases.")]
              .replace("tmpo,", "tmpo_max,")
            + "    }\n  }\n  CmpCtrlDel(cc);\n}"
        )
    if f.path != "Compiler/UAsm.HC":
        return s
    if f.name == "InstEntriesCompare":
        return (
            s[:s.index("  if (tmpins1->flags")]
            + s[s.index("  while (TRUE)"):s.index("      if (tmpins1->flags")]
            + "      return 0;\n    }\n  }\n}"
        )
    if f.name == "InstEntryFind":
        # The original lower-bound search can terminate on a neighbour
        # when an opcode is absent. Check the key before returning it.
        return (
            s[:s.index("  i=0;")]
            + "  if(!rip || seg_size!=64 || !uasm.table_64_entries)return NULL;\n"
            "  i=0;\n  table=uasm.table_64;\n  j=uasm.table_64_entries-1;\n"
            + s[s.index("  while (TRUE)"):s.index("    m=0;")]
            + "    m=*rip-tmpins->opcode[0];\n"
            + s[s.index("    if (m>0)"):s.index("  return table[k];")]
            + "  if (table[k]->opcode[0]!=*rip) return NULL;\n  return table[k];\n}"
        )
    if f.name != "UAsmHashLoad":
        return s
    before = s[:s.index("  uasm.ins64_arg_mask=")]
    first = s[s.index("  for (i=0;"):s.index("  j1=j2")]
    second = s[s.index("  uasm.table_64   ="):s.index("  QSortI64(uasm.table_16")]
    return (
        before + "  if(uasm.table_64 || !cmp.asm_hash)return;\n"
        + first.replace("\t  uasm.table_16_32_entries++;\n", "")
        + "  j2=0;\n"
        + second.replace("\t  uasm.table_16_32[j1++]=tmpins;\n","")
        + s[s.index("  QSortI64(uasm.table_64"):]
    ).replace("\t  if (!(tmpins->flags&IEF_NOT_IN_64_BIT))\n","").replace(
        " && !(tmph->oc_flags&OCF_ALIAS)", ""
    )
