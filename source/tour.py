"""Specialize original V5.03 .IN input-filter tasks as foreground HolyC.
The source table is used only when all bytes match a mounted ISO script.
"""
from pathlib import Path
import re

BASE = "Misc/Tour/"
LESSONS = (1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12)

def menu(s):
    popup=s[s.index("public I64 PopUpTourPart()"):s.index("U0 TourMenu()")]
    popup=popup.replace("public ","").replace(
        'i=PopUpPrint("WinMax;DocMenu(0x%X,0);",doc);','i=DocMenu(doc,0);')
    # A text form lays out one button per line in place of pixel CM
    # positioning. Do not offer lessons without a working continuation.
    def button(m):
        ident = m[2]
        if ident != "DOCM_CANCEL" and int(ident) not in LESSONS:
            return ""
        return m[0].replace("$$CM+LX,4,4$$",r"\n")
    popup=re.sub(r'(?m)^[ \t]*"\$\$CM\+LX,4,4\$\$(.*?)LE=(\d+|DOCM_CANCEL)\$\$.*$',button,popup)
    popup=popup.replace("TempleOS Tours$$FG$$",r"TempleOS Tours$$FG$$\nParts 1 and 2 cover the first steps.\nTab selects. Space opens.\nShift-Esc exits.")
    # Original TourMenu starts the chosen .IN file. InFile posts the
    # next module to the same task after this menu releases its document.
    loop=s[s.index("U0 TourMenu()"):s.index('  tour_task=Fs;')]
    # A .IN restart after a lesson is a continuation of TourMenu's
    # original loop. Clear once per invocation. The menu borrows the
    # foreground terminal here so restore its layout before leaving it.
    start=re.search(r'^"(DocClear;WinMax;)\\n";$',s,re.M)[1]
    loop+='  I64 layout=PortWindowMode;\n  if(!PortTourReturn){'+start+'}else WinMax;\n'
    loop+=s[s.index("    Cd(__DIR__);"):s.index("    if (LBtr(")]
    loop+=s[s.index("    i=PopUpTourPart;"):s.index("      if (!LBts(")]
    loop=loop.replace("    if (i>0)", "    if(!layout)WinTileVert;\n    if(layout==1)WinTileHorz;\n    if (i>0)")
    loop+=s[s.index('      StrPrint(buf,"Tour%X'):s.index("    } else\n      break;")].replace("ExeFile(buf);","InFile(buf);")
    loop+='  } else {Cd;Dir;}\n}\n'
    return popup+loop+'TourMenu;\n'

def put(s):
    # The foreground task and the input filter share a screen. Print
    # directly to its document, retaining the original DolDoc text.
    block=s[s.index("U0 TourPut(U8"):s.index("public I64 PopUpTourPart()")]
    header=block[:block.index("{")]
    print_line=next(x for x in block.splitlines() if 'DocPrint(doc,"%s",st);' in x)
    return header+'{\n'+r"""
  if(wait_okay && StrMatch("$$LK+PU",st)){PopUpOk(st);return;}
""" +print_line.replace('DocPrint(doc,','Print(')+r'''
  if(wait_okay)PopUpOk("Okay");
}
'''

def type_check(s):
    # InGetStr originally waits in the input task while TourPutTask
    # watches Escape. Both now share one resumable keyboard read.
    line=next(x for x in s.splitlines() if "ch==CH_ESC||ch==CH_SHIFT_ESC" in x)
    stop=line[line.index("ch==CH_ESC"):line.index(")) {")]
    data=Path("T/Adam/InFile.HC").read_text("latin1")
    body=data[data.index("U0 InGetStr("):data.index("public U0 InPrint")].rstrip()
    return (body.replace("U0 InGetStr","Bool TourGetStr")
            .replace("ch=GetKey(&sc,FALSE);","ch=GetKey(&sc,FALSE);\n    if("+stop+")return FALSE;")
            .replace("PopUpOk(buf);",'Print("\\n%s\\n",buf);')[:-1]+"  return TRUE;\n}\n")

VIEWER = r'''
U0 TourView()
{
  I64 ch,sc;
  if(!ScanKey(&ch,&sc))return;
  while(PortViewerKey(ch,sc))
    ch=GetKey(&sc,FALSE);
}
'''

def key_check(name,alternate=None):
    # The auxiliary TourPutTask dealt with cancellation concurrently in
    # the live CD. Put that same escape test at the keyboard wait instead.
    data=Path("T/Adam/InFile.HC").read_text("latin1")
    src=Path("T",BASE+"Tour.IN").read_text("latin1")
    stop=re.search(r"(ch==CH_ESC\|\|ch==CH_SHIFT_ESC)",src)[1]
    start=data.index("InGet"+name+"(")
    body=data[start:data.index("\n}",start)+2]
    body=body.replace("InGet","Bool TourGet",1)
    body=body.replace("ch=GetKey(&sc);","ch=GetKey(&sc);\n    if("+stop+")return FALSE;")
    body=body.replace("PopUpOk(buf);",'Print("\\n%s\\n",buf);')
    if name=="Char":
        if alternate:
            # Accept an editor function key when the browser retains the
            # Ctrl chord. Do not change the key used in other exercises.
            expected,scan=alternate
            body=body.replace("ch=GetKey(&sc);", "ch=GetKey(&sc);\n    if(accepted=="+expected+" && !ch && !(sc&(SCF_CTRL|SCF_ALT|SCF_SHIFT)) && (sc&255)=="+scan+")ch=accepted;")
        # This exercise has exactly one accepted character.
        body=body.replace("TourGetChar(...)","TourGetChar(I64 accepted)")
        body=body.replace("argc","1").replace("argv[i]","accepted").replace("return ch;","return TRUE;")
    else:
        body=body.replace("I64 sc_mask=0xFF|SCF_SHIFT|SCF_CTRL|SCF_ALT","I64 sc_mask")
        body=body[:-1]+"  return TRUE;\n}"
    return body+"\n"

