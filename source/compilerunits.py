"""Mounted equivalents of the linked V5.03 Wasm compiler passes."""
import re
import wasmbackend


FILES = ("BackLib", "BackFA", "BackFB", "BackA", "BackB", "BackC", "OptPass789A")
TARGET_UNITS = {
    "Compiler/Asm.HC": set(),
    "Compiler/AsmInit.HC": set(),
    "Compiler/AsmLib.HC": set(),
    "Compiler/AsmResolve.HC": set(),
    "Compiler/UAsm.HC": set(),
}
PATHS = set(TARGET_UNITS) | {
    "Compiler/" + name + ".HC" for name in (*FILES, "CExts", "CExcept", "CMain", "PrsLib", "Templates")
}
SINKS = {"ICU8", "ICU16", "ICU24", "ICU32", "ICU64"}


def declarations(raw):
    # The five x87 template arrays have no Wasm representation.
    # ICCopyTemplate selects Wasm byte sequences from the target unit.
    kept, arrays = raw.split("_extern CMP_TEMPLATES\t", 1)
    assert len(re.findall(r"U32 cmp_templates\w*\[1\];", arrays)) == 5
    return kept


def split_templates(body):
    # The target writer has one operation selector with stack-mode
    # variants. Share its exact bytes with the ahead-of-time emitter.
    start = body.index("  switch (op) {")
    stop = body.index("  if (!i || tmpi->ic_cnt+i>IC_BODY_SIZE)")
    table = (
        "I64 WasmTemplateBytes(CIntermediateCode *tmpi,I64 op,I64 mode,Bool off_the_record,U64 *bytes)\n"
        "{\n  I64 i=0;\n" + body[start:stop] + "  return i;\n}\n"
    )
    call = "  i=WasmTemplateBytes(tmpi,op,mode,off_the_record,bytes);\n"
    return table, body[:start] + call + body[stop:]


def unit(path, items, source_body):
    if path == "Compiler/Templates.HC":
        def templates(raw):
            # These V5.03 tables are target-specific inline assembly.
            # Replace all five variants, never decode their contents.
            assert re.findall(r"(?m)^CMP_TEMPLATES(\w*)::", raw) == [
                "", "_DONT_POP", "_DONT_PUSH", "_DONT_PUSH_POP", "_DONT_PUSH2"
            ]
            writer = next(f for f in items if f.name == "ICCopyTemplate")
            table, _ = split_templates(source_body(writer))
            return "#define WASM_TEMPLATE_TABLE 1\n" + table
        return templates
    if path == "Compiler/CExts.HC":
        return declarations
    if path == "Compiler/CExcept.HC":
        # Apply the AOT invalid-class policy only to ICClassPut on
        # verified source. Keep the original diagnostic routines.
        from compilerstmt import invalid_class_diagnostic
        ic = next(f for f in items if f.path==path and f.name=="ICClassPut")
        def diagnostics(raw):
            assert raw.count(ic.body)==1
            return raw.replace(ic.body,invalid_class_diagnostic(ic.body))
        return diagnostics
    functions = [f for f in items if f.path == path]
    assert functions

    def adapt(raw):
        out = []
        if path in TARGET_UNITS:
            # The AOT versions retain the directive parser and checked
            # relocations for inert data, the Wasm byte sinks, and the
            # instruction metadata and listing routines for this target.
            excluded = TARGET_UNITS[path]
            assert excluded <= {f.name for f in functions}
            for f in functions:
                assert f.head in raw and f.body in raw
                if f.name in excluded:
                    continue
                body = source_body(f)
                assert body != f.body, f.name
                out.append(f.head + "\n" + body)
            return "\n".join(out) + "\n"
        if path == "Compiler/PrsLib.HC":
            # The packed-group schedule owns transient linker queues in
            # the AOT builder. Mounted statement callers use the normal
            # complete-module emission path from the same routine.
            coc = next(f for f in functions if f.name == "COCCompile")
            assert raw.count(coc.body) == 1
            body = source_body(coc)
            body = (
                body[:body.index("  I64 code_size,last_code_size;")]
                + body[body.index("  if (!cc) return NULL;"):body.index("  if (cc->pass==6")]
                + body[body.index("  if (_dbg)"):]
            )
            assert "PortEmitIC" in body and "PortWasmGroup" not in body
            return raw.replace(coc.body, body)
        if path == "Compiler/CMain.HC":
            # Keep the ISO statement and joining loops and the same Wasm
            # module writer used by the ahead-of-time CMain. There are no
            # machine fixups or inline assembler in this mounted unit.
            assert raw.rstrip().endswith("CInit;")
            # The mounted BackLib follows CMain in Compiler.PRJ.
            for f in items:
                if f.path == "Compiler/BackLib.HC" and f.name in {"ICU8", "ICU16", "ICU24"}:
                    out.append("extern " + f.head + ";")
            for f in functions:
                assert f.head in raw and f.body in raw
                if f.name in ("CmpFixUpJITAsm", "CmpFixUpAOTAsm"):
                    continue
                body = source_body(f)
                if f.name == "CmpJoin":
                    body = (body[:body.index("  if(cmp_flags==CMPF_ASM_BLK)")]
                            + body[body.index("  if (cmp_flags&~"):])
                out.append(f.head + "\n" + body)
            return "\n".join(out) + "\nCInit;\n"
        omitted = set()
        # The retargeted selectors introduce forward references. Resolve
        # them to local procedures when the later definition is mounted,
        # retaining the linked implementation for standalone includes.
        forward = {"Compiler/BackLib.HC": "ICPush", "Compiler/BackA.HC": "ICMod", "Compiler/BackB.HC": "ICFlagBranch",
                   "Compiler/BackFB.HC": "ICFlagBranch"}.get(path)
        if forward:
            symbol = next(f for f in items if f.name == forward and f.path in PATHS)
            out.append("extern " + symbol.head + ";")
        if path == "Compiler/BackFA.HC":
            out.extend(re.findall(r"(?m)^#define CN_.*$", raw))
            assert len(out) == 4
        for f in functions:
            if not wasmbackend.selected(f) and not (
                    path == "Compiler/BackLib.HC" and f.name in SINKS):
                omitted.add(f.name)
                continue
            assert f.head in raw and f.body in raw
            # Keep the mounted signature, including default arguments.
            # Only these audited selectors and checked byte sinks belong
            # in Wasm. In particular the old ModR/M and slash-op tables
            # must never accompany the mounted bodies.
            body = source_body(f)
            if f.name == "ICCopyTemplate":
                # A standalone BackFA still has the inline selector.
                _, call = split_templates(body)
                out.append("#ifdef WASM_TEMPLATE_TABLE\n" + f.head + "\n" + call + "\n#else")
            out.append(f.head + "\n" + body)
            if f.name == "ICCopyTemplate":
                out.append("#endif")
        assert not omitted, (path, omitted)
        return "\n".join(out) + "\n"

    return adapt

