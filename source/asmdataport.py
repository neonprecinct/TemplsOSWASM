"""Retain data declarations and typed Wasm instruction bytes from the V5.03 block parser.

There is no machine instruction table. Numeric operands compile through
IsLexExpression2Bin to a Wasm function, just like other HolyC expressions.
"""

import re
import dataimports
import datarefs

DATA = {"PrsAsmInst", "PrsAsmImm", "PrsAsmArg", "AsmMakeArgMask", "AsmStoreNum", "PrsAsmDefine", "PrsBinFile", "PrsAsmBlk"}


def adapt(f, s):
    if f.path == "Compiler/AsmLib.HC" and f.name.startswith("AOTStoreCode"):
        # &aotc->bin is the address of one link. It is not the address of
        # a full 64 KiB CAOTBinBlk. Walk the same links by their declared
        # type so a checked guest member access also works on the root.
        s, n = re.subn(
            r"tmpbin=&aotc->bin;\s*while \(i--\) \{[\s\S]*?tmpbin=tmpbin->next;\s*\}",
            """CAOTBinBlk **slot=&aotc->bin;
      while (i--) {
        if (!*slot) *slot=CAlloc(sizeof(CAOTBinBlk));
        if (!*slot) throw('Mem');
        tmpbin=*slot;
        slot=&tmpbin->next;
      }""", s)
        assert n == 1, f.name
        return s
    if f.path == "Compiler/AsmLib.HC" and f.name == "AsmLexExpression":
        # Never advance to the next line when an operand was omitted.
        return s.replace("LexSkipEol(cc);", 'LexExcept(cc,"Expected a value at ");')
    if f.path != "Compiler/Asm.HC" or f.name not in DATA:
        return s
    if f.name == "PrsAsmInst":
        import wasmoperand
        return wasmoperand.instruction(s)
    if f.name == "PrsAsmArg":
        # Use the original direct operand path. The data parser has no
        # instruction vocabulary or register names. Retain the integer
        # width keywords by reading their cases directly from V5.03.
        widths = re.findall(r"case AKW_I(\d+):\s*case AKW_U\1:\s*arg->size=(\d+);",s)
        assert widths == [("8","1"),("16","2"),("32","4"),("64","8")]
        init = s[s.index("  MemSet(arg,"):s.index("  while (TRUE)")]
        read = s[s.index("PrsAsmImm(cc,arg);"):s.index("if (arg->size<=1")].strip()
        prefixes = "".join(
            '    if (!StrCmp(cc->cur_str,"I'+bits+'") || !StrCmp(cc->cur_str,"U'+bits+'")) arg->size='+width+';\n'
            for bits,width in widths
        )
        return """{
  if(!cc || !arg || rel || arg->num.machine_code ||
     arg->num.local_asm_undef_hash || arg->num.glbl_asm_undef_hash)
    throw('DataArg');
""" + init + """  if(cc->token==TK_IDENT){
""" + prefixes + """    if(arg->size)Lex(cc);
  }
  if(cc->token=='[')LexExcept(cc,"Direct value expected at ");
  """ + read + """
  if(cc->token=='[')LexExcept(cc,"Unexpected indirect operand at ");
}"""
    if f.name == "AsmMakeArgMask":
        # Keep only the original signed/unsigned value tests. No relative
        # branches, register classes, or indirect addresses are accepted.
        # A pending reference has no numeric width until it resolves.
        bounds = s[s.index("if (arg->num.i<0)"):s.index("  } else {\n    res&=  0x3F00FFF000;")]
        sizes = s[s.index("  res=cmp.size_arg_mask"):s.index("  if (aotc->seg_size==64)")]
        return """{
  I64 res;
  if(!cc || !arg || arg->indirect || arg->just_seg || !arg->imm_or_off_present ||
     arg->seg!=REG_NONE || arg->reg1!=REG_NONE || arg->reg2!=REG_NONE ||
     arg->scale!=1 || arg->num.machine_code || arg->num.local_asm_undef_hash ||
     arg->num.glbl_asm_undef_hash)return 0;
  if(arg->size && arg->size!=1 && arg->size!=2 && arg->size!=4 && arg->size!=8)
    return 0;
""" + sizes + "  " + bounds + """  return res&0xFF0;
}"""
    if f.name == "PrsAsmImm":
        # The expression module belongs to this immediate until its
        # single Call. Labels transfer a data reference instead.
        return (s.replace("  if (arg->imm_or_off_present)", """  if(!cc || !arg)throw('DataImm');
  if (arg->imm_or_off_present)""")
            .replace("  arg->imm_or_off_present=TRUE;", """  if(arg->num.machine_code || arg->num.local_asm_undef_hash ||
     arg->num.glbl_asm_undef_hash || cc->asm_undef_hash)throw('DataImm');
  arg->num.i=0;
  arg->imm_or_off_present=TRUE;""")
            .replace("  if (!IsLexExpression2Bin(cc,&arg->num.machine_code))",
                     datarefs.IMMEDIATE+"  if(!reference && !IsLexExpression2Bin(cc,&arg->num.machine_code))")
            .replace("LexSkipEol(cc);", 'LexExcept(cc,"Expected a value at ");')
            .replace('    if (cc->abs_cnts.externs)\n      LexExcept(cc,"Extern Not Allowed at ");',
                     """    if (cc->abs_cnts.externs){
      Free(arg->num.machine_code);
      arg->num.machine_code=NULL;
      LexExcept(cc,"Extern Not Allowed at ");
    }""")
            # Evaluate from a local so a guest function cannot change
            # which allocation we free. Unhandled catches rethrow.
            .replace("      arg->num.i=Call(arg->num.machine_code);", """      U8 *compiled=arg->num.machine_code;
      arg->num.machine_code=NULL;
      try {arg->num.i=Call(compiled);} catch {Free(compiled);}""")
            .replace("      Free(arg->num.machine_code);\n      arg->num.machine_code=NULL;\n    }",
                     "      Free(compiled);\n    }"))
    if f.name == "AsmStoreNum":
        # Retain immediate values and inert label offsets. Branches and
        # machine-code expressions never enter the data parser.
        stores = re.findall(r"AOTStoreCodeU\d+\(cc,num2->num\.i[^;]*;", s)
        assert len(stores) == 5
        loop = s[s.index("  for (i=0;i<cnt;i++)") : s.index("      if (U8_avail")]
        loop=datarefs.store_loop(loop)
        assert all(line in loop for line in stores)
        return s[: s.index("  CAOTAbsAddr")] + """
  if (!aotc || !aotc->bin || !num2 || !num2->imm_flag || U8_avail ||
      ((num2->num.local_asm_undef_hash || num2->num.glbl_asm_undef_hash) &&
       (cnt!=1 || num2->num.machine_code || !(cc->flags&CCF_ASM_EXPRESSIONS))) ||
      (num2->U8_cnt!=1 && num2->U8_cnt!=2 && num2->U8_cnt!=4 && num2->U8_cnt!=8) ||
      aotc->rip<0 || aotc->rip>262144 || cnt<0 ||
      cnt>(262144-aotc->rip)/num2->U8_cnt) return FALSE;
""" + loop + "    }\n  }\n  return TRUE;\n}"
    if f.name == "PrsAsmDefine":
        # Use the same Wasm expression compiler for both arguments.
        a = s.index("      cc->abs_cnts=0;")
        b = s.index("	  is_dup=TRUE;")
        s = s[:a] + """      i=AsmLexExpression(cc);
      if (cc->token==TK_IDENT) {
        if (!StrCmp(cc->cur_str,"DUP")) {
""" + s[b:]
        s = s.replace(
            "      i=cc->cur_str_len-1;",
            """      i=cc->cur_str_len-1;
      if(i<0 || i>262144-cc->aotc->rip)throw('BinSize');""",
        )
        s = s.replace("  Bool is_dup;", "  CAsmArg operand;\n  Bool is_dup;")
        s = s.replace("      i=AsmLexExpression(cc);", dataimports.SLOT.replace(
            "      }else i=AsmLexExpression(cc);",datarefs.OPERAND))
        return re.sub(r"(AsmStoreNum\([^;]+\));", r"if(!\1)throw('BinSize');", s)
    if f.name == "PrsBinFile":
        return s.replace(
            "  Free(st);",
            """  Free(st);
  if(!buf)LexExcept(cc,"Missing binary file at ");
  if(size<0 || size>262144-cc->aotc->rip){Free(buf);throw('BinSize');}""",
        ).replace("  if (Lex(cc)!=';')", "  Free(buf);\n  if (Lex(cc)!=';')")
    cases = s[s.index("	  case AKW_DU8:") : s.index("	  case AKW_LIST:")]
    keywords = re.findall(r"case AKW_(\w+):", cases)
    assert keywords == ["DU8", "DU16", "DU32", "DU64", "BINFILE"]
    lookup = "".join(
        '      if(!StrCmp(cc->cur_str,"' + key + '"))i=AKW_' + key + ";\n"
        for key in keywords + ["IMPORT"]
    )
    return (
        """{
  CAOTCtrl *aotc=cc->aotc;
  I64 i;
  if (!aotc || !aotc->bin || (cmp_flags && cmp_flags!=CMPF_ASM_BLK))throw('DataBlk');
"""
        + datarefs.OPEN
        + s[
            s.index("  if (!(cmp_flags&CMPF_ONE_ASM_INS))") : s.index(
                "    if (cc->token==TK_IDENT && cc->hash_entry)"
            )
        ].replace("if (!(cmp_flags&CMPF_ONE_ASM_INS))", "if (!cmp_flags)")
        + """
    if (cc->token==TK_IDENT) {
      i=-1;
"""
        + lookup
        + datarefs.DEFINE
        # V5.03 has no continue keyword. A label already consumed its
        # colon. Only directives consume another token and dispatch.
        + """      else {
        Lex(cc);
        switch(i) {
"""
        + dataimports.DECLARE.replace("        aotc->last_label=", """        if(HashSingleTableFind(cc->cur_str,cc->htc.glbl_hash_table,HTT_EXPORT_SYS_SYM) ||
           HashSingleTableFind(cc->cur_str,cc->htc.local_hash_table,HTT_EXPORT_SYS_SYM))
          LexExcept(cc,"Label already used at ");
        aotc->last_label=""")
        + cases
        + """        }
      }
    } else if(cc->token==';')Lex(cc);
    else LexExcept(cc,"Expected data directive at ");
  }
  if(cc->token!='}')LexExcept(cc,"Expected '}' at ");
"""
        + datarefs.CLOSE
        + "  aotc->lst=FALSE;\n}"
    )


