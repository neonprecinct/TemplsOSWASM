"""Select the in-session paths through the V5.03 source parser."""
import re


def adapt(f, s):
    p, n = f.path, f.name
    if p == 'Compiler/CExcept.HC' and n == 'UndefinedExtern':
        s = s.replace(r'PrintErr("Undefined Extern\nat %P\n",Caller);', r'PrintErr("Undefined Extern\n");')
    if p == 'Compiler/OptPass012.HC' and n == 'OptPass012':
        # PrsFunCall runs passes 0 and 1 when inferring argument types.
        # Folding an array stride or member offset into its base pointer
        # here would discard the axis / record span the Wasm emitter checks.
        # A cast of an lvalue also carries the type of its address.
        # Keep it until the emitting pass so a field access through a
        # cast inside a call uses that record, not the declared one.
        for op in ("IC_MUL", "IC_ADD", "IC_HOLYC_TYPECAST"):
            marker = f"case {op}:"
            assert s.count(marker) == 1
            s = s.replace(marker, marker + "\n          if (cc->pass<2 && tmpc && tmpc->ptr_stars_cnt) break;")
        s = s.replace('ICPut(cc,tmpi);', 'PrintErr("Invalid intermediate operation %d",code);')
    if p == 'Compiler/PrsVar.HC':
        # Guest static storage is linear memory. Reject creation of native
        # relocation records, keep the original recursive scalar/array logic.
        if n == 'PrsArrayDims':
            # PrsGlblVarLst and PrsVarInit2 recognize a negative count for
            # a missing outer extent. A literal zero remains zero.
            s = s.replace("if (Lex(cc)==']' && !dim->next)\n\tj=0;",
                          "if (Lex(cc)==']' && !dim->next)\n\tj=-1;")
            s = s.replace("tmpad1->total_cnt*=j;", """
        if (j>0 && (j>0x1000000 || tmpad1->total_cnt>0x1000000/j ||
              tmpad1->total_cnt<-(0x1000000/j)))
          LexExcept(cc,"Array too large at ");
        tmpad1->total_cnt*=j;""")
        if n == 'PrsVarInit2':
            # Only i bytes belong to the allocated string. Explicit array
            # extents can exceed that allocation.
            s = s.replace("MemCpy(*_dst,st,tmpad1->cnt);", """
        if (tmpad1->cnt>i) {
          MemSet(*_dst+i,0,tmpad1->cnt-i);
          MemCpy(*_dst,st,i);
        } else MemCpy(*_dst,st,tmpad1->cnt);""")
        if n == 'PrsVarInit':
            a = s.index('    if (tmpc->ptr_stars_cnt==1')
            b = s.index('      old_flags=cc->flags;', a)
            c = s.index('      if (old_flags&CCF_AOT_COMPILE', b)
            d = s.rindex('LexPopNoRestore(cc);')
            s = s[:a] + '    if (cc->flags&CCF_AOT_COMPILE) LexExcept(cc,"Native object output unavailable at ");\n    {\n' + s[b:c] + '      {\n        ' + s[d:]
            # String-pointer fields are object data relocations. Never
            # serialize the temporary compiler pointer into the image.
            s = s.replace("    {\n      old_flags=cc->flags;", """
    if (cc->aot_depth && cc->token==TK_STR && !tmpad &&
          tmpc->ptr_stars_cnt==1 &&
          ((tmpc-1)->raw_type==RT_I8 || (tmpc-1)->raw_type==RT_U8)) {
      LexPopNoRestore(cc);
      machine_code=LexExtStr(cc);
      i=PortWasmJoin(cc,6,dst,machine_code);
      Free(machine_code);
      if (!i) LexExcept(cc,"Object string limit at ");
      *_dst=dst+8;
      return;
    }
    {
      old_flags=cc->flags;""")
            s = s.replace("MemCpy(dst,&r,tmpc->size);", """
        if (cc->aot_depth && tmpc->ptr_stars_cnt && r)
          LexExcept(cc,"Object pointer constant at ");
        MemCpy(dst,&r,tmpc->size);""")
            s = s.replace("while (tmpm) {", """while (tmpm) {
      if (cc->aot_depth && (tmpm->offset!=dst-*_dst ||
            tmpm->size>tmpc->size-tmpm->offset))
        LexExcept(cc,"Non-sequential object initializer at ");""")
        if n == 'PrsStaticInit':
            s = s[:s.index('  if (cc->flags&CCF_AOT_COMPILE')] + '  if (cc->flags&CCF_AOT_COMPILE) LexExcept(cc,"Native static data unavailable at ");\n' + s[s.index('  PrsVarInit2('):s.rindex('  if (cc->flags&CCF_AOT_COMPILE')] + '}\n'
        if n == 'PrsVarLst':
            # The default belongs to CMemberLst until MemberLstDel. A
            # direct string needs no native data fixups or expression call.
            s = s.replace("if (PrsKeyWord(cc)==KW_LASTCLASS) {", """
            if (cc->aot_depth && cc->token==TK_STR &&
                tmpc2->ptr_stars_cnt==1 &&
                ((tmpc2-1)->raw_type==RT_I8 || (tmpc2-1)->raw_type==RT_U8)) {
              tmpm->dft_val=LexExtStr(cc);
              tmpm->flags|=MLF_STR_DFT_AVAILABLE;
            } else if (PrsKeyWord(cc)==KW_LASTCLASS) {""")
            s = re.sub(r'AOTStoreCode(?:U8At|U64)\([^;]+;', 'LexExcept(cc,"Native object storage unavailable at ");', s)
            # Preserve V5.03's configured fill. Otherwise use the
            # browser's default of clearing freshly allocated storage.
            s = s.replace("MemSet(tmpm->static_data,sys_var_init_val,k);",
                          "MemSet(tmpm->static_data,sys_var_init_val,k); else if (k) MemSet(tmpm->static_data,0,k);")
    if p == 'Compiler/PrsStmt.HC' and n == 'PrsFunJoin':
        # Like the V5.03 AOT branch, leave the old import in the table
        # when a definition with the same spelling is compiled.
        s = s.replace("!Bt(&tmpf->flags,Cf_EXTERN))",
                      "(!Bt(&tmpf->flags,Cf_EXTERN) || cc->aot_depth && tmpf->type&HTF_IMPORT))")
    if p == 'Compiler/PrsStmt.HC' and n == 'PrsFun':
        # Keep PrsFunJoin, the local scope, nested PrsStmt, the real
        # entry/exit and return IC queue. Replace native object emission,
        # import patching and disassembly with the packed Wasm backend.
        a = s.index('  if (cc->flags&CCF_AOT_COMPILE)')
        b = s.index('  LBtr(&cc->htc.fun->flags,Cf_EXTERN);', a)
        s = s[:a] + """  cc->htc.fun->exe_addr=COCCompile(cc,&size,&cc->htc.fun->dbg_info,NULL);
  COCDel(cc,&cc->coc);
  if (!cc->htc.fun->exe_addr) {
    COCPop(cc);
    cc->htc.local_var_lst=cc->htc.fun=cc->fun_lex_file=NULL;
    LexExcept(cc,"Unsupported function operation at ");
  }
""" + s[b:]
    if p == 'Compiler/PrsStmt.HC' and n == 'PrsGlblVarLst':
        # Resolve guest declarations through CLexHashTableContext. The
        # browser has no native imports, relocations or separate code heap.
        s = s.replace("  Bool has_alias,", "  Bool obj_import,has_alias,")
        a = s.index('    if (tmpex && mode&255==PRS0_EXTERN')
        b = s.index('      if (tmpad.total_cnt<0)', a)
        # Preserve ISO import records without native relocation or code.
        # CmpJoin owns the private table, even with CCF_AOT_COMPILE clear.
        # An unresolved declaration may be present in a header. Its use
        # as a value, call or address is rejected in PrsUnaryTerm below.
        start = s.index("case PRS0__INTERN:",a)
        header = s[s.index("tmpf=PrsFunJoin(",start):s.index("return;",start)]
        fun = s.index("tmpf=PrsFunJoin(",s.index("case PRS0_IMPORT:",start))
        imp_fun = s[fun:s.index("}",fun)].replace("StrNew(st)","StrNew(tmpf->str)")
        var = s.index("tmpg=CAlloc(",s.index("case PRS0_IMPORT:",b))
        imp_var = s[var:s.index("}",var)]
        s = s[:a] + """    obj_import=cc->aot_depth && !(cc->flags&CCF_EXE_BLK) &&
          ((mode&255)==PRS0_IMPORT || (mode&255)==PRS0__IMPORT);
    if (obj_import && cc->token=='(') {
      if ((mode&255)==PRS0__IMPORT && !(fsp_flags&FSF__))
        LexExcept(cc,"Expecting label with underscore at ");
      """ + imp_fun + """
      return;
    }
    if (cc->aot_depth && !(cc->flags&CCF_EXE_BLK) && (mode&255)==PRS0__INTERN && cc->token=='(') {
      """ + header + """
      i=PortFunHeader(tmpf,tmpf->str,TRUE);
      if (i<0) LexExcept(cc,"Incompatible intrinsic at ");
      if (!i) {
        LBtr(&tmpf->flags,Ff_INTERNAL);
        tmpf->type|=HTF_IMPORT;
        tmpf->exe_addr=NULL;
      }
      return;
    }
    if (!obj_import && (cc->flags&CCF_AOT_COMPILE || (mode&255)!=PRS0_NULL && (mode&255)!=PRS0_EXTERN))
      LexExcept(cc,"Native object declarations unavailable at ");
    if (!obj_import && cc->aot_depth && cc->token!='(') {
      if ((mode&255)==PRS0_EXTERN || tmpc->ptr_stars_cnt ||
            tmpf_fun_ptr || tmpad.total_cnt<1)
        LexExcept(cc,"Unsupported object global at ");
      if (tmpad.next || tmpc->member_lst_and_root && !tmpc->fwd_class || tmpc->size>8)
        if (!tmpc->size || tmpad.total_cnt>8191/tmpc->size || !PortWasmJoin(cc,5))
          LexExcept(cc,"Object global limit at ");
    }
    if (cc->token=='(') {
      if ((mode&255)==PRS0_EXTERN)
        PrsFunJoin(cc,tmpc,st,fsp_flags);
      else
        PrsFun(cc,tmpc,st,fsp_flags);
      return;
    } else {
""" + s[b:]
        a = s.index('      switch (mode&255)')
        b = s.index('      tmpg->dim.next=', a)
        start = s.index('if (Bt(&cc->opts,OPTf_GLBLS_ON_DATA_HEAP))', a)
        start = s.index('if (Bt(&cc->opts,OPTf_GLBLS_ON_DATA_HEAP))', start + 1)
        end = s.index('if (sys_var_init_flag)', start)
        alloc = re.sub(r'&&\s*MHeapCtrl\(tmpex\)==MHeapCtrl\(tmpg\)', '', s[start:end])
        assert 'MHeapCtrl' not in alloc
        s = s[:a] + """      if (j<0 || j>0x1000000 || (i && !tmpf_fun_ptr && j/i!=tmpc->size))
        LexExcept(cc,"Invalid global allocation at ");
      if (obj_import) {
        if (cc->token=='=') LexExcept(cc,"Import initializer at ");
        """ + imp_var + """
      } else if ((mode&255)==PRS0_EXTERN) {
        if (cc->token=='=') LexExcept(cc,"Extern initializer at ");
        tmpg=CAlloc(sizeof(CHashGlblVar),Fs->code_heap);
        tmpg->type=HTT_GLBL_VAR|HTF_UNRESOLVED;
      } else {
        """ + alloc + """if (j && !tmpg->data_addr) LexExcept(cc,"Allocation failed at ");
        if (j) {
          if (sys_var_init_flag && !cc->aot_depth)
            MemSet(tmpg->data_addr,sys_var_init_val,j);
          else
            MemSet(tmpg->data_addr,0,j);
        }
      }
""" + s[b:]
        a = s.index('      if (!(cc->flags&CCF_AOT_COMPILE)')
        b = s.index("      if (cc->token=='=')", a)
        s = s[:a] + s[b:]
        a = s.index('if (tmphg)')
        b = s.index('LexPopRestore(cc);', a)
        # The size of an unsized array is known after the first pass.
        # Use its true extent, not the native output cursor.
        s = s[:a] + """if (tmpg->size) {
            if (sys_var_init_flag && !cc->aot_depth)
              MemSet(tmpg->data_addr,sys_var_init_val,tmpg->size);
            else
              MemSet(tmpg->data_addr,0,tmpg->size);
          }
          """ + s[b:]
        a = s.index('if (cc->flags&CCF_AOT_COMPILE)', s.index('PrsGlblInit(cc,tmpg,2)'))
        b = s.index('LexPopNoRestore(cc);', a)
        s = s[:a] + s[b:]
    if p == 'Compiler/PrsExp.HC' and n == 'PrsUnaryTerm':
        # Unresolved imports have no Wasm address or memory cell. A
        # linked function already has its verified header at this point.
        for label, record in (("if (tmpc->type & HTT_FUN) {","tmpc"),
                              ("case HTt_FUN:","tmpex")):
            assert s.count(label)==1
            s = s.replace(label, label + f"""
          if (cc->aot_depth && {record}->type&HTF_IMPORT)
            LexExcept(cc,"Unlinked Wasm import at ");""")
        # Packed CmpJoin uses V5.03's IC_ADDR_IMPORT instead of embedding
        # the host's linear-memory address in an object. Reject unresolved
        # references at the source token before consuming its identifier.
        a = s.index("case HTt_GLBL_VAR:")
        b = s.index("if (cc->flags&CCF_AOT_COMPILE) {", a)
        s = s[:b] + """if (cc->aot_depth && tmpg->type&HTF_IMPORT &&
                !PortWasmJoin(cc,7,tmpg))
              LexExcept(cc,"Unlinked Wasm import at ");
          if (cc->aot_depth && tmpg->type&HTF_IMPORT || cc->flags&CCF_AOT_COMPILE) {""" + s[b+len("if (cc->flags&CCF_AOT_COMPILE) {"):]
        # Keep &function distinct from a numeric literal. Its packed
        # CHashFun identity is resolved only after verifying task ownership.
        s, count = re.subn(r"ICAdd\(cc,IC_IMM_I64,\s*tmpf->exe_addr,cmp.internal_types\[RT_PTR\]\);",
                          "ICAdd(cc,IC_ABS_ADDR,tmpf,cmp.internal_types[RT_PTR]);", s)
        assert count==1
    if p == 'Compiler/PrsExp.HC' and n == 'PrsFunCall':
        # Reuse the AOT default argument path. Emit IC_STR_CONST and
        # copy the bytes into the module before freeing the private table.
        s = s.replace("cc->flags&CCF_AOT_COMPILE) {",
                      "(cc->aot_depth || cc->flags&CCF_AOT_COMPILE)) {",1)
        # Print/PutChars shorthand uses HashFind directly, bypassing Lex's
        # extern header lookup. Resolve the same immutable parser metadata
        # for core symbols, preserving task shadowing and missing headers.
        for name in ("Print", "PutChars"):
            lookup = f'HashFind("{name}",cc->htc.hash_table_lst,HTT_FUN)'
            assert s.count(lookup) == 1
            s = s.replace(lookup, f'PortFunHeader({lookup},"{name}")')
    if p == 'Compiler/PrsStmt.HC' and n == 'PrsSwitch':
        # Limit ranges before the source parser expands them into a
        # linked list, and avoid incrementing a signed I64_MAX endpoint.
        s = s.replace("for (i=k_start;i<=k_end;i++) {", """
              if ((k_end-k_start)(U64)>=0xFFFF)
                LexExcept(cc,"switch range error at ");
              for (i=k_start;TRUE;i++) {""")
        s = s.replace("header=tmps;\n\t      }", "header=tmps; if (i==k_end) break;\n\t      }")
        assert "if (i==k_end) break;" in s
    if p == 'Compiler/PrsStmt.HC' and n == 'PrsStmt':
        # Give the next top-level command its own compiler choice. A
        # declaration can be followed by a bootstrap-only builtin or name.
        decl = 'PrsGlblVarLst(cc,PRS0_NULL|PRS1_NULL,tmpex,0,fsp_flags);'
        s = s.replace(decl, decl + ' if (!(cmp_flags&CMPF_PRS_SEMICOLON)) goto sm_done;')
        # Leave native assembly outside the packed control.
        a = s.index('  if (cmp_flags&CMPF_ONE_ASM_INS)')
        b = s.index('    while (TRUE)', a)
        s = s[:a] + '  if (cmp_flags&CMPF_ONE_ASM_INS) LexExcept(cc,"Assembly unavailable at ");\n' + s[b:]
        import asmdataport
        a = s.index('case KW_ASM:')
        b = s.index('start:', a)
        s = s[:a] + asmdataport.declaration(s) + s[b:]
        a = s.index('if (tmpex->type & (HTT_OPCODE|HTT_ASM_KEYWORD))')
        b = s.index('goto sm_prs_exp;', a)
        s = s[:a] + 'if (tmpex->type & (HTT_OPCODE|HTT_ASM_KEYWORD)) LexExcept(cc,"Assembly unavailable at ");\n' + s[b:]
    return s