# The saved object has no transient interactive callback address. In its
# private namespace specialize V5.03 QSortI64 to the verified comparator
# chosen in UAsmHashLoad. The ordinary mounted call still uses QSortI64.
SAVED_SERVICES = {
    'PortLexSource': 'U8 *PortLexSource(CCmpCtrl *cc,U8 *path,U8 *data,I64 bytes)',
    'PortFunHeader': 'I64 PortFunHeader(CHashFun *fun,U8 *name,Bool check=FALSE)',
    'PortParseStmt': 'U8 *PortParseStmt(CCmpCtrl *cc,I64 *type,I64 flags)',
    'PortWasmJoin': 'U8 *PortWasmJoin(CCmpCtrl *cc,I64 action,I64 data=0,I64 size=0)',
    'PortProject': 'Bool PortProject(I64 action,U8 *image,I64 size)',
    "PortWasmGroup": "I64 PortWasmGroup(CCmpCtrl *cc,I64 phase)",
    'PortEmitIC': 'U8 *PortEmitIC(CCmpCtrl *cc,I64 *code_size,I64 *type)',
    'PortLexSymbol': 'CHash *PortLexSymbol(U8 *name,I64 mask,CHash *found=NULL)',
    'PortLexNumber': 'I64 PortLexNumber(U8 *name,I64 *value)',
    'PortWasmName': 'U8 *PortWasmName(I64 op)',
    'PortWasmLine': 'I64 PortWasmLine(U8 *buf,U8 **state,Bool just_ins=FALSE)'
}

