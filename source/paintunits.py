"""Scope-sensitive lowering for the V5.03 graphics examples."""

import math
import re
from survey import mask, paired
from layouts import Unresolved


def paint_lock(f, body, source):
    """Match the interactive compiler's draw-only lock acquisition.

    A separately compiled helper qualifies only when every call site is
    inside an exclusively installed DrawIt callback. Preserve LBts/LBtr.
    A busy frame returns to WinMgr so the lock owner can run.
    """
    if "Yield" not in body or "LBts" not in body or not re.match(r"\s*U0\b",f.head):
        return body
    code = mask(body)
    spin = re.search(r"\bwhile\s*\(\s*(LBts\s*\(\s*&(\w+)\s*,\s*(\w+)\s*\))\s*\)\s*Yield\s*;",code)
    if not spin or len(re.findall(r"\bYield\b",code))!=1:
        return body
    close = rf"\bLBtr\s*\(\s*&{spin[2]}\s*,\s*{spin[3]}\s*\)"
    if not re.search(close,code[spin.end():]):
        return body
    unit = mask(source)
    braces = paired(unit)
    sites = [m.start() for m in re.finditer(r"\b"+re.escape(f.name)+r"\b",unit)]
    if len(sites)<2 or not re.search(r"\bU0\s+$",unit[:sites[0]]):
        return body
    callback = re.compile(r"\bU0\s+(\w+)\s*\(\s*CTask\s*\*\s*\w*\s*,\s*CDC\s*\*\s*\w*\s*\)\s*\{")
    for cb in callback.finditer(unit):
        uses = [m.start() for m in re.finditer(r"\b"+cb[1]+r"\b",unit)]
        if len(uses)<2 or uses[0]!=cb.start(1) or any(
            not re.search(r"->\s*draw_it\s*=\s*&\s*$",unit[:i]) for i in uses[1:]
        ):
            continue
        if f.name==cb[1] or all(cb.end()<=i<braces[cb.end()-1] and
                re.match(r"\s*\(",unit[i+len(f.name):]) for i in sites[1:]):
            return body[:spin.start()]+f"if ({spin[1]}) return;"+body[spin.end():]
    return body


def bounds_assertions(text, unit):
    """Check numeric bounds during the build, when #defines are in scope."""
    def check(m):
        try:
            bound=unit.integer(m[3])
        except Unresolved:
            return m[0]
        left=math.sqrt(int(m[1])) if m[1] else int(m[2])
        if left>bound:
            raise ValueError("Failed HolyC assertion: "+m[0])
        return ""
    return re.sub(r"(?m)^#assert[ \t]+(?:Sqrt\(([0-9]+)\)|([0-9]+))<=(\w+)[ \t]*$",check,text)


def external_sprite(body):
    """A linked Sprite call with a BP link reads the live guest document.

    Keep the document open across repeated draws. Procedures with early
    returns or other uses of the attachment need a different lifetime.
    """
    if ',BP="' not in body or re.search(r"\b(?:return|throw|goto)\b",mask(body)):
        return body
    use=re.compile(r'Sprite\(\$IB,"[^"]*",BI=\d+,BP="([\w./:~-]+),(\d+)"\$\);')
    matches=list(use.finditer(body))
    if len(matches)!=1:
        return body
    token=matches[0]
    if not mask(body)[token.start():].startswith("Sprite("):
        return body
    begin=f"""
  CDoc *__image_doc=DocRead("{token[1]}");
  if (!__image_doc) return;
  CDocBin *__image=DocBinFindNum(__image_doc,{token[2]});
  if (!__image) {{DocDel(__image_doc);return;}}
"""
    body=body[:token.start()]+"Sprite(__image->data);"+body[token.end():]
    return body.replace("{","{"+begin,1).rstrip()[:-1]+"  DocDel(__image_doc);\n}"


def library(out, scopes, quote):
    """The linked reader keeps the external SpritePut image on disk."""
    from pathlib import Path
    file="Demo/Graphics/SpritePutExt.HC"
    data=Path("T",file).read_text("latin1")
    calls=data[data.rindex("}")+1:]
    fields=("", "", "T:/"+file, "T:/"+file+".Z", data, calls)
    out.write("{"+",".join(map(quote,fields))+f",{len(data)},{scopes[file]},0}},\n")
