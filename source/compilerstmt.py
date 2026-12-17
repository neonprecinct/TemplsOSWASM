"""Link the V5.03 command loop and code controller to the Wasm emitter."""


def invalid_class_diagnostic(s):
    # Neither invalid-class diagnostic can park a synchronous Wasm
    # compiler forever. Keep the messages and unwind to its handler.
    stuck = "    while (TRUE)\n//TODO:\n      Yield;"
    assert s.count(stuck)==2
    return s.replace(stuck, "    throw('ICClass');\n\n")


def adapt(f, s):
    import datarefs
    if f.path==datarefs.FILE and f.name in datarefs.ROUTINES:
        return datarefs.adapt(f,s)
    if f.path in ("Compiler/Asm.HC","Compiler/AsmLib.HC"):
        import asmdataport
        s=asmdataport.adapt(f,s)
        if f.path=="Compiler/Asm.HC" and f.name=="PrsAsmBlk":
            import wasmoperand
            s=wasmoperand.block(s)
    import wasmops
    s=wasmops.adapt(f,s)
    if f.path=="Compiler/CInit.HC" and f.name=="CmpLoadDefines":
        # Keep V5.03's language type names and IC operand modes. The
        # remaining lists describe physical registers and assembler fields.
        return s[:s.index('  DefineLstLoad("ST_U8_REGS"')]+"}"
    if f.path=="Compiler/PrsStmt.HC" and f.name=="PrsStmt":
        # One LexStmt2Bin call can consume several declarations and the
        # next expression before it returns. Snapshot each top-level
        # source position while its file is still on the include stack.
        # Lex checks for double-character operators after '}'. A newline
        # in putback already advanced the physical line cursor. Keep the
        # next declaration outside this function's CDbgInfo interval.
        last = "cc->max_line=cc->lex_include_stk->line_num;"
        assert last in s
        s = s.replace(last, r"""cc->max_line=cc->lex_include_stk->line_num-
            (cc->aot_depth && cc->token=='}' &&
             cc->flags&CCF_USE_LAST_U16 && cc->last_U16=='\n');""",1)
        anchor = "      if (cc->token=='{') {"
        assert anchor in s
        s = s.replace(anchor, """      if (cc->aot_depth && !cc->htc.fun && !(cc->flags&CCF_EXE_BLK)
          && cc->coc.coc_head.next==&cc->coc.coc_head)
        PortWasmJoin(cc,2);
""" + anchor, 1)
    if f.path=="Compiler/AsmLib.HC" and f.name=="AsmLineLst":
        # The packed compiler controller publishes plain-text buffers.
        # LexPutLine follows the same raw path in the generated parser.
        a = s.index("      if (tmpf->flags& LFSF_DOC)")
        b = s.index("      } else {",a)
        s = s[:a] + "      {" + s[b+len("      } else {"):]
        s = s.replace("CDocEntry *doc_e", "U8 *doc_e").replace("*doc_e2(U8 *)", "*doc_e2")
        return s.replace('"%h*c%08X\x1f",24-aotc->lst_col,CH_SPACE,', '"%08X ",')

    if f.path=="Compiler/BackLib.HC" and f.name.startswith("ICU"):
        width=int(f.name[3:])//8
        if width in (2,4,8):
            # Lower the typed lvalue on the dereference to an explicit
            # typed pointer. Wasm permits these unaligned stores.
            ty=f.name[2:]
            s=s.replace(f"*(&tmpi->ic_body[tmpi->ic_cnt])({ty})=",
                        f"{ty} *dest=&tmpi->ic_body[tmpi->ic_cnt];\n  *dest=")
        # The stock 24-bit writer overwrites a fourth byte. Keep that
        # byte intact, including at the end of the V5.03 IC buffer.
        if width==3:
            s="""{
  tmpi->ic_body[tmpi->ic_cnt++]=d;
  tmpi->ic_body[tmpi->ic_cnt++]=d>>8;
  tmpi->ic_body[tmpi->ic_cnt++]=d>>16;
}"""
        return s.replace("{","{\n  if (tmpi->ic_cnt<0 || tmpi->ic_cnt>IC_BODY_SIZE-"+str(width)+")throw('ICSize');",1)
    if f.path=="Compiler/AsmLib.HC" and f.name.startswith("AOTStoreCode"):
        # Preserve block growth and byte counts while checking positions
        # against the maximum standalone Wasm image size.
        offset="rip" if f.name.endswith("At") else "aotc->rip"
        count="argc" if f.name.endswith("At") else str(int(f.name[13:])//8)
        guard=f"\n  if ({offset}<0 || {offset}>262144-{count})throw('BinSize');"
        return s.replace("aotc=cc->aotc;", "aotc=cc->aotc;"+guard,1)

    if f.path=="Compiler/CMisc.HC" and f.name in ("StreamPrint","StreamDir"):
        # Without a current controller the list head is a task field, not
        # a CCmpCtrl. Never read or write stream pointers on that sentinel.
        i=s.index("{")+1
        s=s[:i]+"""
  if (Fs->last_cc==&Fs->next_cc) {
    PrintErr("No exe{} blk\\n");
    return;
  }
""" + s[i:]

    if f.path == "Compiler/PrsStmt.HC" and f.name == "PrsStreamBlk":
        # An outer Wasm lexer owns the source cursor. In that case the
        # matching braces have already been read. Preserve the ISO stream
        # queue, flags, controller state and cleanup in both entry paths.
        s = s.replace("  if (cc->token=='{')", """  Bool split=PortStream(cc,NULL);
  if (!split) {
  if (cc->token=='{')""")
        s = s.replace("    ExeCmdLine(cc);", "    ExeCmdLine(cc);\n  }")
        s = s.replace("  if (*tmpe->body)", """  if (split) {
    PortStream(cc,tmpe->body);
    Free(tmpe->body);
  } else if (*tmpe->body)""")
        s = s.replace("  Lex(cc); //Skip", "  if (!split) Lex(cc); //Skip")

    if f.path == "Kernel/KTask.HC" and f.name == "ExeCmdLine":
        # Keep the ISO command loop in control after a failed guest load.
        # The Wasm constants own all literal bytes once compilation ends.
        s = s.replace("res=Call(machine_code);", "res=PortStmtCall(cc,machine_code);")
        s = s.replace("if (!(cc->flags&CCF_HAS_MISC_DATA))", "if (machine_code)")

    if f.path == "Compiler/CMain.HC" and f.name == "CmpFixUpJITAsm":
        import asmdataport
        return asmdataport.fixup(s)
    if f.path == "Compiler/CMain.HC" and f.name == "CmpJoin":
        import asmdataport
        data_join=asmdataport.data_join(s)
        # Preserve the V5.03 lex/parse loop and its isolated symbol table.
        # Wasm function indices replace native addresses. No assembler
        # hash or binary relocation list is needed for direct calls.
        s = s.replace("  I64 i,j,l;", """  I64 i,j,l,old_flags=cc->flags;
  if (cmp_flags&~(CMPF_LEX_FIRST|CMPF_PRS_SEMICOLON) || cc->aot_depth) {
    cc->error_cnt++;
    return NULL;
  }""")
        a = s.index("  aotc->bin=CAlloc")
        b = s.index("  MemCpy(htc",a)
        s = s[:a] + """  aotc->org=INVALID_PTR;
  CIntermediateCode *header=NULL;
  if (!PortWasmJoin(cc,0,map_name!=NULL)) {
    cc->error_cnt++;
    cc->aot=parent;
    cc->aotc=old_aot;
    cc->aot_depth--;
    Free(aotc); Free(htc); Free(res);
    return NULL;
  }
""" + s[b:]
        a = s.index("  if (cc->flags&CCF_AOT_COMPILE)")
        b = s.index("  cc->htc.hash_table_lst",a)
        s = s[:a] + """  cc->htc.define_hash_table=cc->htc.glbl_hash_table;
  cc->flags&=~CCF_AOT_COMPILE;
""" + s[b:]
        a = s.index("    if (!(cmp_flags&CMPF_ONE_ASM_INS))")
        b = s.index("      while (cc->token!=TK_EOF)",a)
        s = s[:a] + """    cmp_flags=CMPF_PRS_SEMICOLON;
""" + s[b:]
        a = s.index("	if (cmp_flags&CMPF_ASM_BLK)")
        b = s.index("  } catch",a)
        s = s[:a] + """        if(cc->error_cnt)break;
      }
    // Wasm preamble, type section and the h.svc import. The writer
    // accepts a single seven-i64 calling convention for this module.
    aotc->bin=CAlloc(sizeof(CAOTBinBlk));
    header=CAlloc(sizeof(CIntermediateCode));
    if (!header || !aotc->bin)throw('Mem');
    AOTStoreCodeU32(cc,0x6D736100);
    AOTStoreCodeU32(cc,1);
    ICU16(header,1);
    ICU24(header,0x076001);
    for (i=0;i<7;i++) ICU8(header,126);
    ICU16(header,0x7E01);
    for (i=0;i<header->ic_cnt;i++) AOTStoreCodeU8(cc,header->ic_body[i]);
    AOTStoreCodeU8At(cc,9,header->ic_cnt-2);
    AOTStoreCodeU8(cc,2);
    AOTStoreCodeU8(cc,9);
    AOTStoreCodeU64(cc,0x0063767303680101);
    AOTStoreCodeU8(cc,0);
    if (!(res->buf=PortWasmJoin(cc,1,aotc->bin->body,aotc->num_bin_U8s))) okay=FALSE;
""" + s[b:]
        a = s.index("  if (!okay)")
        b = s.index("  cc->aot=parent;",a)
        s = s[:a] + """  Free(header);
  Free(aotc->bin);
  cc->flags=old_flags;
  if (!okay) {
    PortWasmJoin(cc,-1);
    if (cc->error_cnt<1) cc->error_cnt=1;
    QueDel(&res->next_ie);
    Free(res);
    res=NULL;
  } else {
    if (Bt(&cc->opts,OPTf_TRACE)) {
      U8 *line[2],*save=cc->lex_include_stk->line_start;
      aotc->lst=TRUE;
      aotc->lst_last_lfn=cc->lex_include_stk;
      while (aotc->rip=PortWasmJoin(cc,3,line)) {
        aotc->lst_last_rip=aotc->rip;
        aotc->lst_last_line=line[0];
        cc->lex_include_stk->line_start=line[1];
        AsmLineLst(cc);
      }
      cc->lex_include_stk->line_start=save;
      aotc->lst=FALSE;
    }
    if (map_name)
      MapFileWrite(cc->htc.glbl_hash_table,map_name,mapfile_drv_let);
    PortWasmJoin(cc,4);
    res->aot_U8s=MSize(res->buf);
    res->org=aotc->org;
  }
  HashTableDel(cc->htc.local_hash_table);
  HashTableDel(cc->htc.glbl_hash_table);
""" + s[b:]
        s=s.replace("  if (cmp_flags&~",data_join+"  if (cmp_flags&~",1)
    if f.path == "Compiler/CMain.HC" and f.name == "CmpBuf":
        # Select the project-sized include arena before CmpCtrlNew creates
        # and publishes the controller's stable source pointers.
        s = s.replace("CmpCtrlNew(buf,CCF_DONT_FREE_BUF)",
                      "CmpCtrlNew(buf,CCF_DONT_FREE_BUF|CCF_AOT_COMPILE)")
        s = s.replace("  cc->flags|=", """  if(!cc) {
    if(error_cnt)*error_cnt=1;
    return NULL;
  }
  cc->flags|=""")
        s = s.replace("  if (res)\n    CmpCtrlDel(cc);","  CmpCtrlDel(cc);")
    if f.path == "Compiler/CMain.HC" and f.name == "Cmp":
        # The output is one Wasm module. Keep the ISO filename rules,
        # optional map, diagnostics, FileWrite and ownership of CAOT.
        a = s.index("  U8 *ptr")
        b = s.index("  fbuf=ExtDft",a)
        s = s[:a] + """  U8 *fbuf=NULL,*fbuf2=NULL,*fbuf3=NULL;
  CAOT *tmpaot;
  I64 size=0,error_cnt=0,warning_cnt=0,aot_U8s=0;
""" + s[b:]
        a = s.index("    ptr=patch_table;")
        b = s.index("    Free(fbuf2);",a)
        s = s[:a] + """    size=aot_U8s;
""" + s[b:]
        s = s.replace('"BIN.Z"', '"WASM"')
        s = s.replace("    FileWrite(fbuf2,bfh,size);\n    Free(bfh);", """    if (!FileWrite(fbuf2,tmpaot->buf,size) || !PortProject(0,tmpaot->buf,size)) error_cnt++;
    QueDel(&tmpaot->next_ie);""")
        s = s.replace("  Free(patch_table);","")
    if f.path == "Compiler/PrsExp.HC" and f.name == "LexExpression2Bin":
        # Return the expression bits through the Wasm statement ABI.
        # IC_RETURN_VAL in procedure bodies still targets the declared result.
        s = s.replace("ICAdd(cc,IC_RETURN_VAL,0,0);", "ICAdd(cc,IC_RETURN_VAL2,0,0);")
        # As in LexStmt2Bin, release IC after the Wasm backend copies it.
        s = s.replace("  COCPop(cc);", "  COCDel(cc,&cc->coc);\n  COCPop(cc);")
    if f.path == "Compiler/CMain.HC" and f.name == "LexStmt2Bin":
        # AOT images are built by the offline linker. At the prompt we
        # compile a single statement, preserving the original COC lifecycle.
        a = s.index("  if (!PrsStmt")
        b = s.index("    if (cc->coc.coc_head.next")
        end = s.index("      if (res=COCCompile")
        tail = s.index("  if (cc->aot_depth==2) {")
        s = (
            s[:a]
            + """  res=PortParseStmt(cc,_type,cmp_flags);
  if (!res) {
    if (PrsStmt(cc,,,cmp_flags)) {
      COCDel(cc,&cc->coc);
      return INVALID_PTR;
    }
"""
            + s[b:end]
            + """      res=COCCompile(cc,&size,NULL,_type);
      COCDel(cc,&cc->coc);
      if(!res){cc->error_cnt++;cc->token=0;res=INVALID_PTR;}
    } else res=INVALID_PTR;
  }
"""
            + s[tail:]
        )
    if f.path == "Compiler/CExcept.HC" and f.name == "ICClassPut":
        s = invalid_class_diagnostic(s)
    if f.path == "Compiler/OptPass6.HC" and f.name == "OptPass6Lag":
        # A guest may invoke the lag helper before OptPass012 has supplied
        # a CPrsStk. Each call consumes two entries and PrsPush pre-increments
        # the cursor, so the last usable index in stk[255] is 254.
        a = s.index("  I64 stk_ptr=")
        b = s.index("  code=tmpi->ic_code;")
        s = s[:a] + """  I64 stk_ptr,code,clobbered_stk_tmp_mask,clobbered_reg_mask;
  CHashFun *tmpf;
  if (!cc || !tmpi || !_stk_ptr || !_clobbered_reg_mask) throw('ICStack');
  stk_ptr=*_stk_ptr;
  clobbered_reg_mask=*_clobbered_reg_mask;
""" + s[b:]
        anchor = "  if (code==IC_CALL_START) {"
        assert s.count(anchor)==1
        s = s.replace(anchor, """  if (code==IC_CALL_START) {
    if (!ps || ps->ptr<0 || ps->ptr>252) throw('ICStack');
  } else if (code==IC_CALL_END || code==IC_CALL_END2) {
    if (!ps || ps->ptr<2 || ps->ptr>254) throw('ICStack');
  }
""" + anchor)
    if f.path == "Compiler/OptPass6.HC" and f.name == "OptPass6":
        # Stock queues end with a return/leave that drains the one-entry
        # look-behind. A packed expression group ends on its last producer.
        # Flush that final entry without synthesizing a marker instruction.
        s = s.replace("  CPrsStk *ps=cc->ps;", """  CPrsStk *ps;
  if (!cc || !(ps=cc->ps)) throw('ICStack');""")
        marker = "  if (ps->ptr>2)"
        assert s.count(marker)==1
        s = s.replace(marker, """  if (PortWasmGroup(cc,0) && old_tmpil2!=tmpil1 && tmpil1->ic_code>IC_NOP2)
    OptPass6Lag(cc,ps,tmpil1,&stk_ptr,reg_stk_size,&clobbered_reg_mask);
""" + marker)
    if f.path == "Compiler/PrsLib.HC" and f.name == "COCCompile":
        # A packed group has already been assigned Wasm local numbers.
        # Run the real late-pass schedule only for queues owned by the
        # module builder. The parser's normal COCCompile still builds
        # a complete module, including its functions, branches and data.
        schedule = s[s.index("  COCHeaderPut(cc,6,TRUE);"):s.index("  COCHeaderPut(cc,7,TRUE);")]
        schedule += s[s.index("  COCHeaderPut(cc,7,FALSE);"):s.index("  COCDel(cc,&cc->coc);")]
        schedule = schedule.replace("reg_offsets","NULL")
        # This queue emits at most two IC bodies. Keep the exact-size AOT
        # allocation and leave ownership of the records with the caller.
        a = schedule.index("  if (cc->flags&CCF_AOT_COMPILE)")
        b = schedule.index("  COCHeaderPut(cc,10,FALSE);")
        schedule = schedule[:a] + """  if (code_size<=0 || code_size>2*IC_BODY_SIZE) return NULL;
  res=MAlloc(code_size);
  if (!res) return NULL;
""" + schedule[b:]
        for i in range(6,11):
            hdr = f"COCHeaderPut(cc,{i},{'TRUE' if i==6 else 'FALSE'});"
            assert schedule.count(hdr)==(2 if i==9 else 1)
            schedule = schedule.replace(hdr,hdr+f" PortWasmGroup(cc,{i});")
        s = (
            s[: s.index("  CCodeMisc *lb;")]
            + """  I64 code_size,last_code_size;
  if (!cc) return NULL;
  if (cc->pass==6 && PortWasmGroup(cc,0)) {
""" + schedule + """    if (code_size!=last_code_size) {
      Free(res);
      return NULL;
    }
    if (_code_size) *_code_size=code_size;
    return res;
  }
"""
            + s[s.index("  if (_dbg)") : s.index("  COCHeaderPut")]
            + """  res=PortEmitIC(cc,_code_size,_type);
  if (res && cc->htc.fun && !cc->aot_depth) Fs->last_fun=cc->htc.fun;
  return res;
}"""
        )
    if f.path == "Compiler/CMain.HC" and f.name in ("RunFile", "RunFile2"):
        # A file that fails to load, or declares no executable function,
        # must never invoke an unrelated module from a previous command.
        s = s.replace("  ExeFile", "  Fs->last_fun=NULL;\n  ExeFile")
    if f.path == "Compiler/CMain.HC" and f.name in ("ExePutS", "ExePutS2"):
        # CCmpCtrl and LexView are owned by the task. An exception does
        # not invalidate the Wasm-side lexer allocation.
        s = s.replace("  if (Fs->last_cc!=", "  if(!cc)return 0;\n  if (Fs->last_cc!=")
        s = s.replace(
            "  if (okay)\n    CmpCtrlDel(cc); //TODO: can crash", "  CmpCtrlDel(cc);"
        )
    return s