# Use the same guest DolDoc link data while an instruction is waiting for
# F1/Enter. The link is an optional detour. Returning resumes this step.
LINK_STEP = r"""
Bool TourLinkedStep(U8 *body,U8 *footer,I64 scan)
{
  CDoc *doc=DocNew;
  CDocEntry *entry;
  I64 ch,sc,origin;
  U8 *target;
  Bool ok=FALSE;
  doc->flags|=DOCF_FORM;
  DocPrint(doc,"%s%s",body,footer);
  doc->cur_entry=doc;
  origin=PortFormPaint(doc,-1);
  while(TRUE) {
    PortFormPaint(doc,origin);
    ch=GetKey(&sc,FALSE);
    if(ch==CH_ESC || ch==CH_SHIFT_ESC)break;
    entry=doc->cur_entry;
    if(ch==CH_SPACE && entry!=doc && (target=DocEntryLink(doc,entry))){
      Ed(target);
      Free(target);
      doc->cur_entry=doc;
    }else if(ch=='\t'){
      doc->cur_entry=entry->next;
      DocFormFwd(doc);
    }else if((sc&(0xFF|SCF_SHIFT|SCF_CTRL|SCF_ALT))==scan){
      if(scan==SC_F1)Msg(MSG_KEY_DOWN,ch,sc);
      ok=TRUE;
      break;
    }else if((sc&255)!=SC_SHIFT && (sc&255)!=SC_ALT && (sc&255)!=SC_CTRL)
      DocPrint(doc,"\nPress the indicated key.");
  }
  PortFormPaint(doc,origin,TRUE);
  DocDel(doc);
  return ok;
}
"""

def inline_links(body):
    # Decode embedded source widgets just as DocPlain does for source
    # text. SIF leaves the prompt's Continue/OKAY button as default.
    body=re.sub(r'\$(?:LK\+PU|TX\+L\+PU\+UL),"([^"]+)",A="([^"]+)"\$',
                lambda m:r'$$LK+PU+UL+SIF,\"'+m[1]+r'\",A=\"'+m[2]+r'\"$$',body)
    return body.replace('$$TX+L+PU+UL,','$$LK+PU+UL+SIF,')

def help_step(s):
    # The tutorial's ACTask popup and input task now share one foreground
    # continuation. A sample uses the real browser-updated kbd.scan_code,
    # the same V5.03 KeyMapFamily output and the original one-second test.
    body=s[s.index('TourPut('):s.index('InGetKey(SC_F1);')]
    body=inline_links(body).strip()[len("TourPut("):-2]
    prologue=s[s.index("U0 RevealPopUpHelp"):s.index("    old_key_desc=")]
    prologue=prologue.replace("U0 RevealPopUpHelp","Bool RevealPopUpHelp")
    # A terminal link supplies the actual FL path for the selected handler.
    # Ed runs on this task so that Shift-Esc can return to the key lesson.
    poll=r"""
Bool TourPoll()
{
  I64 msg,a,b;
  U8 *st;
  while(msg=ScanMsg(&a,&b,(1<<MSG_KEY_DOWN)|(1<<MSG_MS_L_DOWN))){
    if(msg==MSG_KEY_DOWN && (a==CH_ESC || a==CH_SHIFT_ESC))return FALSE;
    if(msg==MSG_MS_L_DOWN && (st=PortKeyLink(a,b))){
      Snd;
      Ed(st);
      Free(st);
    }
  }
  return TRUE;
}
"""
    # Retain the modifier-family selection in ACTaskCtrl and ACTaskAlt.
    # The descriptors are collected synchronously in this activation,
    # so restore the task's inhibit bit before yielding to the browser.
    ac=Path("T/Adam/AutoComplete/ACTask.HC").read_text("latin1")
    start=ac.index("KeyMapFamily(",ac.index("U0 ACTaskCtrl"))
    end=ac.index("U0 ACTaskEndCB",start)
    mixed,extra,ctrl,alt=re.findall(r'(?:KeyMapFamily|KeyMapCtrlAltFamily)\(.*?\);',ac[start:end],re.S)
    branch=('''    if(scf&SCF_CTRL) {
      if(scf&SCF_ALT) {
        '''+mixed+extra+'''
      } else '''+ctrl+'''
    } else '''+alt).replace("original_focus_task","Fs").replace("sc&SCF_SHIFT","scf&SCF_SHIFT")
    hold=s[s.index("    while (kbd.scan_code"):s.index("    LBEqu(")]
    hold=hold.replace("      Sleep(1);", "    {if(!TourPoll)return FALSE;Sleep(16);}",1)
    hold=hold.replace("    t0=tS;", """    t0=tS;
    old_key_desc=LBtr(&Fs->win_inhibit,WIf_SELF_KEY_DESC);
"""+branch+"""
    LBEqu(&Fs->win_inhibit,WIf_SELF_KEY_DESC,old_key_desc);
""")
    hold=hold.replace("      ScanKey(,,TRUE);","      if(!TourPoll){Snd;return FALSE;}").replace("Sleep(1);","Sleep(16);")
    hold+=s[s.index("    Snd;\n  } while"):s.index("\n}\n\nRevealPopUpHelp")]+'\n  return TRUE;\n}\n'
    steps=re.findall(r'(?m)^RevealPopUpHelp\((.+)\);',s)
    assert len(steps)==6
    return LINK_STEP+key_check("Key")+poll+prologue+hold+r"""
U0 TourHelp()
{
  I64 ch,sc;
  if(!TourLinkedStep("""+body+r""",
    "Shift-Esc continues to keyboard help. Esc also works.\n",SC_F1))return;
  if(!ScanKey(&ch,&sc))return;
  while(PortViewerKey(ch,sc))ch=GetKey(&sc,FALSE);
  "Escape ends the key exercise. Release each chord after the beep.\n";
"""+''.join('  if(!RevealPopUpHelp('+mask+'))return;\n' for mask in steps)+'}\nTourHelp;\n'

