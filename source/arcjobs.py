"""V5.03 streaming archive jobs operating on the packed guest CArcCtrl."""

from pathlib import Path
import re


def entry():
    # The ISO includes the HolyC algorithm in a comment immediately above
    # the native binding. Inline only that text. Keep hash-head addresses
    # as pointer-sized links and mark dictionary membership in entry padding.
    source = Path("T/Kernel/Compress.HC").read_text("latin1")
    text = source.split("/****", 1)[1].split("****/", 1)[0]
    assert text.strip().startswith("U0 ArcEntryGet(CArcCtrl *c)")
    text = text[text.index("{"):]
    for name in ("tmp1", "tmp", "i"):
        text = re.sub(r"\b"+name+r"\b","arc_"+name,text)
    return text.replace("      arc_tmp1=&c->hash", """      arc_tmp(U8 *)[11]=0;
      arc_tmp1=&c->hash""")


def bounds(name):
    # Packed pointers stay guest pointers. The only host query below
    # checks the number of accessible bytes in each current buffer.
    finish = name == "ArcFinishCompression"
    expand = name == "ArcExpandBuf"
    failed = "return FALSE;" if finish else "throw('Compress');"
    out_size = "c->dst_size" if expand else "((c->dst_size+7)>>3)"
    checks = [
        "!c || MSize(c)!=sizeof(CArcCtrl)",
        "c->min_bits<7 || c->min_bits>8 || c->min_table_entry!=(1<<c->min_bits)",
        "c->next_bits_in_use<c->min_bits+1 || c->next_bits_in_use>ARC_BITS_MAX",
        "c->free_limit!=(1<<c->next_bits_in_use)",
        "c->free_idx<c->min_table_entry || c->free_idx>=c->free_limit",
        "c->dst_pos<0 || c->dst_pos>c->dst_size || c->dst_size>0x10000000",
        "!PortArcSpan(c->dst_buf,"+out_size+",TRUE)",
        "c->saved_basecode!=U32_MAX && (c->saved_basecode<0 || c->saved_basecode>=(1<<ARC_BITS_MAX))",
    ]
    if not finish:
        in_size = "((c->src_size+7)>>3)" if expand else "c->src_size"
        checks += [
            "c->src_pos<0 || c->src_pos>c->src_size || c->src_size>0x10000000",
            "!PortArcSpan(c->src_buf,"+in_size+",FALSE)",
        ]
    if expand:
        checks += [
            "!c->stk_base || MSize(c->stk_base)!=(1<<ARC_BITS_MAX)",
            "c->stk_ptr<c->stk_base || c->stk_ptr>c->stk_base+(1<<ARC_BITS_MAX)",
        ]
    else:
        checks.append("c->stk_base!=NULL")
    return "\n  if (" + " ||\n      ".join(checks) + ")"+failed+"\n"


