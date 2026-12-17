"""V5.03 single-label data fixups, always offsets within the same byte table.

Every reference (including a backward one) goes on the ISO's local or
global list until the closing brace. No callable expression, PC-relative
field, exported address or code pointer is accepted by these routines.
"""
import re

FILE = "Compiler/AsmResolve.HC"
ROUTINES = {"AsmUnresolvedAdd", "AsmResolve", "AOTLocalsResolve", "AOTGlblsResolve"}


def adapt(f, s):
    if f.name == "AsmUnresolvedAdd":
        # The expression field stays NULL. A CAsmUndefHash owns just one
        # link to a private table entry, even for an already-known label.
        return ("""{
  if(!cc || !(cc->flags&CCF_ASM_EXPRESSIONS) || !cc->aotc ||
     !cc->aotc->bin || machine_code || rel_rip || U8_avail ||
     rip<0 || rip!=cc->aotc->rip || rip>=262144 ||
     type<IET_IMM_U8 || type>IET_IMM_I64 || !(type&IEF_IMM_NOT_REL) ||
     (!local_asm_undef_hash)==(!glbl_asm_undef_hash))throw('DataRef');
  CAsmUndefHash *ref=local_asm_undef_hash;
  if(!ref)ref=glbl_asm_undef_hash;
  if(MSize(ref)!=sizeof(CAsmUndefHash) || ref->next ||
     MSize(ref->hash)!=sizeof(CHashExport))throw('DataRef');
""" + s[s.index("  CAsmUnresolvedRef *tmpu="):s.index("    if (glbl_asm_undef_hash->hash")]
            .replace("  tmpu->machine_code=machine_code;", """  if(!tmpu){Free(local_asm_undef_hash);Free(glbl_asm_undef_hash);throw('Mem');}
  tmpu->machine_code=NULL;""") + "  }\n}")
    if f.name == "AsmResolve":
        # In place of the original Call, read the private symbol's byte
        # offset. Check the target and the ENTIRE destination span before
        # executing the original width-dependent little-endian stores.
        return """{
  if(!cc || !(cc->flags&CCF_ASM_EXPRESSIONS) || undefined ||
     !cc->aotc || !cc->aotc->bin || MSize(tmpu)!=sizeof(CAsmUnresolvedRef) ||
     (tmpu!=cc->aotc->local_unresolved && tmpu!=cc->aotc->glbl_unresolved) ||
     tmpu->machine_code || tmpu->rel_rip || tmpu->U8_avail ||
     tmpu->aot!=cc->aot || !label || tmpu->type<IET_IMM_U8 ||
     tmpu->type>IET_IMM_I64 || !(tmpu->type&IEF_IMM_NOT_REL))throw('DataRef');
  CAsmUndefHash *ref=tmpu->asm_undef_hash;
  CHashTable *table;
  if(MSize(ref)!=sizeof(CAsmUndefHash) || ref->next ||
     MSize(ref->hash)!=sizeof(CHashExport))throw('DataRef');
  if(tmpu==cc->aotc->local_unresolved)table=cc->htc.local_hash_table;
  else table=cc->htc.glbl_hash_table;
  if(ref->hash->str!=label || ref->hash->type&~(HTT_EXPORT_SYS_SYM|HTF_LOCAL) ||
     HashSingleTableFind(label,table,HTT_EXPORT_SYS_SYM)!=ref->hash)throw('DataRef');
  I64 res=ref->hash->val,limit=cc->aotc->num_bin_U8s;
  I64 width=1<<((tmpu->type-IET_IMM_U8)/2);
  if(limit>262144 || res<0 || res>=limit ||
     tmpu->rip<0 || tmpu->rip>limit-width ||
     (width==1 && res>U8_MAX) || (width==2 && res>U16_MAX))
    LexExcept(cc,"Data offset out of range at ");
""" + s[s.index("  AOTStoreCodeU8At("):]
    if f.name in ("AOTLocalsResolve","AOTGlblsResolve"):
        # There are no functions, external link records or jumps here.
        # IMPORT has a separate, explicitly typed DU64 slot.
        local = f.name=="AOTLocalsResolve"
        queue = "local_unresolved" if local else "glbl_unresolved"
        head = s[s.index("  while (tmpu)"):s.index("      if (tmpauh->hash->type")]
        head = head.replace("    tmpu1=tmpu->next;", """    if(MSize(tmpu)!=sizeof(CAsmUnresolvedRef))throw('DataRef');
    tmpu1=tmpu->next;""").replace("    while (tmpauh)", """    if(MSize(tmpauh)!=sizeof(CAsmUndefHash) || tmpauh->next ||
       MSize(tmpauh->hash)!=sizeof(CHashExport))throw('DataRef');
    while (tmpauh)""")
        tail = s[s.index("    LinkedLstDel(tmpu->asm_undef_hash);"):s.index("    tmpu=tmpu1;")]
        return ("""{
  if(!cc || !(cc->flags&CCF_ASM_EXPRESSIONS) || !cc->aotc)throw('DataRef');
  CAOTCtrl *aotc=cc->aotc;
  CAsmUnresolvedRef *tmpu=aotc->""" + queue + """,*tmpu1;
  CAsmUndefHash *tmpauh;
  Bool undefined;
  U8 *label=NULL;
""" + head + r'''      if(tmpauh->hash->type&HTF_UNRESOLVED){
        PrintErr("Undefined data label at line:%04d %s\n",tmpu->line_num,tmpauh->hash->str);
        LexExcept(cc);
      }
      label=tmpauh->hash->str;
      tmpauh=tmpauh->next;
    }
    AsmResolve(cc,tmpu,label,undefined);
''' + tail + "    aotc->" + queue + "=tmpu=tmpu1;\n  }\n}")
    return s


