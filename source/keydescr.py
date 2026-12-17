"""Retain the ISO descriptor paths for the modal editor and home bindings."""

from pathlib import Path
import re


def describe(put_key):
    # DocEd runs the actual command cases in the browser task. For the
    # separate SCF_KEY_DESC pass, emit only their original KeyDescSet
    # branches. Requesting help must never run an editor command.
    src=Path("T/Adam/DolDoc/DocPutKey.HC").read_text("latin1")
    blocks=dict(re.findall(r'(?ms)^\s*case CH_CTRL([A-Z]):(.*?)(?=^\s*case |\Z)',src))
    def labels(text):
        return re.findall(r'KeyDescSet\("[^"]+"\);',text)
    def pair(text):
        on,off=labels(text)
        return "if(sc&SCF_SHIFT)"+on+"else "+off
    cases=[]
    for ch in "ABCDFGIKLMOPRSTUVWXYZ":
        text=blocks[ch]
        if ch in "KLMOSTUWZ":
            body=pair(text)
        elif ch=="I":
            # CH_CTRLI and Tab share a character, but different keys.
            body="if((sc&255)!=SC_TAB){"+pair(text)+"}"
        elif ch=="P":
            # The first description is the exit action from either
            # script mode. At the shell show the normal entry actions.
            body=pair("".join(labels(text)[-2:]))
        else:
            body="if(!(sc&SCF_SHIFT))"+labels(text)[-1]
        cases.append("    case CH_CTRL"+ch+":"+body+"break;")
    keys=[]
    fkeys=src[src.index("case SC_F1...SC_F10:"):src.index("case SC_F1:")]
    keys.append("    case SC_F1...SC_F10:"+pair(fkeys)+"break;")
    for key in ("SC_CURSOR_LEFT","SC_CURSOR_RIGHT"):
        text=src.split("case "+key+":",1)[1].split("case ",1)[0]
        keys.append("    case "+key+":"+labels(text)[0]+"break;")
    # Expose the cursor and function keys routed by the editor. Leave
    # unsupported branches out. KeyMapFamily suppresses Char descriptions.
    plain=[]
    for key in ("SC_CURSOR_DOWN","SC_END","SC_CURSOR_UP","SC_HOME","SC_PAGE_DOWN",
                "SC_PAGE_UP","SC_CURSOR_LEFT","SC_CURSOR_RIGHT","SC_F1","SC_F2","SC_F3","SC_F4","SC_F5","SC_F6","SC_F7"):
        text=src.split("case "+key+":",1)[1].split("case ",1)[0]
        plain.append("    case "+key+":"+pair("".join(labels(text)[-2:]))+"break;")
    # Browser editor accelerators for Ctrl-L and Ctrl-T.
    for key,ch in (("SC_F8","L"),("SC_F9","T")):
        plain.append("    case "+key+":"+pair(blocks[ch])+"break;")
    # Preserve the priority-ordered handler chain during description
    # queries. The modal editor supplies the default DolDoc handler.
    chain=put_key[put_key.index("      while (tmpk!="):put_key.index("\n    }\n  }")]
    # MakeDoc registers KDDocPutKey on a cold source boot. Its
    # DocPutKey descriptor path delegates to this very routine. Run
    # the lowered DolDoc description cases below once, after the other
    # registered handlers have had the opportunity to claim the chord.
    chain=chain.replace("if ((!(sc&SCF_KEY_DESC)",
                        "if (tmpk->put_key!=&KDDocPutKey && (!(sc&SCF_KEY_DESC)")
    assert "&KDDocPutKey" in chain
    # KeyDescSet normally records Caller. For registered handlers the
    # queue already owns the exact callback identity (including a
    # cold-installed HomeKeyPlugIns) used by SrcEdLink.
    chain=chain.replace("  break;","  {if(*keydev.desc)keydev.hndlr=tmpk->put_key;return;}")
    acct=Path("T/Demo/AcctExample/HomeKeyPlugIns.HC").read_text("latin1")
    pick=pair(acct.split("case SC_F8:",1)[1].split("return TRUE;",1)[0])
    undo=labels(src.split("case CH_BACKSPACE:",1)[1])[0]
    return """{
  CKeyDevEntry *tmpk;
  if(!(ch||sc) || Bt(&Fs->display_flags,DISPLAYf_SILENT))return;
  if(!(sc&SCF_KEY_DESC)){if(ch)PutChars(ch);return;}
  *keydev.desc=0;
  keydev.hndlr=NULL;
  tmpk=keydev.put_key_head.next;
"""+chain+"""
  if(sc&SCF_ALT) {
    if(sc&SCF_CTRL)return;
    if(MyPutKey(ch,sc)) {
      if(*keydev.desc)keydev.hndlr=&MyPutKey;
      return;
    }
    if(ch==CH_BACKSPACE && !(sc&SCF_SHIFT))"""+undo+"""
    if((sc&255)==SC_F8){
      """+pick+"""
      keydev.hndlr=NULL;
      return;
    }
  }else if(sc&SCF_CTRL){
    switch(ch){
"""+'\n'.join(cases)+"""
      case 0:
        switch(sc&255){
"""+'\n'.join(keys)+"""
        }
        break;
    }
  } else if(!ch){
    switch(sc&255){
"""+'\n'.join(plain)+"""
    }
  }
  if(*keydev.desc)keydev.hndlr=&DocPutKey;
}"""


def lower(f, s):
    if f.path=="Kernel/KeyDev.HC" and f.name=="PutKey":
        return describe(s)
    if f.path=="Adam/Training.HC" and f.name=="KeyMapKeyMStrPrint":
        # The account picker is a waiting function. Do not coerce it to
        # a synchronous callback just to read its source location.
        from homekeys import ACCOUNT_KEYS
        src=Path("T",ACCOUNT_KEYS).read_text("latin1")
        line=src[:src.index("Bool MyPutKey(")].count("\n")+1
        link=f"FL:T:/{ACCOUNT_KEYS},{line}"
        # Ctrl-Alt-Esc points at &User. Its waiting signature likewise
        # cannot be used as a synchronous handler by the key map.
        task=Path("T/Kernel/KTask.HC").read_text("latin1")
        line=task[:task.index("CTask *User(")].count("\n")+1
        user=f"FL:T:/Kernel/KTask.HC,{line}"
        return s.replace("  st2=SrcEdLink(fp_hndlr,256);",
            '  if(!fp_hndlr && sc&SCF_ALT && (sc&255)==SC_F8)st2=StrNew("'+link+'");\n'
            '  else if(sc&SCF_CTRL && sc&SCF_ALT && (sc&255)==SC_ESC)st2=StrNew("'+user+'");\n'
            '  else st2=SrcEdLink(fp_hndlr,256);')
    if f.path=="Adam/Training.HC" and f.name=="KeyMapFamily2":
        # The active page can query its registered help text inline.
        # No polling delay or keyboard message to a separate task.
        a=s.index("      if (task==Fs)")
        b=s.index("    }\n    if (*keydev.desc",a)
        return s[:a]+"      PutKey(arg1,arg2);\n"+s[b:]
    return s
