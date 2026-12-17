"""Portable KHashA entry points. Only substitute the unmodified ISO unit."""
from pathlib import Path
import re


def adapt(raw):
    # The assembly exports six signatures here. The seventh, AddAfter,
    # has its declaration in KernelC.HH only. Preserve the default args.
    header=Path("T/Kernel/KernelC.HH").read_text("latin1")
    def entry(label, body):
        src=header if label=="ADD_AFTER" else raw
        label="_HASH_"+label
        assert raw.count("\n"+label+"::")==1
        sig=re.search(r"_extern "+label+r"\s+([^;]+);",src)[1]
        return sig+"\n{\n"+body.strip("\n")+"\n}\n"
    # SHL followed by ADC rotates the dropped high bit back in. The
    # final unsigned 16-bit shift contributes bit 15 as a second carry.
    # Resolve HashDel to the later local KHashB definition when present,
    # or its linked ISO body if this unit is included alone.
    assert "CALL\t&HashDel" in raw
    text=re.search(r"extern U0 HashDel\([^;]+;",header)[0]+"\n"
    text+=entry("STR","""
  U64 v=0;
  if(st)
    while(*st) {
      v=((v<<1)|((v>>63)&1))+*st;
      st++;
    }
  return v+((v>>16)&0xFFFFFFFFFFFF)+((v>>15)&1);
""")
    text+=entry("BUCKET_FIND","""
  if(!haystack_table)haystack_table=Fs->hash_table;
  if(!haystack_table)return NULL;
  return &haystack_table->body[HashStr(needle_str)&haystack_table->mask];
""")
    # The single-table search updates the remaining instance count even
    # on a miss. Retain the exact predecessor link for HashRemDel.
    text+="""
CHash **HashUnitLink(U8 *name,CHashTable *table,I64 mask,I64 *left)
{
  CHash **link,*item;
  if(!name||*left<=0)return NULL;
  link=HashBucketFind(name,table);
  while(link&&(item=*link)) {
    if((item->type&(mask&0xFFFFFFFF))&&!StrCmp(name,item->str)) {
      *left=*left-1;
      if(!*left) {
        item->use_cnt++;
        return link;
      }
    }
    link=&item->next;
  }
  return NULL;
}
"""
    text+=entry("FIND","""
  CHash **slot;
  if(!haystack_table)haystack_table=Fs->hash_table;
  while(haystack_table) {
    slot=HashUnitLink(needle_str,haystack_table,mask,&instance);
    if(slot)return *slot;
    haystack_table=haystack_table->next;
  }
  return NULL;
""")
    text+=entry("SINGLE_TABLE_FIND","""
  CHash **slot=HashUnitLink(needle_str,haystack_table,mask,&instance);
  if(slot)return *slot;
  return NULL;
""")
    text+=entry("ADD","""
  CHash **slot;
  if(!tmph)return;
  slot=HashBucketFind(tmph->str,table);
  if(!slot||*slot==tmph)return;
  tmph->next=*slot;
  *slot=tmph;
  if(tmph->type&HTT_WORD)HashTableChanged(table);
""")
    text+=entry("ADD_AFTER","""
  if(!tmph||!pred||pred==tmph||pred->next==tmph)return;
  tmph->next=pred->next;
  pred->next=tmph;
  if(tmph->type&HTT_WORD)HashTableChanged(table);
""")
    text+=entry("REM_DEL","""
  CHash **slot;
  if(!tmph)return FALSE;
  slot=HashUnitLink(tmph->str,table,tmph->type&~HTG_FLAGS_MASK,&instance);
  if(!slot||*slot!=tmph)return FALSE;
  *slot=tmph->next;
  if(tmph->type&HTT_WORD)HashTableChanged(table);
  HashDel(tmph);
  return TRUE;
""")
    return text