def store_loop(loop):
    # Retain the four calls to AsmUnresolvedAdd, replacing only the
    # absolute-address and branch handling before each byte writer.
    loop, count = re.subn(r"(AsmUnresolvedAdd\(cc,.*?U8_avail\);).*?(?=AOTStoreCode)",
                          r"\1\n        ",loop,flags=re.S)
    assert count==4
    return loop


# Single-colon declarations use private CHashExport records, as in the
# V5.03 PrsAsmBlk and PrsUnaryTerm paths. Lex owns cc->cur_str here, so
# take a copy, and leave normal HolyC lookup and definitions intact.
LOOKUP = r"""
        local=cc->cur_str[0]=='@' && cc->cur_str[1]=='@';
        if(local)table=cc->htc.local_hash_table;
        else table=cc->htc.glbl_hash_table;
        tmpex=HashSingleTableFind(cc->cur_str,table,HTT_EXPORT_SYS_SYM);
        if(!tmpex){
          tmpex=CAlloc(sizeof(CHashExport));
          if(!tmpex)throw('Mem');
          tmpex->str=StrNew(cc->cur_str);
          if(!tmpex->str){Free(tmpex);throw('Mem');}
          tmpex->type=HTT_EXPORT_SYS_SYM|HTF_UNRESOLVED;
          if(local)tmpex->type|=HTF_LOCAL;
          HashAdd(tmpex,table);
        }
"""

DECLS = """  CHashExport *tmpex;
  CHashTable *table;
  Bool local;
"""

DEFINE = """      if(i<0){
        if(cc->hash_entry || ++labels>1024 ||
           (aotc->last_label && !StrCmp(aotc->last_label,cc->cur_str)))
          LexExcept(cc,"Reserved data label at ");
""" + LOOKUP + """        if(!(tmpex->type&HTF_UNRESOLVED))LexExcept(cc,"Duplicate label at ");
        if(Lex(cc)!=':')LexExcept(cc,"Expected data label at ");
        tmpex->val=aotc->rip;
        tmpex->type&=~HTF_UNRESOLVED;
        Lex(cc);
      }
"""

