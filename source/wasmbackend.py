"""Retarget the V5.03 binary floating-point selectors to Wasm locals."""

import re
import intbackend
import stepbackend
import logicbackend
import intrinsicbackend
import bitbackend
import queuebackend
import branchbackend
import initbackend
import unarybackend
import controlbackend
import mathbackend
import databackend
import addressbackend
import passbackend

OPS = {"ICFAdd": 0xA0, "ICFSub": 0xA1, "ICFMul": 0xA2, "ICFDiv": 0xA3}


def selected(f):
    if passbackend.selected(f):
        return True
    if addressbackend.selected(f):
        return True
    if databackend.selected(f):
        return True
    if mathbackend.selected(f):
        return True
    if controlbackend.selected(f):
        return True
    if unarybackend.selected(f):
        return True
    if initbackend.selected(f):
        return True
    if branchbackend.selected(f):
        return True
    if queuebackend.selected(f):
        return True
    if bitbackend.selected(f):
        return True
    if intrinsicbackend.selected(f):
        return True
    if logicbackend.selected(f):
        return True
    if stepbackend.selected(f):
        return True
    if intbackend.selected(f):
        return True
    if (f.path, f.name) in {
        ("Compiler/BackA.HC","ICMul"), ("Compiler/BackB.HC","ICCmp"),
        ("Compiler/BackFA.HC","ICFCmp")}:
        return True
    return (f.path == "Compiler/BackFA.HC" and f.name == "ICFOp") or (
        f.path == "Compiler/BackFB.HC" and f.name in OPS
    )


def lower(f, body):
    if passbackend.selected(f):
        return passbackend.lower(body)
    if addressbackend.selected(f):
        return addressbackend.lower(f,body)
    if databackend.selected(f):
        return databackend.lower(f,body)
    if mathbackend.selected(f):
        return mathbackend.lower(f,body)
    if controlbackend.selected(f):
        return controlbackend.lower(f,body)
    if unarybackend.selected(f):
        return unarybackend.lower(f,body)
    if initbackend.selected(f):
        return initbackend.lower(body)
    if branchbackend.selected(f):
        return branchbackend.lower(f,body)
    if queuebackend.selected(f):
        return queuebackend.lower(f,body)
    if bitbackend.selected(f):
        return bitbackend.lower(f,body)
    if intrinsicbackend.selected(f):
        return intrinsicbackend.lower(f,body)
    if logicbackend.selected(f):
        return logicbackend.lower(f,body)
    if stepbackend.selected(f):
        return stepbackend.lower(f,body)
    if intbackend.selected(f):
        return intbackend.lower(f,body)
    if not selected(f):
        return body
    if f.name in ("ICCmp","ICFCmp"):
        return compare(body, f.name=="ICFCmp")
    if f.name=="ICMul":
        return multiply(body)
    if f.name == "ICFOp":
        # Keep the original operand ordering logic. IC registers are local
        # indices, and both locals hold the I64 bit representation of an F64.
        order = body[body.index("  if (tmpi->ic_flags"):body.index("  if (cc->flags")]
        order = re.sub(r"\s*alt=(?:TRUE|FALSE);","",order)
        return """{
  CICArg *arg1,*arg2;
""" + order + """
  if (arg1->reg>=128 || arg2->reg>=128 || op<0xA0 || op>0xA3)
    throw('WasmArg');
  ICU24(tmpi,0xBF0020+(arg1->reg<<8));
  ICU24(tmpi,0xBF0020+(arg2->reg<<8));
  ICU8(tmpi,op);
  ICU8(tmpi,0xBD);
}"""
    # Extract the immediate predicates in original evaluation order. Each
    # value is already materialized by the packed emitter. The only move
    # needed for an identity is local.get on the other operand. Neither
    # architecture-specific float stack state nor templates are carried over.
    terms = re.findall(r"if \((tmpi->arg([12])\.type&MDF_IMM[^{}]*?)\) \{",body)
    expected = "12" if f.name in ("ICFMul","ICFAdd") else "2"
    assert "".join(k for _,k in terms)==expected
    assert "ICFOp(cc,tmpi,SLASH_OP_F" in body
    out = ["{", "  if (tmpi->arg1.reg>=128 || tmpi->arg2.reg>=128)throw('WasmArg');"]
    for cond, k in terms:
        other="arg"+str(3-int(k))
        assert "tmpi->"+other+".reg" in body
        out += [f"  if ({cond}) {{",
                f"    ICU16(tmpi,0x20+(tmpi->{other}.reg<<8));",
                "    return;", "  }"]
    out += [f"  ICFOp(cc,tmpi,{OPS[f.name]},buf,rip);","}"]
    return "\n".join(out)


def compare(body, real):
    """Preserve V5.03 chained comparisons across two Wasm operations."""
    # ICF_PUSH_CMP retains the middle value for the following IC_PUSH_CMP.
    # PF_COMPARE is the dedicated shared local for the comparison chain.
    push = re.search(r"if \(tmpi->ic_flags\s*&\s*ICF_PUSH_CMP\)\s+ICPushRegs",body)
    assert push
    selector = ""
    if not real:
        # Original choice between unsigned and signed comparisons also
        # handles an explicit flag on a signed class.
        selector = body[body.rindex("    if (tmpi->ic_class->raw_type"):].split("    ICU16",1)[0]
        assert "is=us;" in selector
    result= "op" if real else "is"
    arg = "ICU24(tmpi,0xBF0020+" if real else "ICU16(tmpi,0x20+"
    guard="op<0x61 || op>0x66" if real else "is<0x51 || is>0x5A"
    return f"""{{
  if (tmpi->arg1.reg>=128 || tmpi->arg2.reg>=128)throw('WasmArg');
  {push[0].split('ICPushRegs')[0].strip()}
    ICU32(tmpi,0x70210020+(tmpi->arg2.reg<<8));
{selector}  if ({guard})throw('WasmArg');
  {arg}(tmpi->arg1.reg<<8));
  {arg}(tmpi->arg2.reg<<8));
  ICU8(tmpi,{result});
  ICU8(tmpi,0xAD);
}}"""


def multiply(body):
    # The original selects one immediate operand, exchanging operands
    # for constant * variable. Wasm signed LEB fits in one byte at
    # -64..63. Outside that range use the existing local.
    select=body[body.index("  if (tmpi->arg1.type&MDF_IMM)"):body.index("    if (tmpi->res.type")]
    select=re.sub(r"\s*alt=(?:TRUE|FALSE);","",select)
    assert "I32_MIN<=i<=I32_MAX" in select
    return """{
  I64 i;
  CICArg *arg1,*arg2;
  if (tmpi->arg1.reg>=128 || tmpi->arg2.reg>=128)throw('WasmArg');
""" + select.replace("I32_MIN<=i<=I32_MAX","-64<=i && i<=63") + """
    ICU16(tmpi,0x20+(arg1->reg<<8));
    ICU16(tmpi,0x42+((i&127)<<8));
  } else {
    ICU16(tmpi,0x20+(arg1->reg<<8));
    ICU16(tmpi,0x20+(arg2->reg<<8));
  }
  ICU8(tmpi,0x7E);
}"""
