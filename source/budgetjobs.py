"""Budget's ISO library units and its keyboard-driven document viewport."""

from pathlib import Path
import re


def units(scopes, quote):
    # Load.HC and Run.HC execute normally. The files named in this list
    # contain only declarations except for DefineLstLoad in Budget.HC.
    loader = Path("T/Apps/Budget/Load.HC").read_text("latin1")
    paths = re.findall(r'(?m)^#include "([^"]+)"', loader)
    assert paths == [
        "BgtStrs",
        "Budget",
        "BgtAccts",
        "BgtEntry",
        "BgtTemplate",
        "BgtFile",
        "BgtMain",
    ]
    rows = []
    for name in paths:
        path = "Apps/Budget/" + name + ".HC"
        raw = Path("T", path).read_bytes()
        assert b"\0" not in raw
        data = raw.decode("latin1")
        actions = ""
        if name == "Budget":
            a = data.index("DefineLstLoad(")
            actions = data[a : data.index(";", a) + 1]
        bits = (1 << len(rows)) - 1
        rows.append(
            "{"
            + ",".join(
                map(
                    quote,
                    [
                        "T:/Apps/Budget/Load.HC",
                        "T:/Apps/Budget/Load.HC.Z",
                        "T:/" + path,
                        "T:/" + path + ".Z",
                        data,
                        actions,
                    ],
                )
            )
            + f",{len(data)},{scopes[path]},{bits}}},"
        )
    Path("sysunits.inc").write_text("\n".join(rows) + "\n")


def adapt(f, s):
    if f.name == "BgtPopUpAcct":
        # A menu without a default starts at its first selectable account.
        s = s.replace(
            "  res=PopUpMenu(doc,DOF_DONT_HOME);",
            "  res=PopUpMenu(doc,ToBool(doc_dft)*DOF_DONT_HOME);",
        )
    if f.name == "BgtRegen":
        s = s.replace("if (pdoc=Fs->put_doc)", 'if (pdoc=FramePtr("BudgetDoc"))')
        s = s.replace("  DocRecalc(doc);", "  DocRecalc(doc);DocTop(doc);")
        s = s.replace(
            "    tmpb=tmpb->next;",
            "    if(!tmpb->doc_e)throw('BudgetMU');tmpb->doc_e->user_data=tmpb;\n    tmpb=tmpb->next;",
            1,
        )
        s = s[: s.index("  ddoc=Fs->display_doc;")] + """
  FramePtrSet("BudgetDoc",doc);
  if(pdoc)DocDel(pdoc);
}"""
    if f.name == "BgtPutKey":
        s = s.replace("PopUpEd(bgt_accts_file,Fs)", "Ed(bgt_accts_file,EDF_WAS_WRITE)")
    if f.name == "Budget":
        s = (
            s[: s.index("  SettingsPush;")].replace(
                "  Cd(dirname);",
                "  if(accts_table)throw('BgtBusy');if(!Cd(dirname))throw('BgtDir');",
            )
            + r"""
  I64 origin,ch,sc,row,first,rows;
  CDocEntry *line;
  FramePtrAdd("BudgetDoc",0);
  StrCpy(view_acct,"BANK");
  BgtRegen;
  origin=PortFormPaint(FramePtr("BudgetDoc"),-1);
  while(TRUE){
    pdoc=FramePtr("BudgetDoc");
    PortFormPaint(pdoc,origin,TRUE);
    "Budget   Viewing %s\n",view_acct;
    "n New   c Copy   t Template   p Periodic   v View   a Accounts\n";
    "Enter edit   Ctrl-Y delete   Esc save   Shift-Esc cancel\n";
    line=pdoc->cur_entry;rows=Fs->win_height-9;
    first=line->y-rows+1;
    line=pdoc->head.next;row=0;
    while(line!=pdoc && row<rows) {
      if (line->type_u8==DOCT_MENU_VAL && line->y>=first) {
        if(line==pdoc->cur_entry)"> ";else "  ";
        "$$FG,%d$$%s$$FG$$\n",line->type.u8[1]&15,line->tag;row++;
      }
      line=line->next;
    }
    ch=GetKey(&sc,FALSE);
    if(ch==CH_ESC || ch==CH_SHIFT_ESC)break;
    if(!ch && (sc&255)==SC_CURSOR_UP) {
      pdoc->cur_entry=pdoc->cur_entry->last;DocFormBwd(pdoc);
    } else if(!ch && (sc&255)==SC_CURSOR_DOWN) {
      pdoc->cur_entry=pdoc->cur_entry->next;DocFormFwd(pdoc);
    } else if(ch) BgtPutKey(pdoc,NULL,ch,sc);
  }
  PortFormPaint(pdoc,origin,TRUE);
"""
            + s[
                s.index("  try\n    if (View)") : s.index("  pdoc=Fs->put_doc;")
            ].replace("if (View)", "if (ch==CH_ESC)")
            + """
  DocDel(FramePtrDel("BudgetDoc"));
  BgtDel;
  Free(bgt_string_file);Free(bgt_accts_file);Free(bgt_data_file);
}"""
        )
    return validate_files(f, s)