# The data-only label path leaves a single CAsmUndefHash for the
# original PrsAsmImm local/global ownership transfer. Neither global
# HolyC symbols nor explicit IMPORT slots are table-relative offsets.
IMMEDIATE = DECLS + """  Bool reference=cc->token==TK_IDENT && !cc->hash_entry &&
                        (cc->flags&CCF_ASM_EXPRESSIONS)!=0;
  if(reference){
    CAsmUndefHash *tmpauh;
    if(!cc->aotc || !cc->aotc->bin || !cc->htc.local_hash_table ||
       !cc->htc.glbl_hash_table || cc->htc.local_hash_table==Fs->hash_table ||
       cc->htc.glbl_hash_table==Fs->hash_table)throw('DataRef');
""" + LOOKUP + """    Lex(cc);
    if(cc->token!=',' && cc->token!=';')LexExcept(cc,"Expected a single label at ");
    tmpauh=CAlloc(sizeof(CAsmUndefHash));
    if(!tmpauh)throw('Mem');
    tmpauh->hash=tmpex;
    cc->asm_undef_hash=tmpauh;
    cc->flags|=CCF_UNRESOLVED;
    if(local)cc->flags|=CCF_LOCAL;
  }
"""

OPERAND = """      }else {
        if(cc->token==TK_IDENT && !cc->hash_entry && cc->flags&CCF_ASM_EXPRESSIONS)
          if(cc->aotc->arg1.num.i++>=1024 || cc->aotc->rip<0 ||
             cc->aotc->rip>262144-U8_cnt)throw('BinSize');
        MemSet(&operand,0,sizeof(CAsmArg));
        PrsAsmArg(cc,&operand,FALSE);
        MemCpy(&num2.num,&operand.num,sizeof(CAsmNum));
        i=operand.num.i;
      }"""

OPEN = DECLS + """  CHashTable *saved_local=cc->htc.local_hash_table,*saved_global=cc->htc.glbl_hash_table;
  CAsmUnresolvedRef *tmpu;
  I64 labels=0,saved_count=aotc->arg1.num.i;
  I64 saved_flags=cc->flags&(CCF_UNRESOLVED|CCF_LOCAL),saved_abs=cc->abs_cnts;
  CAsmUndefHash *saved_ref=cc->asm_undef_hash;
  Bool failed=FALSE;
  if(cc->flags&CCF_ASM_EXPRESSIONS || aotc->glbl_unresolved ||
     aotc->local_unresolved)throw('DataRef');
  CHashTable *locals=HashTableNew(64),*globals=HashTableNew(64);
  cc->htc.local_hash_table=locals;
  cc->htc.glbl_hash_table=globals;
  cc->asm_undef_hash=NULL;
  cc->flags|=CCF_ASM_EXPRESSIONS;
  // Use the directive parser's otherwise idle first-argument scratch
  // integer to bound outstanding references. Restore it on every exit.
  aotc->arg1.num.i=0;
  try {
    if(!cc->htc.local_hash_table || !cc->htc.glbl_hash_table)throw('Mem');
    if(cmp_flags){
      if(!cc->aot || !cc->aot->next_ie || !cc->aot->next_ie->str)throw('DataBlk');
      tmpex=CAlloc(sizeof(CHashExport));
      if(!tmpex)throw('Mem');
      tmpex->str=StrNew(cc->aot->next_ie->str);
      if(!tmpex->str){Free(tmpex);throw('Mem');}
      tmpex->type=HTT_EXPORT_SYS_SYM;
      tmpex->val=aotc->rip;
      HashAdd(tmpex,cc->htc.glbl_hash_table);
    }
"""

CLOSE = """  if(cc->htc.local_hash_table!=locals || cc->htc.glbl_hash_table!=globals)throw('DataRef');
  AOTLocalsResolve(cc);
  AOTGlblsResolve(cc,cc->aot);
  } catch {
    Fs->catch_except=TRUE;
    failed=TRUE;
    while(tmpu=aotc->local_unresolved){
      aotc->local_unresolved=tmpu->next;
      Free(tmpu->asm_undef_hash);
      Free(tmpu);
    }
    while(tmpu=aotc->glbl_unresolved){
      aotc->glbl_unresolved=tmpu->next;
      Free(tmpu->asm_undef_hash);
      Free(tmpu);
    }
  }
  HashTableDel(locals);
  HashTableDel(globals);
  cc->htc.local_hash_table=saved_local;
  cc->htc.glbl_hash_table=saved_global;
  cc->flags&=~(CCF_ASM_EXPRESSIONS|CCF_UNRESOLVED|CCF_LOCAL);
  cc->flags|=saved_flags;
  cc->abs_cnts=saved_abs;
  cc->asm_undef_hash=saved_ref;
  aotc->arg1.num.i=saved_count;
  if(failed)throw('DataRef');
"""