def data_join(s):
    # One exported byte table per block. PrsAsmBlk consumes the directives
    # following the label. Only publish the hash after the final brace.
    copy = s[
        s.index("      res->aot_U8s=aotc->num_bin_U8s;") : s.index(
            "    LinkedLstDel(aotc->bin);",
            s.index("      res->aot_U8s=aotc->num_bin_U8s;"),
        )
    ]
    copy = copy.rstrip().removesuffix("}").rstrip() + "\n"
    return (
        r"""
  if(cmp_flags==CMPF_ASM_BLK) {
    if (cc->htc.fun || cc->aot_depth || cc->aot || cc->aotc ||
        cc->flags&CCF_AOT_COMPILE) LexExcept(cc,"Top level data only at ");
    CAOT *data=CAlloc(sizeof(CAOT));
    CAOTCtrl *ctrl=CAlloc(sizeof(CAOTCtrl));
    CAOTImportExport *entry=CAlloc(sizeof(CAOTImportExport));
    CAOTBinBlk *block;
    if(!ctrl || !data || !entry){
      Free(ctrl);Free(data);Free(entry);throw('Mem');
    }
    QueInit(data);
    QueInit(&data->next_ie);
    cc->aot=data;
    cc->aotc=ctrl;
    Bool good=FALSE;
    try {
      ctrl->bin=CAlloc(sizeof(CAOTBinBlk));
      if(!ctrl->bin)throw('Mem');
      if(Lex(cc)!='{' || Lex(cc)!=TK_IDENT)LexExcept(cc,"Expected table label at ");
      if(HashFind(cc->cur_str,Fs->hash_table,HTG_ALL-HTT_IMPORT_SYS_SYM))
        LexExcept(cc,"Redefinition at ");
      entry->str=StrNew(cc->cur_str);
      if(!entry->str)throw('Mem');
      entry->type=IET_REL64_EXPORT;
      if(Lex(cc)!=TK_DBL_COLON)LexExcept(cc,"Expected double colon at ");
      Lex(cc);
      QueIns(entry,&data->next_ie);
      PrsAsmBlk(cc,CMPF_ASM_BLK);
"""
        + dataimports.RECORD
        + r"""
      if(!ctrl->num_bin_U8s)LexExcept(cc,"Empty table at ");
      data->buf=MAlloc(ctrl->num_bin_U8s);
      if(!data->buf)throw('Mem');
"""
        + copy.replace("res->", "data->")
        .replace("tmpbin", "block")
        .replace("aotc->", "ctrl->")
        + r"""
      good=TRUE;
    } catch {
      Fs->catch_except=TRUE;
      if (!cc->error_cnt)cc->error_cnt=1;
    }
    Free(ctrl->last_label);
    LinkedLstDel(ctrl->bin);
    cc->aotc=NULL;
    cc->aot=NULL;
    Free(ctrl);
    if(!good){
      Free(entry->src_link);Free(entry->str);Free(entry);Free(data->buf);Free(data);
      return NULL;
    }
    return data;
  }
"""
    )


