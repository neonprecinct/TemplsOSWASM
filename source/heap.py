"""Lower the V5.03 page, heap and allocation helpers for a single browser thread.

Invoked by build.py with fn, save and unlocked defined. All allocation services
use the CMemBlk pool. The task controllers have static storage on this target.
"""


def lower_heap():
    page = "Kernel/Mem/MemPag"
    control = "Kernel/Mem/HeapCtrl"
    wrappers = "Kernel/Mem/MAllocFree"
    params = Path("T/Kernel/KernelA.HH").read_text("latin1")

    def value(name):
        token = re.search(r"^#define\s+" + name + r"\s+(\S+)", params, re.M)[1]
        if token.startswith("'"):
            return hex(int.from_bytes(token[1:-1].encode("ascii"), "little"))
        return token

    symbols = (
        "MEM_HEAP_HASH_SIZE",
        "MBS_USED_SIGNATURE_VAL",
        "HEAP_CTRL_SIGNATURE_VAL",
    )
    save(
        "heapconstants", "".join(f"#define {name} {value(name)}\n" for name in symbols)
    )

    def function(unit, name):
        code = unlocked(fn(unit, name))
        code = re.sub(r"^#assert.*\n", "", code, flags=re.M)
        return "static " + re.sub(r"\n{3,}", "\n\n", code) + "\n"

    pages = page_links(function(page, "MemPagFree")).replace("bp=NULL", "bp")
    alloc = function(page, "MemPagTaskAlloc")
    alloc = alloc.replace("res=MemPagAlloc(", "res=(CMemBlk*)MemPagAlloc(")
    alloc = alloc.replace(
        "QueIns(res,hc->last_mem_blk)", "heapInsert(res,hc->ring.last)"
    )
    # Keep 8-byte chunk buckets even though a wasm32 pointer is four bytes.
    alloc = alloc.replace("(&hc->heap_hash)(U8 *)+size", "&hc->heap_hash[size/8]")
    alloc = alloc.replace("_uum=uum;", "_uum=&uum->next;")
    release = function(page, "MemPagTaskFree")
    release = release.replace("SysBadFree(m);", "return;")
    release = release.replace("QueRem(m);", "forgetPages(m);\n      heapRemove(m);")
    init = function(control, "HeapCtrlInit")
    init = init.replace("hc=NULL", "hc").replace("task=NULL", "task")
    init = init.replace(
        "  if (!hc)\n    hc=ACAlloc(sizeof(CHeapCtrl));", "  MemSet(hc,0,sizeof(*hc));"
    )
    init = init.replace(
        "QueInit(&hc->next_mem_blk);", "hc->ring.next=hc->ring.last=&hc->ring;"
    )
    init = init.replace("  hc->last_mergable=NULL;\n", "")
    init = re.sub(r"^  hc->next_um=.*\n", "", init, flags=re.M)
    delete = function(control, "HeapCtrlDel")
    delete = delete.replace("&hc->next_mem_blk", "&hc->ring").replace(
        "hc->next_mem_blk", "hc->ring.next"
    )
    delete = delete.replace("Free(hc);", "MemSet(hc,0,sizeof(*hc));")
    save("heappages", pages + alloc + release + init + delete)

    code = ""
    for name in (
        "AMAlloc",
        "CAlloc",
        "ACAlloc",
        "MAllocIdent",
        "AMAllocIdent",
        "MAllocAligned",
        "CAllocAligned",
        "StrNew",
        "AStrNew",
    ):
        f = function(wrappers, name).replace("mem_task=NULL", "mem_task")
        f = f.replace("misalignment=0", "misalignment")
        f = f.replace("MemCpy(", "memcpy(")
        f = f.replace("if (!src)", "if (!heapBase(src))")
        if name in ("MAllocAligned", "CAllocAligned"):
            f = f.replace(
                "  I64 mask",
                """  if(size<0 || size>(I64)sizeof region.arena || alignment<1 ||
      alignment>(I64)sizeof region.arena || (alignment & (alignment-1)) ||
      misalignment<0 || misalignment>(I64)sizeof region.arena)return NULL;
  I64 mask""",
            )
            f = f.replace(
                """,mem_task),
\t*res=(ptr+sizeof(I64)+mask)&~mask+misalignment;""",
                """,mem_task);
  if(!ptr)return NULL;
  U8 *res=(U8*)(U32)((((U64)(U32)ptr+sizeof(I64)+mask)&~mask)+misalignment);""",
            )
            f = f.replace("res(I64 *)[-1]=ptr-res;", "heapAlign(ptr,res,size);")
        else:
            f = re.sub(r"(res=MAlloc\([^;]+;)", r"\1\n    if(!res)return NULL;", f)
        if name == "StrNew":
            f = f.replace(
                "size=StrLen(buf)+1;",
                "size=heapStringSize(buf);\n    if(size<1)return NULL;",
            )
        code += f
    save("heapalloc", code)


lower_heap()