def directory_widgets():
    # The shell paints directory links directly into its display document.
    # Make an editable DolDoc rendition of the same directory for Ctrl-T,
    # using the ISO Dir fields and the no-line-number link formats.
    src=Path("T/Kernel/BlkDev/DskDirB.HC").read_text("latin1")
    row=src[src.index("I64 Dir("):src.index("Bool DirMk(")]
    fmt=Path("T/Kernel/BlkDev/DskDirA.HC").read_text("latin1")
    def link(tag,args):
        template=next(line.strip() for line in fmt.splitlines() if tag in line and args in line)
        return "DocPrint(doc,"+template[:-1].replace(args,"tmpde1->name,tmpde1->full_name")+");"
    file_link=link(r'A=\"FI:',"filename,full_name")
    dir_link=link("$$MA,T=","dirname,full_name")
    header=next(line.strip() for line in row.splitlines() if "$$MA,T=" in line)
    cols=next(line.strip() for line in row.splitlines() if line.strip().startswith('"DATE_'))
    fields=row[row.index("      while (tmpde1)"):row.index("\tif (tmpde1->attr")]
    fields=fields[:fields.index("\tif (full)")]+fields[fields.index("\t  Date2Struct"):fields.index("\n\t}")]
    fields=fields.replace('"%02d/', 'DocPrint(doc,"%02d/').replace("csize,tmpde1->size;","csize,tmpde1->size);")
    return r"""
U0 TourDirectory(CDoc *doc)
{
  CDirEntry *tmpde1=FilesFind("*"),*tmpde2;
  U8 *st=DirCur;
  CDateStruct ds;
  I64 csize=0xFFFF,c=0xFFFF,res=0;
"""+row[row.index("//Find max columns"):row.index('      "$$MA')]+"""
  DocPrint(doc,"""+header[:-1]+""");
  Free(st);
  DocPrint(doc,"""+cols[:-1]+""");
"""+fields+"""
  if (tmpde1->attr & RS_ATTR_DIR)
    """+dir_link+"""
  else
    """+file_link+r"""
  DocPrint(doc,"\n");
  DirEntryDel(tmpde1);
  tmpde1=tmpde2;
  }
  DocTop(doc);
}
"""