def validate_files(f, s):
    # Keep the ISO's packed BE_SIZE and BT_SIZE layouts. Refuse malformed
    # count fields and dangling number-to-string references before copying.
    if f.name == "StrFileRead":
        # Sparse string tables are valid. Verify the array extent fits
        # in a Wasm32 allocation before multiplying by sizeof(U8 *).
        s = s.replace(
            "if (i>max_num) max_num=i;",
            "if(i<0||i>=0x1FFFFFFF){DocDel(doc);throw('BgtStr');}if (i>max_num) max_num=i;",
        )
        s = s.replace(
            "  colors=CAlloc(sizeof(U8)*(max_num+1));",
            """  colors=CAlloc(sizeof(U8)*(max_num+1));
  if(!res||!colors){Free(res);Free(colors);DocDel(doc);throw('BgtStr');}""",
        )
        # Bgt.DATA.Z records refer to immutable string numbers. A duplicate
        # number in Strs.DD.Z would silently relabel every earlier charge.
        # Reject it before transferring this entry or committing any files.
        s = s.replace("      res[doc_e->user_data]=doc_e->tag;", """
      if(res[doc_e->user_data]){
        for(i=0;i<=max_num;i++)Free(res[i]);
        Free(res);Free(colors);DocDel(doc);
        throw('BgtStr');
      }
      res[doc_e->user_data]=doc_e->tag;""")
    if f.name == "BgtDataRead":
        s = s.replace("**s=StrFileRead(bgt_string_file,&max_num);", "**s;")
        a = s.index("  if (ptr=b=FileRead(bgt_data_file,&size)) {")
        b = s.index("    cnt=*ptr(I64 *)++;", a)
        s = s[:a] + """
  s=StrFileRead(bgt_string_file,&max_num);
  b=NULL;
  if(FileFind(bgt_data_file)) {
    ptr=b=FileRead(bgt_data_file,&size);
    if(!b||size<16)goto corrupt;
""" + s[b:]
        a, b, c = s.split("    cnt=*ptr(I64 *)++;")
        s = (
            a
            + """
    cnt=*ptr(I64 *)++;
    if(cnt<0 || cnt>(size-16)/BE_SIZE)goto corrupt;
"""
            + b
            + """
    cnt=*ptr(I64 *)++;
    if(cnt<0 || cnt>(size-16)/(BT_SIZE+BE_SIZE) ||
       size-(ptr-b)!=cnt*(BT_SIZE+BE_SIZE))goto corrupt;
"""
            + c
        )
        for expr, base in [("tmpb->", "tmpb"), ("tmpt->b.", "tmpt")]:
            checks = " || ".join(
                f"{expr}{k}_idx>max_num || !s[{expr}{k}_idx]"
                for k in ("credit", "debit", "desc")
            )
            if base == "tmpt":
                checks += " || tmpt->type<BT_INTERVAL || tmpt->type>BT_ANNUAL || StrLen(tmpt->start_date)>15 || StrLen(tmpt->end_date)>15"
            a = s.index(expr + "credit=StrNew")
            s = (
                s[:a]
                + "if("
                + checks
                + "){Free("
                + base
                + ");goto corrupt;}\n      "
                + s[a:]
            )
        s = s.replace(
            "  BgtAcctsUpdate;",
            """  BgtAcctsUpdate;
  return;
corrupt:
  StrFileArrDel(s,max_num);
  Free(b);
  throw('BgtData');""",
        )
    if f.name == "BgtTemplateExpand":
        s = s.replace(
            "    case BT_INTERVAL:",
            """    case BT_INTERVAL:
      if(!(tmpt->period*0x100000000>=1))throw('BgtDate');""",
        )
    if f.name == "BgtDataWrite":
        s = s.replace(
            "  FileWrite(bgt_data_file,buf,size);",
            "  if(!FileWrite(bgt_data_file,buf,size)){Free(buf);throw('BgtSave');}",
        )
    if f.name == "StrFileWrite":
        s = s.replace(
            "  DocWrite(doc);", "  if(!DocWrite(doc)){DocDel(doc);throw('BgtSave');}"
        )
    if f.name == "Budget":
        s = s.replace(
            "  BgtDataRead;\n  CBgtTemplatesExpand;",
            r"""  try {
    BgtDataRead;
    CBgtTemplatesExpand;
  } catch {
    Fs->catch_except=TRUE;
    BgtDel;
    Free(bgt_string_file);Free(bgt_accts_file);Free(bgt_data_file);
    "Budget data could not be loaded. Files unchanged.\n";
    return;
  }""",
        )
        s = s.replace(
            "  catch\n    PutExcept;",
            r"""  catch {
    Fs->catch_except=TRUE;
    "Budget could not save all files.\n";
  }""",
        )
    return s