def saved_lexer(raw):
    # The saved Lex.HC owns its own cursor and private HashFind tables.
    # Add the same immutable fallback that laSync gives the compact cursor
    # only after ruling out local variables and private declarations.
    lookup = 'HashFind(buf,cc->htc.hash_table_lst,cc->htc.hash_mask)'
    assert raw.count(lookup)==1
    begin=raw.index('if (Bt(&sys_run_level,RLf_DOC))',raw.index('case KW_INCLUDE:'))
    raw=raw[:begin]+"""if (cc->aot_depth) {
              I64 input_size;
              U8 *input_file=FileRead(buf2,&input_size),*target_file;
              if (!input_file) LexExcept(cc,"Missing project include at ");
              target_file=PortLexSource(cc,buf2,input_file,input_size);
              if (target_file) {
                Free(input_file);
                input_file=target_file;
              }
              LexIncludeStr(cc,buf2,input_file,TRUE);
            } else """+raw[begin:]
    raw='import '+SAVED_SERVICES['PortLexSource']+';\n'+raw
    target=raw.replace(lookup,'PortLexSymbol(buf,cc->htc.hash_mask,'+lookup+')')
    marker='if (tmph)\n\t  j=tmph->type;'
    assert target.count(marker)==1
    target=target.replace(marker,'''if (!tmph && !cc->local_var_entry && cc->aot_depth &&
            !(cc->flags&CCF_NO_DEFINES) && cc->htc.hash_mask&HTT_DEFINE_STR &&
            (j=PortLexNumber(buf,&cc->cur_i64))) {
          if (j==TK_STR) {
            LexIncludeStr(cc,buf,cc->cur_i64,FALSE);
            cc->lex_include_stk->flags|=LFSF_DEFINE;
            goto lex_cont;
          }
          if (j==TK_F64) cc->cur_f64(I64)=cc->cur_i64;
          cc->token=j;
          goto lex_end;
        }
        '''+marker)
    return ('import '+SAVED_SERVICES['PortLexSymbol']+';\n' +
            'import '+SAVED_SERVICES['PortLexNumber']+';\n'+target)

def saved_target(path, edited):
    if path in ('Compiler/PrsLib.HC','Compiler/CMain.HC'):
        # CmpJoin, expression imports and variable initializers share this
        # one checked service even when a saved project includes both units.
        edited = ('#ifndef WASM_JOIN_HEADER\n#define WASM_JOIN_HEADER\nimport '
                  + SAVED_SERVICES['PortWasmJoin']+';\n#endif\n'+edited)
    if path=='Compiler/CMain.HC':
        # Keep the RunFile and RunFile2 cleanup as a typed task write.
        # The packed IC_MOV_FS selector only supports reading a field.
        assert edited.count('Fs->last_fun=NULL;')==2
        edited = edited.replace('Fs->last_fun=NULL;', 'CTask *task=Fs; task->last_fun=NULL;')
        services = ('PortParseStmt', 'PortProject')
        return ''.join('import '+SAVED_SERVICES[name]+';\n' for name in services)+edited
    if path=='Compiler/PrsLib.HC':
        # In COCAppend the tail may still be the queue sentinel in
        # CCodeCtrl. It owns a CQue prefix, not a standalone record.
        start=edited.index("U0 COCAppend(")
        end=edited.index("\n}",start)
        append=edited[start:end]
        for link,field in (("coc_last_misc","next"),("coc_next_misc","last"),
                           ("coc_head.last","next"),("coc_head.next","last")):
            append=append.replace(link+'->'+field,link+'(CQue *)->'+field)
        edited=edited[:start]+append+edited[end:]
        return 'import '+SAVED_SERVICES['PortEmitIC']+';\n'+edited
    if path=='Compiler/AsmInit.HC':
        # The descriptor arrays in the page keep V5.03's five-record
        # pointer stride. Bind the saved cmp globals to those same typed
        # entries while keeping the module's hash table independently owned.
        prefix = ''.join('import '+SAVED_SERVICES[name]+';\n'
                         for name in ('PortWasmName','PortLexSymbol'))
        old='  if (cmp.asm_hash) return;'
        assert edited.count(old)==1
        return prefix+edited.replace(old, old+'''
  for (i=0;i<INTERNAL_TYPES_NUM;i++)
    cmp.internal_types[internal_types_table[i].type]=
      PortLexSymbol(internal_types_table[i].name,HTT_INTERNAL_TYPE);''')
    if path != 'Compiler/UAsm.HC':
        return None
    from pathlib import Path
    text = Path("T/Kernel/QSort.HC").read_text("latin1")
    sort = text[:text.index("U0 QSort2a")]
    head = "U0 QSortI64(I64 *base,I64 num, I64 (*fp_compare)(I64 e1,I64 e2))"
    assert sort.startswith(head) and sort.count("(*fp_compare)(")==3
    sort = sort.replace(head,"U0 WasmOpcodeSort(I64 *base,I64 num)")
    sort = sort.replace("(*fp_compare)(","InstEntriesCompare(")
    sort = sort.replace("QSortI64(","WasmOpcodeSort(").replace(",fp_compare);",");")
    assert edited.count(",&InstEntriesCompare);")==1
    body = edited.replace("QSortI64(","WasmOpcodeSort(").replace(",&InstEntriesCompare);",");")
    body = body.replace("U0 UAsmHashLoad()",sort+"U0 UAsmHashLoad()")
    return 'import '+SAVED_SERVICES['PortWasmLine']+';\n'+body


