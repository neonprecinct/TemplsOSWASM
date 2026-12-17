"""Adapt Adam's inventory report to the browser's hardware boundary.

There is no PCI bus in a browser. Guests can insert CPCIDev records into
the original queue for description. These are data, never emulated devices.
"""

import re
from pathlib import Path


def adapt(f, text):
    src = Path("T", f.path).read_text("latin1")
    filename = re.search(r'^#define\s+PCI_DEV_FILE\s+("[^"]+")', src, re.M)[1]
    text = text.replace("PCI_DEV_FILE", filename)
    if f.name == "PCIRep":
        # The bus count comes from the BIOS in V5.03. Physical busses are
        # never exposed here, even when the guest has its own inventory.
        return text.replace("sys_pci_busses", "0")

    # The original inner loop reads the IDs from PCI and inserts a fresh
    # record into the queue. Here we already have the records. Preserve
    # preexisting strings and lazily decode missing ones from the real file.
    read = text[text.index("  doc=DocRead"):text.index("  for (b=")]
    lookup = text[text.index("  PCILookUpSingle("):text.index("  QueIns(")]
    return (
        "{\n  CPCIDev *tmppci;\n  I64 w1,w2;\n  CDoc *doc=NULL;\n"
        "  U8 *vendor,*device;\n"
        "  tmppci=dev.pci_head.next;\n"
        "  while (tmppci!=&dev.pci_head) {\n"
        "    if (!tmppci->vendor_str || !tmppci->dev_id_str) {\n"
        "      if (!doc) {\n"
        + "      " + read
        + "        if (!doc) return;\n      }\n"
        "      w1=tmppci->vendor;\n      w2=tmppci->dev_id;\n"
        + "    " + lookup.replace("&tmppci->vendor_str", "&vendor").replace(
            "&tmppci->dev_id_str", "&device"
        ).rstrip()
        + "\n      if (!tmppci->vendor_str) tmppci->vendor_str=vendor;\n"
        "      else Free(vendor);\n"
        "      if (!tmppci->dev_id_str) tmppci->dev_id_str=device;\n"
        "      else Free(device);\n"
        "    }\n    tmppci=tmppci->next;\n  }\n"
        "  if (doc) DocDel(doc);\n}"
    )


def capture_region(width, write):
    """Optional file data attached by a guest, outside the CPCIDev layout.

    A tagged extension holds a conventional 256-byte dump. Keep bytes 0..15
    out of the editing path. Identity and class still come from the queue.
    Require an exact guest allocation, not padding on an ordinary CPCIDev.
    """
    flag = "TRUE" if write else "FALSE"
    return f"""rg>=16 && rg<={256-width} && !(rg&{width-1}) &&
       PortBuffer(p,sizeof(CPCIDev)+264,{flag}) &&
       MSize(p)==sizeof(CPCIDev)+264 &&
       *(p(U8 *)+sizeof(CPCIDev))(U64 *)=='PCIFILE'"""


def inventory_write(f, text):
    """Keep V5.03's semaphore, request packing, offset and value.

    A cooperative task cannot spin on the shared service lock. A busy
    request fails closed. Resolve the packed address against the whole
    list before changing any bytes, including the final backlink.
    """
    width = int(f.name.split("U")[-1]) // 8
    data_type = f"U{width*8}"
    request = text[text.index("  c32_ebx="):text.index("  FarCall32(")]
    request = (request.replace("c32_ebx", "location")
               .replace("c32_edi", "offset_in_file").replace("c32_ecx", "value"))
    lock = text[text.index("  while (LBts"):text.index("  c32_eax=")]
    lock = lock.replace("while (", "if (").replace("Yield;", "return;")
    unlock = text[text.index("  LBtr("):text.index("  POPFD")]
    return text[:text.index("  PUSHFD")] + """
  CPCIDev *head=&port_pci_head,*last=head,*p=head->next,*dest=NULL;
  I64 remaining=65536,location,offset_in_file,value;
  Bool valid=TRUE;
  if(bus<0 || bus>=256 || dev<0 || dev>=32 || fun<0 || fun>=8)return;
""" + lock + request + """
  while(p!=head){
    if(!remaining-- || !PortBuffer(p,sizeof(CPCIDev),FALSE) ||
       p->last!=last || p->dev>=32 || p->fun>=8){valid=FALSE;break;}
    if(((p->bus<<8)|(p->dev<<3)|p->fun)==location){
      if(dest){valid=FALSE;break;}
      dest=p;
    }
    last=p;
    p=p->next;
  }
  if(valid && head->last==last && dest){
    p=dest;
    if(""" + capture_region(width, True) + """)
      *(p(U8 *)+sizeof(CPCIDev)+8+offset_in_file)(""" + data_type + """ *)=value;
  }
""" + unlock + "}"