def fixup(s):
    # Keep the ISO data export branch. Import records describe only DU64 slots.
    header = s[: s.index("  tmpa=tmpaot->abss;")]
    export = s[s.index("  tmpie=tmpaot->next_ie;") : s.index("	SysSymImportsResolve(")]
    export = export.replace("tmpex->src_link=tmpie->src_link;", "ptr=tmpie->src_link;")
    export += """        SysSymImportsResolve(tmpex->str,0);
        if(ptr){
          U8 *ref=ptr;
          LoadOneImport(&ptr,tmpaot->buf,LDF_SILENT);
          Free(ref);
        }
"""
    close = s[s.index("    Free(tmpie->src_link);") : s.index("  if (!cc->aot_depth")]
    return (
        header
        + """  if(!tmpaot->buf || tmpaot->rip || tmpaot->abss ||
     tmpaot->aot_U8s<1 || tmpaot->aot_U8s>262144 ||
     MSize(tmpaot->buf)<tmpaot->aot_U8s)throw('DataBlk');
  tmpie=tmpaot->next_ie;
  if(!tmpie || tmpie==&tmpaot->next_ie || tmpie->next!=&tmpaot->next_ie ||
     !tmpie->str || tmpie->type!=IET_REL64_EXPORT || tmpie->rip)
    throw('DataSym');
"""
        + export.replace(
            "tmpex->str=str;",
            """if(!tmpex)throw('Mem');
        tmpex->str=str;""",
        )
        + "        break;\n    }\n"
        + close
        + s[s.index("  QueRem(tmpaot);") :]
    )


def declaration(s):
    call = s[
        s.index(
            "if (tmpaot=CmpJoin(cc,CMPF_ASM_BLK))", s.index("case KW_ASM:")
        ) : s.index("		  start:")
    ]
    call = call[call.rindex("if (tmpaot=CmpJoin(cc,CMPF_ASM_BLK))") :].split(
        "Lex(cc);"
    )[0]
    return (
        """case KW_ASM:
                    if(cc->htc.fun || cc->aot_depth || cc->flags&CCF_AOT_COMPILE)
                      LexExcept(cc,"Only top-level data blocks at ");
                    """
        + call
        + """
                    else LexExcept(cc,"Invalid data block at ");
                    Lex(cc);
                    fsp_flags=FSF_ASM;
                    break;
                  """
    )