def basic_step(s):
    # Compile the Dir exercise, then let the current PersonalMenu supply
    # the command. A second activation can inspect the resulting directory
    # only after the macro's own Cd and Dir have returned.
    body=s[s.index("TourPut("):s.index("InGetChar(CH_CTRLM);")]
    ask,command=re.search(r'InGetStr\("([^"]+)\\n"\);',body).group(0,1)
    body=body.replace(ask,'if(!'+ask[:-1].replace("InGetStr","TourGetStr")+')return FALSE;\n'+command)
    _,_,title,down,commands,activate,describe,toggle,reset=re.findall(r'TourPut\(.*?\);',s,re.S)
    describe=describe.replace('"are macros','" are macros')
    count=re.search(r'for \(i=0;i<(\d+);i\+\+\)',s)[1]
    assert s.count("InGetChar(CH_CTRLT);")==2
    char=key_check("Char",("CH_CTRLT","SC_F9")).replace('Msg(MSG_KEY_DOWN,ch,sc);','')
    key=key_check("Key").replace('Msg(MSG_KEY_DOWN,ch,sc);','')
    return char+key+directory_widgets()+r"""
Bool TourMenuMacro(CDoc *doc)
{
  I64 origin,i,y;
  Bool ok;
  DocTop(doc);
  origin=PortFormPaint(doc,-1);
  PortFormPaint(doc,origin);
  """+title.replace(',TRUE);',');')+r"""
  "Space continues. Shift-Esc returns to the tour menu.\n";
  ok=TourGetChar(CH_SPACE);
  for(i=0;ok && i<"""+count+r""";i++){
    PortFormPaint(doc,origin);
    if(i && doc->cur_entry!=doc && doc->cur_entry->type_u8==DOCT_MACRO && doc->cur_entry->left_macro)
      Print("> %s",doc->cur_entry->left_macro);
    """+down+r"""
    ok=TourGetKey(SC_CURSOR_DOWN,0xFF|SCF_SHIFT|SCF_CTRL|SCF_ALT);
    // Tour2 counts logical rows. Skip only continuations introduced
    // by word wrapping in a narrow PersonalMenu window.
    if(ok){
      do {
        y=doc->y;
        EdLineDown(doc);
      } while(doc->y>y && doc->cur_entry!=doc &&
              doc->cur_entry->last->type_u8==DOCT_SOFT_NEW_LINE);
    }
  }
  if(ok){
    PortFormPaint(doc,origin);
    if(doc->cur_entry==doc || doc->cur_entry->type_u8!=DOCT_MACRO ||
       !doc->cur_entry->left_macro){
      PortFormPaint(doc,origin,TRUE);
      PopUpOk("The selected row is not a macro.");
      return FALSE;
    }
    Print("> %s",doc->cur_entry->left_macro);
    """+commands+activate+r"""
    ok=TourGetChar(CH_SPACE);
  }
  PortFormPaint(doc,origin,TRUE);
  if(ok)return PortMenuRun(doc,doc->cur_entry);
  return FALSE;
}
// Keep a mounted directory open for both the explanation and Ctrl-T.
// Route its FI links to the same guest editors and terminal action menu.
// A directory macro is built by PutDirLink with its basename as the tag.
Bool TourBrowse()
{
  CDoc *doc;
  CDocEntry *entry;
  I64 origin,ch,sc,visits=0;
  Bool accepted=FALSE,plain=FALSE,done=FALSE;
  U8 *target;
  while(!done) {
    doc=DocNew;
    doc->desc='TourDir';
    TourDirectory(doc);
    if(!accepted){
      DocBottom(doc);
      DocPrint(doc,"$$MA,T=\"OKAY\",LM=\"\"$$\n");
    }
    DocRecalc(doc);
    DocTop(doc);
    doc->cur_entry=doc;
    origin=PortFormPaint(doc,-1);
    while(TRUE) {
      PortFormPaint(doc,origin);
      if(visits)Print("Directory visits: %d\n",visits);
      if(!accepted) {
        """+describe.replace(',TRUE);',');')+r"""
        "Space continues.\n";
      } else {
        """+toggle+r"""
        "\nF9 also toggles plain text.\n";
      }
      macro_editor_doc=doc;
      ch=GetKey(&sc,FALSE);
      macro_editor_doc=NULL;
      entry=doc->cur_entry;
      if(ch==CH_SHIFT_ESC || ch==CH_ESC){done=TRUE;break;}
      if(accepted && (ch==CH_CTRLT || (!ch && (sc&0x7FF)==SC_F9))){
        plain=TRUE;done=TRUE;break;
      }
      if(ch=='\t' || (sc&255)==SC_CURSOR_DOWN) {
        do entry=entry->next;while(entry!=doc && entry->type_u8!=DOCT_MACRO && !(entry->de_flags&DOCEF_LINK));
        doc->cur_entry=entry;
        doc->cur_col=0;
        DocRecalc(doc);
        continue;
      }
      if(ch!=CH_SPACE && ch!='\n')continue;
      if(entry!=doc && entry->de_flags&DOCEF_LINK) {
        PortFormPaint(doc,origin,TRUE);
        if(ch=='\n'){
          DocLock(doc);
          TermRightClickLink(doc,entry);
        } else if(target=DocEntryLink(doc,entry)){
          Ed(target);
          Free(target);
        }
        break;
      }
      if(entry!=doc && entry->type_u8==DOCT_MACRO && entry->tag && StrCmp(entry->tag,"OKAY")) {
        PortFormPaint(doc,origin,TRUE);
        if(!StrCmp(entry->left_macro,"PopUpCd;Dir;\n"))PopUpCd;
        else Cd(entry->tag);
        visits++;
        break;
      }
      if(!accepted){accepted=TRUE;break;}
    }
    PortFormPaint(doc,origin,TRUE);
    DocDel(doc);
  }
  return plain;
}
U0 TourPlain()
{
  CDoc *doc;
  I64 origin;
  Clear;
  if(!TourBrowse)return;
  doc=DocNew;
  TourDirectory(doc);
  DocFlagsToggle(doc,DOCF_PLAIN_TEXT);
  DocTop(doc);
  origin=PortFormPaint(doc,-1);
  PortFormPaint(doc,origin);
  """+reset+r"""
  "F9 also restores the rendered document.\n";
  if(TourGetChar(CH_CTRLT))DocFlagsToggle(doc,DOCF_PLAIN_TEXT);
  PortFormPaint(doc,origin,TRUE);
  DocDel(doc);
}
Bool TourBasics()
{
  CDoc *doc=PortMenuRun(0,0);
  if(doc){
    DocDel(doc);
    TourPlain;
    return FALSE;
  }
  """+body+r"""
  if(!TourGetChar(CH_CTRLM))return FALSE;
  doc=DocRead("~/PersonalMenu.DD.Z",DOCF_DONT_SWAP_OUT);
  if(!doc)return FALSE;
  if(TourMenuMacro(doc)){
    InFile("::/Misc/Tour/Tour2.IN");
    return TRUE;
  }
  DocDel(doc);
  return FALSE;
}
if(TourBasics)return;
Cd(__DIR__);
"""

