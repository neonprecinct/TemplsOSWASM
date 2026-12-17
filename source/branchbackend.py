"""BackC assignments, tests and jump tables, using Wasm indices throughout."""

import re
from intrinsicbackend import service


def selected(f):
    return f.path=="Compiler/BackC.HC" and f.name in {
        "ICAssign","ICAndBranch","ICBrBitOps","ICSwitch"}


def lower(f,s):
    return {"ICAssign":assign,"ICAndBranch":mask,"ICBrBitOps":bit,
            "ICSwitch":table}[f.name](s)


def assign(s):
    # The Wasm caller has already converted the right side to the type
    # pointed to. Preserve the original lvalue and result-use decisions.
    # Memory always uses the checked address local, never a folded offset.
    direct=s[s.index("  if (tmpi->ic_flags"):s.index("    ICMov(")]
    result=s[s.index("    if (tmpi->res.type.mode)"):].splitlines()[0]
    indirect=s[s.index("  } else {\n    if (tmpi->arg1.type&MDF_REG)"):]
    indirect=indirect[:indirect.index("      if (!(tmpi1=")]
    assert s.count("tmpi->res.type.mode")==4
    return """{
  I64 target=tmpi->arg1.reg,value=tmpi->arg2.reg,width,id;
  if (target>=128 || value>=128) throw('WasmArg');
"""+direct+"""    ICU16(tmpi,0x20+(value<<8));
    if (tmpi->arg1.type&MDF_REG)
      ICU16(tmpi,0x21+(target<<8));
    else
      ICU16(tmpi,0x24+(target<<8));
"""+result+""" {
      if (tmpi->arg1.type&MDF_REG)
        ICU16(tmpi,0x20+(target<<8));
      else
        ICU16(tmpi,0x23+(target<<8));
    }
"""+indirect+"""      width=tmpi->arg1.disp;
      if (!width || width< -8 || width>8) throw('WasmArg');
      width&=127;
      """+service("tmpi->arg2.disp",["target","width","value","="])+"""
      if (!tmpi->res.type.mode) ICU8(tmpi,0x1A);
    } else
      throw('WasmArg');
  }
}"""


def mask(s):
    # Keep the real swap, override and short-mask selection. Both inputs
    # have already been evaluated. A small mask can be embedded as SLEB.
    pick=s[s.index("  if (tmpi->arg1.type&MDF_IMM)"):s.index("  if (arg1->type.raw_type")]
    test=s[s.index("  i=arg2->disp;"):s.index("    ICMov(")]
    return """{
  U64 i;
  Bool swap,override;
  CICArg *arg1,*arg2;
  if (tmpi->arg1.reg>=128 || tmpi->arg2.reg>=128) throw('WasmArg');
"""+pick+test+"""    ICU16(tmpi,0x20+(arg1->reg<<8));
    ICU8(tmpi,0x42);
    while (i>63) {
      ICU8(tmpi,i&127|128);
      i>>=7;
    }
    ICU8(tmpi,i);
  } else if (swap && override) {
    ICU16(tmpi,0x20+(arg2->reg<<8));
    ICU16(tmpi,0x20+(arg1->reg<<8));
  } else {
    ICU16(tmpi,0x20+(arg1->reg<<8));
    ICU16(tmpi,0x20+(arg2->reg<<8));
  }
  ICU16(tmpi,0x5083);
  if (is==IC_BR_NOT_ZERO) ICU8(tmpi,0x45);
  ICU8(tmpi,0xAD);
}"""


