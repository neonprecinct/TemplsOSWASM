"""V5.03 DocFind/DocGet sweeps over the packed guest CDocEntry list.

A large plain document like the Bible contains about 200,000 entries. Make
one queue validation per pass instead of a guest call per field per visit.
The original DocEd, form, lock and recalculation code is still in HolyC.
"""
import re


def adapt(f,s):
    if f.path=="Adam/DolDoc/DocFind.HC" and f.name=="EdFindReplace":
        a=s.index("      doc_ce=doc->head.next;")
        b=s.index("      goto fr_unlock_done;",a)
        return (s[:a]+"      res=PortDocFilter(doc,1,sf_flags);\n"+s[b:]).replace(
            "    DocRemSoftNewLines(doc,NULL);","    PortDocFilter(doc,2,0);")
    if f.path=="Adam/DolDoc/DocGet.HC" and f.name=="EdUndoFilter":
        return s[:s.index("  CDocEntry *doc_ce=")]+"  PortDocFilter(doc,0,0);\n"+s[s.index("  if (unlock)"):]
    return s


def code(fn, values):
    def read(src,name):
        return fn("Adam/DolDoc/"+src,name)
    undo=read("DocGet","EdUndoFilter")
    undo=undo[undo.index("  CDocEntry *doc_ce="):undo.index("  if (unlock)")].replace("CDocEntry *doc_ce","doc_ce")
    rm=read("DocNew","DocRemSoftNewLines")
    rm=rm[rm.index("  if (!doc_e)"):rm.index("  if (unlock)")]
    rm=rm.replace("DocEntryDel(","GDocEntryDel(").replace("doc->cur_entry->min_col","GE(doc->cur_entry)->min_col")
    rm=rm.replace("doc->cur_entry==doc_e","doc->cur_entry==(U32)doc_e").replace(
        "doc->cur_entry=doc_e2;","doc->cur_entry=(U32)doc_e2;")
    sel=read("DocFind","EdSelAll")
    sel=sel[sel.index("  CDocEntry *doc_e="):sel.index("  if (unlock)")].replace("CDocEntry *doc_e","doc_e")
    sel=sel.replace("BEqu(&doc_e->type,DOCEt_SEL,sel);","doc_e->type&=~DOCET_SEL;")
    src=read("DocFind","EdFindReplace")
    a=src.index("      doc_ce=doc->head.next;")
    b=src.index("      doc_ce=doc->head.next;",a+1)
    mark=src[a:b].replace("doc_ce->tag,sf_flags","(U8*)literal(doc_ce->tag),sf_flags")
    sweep=src[b:src.index("      EdSelAll(doc,FALSE);",b)]
    # Reuse nearest selected neighbors in each direction for sorted text.
    # This is the same strict range as the V5.03 forward/backward scans.
    # For graphical entries with out-of-order Y, keep the original scans.
    lo,hi=re.findall(r'doc_e->y([<>])doc_ce->y([+-])i',sweep)
    assert lo==('>','-') and hi==('<','+')
    mark=mark.replace("if (doc_ce->de_flags&DOCEF_TAG", """if (doc_ce->y<prior)ordered=FALSE;
        prior=doc_ce->y;
        if (doc_ce->de_flags&DOCEF_TAG""")
    linear="""
  GDocEntry *before=NULL,*after=GE(doc->head.next);
  for(doc_ce=after;doc_ce!=GE(doc);doc_ce=GE(doc_ce->next)) {
    while(after!=GE(doc) && !(after->type&DOCET_SEL))after=GE(after->next);
    if(after==doc_ce) {
      before=after;
      after=GE(after->next);
    }
    if(!(before && before->y>doc_ce->y-i) &&
       !(after!=GE(doc) && after->y<doc_ce->y+i))
      doc_ce->de_flags|=DOCEF_FILTER_SKIP;
  }
"""
    body="""static I64 GDocFilter(GDoc *doc,I64 mode,I64 sf_flags) {
  GDocEntry *doc_ce,*doc_e=NULL,*doc_e2,*saved_ll=NULL;
  GEdFindText *opt=(GEdFindText*)GP(doc->find_replace);
  if(mode==2) {
"""+rm+"""
    return 0;
  }
  if((U64)doc->find_replace>0xffffffffU || MSize((U8*)opt)<sizeof(*opt))return -1;
  if(mode==0) {
"""+undo+"""
    return 0;
  }
  if(mode!=1 || !opt->filter_lines)return -1;
  int n=0;
  while(n<sizeof(opt->find_text) && opt->find_text[n])n++;
  if(n==sizeof(opt->find_text))return -1;
  I64 i=opt->filter_lines,res=0;
  if(i>4294967296LL)i=4294967296LL;
  if(i<0)i=-1;
  I64 prior=-2147483648LL;
  Bool ordered=TRUE,found;
"""+mark+"  if(ordered){"+linear+"  }else{\n"+sweep+"  }\n"+sel+"  return res;\n}\n"
    body=body.replace("DOCET_SEL",str(values["DOCET_SEL"])+"U").replace("doc->find_replace->","opt->")
    body=re.sub(r'=(doc->head.next|doc_\w+->(?:next|last));',r'=GE(\1);',body)
    return re.sub(r'!=doc\b','!=GE(doc)',body)