def programs(s):
    # The game and its second invocation must share the same compiled
    # module, including the source document's attached sprite records.
    # Lower the input filter's literal commands in their execution order.
    first,opening,explain,abort,run,move,restart,again,keys,launch,stop,close,final = re.findall(r'TourPut\(.*?\);',s,re.S)
    cd,ed,include,call,_=re.findall(r'(?m)InPrint\(\d+,"(.+)"\);$',s)
    assert s.count(r'InGetStr("\n");')==4 and 'InGetKey(SC_F5);' in s
    basedir=re.search(r'Cd\(\\"(.+?)\\"\)',cd)[1]
    source=re.search(r'Ed\(\\"(.+?)\\"\)',ed)[1]
    unit=include.replace(r'\"','"').replace('#include "','#include "'+basedir+'/')
    def enter(action):
        return '"'+action+r'\n";'+'\n'+r'if(!TourGetStr("\n")){Cd(__DIR__);InFile("Tour.IN");return;}'+'\n'
    # The CD holds an editor and a popup task. Release the first,
    # disposable document before the game activates its own draw_it.
    inspect='''U0 TourInspect(U8 *path)
{
  CDoc *doc=DocRead(path);
  if(!doc)return;
  I64 origin;
  doc->filename.name[0]=0;
  DocTop(doc);
  origin=PortFormPaint(doc,-1);
  PortFormPaint(doc,origin);
  Sleep(1000);
  PortFormPaint(doc,origin,TRUE);
  DocBottom(doc);
  '''+explain+abort+'''
  DocEd(doc,DOF_DONT_HOME);
  DocDel(doc);
}
'''
    intro=(first+enter(cd)+cd.replace(r'\"','"')+opening+enter(ed)+
           'TourInspect("'+source+'");\n'+run+enter(include)+move)
    # F5 posts the include and the return to Ed. Queue the closing
    # explanation after them, so a wait in either consumes its own input.
    final=inline_links(final)
    message=final[final.index('(')+1:final.rindex(',TRUE')]
    # A waiting parent keeps the return to Ed and Tour.IN in order.
    # The child keeps its own real terminal after the game has stopped.
    child_editor=ed.replace(r'\"','"').replace(');',',(0x1000));')
    ending=(keys+launch+stop+close+child_editor+'\n'+
            r'''InStr("PortModalRun(1);PopUpOk(\"%Q\");if(PortModalRun(3)){InStr(\"Ed(\\\"FI:::/Doc/DemoIndex.DD\\\");\");PortModalRun(4);}else InFile(\"Tour.IN\");",'''+message+');\nCd(__DIR__);\n')
    return (inspect+intro+'\n'+unit+'\nClear;\n'+restart+enter(call)+again+call+
            '\nClear;\n'+ending)

def personal_macros(s):
    # Retain the editable menu between runs. Each InFile re-enters the
    # mounted lesson after the chosen command and any popup have exited.
    (intro,wizard,select,space,fill,first_esc,feed,test,move,fancy,down,
     check,pop_esc,pop_feed,pop_test,pop_move,save)=re.findall(r'TourPut\(.*?\);',s,re.S)
    tag,action,tag2,action2=re.findall(r'(?m)^InPrint\(,"(.+)"\);$',s)
    assert action==action2 and s.count("InGetKey(SC_ENTER|SCF_CTRL|SCF_SHIFT)")==2
    start=re.search(r'\\n(Cd\(.*?\);Dir;)\\n',s)[1].replace(r'\"','"')
    char=key_check("Char",("CH_CTRLL","SC_F8")).replace('Msg(MSG_KEY_DOWN,ch,sc);','')
    key=key_check("Key").replace('Msg(MSG_KEY_DOWN,ch,sc);','')
    reopen=s[s.index("Msg(MSG_KEY_DOWN,CH_CTRLM"):s.index('InPrint(," Click here')]
    reopen=reopen.replace("Msg(MSG_KEY_DOWN,0,SC_CURSOR_UP|SCF_CTRL);","if(!TourGetChar(CH_CTRLM))return FALSE;DocTop(doc);")
    reopen=reopen.replace("for (i=0;i<6;i++)","if(!TourGetChar(CH_CTRLL))return FALSE;\nfor (i=0;i<6;i++)")
    return char+key+r"""
U0 TourTypeMacro(U8 *st)
{
  while(*st)Msg(MSG_KEY_DOWN,*st++,0);
}
Bool TourMacro(CDoc *doc,Bool popup)
{
  CDocEntry *old,*entry;
  I64 origin,i;
  Bool ok;
  DocTop(doc);
  old=doc->head.next;
  if(!popup) {
    origin=PortFormPaint(doc,-1);
    PortFormPaint(doc,origin);
    """+wizard+r"""
    "F8 also opens the wizard.\n";
    ok=TourGetChar(CH_CTRLL);
    PortFormPaint(doc,origin,TRUE);
    if(!ok)return FALSE;
    """+select+space+r"""
    if(PopUpWidgetType!=DOCT_MACRO)return FALSE;
    """+fill+r"""
    TourTypeMacro("""+'"'+tag+'"'+r""");
  } else {
    """+fancy+reopen+r"""
    Msg(MSG_KEY_DOWN,CH_SPACE,0);
    if(PopUpWidgetType!=DOCT_MACRO)return FALSE;
    TourTypeMacro("""+'"'+tag2+'"'+r""");
  }
  Msg(MSG_KEY_DOWN,0,SC_CURSOR_DOWN);
  TourTypeMacro("""+'"'+action+'"'+r""");
  if(popup) {
    Msg(MSG_KEY_DOWN,0,SC_HOME);
    """+down+check+pop_esc+r"""
  } else """+first_esc+r"""
  macro_editor_doc=doc;
  EdInsMacroMenu(TRUE);
  macro_editor_doc=NULL;
  DocTop(doc);
  entry=doc->head.next;
  if(entry==old || entry->type_u8!=DOCT_MACRO || !entry->left_macro ||
     ToBool(entry->de_flags&DOCEF_POPUP)!=popup)return FALSE;
  if(popup) """+pop_feed+"else "+feed+r"""
  if(!TourGetKey(SC_ENTER|SCF_CTRL|SCF_SHIFT,0xFF|SCF_SHIFT|SCF_CTRL|SCF_ALT))return FALSE;
  doc->cur_entry=entry->next;doc->cur_col=0;
  DocPrintPartial(doc,"\n");
  DocTop(doc);
  origin=PortFormPaint(doc,-1);
  PortFormPaint(doc,origin);
  """+test+r"""
  ok=TourGetChar(CH_SPACE);
  PortFormPaint(doc,origin,TRUE);
  if(!ok)return FALSE;
  """+move+r"""
  if(popup)doc->desc='Second';else doc->desc='First';
  return PortMenuRun(doc,entry);
}
Bool TourPersonal()
{
  CDoc *doc=PortMenuRun(0,0);
  I64 ch,sc;
  if(!doc) {
    """+start+intro+r"""
    if(!TourGetChar(CH_CTRLM))return FALSE;
    doc=DocRead("~/PersonalMenu.DD.Z",DOCF_DONT_SWAP_OUT);
    if(!doc)return FALSE;
  }
  if(doc->desc=='Second') {
    """+save.replace(',TRUE);',');')+r"""
    "Space or Shift-Esc returns without saving.\n";
    do ch=GetKey(&sc,FALSE);while(ch!=CH_SPACE && ch!=CH_ESC && ch!=CH_SHIFT_ESC && ch!=CH_CTRLS);
    if(ch==CH_CTRLS && !DocWrite(doc))PopUpOk("Save failed.");
  } else if(TourMacro(doc,doc->desc=='First')) {
    InFile("::/Misc/Tour/Tour4.IN");
    return TRUE;
  }
  DocDel(doc);
  return FALSE;
}
if(TourPersonal)return;
Cd(__DIR__);
"""