def bit(s):
    # Normalize swapped inputs before selecting the tested byte or word.
    # For a modifying operation the prior bit decides the branch. Keep it
    # below the new value so the same checked writeback path can be used.
    args=s[s.index("  CICArg *arg1="):].splitlines()[0]
    swap=s[s.index("  if (tmpi->ic_flags&ICF_SWAP) {"):]
    pick=swap[swap.index("    if (arg1->type&MDF_IMM && arg1->disp<32) {"):]
    lines=pick.splitlines()
    assert "SwapI64(&arg1,&arg2);" in swap
    return """{
  I64 mask=tmpi->res.disp,r2;
  Bool direct=FALSE;
"""+args+"""
  if (tmpi->ic_flags&ICF_SWAP) SwapI64(&arg1,&arg2);
  if (tmpi->ic_flags & ICF_BY_VAL)
    r2=arg2->reg;
  else
    r2=arg2->disp;
  if (mask<0 || mask>=128 || r2<0 || r2>=128 || r2==mask ||
      arg1->reg>=128) throw('WasmArg');
  if (tmpi->ic_flags&ICF_LOCK && op!=IC_BT) {
    if (op<IC_LBTS || op>IC_LBTC) throw('WasmArg');
    op=op-IC_LBTS+IC_BTS;
  }
"""+lines[0]+"\n"+re.sub(r"op==\w+","op==IC_BT",lines[1])+"""
        direct=TRUE;
      }
    }
  if (direct) {
    // A one-byte TEST can use the mask directly. 64 and 128 need
    // a second signed LEB byte to keep their sign positive.
    if (arg1->disp<0) throw('WasmArg');
    ICU8(tmpi,0x42);
    if (arg1->disp<6)
      ICU8(tmpi,1<<arg1->disp);
    else if (arg1->disp==6)
      ICU16(tmpi,0x00C0);
    else
      ICU16(tmpi,0x0180);
  } else {
    ICU16(tmpi,0x0142);
    if (arg1->type&MDF_IMM && arg1->disp<64) {
      if (arg1->disp<0) throw('WasmArg');
      ICU16(tmpi,0x42+(arg1->disp<<8));
    } else
      ICU16(tmpi,0x20+(arg1->reg<<8));
    ICU8(tmpi,0x86);
  }
  ICU16(tmpi,0x21+(mask<<8));
  ICU16(tmpi,0x20+(r2<<8));
  ICU16(tmpi,0x20+(mask<<8));
  ICU16(tmpi,0x5083);
  if (is==IC_BR_NOT_ZERO) ICU8(tmpi,0x45);
  ICU8(tmpi,0xAD);
  if (op!=IC_BT) {
    ICU16(tmpi,0x20+(r2<<8));
    ICU16(tmpi,0x20+(mask<<8));
    switch (op) {
      case IC_BTS: ICU8(tmpi,0x84); break;
      case IC_BTR: ICU24(tmpi,0x857F42); ICU8(tmpi,0x83); break;
      case IC_BTC: ICU8(tmpi,0x85); break;
      default: throw('WasmArg');
    }
  }
}"""


def table(s):
    # Wasm has its own relative targets: block depths. Reuse the jump
    # table scan, with the validated depths replacing address differences.
    # Emit in bounded batches to respect V5.03's fixed-size ic_body.
    scan=s[s.index("    min=I64_MAX;"):s.index("    if (I8_MIN<=min")]
    scan=scan.replace("i=0;i<lb->range","i=rip;i<rip2")
    scan=scan.replace("lb->jmp_table[i]->addr","targets[i]").replace("==INVALID_PTR",">=1536")
    assert scan.count("targets[i]")==2
    return """{
  I64 i,j,min,max,r=tmpi->arg1.reg,begin=0;
  CCodeMisc *lb=tmpi->ic_data;
  U16 *targets=buf;
  if (!lb || lb(U64)>U32_MAX || MSize(lb)!=sizeof(CCodeMisc) ||
      lb->type!=CMT_JMP_TABLE || lb->range<=0 || lb->range>2048 ||
      rip<0 || rip>=rip2 || rip2-rip>48 || rip2>lb->range+1 ||
      r>=128 || tmpi->arg2.reg>=128 || tmpi->res.reg>=1536 ||
      !(tmpi->arg2.type&MDF_IMM) || tmpi->arg2.disp!=lb->range ||
      !targets || targets(U64)>U32_MAX || MSize(targets)!=2*(lb->range+1) ||
      targets[lb->range]!=tmpi->res.reg ||
      tmpi->ic_cnt>IC_BODY_SIZE-111) throw('WasmArg');
"""+scan+"""  if (min<0 || max>=1536) throw('WasmArg');
  if (!rip) {
    // Even switch[expr] needs an unsigned 64-bit guard because
    // i32.wrap_i64 alone would send a bad index to a valid label.
    ICU16(tmpi,0x20+(r<<8));
    ICU16(tmpi,0x20+(tmpi->arg2.reg<<8));
    ICU16(tmpi,0x0D5A);
    j=tmpi->res.reg;
    if (j<128) ICU8(tmpi,j);
    else ICU16(tmpi,j&127|128|((j>>7)<<8));
    ICU16(tmpi,0x20+(r<<8));
    ICU16(tmpi,0x0EA7);
    j=tmpi->arg2.disp;
    if (j<128) ICU8(tmpi,j);
    else ICU16(tmpi,j&127|128|((j>>7)<<8));
  }
  if (max<128) {
    for (i=rip;i<rip2;i++)
      ICU8(tmpi,targets[i]);
  } else {
    for (i=rip;i<rip2;i++) {
      j=targets[i];
      if (j<128) ICU8(tmpi,j);
      else ICU16(tmpi,j&127|128|((j>>7)<<8));
    }
  }
}"""
