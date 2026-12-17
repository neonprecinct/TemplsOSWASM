"""V5.03 data symbol imports for the Wasm page.

A guest record starts with an IET_IMM_I64 tag, a 32-bit byte offset,
a NUL-terminated target and the zero end marker. Append a NUL-terminated
owner name so a delayed reference can only modify a still-published table.
No instruction operands or callable addresses are supported.
"""


def load(s):
    a = s.index("  while (etype=")
    b = s.index("    if (*st_ptr)")
    c = s.index("if (!(tmpex=HashFind(")
    d = s.index("	  tmpiss->module_header_entry=")
    e = s.index("	  tmpiss->module_base=")
    f = s.index("    if (tmpex) {")
    first = s[c:d].replace("HTG_ALL-HTT_IMPORT_SYS_SYM", "HTT_EXPORT_SYS_SYM")
    first = first.replace(
        "	  tmpiss->str=", "          if(!tmpiss)throw('Mem');\n          tmpiss->str="
    )
    return (
        s[:a]
        + """  // Check the entire record before calling StrLen or touching a slot.
  I64 bytes=MSize(src),n=5;
  CHashExport *owner;
  I64 *slot;
  if(bytes<10 || bytes>2*STR_LEN+8 || *src!=IET_IMM_I64)return;
  while(n<bytes && src[n])n++;
  if(n<6 || n>=bytes-3 || src[n+1] || !src[n+2] || src[bytes-1])return;
  if(StrLen(src+n+2)!=bytes-n-3)return;
  owner=HashSingleTableFind(src+n+2,Fs->hash_table,HTT_EXPORT_SYS_SYM);
  if(!owner || !(owner->type&HTF_IMM) || owner->val!=module_base)return;
"""
        + s[a:b]
        + """    if(i<0 || i>MSize(module_base)-8)return;
    if (*st_ptr) {
"""
        + first
        + """          tmpiss->module_header_entry=MAlloc(bytes);
          if(!tmpiss->str || !tmpiss->module_header_entry){
            Free(tmpiss->str);Free(tmpiss->module_header_entry);Free(tmpiss);throw('Mem');
          }
          MemCpy(tmpiss->module_header_entry,st_ptr-5,bytes);
"""
        + s[e:f].replace("      }\n    }\n", "    }\n")
        + """    if (tmpex && tmpex->type&HTF_IMM && MSize(tmpex->val)>0) {
      ptr2=module_base+i;
      slot=ptr2;
      *slot=tmpex->val;
    }
  }
  *_src=src-1;
}"""
    )


def resolve(s):
    # Never enqueue a duplicate pending entry if called before the export.
    s = s.replace(
        "  while (tmpiss=",
        """  CHashExport *exported=HashSingleTableFind(st_ptr,Fs->hash_table,HTT_EXPORT_SYS_SYM);
  if(!exported || !(exported->type&HTF_IMM))return;
  while (tmpiss=""",
    )
    return s.replace(
        "    tmpiss->type=HTT_INVALID;",
        """    Free(tmpiss->module_header_entry);
    tmpiss->module_header_entry=NULL;
    if(!HashRemDel(tmpiss,Fs->hash_table))return;""",
    )


# An explicit IMPORT declaration and its one DU64 slot have to agree. They
# share a flag on the current export queue node until the full block parses.
DECLARE = r"""
      case AKW_IMPORT:
        if(!cmp_flags || aotc->last_label || cc->aot->next_ie->flags ||
           cc->token!=TK_IDENT)LexExcept(cc,"Expected one imported symbol at ");
        aotc->last_label=StrNew(cc->cur_str);
        if(!aotc->last_label)throw('Mem');
        if(Lex(cc)!=';')LexExcept(cc,"Expected semicolon at ");
        Lex(cc);
        break;
"""
SLOT = r"""
      if(cc->aotc->last_label && cc->token==TK_IDENT &&
         !StrCmp(cc->cur_str,cc->aotc->last_label)){
        if(U8_cnt!=8 || cc->aot->next_ie->flags)
          LexExcept(cc,"One DU64 slot required at ");
        cc->aot->next_ie->flags=cc->aotc->rip+1;
        i=0;
        Lex(cc);
        if(cc->token!=',' && cc->token!=';')LexExcept(cc,"Expected a data slot at ");
      }else i=AsmLexExpression(cc);
"""
RECORD = r"""
      if(ctrl->last_label) {
        if(!entry->flags)LexExcept(cc,"Missing DU64 slot at ");
        U8 *ref=CAlloc(8+StrLen(entry->str)+StrLen(ctrl->last_label));
        if(!ref)throw('Mem');
        U32 *offset=ref+1;
        *offset=entry->flags-1;
        *ref=IET_IMM_I64;
        StrCpy(ref+5,ctrl->last_label);
        StrCpy(ref+7+StrLen(ctrl->last_label),entry->str);
        entry->src_link=ref;
      }
"""
