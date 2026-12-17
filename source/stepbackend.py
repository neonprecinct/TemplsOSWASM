"""V5.03's prefix and postfix selectors with Wasm local operands."""

import re

def selected(f):
    return ((f.path == "Compiler/BackB.HC" and f.name in ("ICPreIncDec","ICPostIncDec",
                                                "ICDerefPostIncDec","ICAssignPostIncDec")) or
            (f.path == "Compiler/BackFB.HC" and f.name in ("ICFPreIncDec","ICFPostIncDec")))


# Direct operands use their Wasm local. An indirect value has already been
# read once through the checked memory service, into the local named by disp.
CHECK = """
  if ((op!=IC_ADD && op!=IC_SUB) || tmpi->arg1.reg>=128 ||
      tmpi->arg1.disp<0 || tmpi->arg1.disp>=128 || tmpi->res.reg>=128)
    throw('WasmArg');
"""


def integer(s):
    # Preserve both addressing decisions, the original position of each
    # result move and both tests for element-sized pointer increments.
    # The accumulator is the current Wasm local. The temporary holding the
    # address of an indirect lvalue must survive until checked writeback.
    assert s.count("ICSlashOp(")==2 and s.count("ICAddSubEctImm(")==2
    assert s.count("if (tmpi->res.type.mode)")==2
    start=s.index("  I64 r;")
    s=s[start:].replace("  if (tmpi->ic_flags & ICF_BY_VAL) {", CHECK+"""
  if (tmpi->ic_flags & ICF_BY_VAL) {
    r=tmpi->arg1.reg;""")
    s,n=re.subn(r'ICMov\(tmpi,MDF_REG[^;]+;\s*r=[^;]+;', "r=tmpi->arg1.disp;",s)
    assert n==1
    s,n=re.subn(r'ICMov\(tmpi,tmpi->res.type,[^;]+;', """{
      ICU16(tmpi,0x20+(r<<8));
      ICU16(tmpi,0x21+(tmpi->res.reg<<8));
    }""",s)
    assert n==2
    s=s.replace("  I64 r;", "  I64 r,w=RT_I64;").replace(CHECK,CHECK+"""
  if (!tmpc->ptr_stars_cnt && tmpi->arg1_type_pointed_to)
    w=tmpi->arg1_type_pointed_to;
  if (w<RT_I8 || w>RT_U64) throw('WasmArg');
""")
    return arithmetic(s, "tmpc->ptr_stars_cnt")


def arithmetic(s, pointer):
    # The pointer addition itself uses the BackA immediate selector. Take
    # the signed difference from the unmodified original to pass to the same
    # checked offset service as indexing. Its first two operands (service
    # number and base) have been put on the stack by the calling emitter.
    test="if ("+pointer+") " if pointer else ""
    finish="""
      """+test+"""{
        ICU16(tmpi,0x20+(r<<8));
        ICU8(tmpi,0x7D);
        ICU16(tmpi,0x0142);
        ICU32(tmpi,0x00420042);
        ICU16(tmpi,0x0042);
        ICU16(tmpi,0x0010);
      }
      ICU16(tmpi,0x21+(r<<8));
    }"""
    s=re.sub(r'ICAddSubEctImm\([^;]+;', """{
      ICAddSubEctImm(tmpi,MDF_REG+RT_I64,r,0,
                     MDF_REG+RT_I64,r,0,tmpc1->size,op,rip);"""+finish,s)
    # Fused pointer operations always update a full-width address.
    # Scalar steps preserve the signedness and width of their storage.
    width = "w" if pointer else "RT_I64"
    s=re.sub(r'ICSlashOp\([^;]+;', """{
      ICSlashOp(tmpi,MDF_REG+"""+width+""",r,0,op,rip);"""+finish,s)
    return "{\n"+s


def floating(s,post):
    # A floating value is an I64 payload in each Wasm local. The two moves
    # surrounding the arithmetic become local.get/set. Postfix saves the
    # original with local.tee at the two original conditional move sites.
    s=s[s.index("  if (tmpi->ic_flags & ICF_BY_VAL)"):]
    parts=re.split(r'ICMov\([^;]+;',s)
    assert len(parts)==(9 if post else 7)
    assert s.count("ICCopyTemplate(")==2
    out=parts[0]
    for slot in ("tmpi->arg1.reg","tmpi->arg1.disp"):
        out+="ICU16(tmpi,0x20+("+slot+"<<8));"+parts.pop(1)
        if slot.endswith("disp"):
            # The address-to-local load is already complete in this mode.
            out+=parts.pop(1)
        if post:
            out+="ICU16(tmpi,0x22+(tmpi->res.reg<<8));"+parts.pop(1)
        out+="ICU16(tmpi,0x21+("+slot+"<<8));"+parts.pop(1)
    assert len(parts)==2
    result="tmpi->res.reg" if post else "r"
    out+="ICU16(tmpi,0x20+("+result+"<<8));"+parts[1]
    if not post:
        out=out.replace("if (tmpi->ic_flags & ICF_BY_VAL) {",
                        "if (tmpi->ic_flags & ICF_BY_VAL) {\n    r=tmpi->arg1.reg;")
        out=out.replace("} else {","} else {\n    r=tmpi->arg1.disp;")
    out=re.sub(r'ICCopyTemplate\([^;]+;',"""ICU8(tmpi,0xBF);
    ICU8(tmpi,0x44);
    ICU64(tmpi,0x3FF0000000000000);
    if (op==IC_ADD)
      ICU8(tmpi,0xA0);
    else
      ICU8(tmpi,0xA1);
    ICU8(tmpi,0xBD);""",out)
    return "{\n  I64 r;"+CHECK+out


def lower(f,s):
    if f.name in ("ICDerefPostIncDec","ICAssignPostIncDec"):
        import fusedbackend
        return fusedbackend.lower(s,f.name=="ICAssignPostIncDec")
    return floating(s, f.name=="ICFPostIncDec") if f.name.startswith("ICF") else integer(s)
