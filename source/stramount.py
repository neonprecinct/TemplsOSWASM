"""Mounted Kernel/StrA.HC. Replace seven register-call exports at build time."""

import re


def adapt(raw):
    start = raw.index("asm {")
    end = raw.index("//These bitmaps")
    block = raw[start:end]
    assert raw.count("asm {") == 1 and block.count("_extern ") == 7
    signatures = dict(re.findall(r"_extern _\w+ ((?:I64 |U8 \*|U0 )(\w+)\([^;]+\));", block))
    names = ["StrCmp", "StrICmp", "StrNCmp", "StrNICmp", "StrMatch", "StrIMatch", "StrCpy"]
    assert list(signatures.values()) == names
    bodies = []
    for declaration, name in signatures.items():
        assert "_" + name.upper() + "::" in block
        if name == "StrCpy":
            body = """
  if (!dst) return;
  if (!src) {*dst=0;return;}
  while (*src) *dst++=*src++;
  *dst=0;
"""
        elif name.endswith("Cmp"):
            # The ISO compares unsigned bytes and returns a sign. Fold
            # only ASCII a..z, preserving bytes above the ASCII range.
            limit = "n--" if "N" in name else "TRUE"
            body = """
  U8 a,b;
  while (""" + limit + """) {
    a=*st1++;b=*st2++;
    if (a!=b) {
      if (a<b) return -1;
      return 1;
    }
    if (!a) break;
  }
  return 0;
"""
        else:
            body = """
  I64 i;
  U8 a,b;
  if (!needle || !haystack_str) return NULL;
  if (!*needle) return haystack_str;
  while (*haystack_str) {
    i=0;
    while (needle[i]) {
      a=needle[i];b=haystack_str[i];
      if (a!=b) break;
      i++;
    }
    if (!needle[i]) return haystack_str;
    haystack_str++;
  }
  return NULL;
"""
        if "I" in name:
            body = body.replace("if (a!=b)", "a=ToUpper(a);b=ToUpper(b);if (a!=b)")
        bodies.append(declaration + "\n{" + body + "}\n")
    replacement = "".join(bodies)
    pad = block.count("\n") - replacement.count("\n")
    assert pad >= 0
    # Preserve the ISO locations for later definitions. The initial
    # PutHex store through a call needs an explicit pointer in Wasm.
    prefix = raw[:start].replace("I64 num;I64 width", "I64 num,I64 width")
    prefix = prefix.replace("*StrPrintHex(buf,num,width)=0;",
                            "if (width<0) return; U8 *end=StrPrintHex(buf,num,width); *end=0;")
    return prefix + replacement + "\n" * pad + raw[end:]