def choose_filename(s):
    # The ISO demonstration puts Ctrl-L, Space, Space, Down into the
    # editor's queue. Use its real widget menus and edit a disposable
    # copy so aborting the lesson never writes back the tour source.
    path=re.search(r'Ed\(\\"([^"]+?)\\"\)',s)[1]
    intro,pick,form,abort,done=re.findall(r'TourPut\(.*?\);',s,re.S)
    automation=s[s.index("'' CH_CTRLL;"):s.index('TourPut(',s.index("'' CH_CTRLL;"))]
    automation=re.sub(r"Sleep\(\d+\);\n","",automation)
    automation=automation.replace("'' CH_CTRLL;","Msg(MSG_KEY_DOWN,CH_CTRLL,SCF_CTRL);")
    automation=automation.replace("'' CH_SPACE;","Msg(MSG_KEY_DOWN,CH_SPACE,0);")
    return 'U0 TourFileName(){\n'+intro+r"""
  CDoc *doc=DocRead("""+'"'+path+'"'+r""",DOCF_DONT_SWAP_OUT);
  if(!doc)return;
  doc->filename.name[0]=0;
  DocGoToLine(doc,2);
  DocPrintPartial(doc,"//");
"""+pick+'\n"\\n";\n'+form+'\n'+abort+'\n'+automation+r"""
  DocEd(doc,DOF_DONT_HOME);
  DocDel(doc);
"""+done+'\n}\nTourFileName;\n'

def complete(s):
    # ACInit runs on the mounted volume, retaining the original mask.
    # Suppress its file list in place of opening a separate task.
    setup=s[s.index('PopUp("')+7:s.index('");\nAutoComplete')].replace(r'\"','"')
    setup="Bool quiet=Silent(ON);\n"+setup+"\nSilent(quiet);\nAutoComplete(ON);\n"
    cd=re.search(r'\\n(Cd\(.*?\);)\\n',s)[1].replace(r'\"','"')
    body=s[s.index("TourPut("):]
    body=re.sub(r'(?m)^"(\w+)";$',r'PortPreviewLine("\1");',body)
    body=re.sub(r'(?m)^InGetKey\((.*?)\);',r'if(!TourGetKey(\1,0xFF|SCF_SHIFT|SCF_CTRL|SCF_ALT)){PortPreviewLine(NULL);return;}',body)
    body=body.replace("Sleep(500);","").replace("WinToTop;//Kludge","")
    body=body.replace("InUntilChar(CH_ESC,CH_SHIFT_ESC);","TourView;",1)
    body=body.replace(r"Msg(MSG_KEY_DOWN,'\n',SCF_CTRL|SCF_SHIFT);","TourView;\nPortPreviewLine(NULL);")
    # The actual editor invoked by Man waits before returning.
    cmd=re.search(r'InPrint\(,"(Man\(.*?\);)"\);',body)[1]
    body=body[:body.index("InPrint(")]+body[body.rindex("TourPut("):body.rindex("InUntilChar")]
    body+='"'+cmd+r'\n";'+'\n'+cmd.replace(r'\"','"')+'\n'
    return VIEWER+key_check("Key")+'U0 TourComplete(){\n'+setup+cd+'\n'+body+'}\nTourComplete;Cd(__DIR__);\n'

def search(s):
    s=inline_links(s)
    # F and R are wrappers declared by the user's HomeWrappers source.
    # These two names have no permanent kernel symbol in a fresh session.
    for name in ("F","R"):
        s=s.replace("MN:"+name+'\\"',"FF:~/HomeWrappers.HC.Z,public I64 "+name+'(\\"')
    # In the foreground, wait for Enter and execute the expression
    # InGetStr supplied to the shell. Keep the wrapper source editable.
    def run(m):
        command=m[1].replace(r'\"','"')
        if command.startswith("F("):
            command='Print("%d matches.\\n",'+command[:-1]+');'
        return '"'+m[1]+'";\nif(!TourGetStr("\\n"))return;\n'+command
    s=re.sub(r'(?m)^Msg\(MSG_KEY_DOWN,0,SC_CURSOR_DOWN\|SCF_CTRL\);','',s)
    s=s.replace("Sleep(2000);","")
    s,n=re.subn(r'(?m)^"((?:F|Ed)\(.*?\);)";\s*InGetStr\("\\n"\);',run,s)
    assert n==4
    # Ed suspends the calling HolyC module until the editor exits, so
    # display its Shift-Esc instruction before handing it the keyboard.
    reminder=s[s.index('TourPut("Press $$GREEN$$<SHIFT-ESC>'):s.index("InUntilChar")]
    s=s.replace(reminder+'InUntilChar(CH_ESC,CH_SHIFT_ESC);','')
    s=s.replace('"Ed(',reminder+'"Ed(')
    # Bring in the same mounted wrappers MakeHome uses on the live CD.
    return '#include "~/HomeWrappers";\nU0 TourSearch(){\n'+s+'}\nTourSearch;\n'