def adapt(f, s, *, inline_entry=True):
    if f.name in ("ArcCompressBuf","ArcExpandBuf","ArcFinishCompression"):
        s = s.replace("{","{"+bounds(f.name),1)
    if f.name == "ArcCtrlNew":
        s = s.replace("c=CAlloc(sizeof(CArcCtrl));", "c=CAlloc(sizeof(CArcCtrl));if(!c)return NULL;")
        s = s.replace("c->stk_ptr=c->stk_base;", "if(!c->stk_base){Free(c);return NULL;}c->stk_ptr=c->stk_base;")
    if f.name == "ArcCtrlDel":
        s = s.replace("  Free(c->stk_base);", "  if(!c || MSize(c)!=sizeof(CArcCtrl))return;Free(c->stk_base);")
    if f.name in ("ArcCompressBuf","ArcFinishCompression"):
        # A 32-bit OR may overrun an exactly sized output buffer. Emit
        # just the bytes needed for this code, including partial bytes.
        s = s.replace("c->dst_pos+c->cur_bits_in_use", "c->dst_pos+c->next_bits_in_use")
        s = re.sub(r"BFieldOrU32\(c->dst_buf,c->dst_pos,(.*?)\);",r"""{
      I64 bits=(\1)<<(c->dst_pos&7),at=c->dst_pos>>3;
      while(bits){c->dst_buf[at++]|=bits;bits>>=8;}
    }""",s)
    if f.name == "ArcCompressBuf":
        s = s.replace("  src_ptr=", """  if(c->src_pos>=c->src_size)return;
  src_ptr=""",1)
        s = s.replace("  while (src_ptr<src_limit", """  if(c->saved_basecode==U32_MAX && basecode>=c->min_table_entry)throw('Compress');
  while (src_ptr<src_limit""",1)
        s = s.replace("    ch=*src_ptr++;","    ch=*src_ptr++;if(ch>=c->min_table_entry)throw('Compress');")
        s = s.replace("basecode=tmp-&c->compress[0];","basecode=(tmp(U8 *)-&c->compress[0](U8 *))/sizeof(CArcEntry);")
    if f.name == "ArcFinishCompression":
        s = s.replace("  if (c->dst_pos", """  if(c->saved_basecode==U32_MAX)return FALSE;
  if (c->dst_pos""")
    if f.name == "ArcExpandBuf":
        s = s.replace("      lastcode=BFieldExtU32", """      if(c->src_pos+c->next_bits_in_use>c->src_size)return;
      lastcode=BFieldExtU32""")
        s = s.replace("      *dst_ptr++=lastcode;", """      if(lastcode>=c->min_table_entry)throw('Compress');
      *dst_ptr++=lastcode;""")
        s = s.replace("      while (code>=c->min_table_entry) {", """      while (code>=c->min_table_entry) {
        if(code>=(1<<ARC_BITS_MAX) || !(&c->compress[code])(U8 *)[11] ||
           c->stk_ptr-c->stk_base>=(1<<ARC_BITS_MAX)-1)throw('Compress');""")
        s = s.replace("      tmp->basecode=lastcode;", "      tmp(U8 *)[11]=1;tmp->basecode=lastcode;")
    if inline_entry and "ArcEntryGet(c);" in s:
        # Expansion has two call sites in different scopes. The guest
        # compiler assigns a single local slot per name in the function.
        block=entry()
        s=s.replace("ArcEntryGet(c);",block,1).replace("ArcEntryGet(c);",block.replace("arc_","later_"))
    if f.name == "ExpandBuf":
        a=s.index("  if (!(CT_NONE")
        b=s.index("  res=MAlloc")
        s=s[:a]+"""  if(!arc || MSize(arc)<sizeof(CArcCompress) ||
     arc->compressed_size<sizeof(CArcCompress) || arc->compressed_size>MSize(arc) ||
     arc->expanded_size<0 || arc->expanded_size>0x2000000 ||
     !(CT_NONE<=arc->compression_type<=CT_8_BIT))return NULL;
  if(arc->compression_type==CT_NONE && arc->expanded_size!=arc->compressed_size-sizeof(CArcCompress))return NULL;
"""+s[b:]
        s=s.replace("  res[arc->expanded_size]", "  if(!res)return NULL;res[arc->expanded_size]")
        s=s.replace("      c->src_size=", "      if(!c){Free(res);return NULL;}c->src_size=")
        s=s.replace("      ArcExpandBuf(c);","      try {ArcExpandBuf(c);}catch{Fs->catch_except=TRUE;ArcCtrlDel(c);Free(res);return NULL;}")
        s=s.replace("      ArcCtrlDel(c);", """      if(c->dst_pos!=arc->expanded_size || c->stk_ptr!=c->stk_base ||
         c->src_pos>c->src_size || c->src_size-c->src_pos>8 ||
         (c->src_size-c->src_pos==8 && (c->cur_bits_in_use==c->next_bits_in_use ||
         c->src_buf[c->src_pos>>3]))){Free(res);res=NULL;}
      ArcCtrlDel(c);""")
    if f.name == "CompressBuf":
        s=s.replace("  CArcCompress *arc;", """  if(!PortArcSpan(src,size,FALSE))return NULL;
  CArcCompress *arc;""")
        s=s.replace("  c->src_size=", "  if(!c)return NULL;c->src_size=")
        s=s.replace("  c->dst_pos=", "  if(!c->dst_buf){ArcCtrlDel(c);return NULL;}c->dst_pos=")
        s=s.replace("    MemCpy(", "    if(!arc){Free(c->dst_buf);ArcCtrlDel(c);return NULL;}MemCpy(")
        s=s.replace("MemCpy(&arc->body,src,size);","if(size)MemCpy(&arc->body,src,size);")
    return s


def mounted(raw, items):
    """Compile the supplied HolyC dictionary routine once per include.

    The linked form inlines the ISO's commented reference implementation.
    When recompiling the file in-session we can keep the call and give it
    a local definition, replacing the asm and its extern declaration.
    """
    a = raw.index("asm {")
    b = raw.index("I64 ArcDetermineCompressionType(")
    assert raw[a:b].count("_ARC_ENTRY_GET::") == 1
    assert raw[a:b].count("_extern _ARC_ENTRY_GET U0 ArcEntryGet(CArcCtrl *c);") == 1
    definition = "U0 ArcEntryGet(CArcCtrl *c)\n" + entry()
    pad = raw[a:b].count("\n") - definition.count("\n")
    assert pad >= 0
    out = raw[:a] + definition + "\n"*pad + raw[b:]
    functions = [f for f in items if f.path == "Kernel/Compress.HC" and f.kind == "HolyC"]
    assert len(functions) == 8
    for f in functions:
        assert out.count(f.body) == 1
        out = out.replace(f.body, adapt(f, f.body, inline_entry=False))
    assert out.count("ArcEntryGet(c);") == 4
    return out