def inventory_query(f, text):
    """Query only guest-owned CPCIDev fields, never a device or host bus.

    Keep the ISO's failure results and the class lookup's result packing.
    Queries on normal records have no backing storage. An opt-in dump
    on the same allocation can provide additional file bytes.
    """
    if f.name in ("PCIWriteU8", "PCIWriteU16", "PCIWriteU32"):
        return inventory_write(f, text)
    if f.name not in ("PCIReadU8", "PCIReadU16", "PCIReadU32", "PCIClassFind"):
        return text
    # A complete walk validates backlinks and detects malformed or stale
    # records even when an earlier entry matched. The array size bound is
    # the number of distinct (8,5,3)-bit locations the API can represent.
    missing = text[text.index("  else\n    res=") + len("  else\n"):text.index("  LBtr(")].strip()
    failure = missing.split("=")[1].rstrip(";")
    start = text[:text.index("  PUSHFD")] + """
  CPCIDev *head=&port_pci_head,*last=head,*p=head->next;
  I64 remaining=65536,where;
  Bool found=FALSE;
  """ + missing + "\n"
    end = """
    last=p;
    p=p->next;
  }
  if(head->last!=last)return """ + failure + ";\n" + text[text.index("  return res;"):]
    loop = """
  while(p!=head){
    if(!remaining-- || !PortBuffer(p,sizeof(CPCIDev),FALSE) ||
       p->last!=last || p->dev>=32 || p->fun>=8)return """ + failure + ";\n"
    if f.name == "PCIClassFind":
        # CPCIDev carries the base and sub-class only. A nonzero
        # programming interface cannot be inferred from these records.
        packing = text[text.index("    res=c32_ebx.u8[1]"):text.index("  else\n    res=")]
        packing = packing.replace("c32_ebx.u8[1]", "p->bus").replace("c32_ebx", "where")
        return start + """  if(n<0 || class_code<0 || class_code>0xFFFFFF || (class_code&255))return res;""" + loop + """
    if(!found && p->base_code==(class_code>>16) && p->sub_code==((class_code>>8)&255)){
      if(!n){
        where=(p->dev<<3)|p->fun;
    """ + packing + """        found=TRUE;
      }else n--;
    }""" + end
    select = {
        "PCIReadU8": """      if(rg==0)res=p->vendor&255;
      else if(rg==1)res=p->vendor>>8;
      else if(rg==2)res=p->dev_id&255;
      else if(rg==3)res=p->dev_id>>8;
      else if(rg==10)res=p->sub_code;
      else if(rg==11)res=p->base_code;""",
        "PCIReadU16": """      if(rg==0)res=p->vendor;
      else if(rg==2)res=p->dev_id;
      else if(rg==10)res=(p->base_code<<8)|p->sub_code;""",
        "PCIReadU32": """      if(rg==0)res=(p->dev_id<<16)|p->vendor;""",
    }
    width = int(f.name.split("U")[-1]) // 8
    select[f.name] += """
      else if(""" + capture_region(width, False) + """)
        res=*(p(U8 *)+sizeof(CPCIDev)+8+rg)(U""" + str(width*8) + """ *);"""
    return start + """  if(bus<0 || bus>=256 || dev<0 || dev>=32 || fun<0 || fun>=8)return res;""" + loop + """
    if(!found && p->bus==bus && p->dev==dev && p->fun==fun){
      found=TRUE;
""" + select[f.name] + "\n    }" + end