def masks(s):
    # The original filter types these exact commands into its terminal.
    # Compile each expression in place after the user supplies Enter.
    def step(m):
        command=m[1].replace(r'\"','"')
        return m[0].replace('";\nTourPut(', '\\n";\nTourPut(').replace('InGetStr("\\n");','if(!TourGetStr("\\n"))return;\n'+command)
    result,n=re.subn(r'(?ms)^"(FF\(.*?\);)";\s*TourPut\(.*?\);\s*InGetStr\("\\n"\);',step,s)
    assert n==4
    return 'U0 TourMasks(){\n'+result+'}\nTourMasks;\n'

def editor_filter(s):
    # The keyboard filter and the editor run in one foreground task.
    # Use the real CEdFindText form, prefilled with InPrint's text.
    path=re.search(r'Ed\(\\"([^"]+?)\\"\)',s)[1]
    query=re.search(r'InPrint\(\d+,"([^"]+)"\);',s)[1]
    radius=re.search(r'InGetStr\("(\d+)"\);',s)[1]
    start,down,number,save,view,done=re.findall(r'TourPut\(".*?\);',s)
    stop='CH_ESC,CH_SHIFT_ESC'
    assert 'InUntilChar('+stop+');' in s and 'InGetChar(CH_CTRLF);' in s
    key=key_check("Char").replace('Msg(MSG_KEY_DOWN,ch,sc);','')
    return key+r"""
U0 TourFilterDoc(CDoc *doc)
{
  I64 origin,ch,sc,rows;
  CEdFindText *f=doc->find_replace;
  DocRecalc(doc);
  // Display the actual source before starting the search. Release its
  // viewport while the modal form is active, including on early exit.
  origin=PortFormPaint(doc,-1);
  doc->y=0;
  PortFormPaint(doc,origin);
  """+start+r"""
  ch=TourGetChar(CH_CTRLF);
  PortFormPaint(doc,origin,TRUE);
  if(!ch)return;
  StrCpy(f->find_text,"""+'"'+query+'"'+r""");
  do {
    """+down+number+save+r"""
    if(!DocForm(f,"CEdFindText"))return;
  } while(f->filter_lines!="""+radius+r""");
  f->pmt=FALSE;
  EdFindReplace(doc);
  """+view+r"""
  origin=PortFormPaint(doc,-1);
  rows=Fs->win_height-5;
  doc->y=0;
  while(TRUE) {
    PortFormPaint(doc,origin);
    ch=GetKey(&sc,FALSE);
    if(ch==CH_ESC || ch==CH_SHIFT_ESC)break;
    switch(sc&255) {
      case SC_CURSOR_DOWN:doc->y++;break;
      case SC_CURSOR_UP:doc->y--;break;
      case SC_PAGE_DOWN:doc->y+=rows;break;
      case SC_PAGE_UP:doc->y-=rows;break;
      case SC_HOME:doc->y=0;break;
      case SC_END:doc->y=doc->max_y;break;
    }
    if(doc->y<rows-1)doc->y=rows-1;
    if(doc->y>doc->max_y)doc->y=doc->max_y;
  }
  PortFormPaint(doc,origin,TRUE);
  EdUndoFilter(doc);
  if(ch==CH_ESC) {
    f->filter_lines=0;
    doc->y=0;
    DocRecalc(doc);
    PortFormPaint(doc,origin);
    """+done+r"""
    PortFormPaint(doc,origin,TRUE);
  }
}
U0 TourFilter()
{
  CDoc *doc=DocRead("""+'"'+path+'"'+r""",DOCF_PLAIN_TEXT|DOCF_NO_CURSOR);
  if(!doc)return;
  TourFilterDoc(doc);
  DocDel(doc);
}
TourFilter;
"""

