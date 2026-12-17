"""Retarget BackC's circular queue selectors to checked Wasm loads/stores."""

import re
from intrinsicbackend import service

NAMES=("ICQueInit","ICQueIns","ICQueInsRev","ICQueRem")


def selected(f):
    return f.path=="Compiler/BackC.HC" and f.name in NAMES


def access(dest,offset,src,load):
    # next is the first packed pointer, last the second. Wasm locals hold
    # byte offsets in the page's memory, with each guest pointer eight bytes.
    assert offset in ("0","sizeof(U8 *)")
    base=src if load else dest
    text=service("tmpi->ic_data" if load else "tmpi->res.disp",
                 [base,"width"] if load else [base,"width",src,"="])
    if offset!="0":
        pos=text.index("\n",text.index("ICU16(tmpi,0x20+"))
        text=text[:pos]+"\n    ICU24(tmpi,0x7C0842);"+text[pos:]
    if load:
        text+="\n    ICU16(tmpi,0x21+("+dest+"<<8));"
    else:
        text+="\n    ICU8(tmpi,0x1A);"
    return text


def lower(f,s):
    # Original operand ordering, including the overlap check for a
    # two-argument insertion. Use the IC's spare local indices for copies.
    a=s.index("  if (tmpi->arg")
    b=s.index("\n  ICMov(",a)+1
    setup=s[a:b]
    setup=re.sub(r"tmpi->arg2.reg!=\w+","tmpi->arg2.reg!=tmpi->arg1.disp",setup)
    def copy(m):
        i=m[1]
        return f"""r{i}=tmpi->arg{i}.disp;
    ICU16(tmpi,0x20+(tmpi->arg{i}.reg<<8));
    ICU16(tmpi,0x21+(r{i}<<8));"""
    setup,n=re.subn(r"ICMov\([^;]*tmpi->arg(\d).type,[^;]+;\s*r\d=\w+;",copy,setup)
    assert n==(2 if f.name in ("ICQueIns","ICQueInsRev") else 1)
    # Lower the remaining typed link moves in their original order.
    # A loaded pointer is kept in a scratch local until all stores finish.
    moves=s[b:]
    if f.name=="ICQueRem":
        moves=moves[:moves.index("  ICU24(")]
    regs={"r1":"r1","r2":"r2"}
    out=[]
    for move in re.findall(r"ICMov\(([^;]+)\);",moves):
        _,target,dest,doff,source,src,soff,_=move.split(",")
        if target=="MDF_REG+RT_I64":
            assert source=="MDF_DISP+RT_I64" and doff=="0" and dest not in regs
            regs[dest]="next" if soff=="0" else "last"
            out.append(access(regs[dest],soff,regs[src],True))
        else:
            assert target=="MDF_DISP+RT_I64" and source=="MDF_REG+RT_I64" and soff=="0"
            out.append(access(regs[dest],doff,regs[src],False))
    if f.name=="ICQueRem":
        # Replace the native tail by the two circular-list invariants:
        # predecessor.next=successor and successor.last=predecessor.
        out.extend([access("last","0","next",False),
                    access("next","sizeof(U8 *)","last",False)])
    assert len(out)==dict(zip(NAMES,(2,5,5,4)))[f.name]
    return """{
  I64 r1,r2,next=tmpi->res.reg,last=next+1,width=8,id;
  if (last>=128 || tmpi->arg1.reg>=128 || tmpi->arg2.reg>=128 ||
      tmpi->arg1.disp<0 || tmpi->arg1.disp>=128 ||
      tmpi->arg2.disp<0 || tmpi->arg2.disp>=128) throw('WasmArg');
"""+setup+"    "+"\n    ".join(out)+"\n}"