from pathlib import Path
def optsort(src):
    # OptPass3 uses the fixed COptMemberVar stride. Specialize V5.03's
    # wide-record branch so a saved project calls its own comparator and
    # never saves a session-local callback pointer in the object.
    raw = Path("T/Kernel/QSort.HC").read_text("latin1")
    split=raw.index("U0 QSort2b(")
    sort=raw[split:raw.index("U0 QSort(",split)]
    assert sort.count("(*fp_compare)(")==3
    sort=sort.replace(",\n\tI64 (*fp_compare)(U8 *e1,U8 *e2),U8 *tmp)",",U8 *tmp)")
    sort=sort.replace("(*fp_compare)(","OptMVCompare(")
    sort=sort.replace("QSort2b(","OptMVSortRange(").replace(",fp_compare,tmp);",",tmp);")
    # Stepping left of the first entry would form an invalid Wasm pointer.
    # With a pivot selected from this range, the only case is a final
    # equal-element exchange at the first index, so the left side is empty.
    sort=sort.replace("      right-=width;\n    }","      if (right==base) break;\n      right-=width;\n    }")
    head=raw[raw.index("U0 QSort(",split):]
    support=head[head.index("  U8 *tmp;"):]
    support=support[:support.index("    if (width==")] + support[support.index("      tmp=MAlloc"):].replace("    }\n  }\n}","  }\n}")
    support=support.replace("QSort2b(base,num,width,fp_compare,tmp);","OptMVSortRange(base,num,width,tmp);")
    call="QSort(mv,member_cnt,sizeof(COptMemberVar),&OptMVCompare);"
    assert src.count(call)==1 and "fp_compare" not in sort+support
    return sort+"U0 OptMVSort(U8 *base,I64 num,I64 width)\n{\n"+support+"\n"+src.replace(call,"OptMVSort(mv,member_cnt,sizeof(COptMemberVar));")


def project_stream():
    return r"""{
  I64 option,value;
  U8 *dir,*slash;
  if (cc->token!='{') LexExcept(cc,"Expecting stream body at ");
  Lex(cc);
  while (cc->token && cc->token!='}') {
    while (cc->token==';') Lex(cc);
    if (cc->token=='}') break;
    if (cc->token!=TK_IDENT) LexExcept(cc,"Expecting stream command at ");
    if (!StrCmp(cc->cur_str,"Cd")) {
      if (Lex(cc)!='(' || Lex(cc)!=TK_IDENT || StrCmp(cc->cur_str,"__DIR__"))
        LexExcept(cc,"Expecting project directory at ");
      dir=StrNew(cc->lex_include_stk->full_name);
      slash=StrLastOcc(dir,"/");
      if (slash) *slash=0;
      value=Cd(dir);
      Free(dir);
      if (!value) LexExcept(cc,"Missing project directory at ");
    } else if (!StrCmp(cc->cur_str,"Option")) {
      if (Lex(cc)!='(') LexExcept(cc,"Expecting '(' at ");
      if (Lex(cc)==TK_I64)
        option=cc->cur_i64;
      else if (cc->token==TK_IDENT) {
        if (!StrCmp(cc->cur_str,"OPTf_WARN_PAREN")) option=OPTf_WARN_PAREN;
        else if (!StrCmp(cc->cur_str,"OPTf_WARN_DUP_TYPES")) option=OPTf_WARN_DUP_TYPES;
        else if (!StrCmp(cc->cur_str,"OPTf_KEEP_PRIVATE")) option=OPTf_KEEP_PRIVATE;
        else if (!StrCmp(cc->cur_str,"OPTf_EXTERNS_TO_IMPORTS")) option=OPTf_EXTERNS_TO_IMPORTS;
        else LexExcept(cc,"Unsupported project option at ");
      } else LexExcept(cc,"Expecting option at ");
      if (Lex(cc)!=',' || option<0 || option>=64) LexExcept(cc,"Invalid option at ");
      if (Lex(cc)==TK_I64) value=cc->cur_i64;
      else if (cc->token==TK_IDENT && !StrCmp(cc->cur_str,"ON")) value=1;
      else if (cc->token==TK_IDENT && !StrCmp(cc->cur_str,"OFF")) value=0;
      else LexExcept(cc,"Expecting option value at ");
      Option(option,value);
    } else LexExcept(cc,"Unsupported project stream command at ");
    if (Lex(cc)!=')' || Lex(cc)!=';') LexExcept(cc,"Expecting end of command at ");
    Lex(cc);
  }
  if (cc->token!='}') LexExcept(cc,"Expecting '}' at ");
  Lex(cc);
}
"""