def debugging(s):
    # The page has no x86 instruction addresses. Uf and U follow Wasm
    # handles. Open the source via MN, then replay the ISO's queued
    # Ctrl-F, MOV and Escape through the editor and its own Find form.
    (enter,abort,about,up,space,finish,numeric,opcodes,abort2)=re.findall(
        r'TourPut\(.*?\);',s,re.S)
    help_cmd,by_name,by_id,opcode_cmd=re.findall(r'(?m)^"(.+?)";$',s)[:4]
    name=re.search(r'Uf\(\\"(\w+)\\"\)',by_name)[1]
    ptr=re.search(r'U\((&\w+)\)',by_id)[1]
    assert ptr=="&"+name and s.count('InGetStr("\\n");')==3
    count=re.search(r'for \(i=0;i<(\d+);i\+\+\)',s)[1]
    key=key_check("Key").replace('Msg(MSG_KEY_DOWN,ch,sc);','')
    needle=re.search(r'(?m)^"(\w+)";$',s)[1]
    file=re.search(r'Ed\(\\"(.+?)\\"\)',opcode_cmd)[1]
    def execute(command,prompt=''):
        return '"'+command+'";\n  if(!TourGetStr("\\n"))return;\n  '+prompt+command.replace(r'\"','"')
    def linked(put,command):
        body=inline_links(put)[len("TourPut("):-2]
        return 'if(!TourLinkedStep('+body+',"'+command+'",SC_ENTER))return;\n'
    show=by_name.split(r'\n')[1].replace(r'\"','"')
    return LINK_STEP+key+r"""
Bool TourInspect(U8 *name,U8 *cursor,I64 count)
{
  CDoc *doc=DocNew;
  U8 *line=CAlloc(1024);
  I64 i,origin,offset=0;
  Bool open=FALSE;
  DocPrint(doc," $$BT,\"Wasm %s\",LE=0$$\n",name);
  for(i=0;i<count;i++) {
    Ui(line,&cursor,64,NULL,TRUE);
    if(!*line)break;
    line[StrLen(line)-1]=0;
    DocPrint(doc," $$BT,\"%05X %s\",LE=%d$$\n",offset,line,i+1);
    offset=cursor(I64)&0xFFFFF;
  }
  Free(line);
  doc->flags|=DOCF_FORM;
  doc->cur_entry=doc->head.last;
  DocFormBwd(doc);
  """+up+r"""
  "\n";
  origin=PortFormPaint(doc,-1);
  while(i) {
    PortFormPaint(doc,origin);
    if(!TourGetKey(SC_CURSOR_UP,0xFF|SCF_SHIFT|SCF_CTRL|SCF_ALT))break;
    doc->cur_entry=doc->cur_entry->last;
    DocFormBwd(doc);
    i--;
  }
  if(!i) {
    PortFormPaint(doc,origin);
    """+space+r"""
    open=TourGetStr(" ");
  }
  PortFormPaint(doc,origin,TRUE);
  DocDel(doc);
  return open;
}
U0 TourDebug()
{
  Bool border,open;
  I64 mode;
  """+enter+execute(help_cmd,abort)+linked(about,by_name)+r"""
  mode=PortWindowMode;
  border=WinBorder;WinMax;
  """+show+r"""
  open=TourInspect("""+'"'+name+'",'+ptr+','+count+r""");
  WinBorder(border);
  if(!mode)WinTileVert;
  if(mode==1)WinTileHorz;
  if(!open)return;
  """+finish+'Ed("MN:'+name+'");\n'+linked(numeric,by_id)+by_id+opcodes+r"""
  "The mounted OpCodes.DD is historical reference text. This session emits Wasm.\n";
  """+abort2+r"""
  Msg(MSG_KEY_DOWN,CH_CTRLF,SCF_CTRL|0x21);
"""+''.join("  Msg(MSG_KEY_DOWN,'"+ch+"',0);\n" for ch in needle)+r"""
  Msg(MSG_KEY_DOWN,CH_ESC,SC_ESC);
  Ed("""+'"'+file+'"'+r""");
}
TourDebug;
"""

def widgets(s):
    # Type the menu from the mounted drive. The foreground keyboard
    # continuation replaces InPrint's scripted delivery of Dir.
    s=s.replace("Msg(MSG_KEY_DOWN,0,SC_CURSOR_DOWN|SCF_CTRL);","")
    cmd=re.search(r'^"(Type\(.*?\);)";',s,re.M)[1].replace(r'\"','"')
    s=s.replace('InGetStr("\\n");','if(!TourGetStr("\\n"))return;\n'+cmd)
    s=s.replace("Sleep(1500);","")
    s=re.sub(r'InPrint\(250,"(\w+;)\\n"\);',lambda m:'"'+m[1]+r'\n";'+m[1],s)
    # Keep the original terminal Type output and its popup sprite
    # links visible while waiting for the final acknowledgement.
    s=s.replace('files!",TRUE);','files!\\n");')
    return 'U0 TourWidgets(){\n'+s+r"""
  CDoc *prompt=DocNew;
  I64 origin,ch,sc;
  prompt->desc='TourType';
  prompt->flags|=DOCF_FORM;
  DocPrint(prompt,"Click an icon to run it or press Space to finish. $$BT,\"OKAY\",LE=1$$\n");
  DocTop(prompt);
  origin=PortFormPaint(prompt,-1);
  PortFormPaint(prompt,origin);
  do ch=GetKey(&sc,FALSE);while(ch!=CH_SPACE && ch!=CH_ESC && ch!=CH_SHIFT_ESC);
  PortFormPaint(prompt,origin,TRUE);
  DocDel(prompt);
}
TourWidgets;
"""

def test_suite(s):
    # The original TourC submits #include on Enter and hides the TourPut
    # window. Queue that mounted HolyC file before returning to Tour.IN.
    # Its peer jobs need their own foreground input and display callbacks.
    title, wait = s.split('InGetStr(',1)
    name=re.search(r'#include \\"([^"]+)\\"',title)[1]
    assert wait.startswith(r'"\n");')
    return ('U0 TourSuite(){\n' + title + 'if(TourGetStr("\\n")){PortTourSeries;InFile("' +
            name + '.HC");}\n}\nTourSuite;\n')


def units(quote):
    import tourplay
    tourplay.emit(quote)
    src=Path("T",BASE+"Tour.IN").read_bytes().decode("latin1")
    common=put(src)
    check=type_check(src)
    with Path("sysunits.inc").open("a") as out:
        for part,lower in (("",menu),("1",help_step),("2",basic_step),("3",programs),("4",personal_macros),("5",choose_filename),("6",complete),("7",search),("8",masks),("9",editor_filter),("A",debugging),("B",widgets),("C",test_suite)):
            path=BASE+"Tour"+part+".IN"
            source=Path("T",path).read_bytes().decode("latin1")
            action=lower(source)
            if part:
                action=common+(check if part!="1" else "")+action+('' if part=='3' else 'InFile("Tour.IN");\n')
                action=action.replace('InFile("Tour.IN")','PortTourReturn("Tour.IN")')
                action=action.replace(r'InFile(\"Tour.IN\")',r'PortTourReturn(\"Tour.IN\")')
            fields=("","","T:/"+path,"T:/"+path+".Z",source,action)
            out.write("{"+",".join(map(quote,fields))+f",{len(source)},0,0,1"+"},\n")
