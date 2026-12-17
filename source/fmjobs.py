"""V5.03 FileMgr on the browser drives and modal terminal viewport."""

import re


def adapt(f, s):
    if f.name == "MGFind":
        # The browser volume exposes expanded ISO spellings and actual
        # archives. Keep the exact-name pass first, then try the other
        # spelling for files only. Never merge through a directory alias.
        s = s.replace("  while (haystack_lst)", """  CDirEntry *head=haystack_lst;
  U8 *alternate;
  while (haystack_lst)""")
        s = s.replace("    if (!StrCmp(", """    if (!((haystack_lst->attr^needle_entry->attr)&RS_ATTR_DIR)
          && !StrCmp(""")
        return s.replace("  return NULL;", """  if(needle_entry->attr&RS_ATTR_DIR)return NULL;
  alternate=ToggleZorNotZ(needle_entry->name);
  if(!alternate)return NULL;
  while(head && (head->attr&RS_ATTR_DIR || StrCmp(alternate,head->name)))head=head->next;
  Free(alternate);
  return head;""")
    if f.name == "Diff":
        # DocRead in plain mode rejects attachments. Do not treat an
        # unreadable or binary document as an empty replacement.
        s = s.replace("  if (_df_flags)", r"""  if(!doc1 || !doc2) {
    if(doc1)DocDel(doc1);
    if(doc2)DocDel(doc2);
    "Skipped binary or unreadable file: %s and %s\n",dst_file,src_file;
    return FALSE;
  }
  if (_df_flags)""", 1)
        return s.replace("    DocWrite(doc1);", r"""    if(!DocWrite(doc1)) {
      "Failed to write %s\n",dst_file;
      res=FALSE;
    }""")
    if f.name == "AdamFile":
        # Job input takes expression statements. Let the nested compiler
        # open the source by its real expanded or compressed name.
        s = s.replace(
            'ExtDft(name,"HC.Z")', 'NULL; if(FileFind(name))name2=StrNew(name);else name2=ExtDft(name,"HC.Z")'
        )
        return s.replace(
            r'Adam("#include \"%s\";",name2)', r'Adam("ExeFile(\"%Q\");",name2)'
        )
    if f.name == "PopUpTermRight":
        return term_menu(s)
    if f.name == "TermRightClickLink":
        return term_link(s)
    if f.name == "PopUpFileName":
        # The nested PopUp compilation cannot suspend for input. Call the
        # original filename form in the modal task and allocate its result
        # in the caller's heap, like Fs->parent_task in the generated script.
        return s[: s.index("  U8 *st=")] + (
            "  return FileNameForm(dft,dof_flags|DOF_SIZE_MIN,Fs);}"
        )
    if f.name in ("PopUpPickDir", "PopUpPickFile"):
        # Inline the two statements passed to PopUp. Save and restore the
        # caller directory because the modal runs on the same task.
        mode = re.search(r"FileMgr\((FM_PICK_\w+)", s)[1]
        return (
            s[: s.index("  if (dir)")]
            + """
  st2=DirCur;
  if(!dir || Cd(dir))
    res=FileMgr("""
            + mode
            + """,Fs);
  else res=StrNew("");
  Cd(st2);
  Free(st2);
  return res;
}"""
        )
    if f.name in ("FMRebuildDocDrv", "DirFileDoc"):
        # The fast dollar parser for generated menu entries preserves the
        # source spelling. Bind the numeric U argument directly, without
        # asking a secondary compiler to evaluate a pointer expression.
        s = s.replace("%s", "%$$Q")
        s = re.sub(
            r"(tmpde->user_data=DocPrint\([^;]*;)",
            r"\1\n      if(!tmpde->user_data)throw('FMMem');tmpde->user_data(CDocEntry *)->user_data=tmpde;",
            s,
        )
    if f.name == "FMRebuildDoc":
        # The guest's doc and drive tree outlive each event. Leave the
        # task's actual output installed for the modal viewport.
        s = s.replace("    Fs->put_doc=Fs->display_doc=NULL;", "")
        s = s.replace("    Refresh;", "")
        s = s.replace("  Fs->put_doc=Fs->display_doc=doc;", "")
        s = s[: s.index("  for (i=0;i<DRVS_NUM;i++)")] + """  dv=Let2Drv('T');
  if(!dv||dv->fs_type!=FSt_REDSEA)throw('FMDrv');
  FMRebuildDocDrv(Drv2Let(dv),doc,_head,TRUE);
  if(dv=PortReportDrive('M'))FMRebuildDocDrv(Drv2Let(dv),doc,_head,TRUE);
  if(dv=PortReportDrive('A'))FMRebuildDocDrv(Drv2Let(dv),doc,_head,TRUE);
""" + s[s.index("  DocTop(doc);") :]
    if f.name in ("FMRename", "FMMkDir"):
        s = s.replace(
            "if (DocForm(&fn)) {",
            "if (DocForm(&fn) && FileNameChk(fn.name) && *fn.name!='.' && StrCmp(fn.name,\"~\") && !FileFind(fn.name)) {",
        )
        s = s.replace(
            "      Cd(parent->full_name);", "      if(!Cd(parent->full_name))return;"
        )
        s = s.replace(
            "    Cd(tmpde->full_name);", "    if(!Cd(tmpde->full_name))return;"
        )
    if f.name == "FMMountISO":
        # The archive lives in an ordinary RedSea file. This modal view
        # owns a separate Doc/Dir tree but never a drive letter.
        return archive_view(s)
    if f.name == "FMBurnISO":
        # The source chooses the physical drive containing the selected
        # entry. For virtual media, select the source ISO file instead.
        return (s[:s.index("  if (tmpde) {")]
                + """  if(Let2Drv('M',FALSE)){PopUpOk("Unmount M: first");return;}
  if(!tmpde || tmpde->attr&RS_ATTR_DIR ||
       !FilesFindMatch(tmpde->full_name,"*.ISO;*.ISO.C")){
    PopUpOk("Select a RedSea data ISO file");
    return;
  }
  Silent;
  DVDImageWrite('M',tmpde->full_name);
  Silent(OFF);
  if(Let2Drv('M',FALSE))PopUpOk("Mounted M: read-only");
  else PopUpOk("Invalid archive or transfer failed");
}""")
    if f.name == "FMMakeISO":
        # Keep the selected directory or a selected file's parent.
        return s.replace("      Silent;\n      RedSeaISO(,tmpde->full_name);\n      Silent(OFF);",
                         """      U8 *note;
      if(RedSeaISO(,tmpde->full_name))
        note=MStrPrint("Saved data archive %s",blkdev.dft_iso_c_filename);
      else note=MStrPrint("Archive failed. Check free space and existing %s",blkdev.dft_iso_c_filename);
      PopUpOk(note);
      Free(note);""")
    if f.name == "FMDelete":
        # Leave popup painting enabled until confirmation.
        s = s.replace("    Silent;", "").replace("    Silent(OFF);", "")
        s = s.replace(
            "    st=MStrPrint(",
            '    if(!tmpde||!tmpde->parent||!StrCmp(tmpde->full_name,"T:/Home"))return;st=MStrPrint(',
        )
    if f.name == "PopUpFMRight":
        # Preserve the source's filenames, labels and action codes, dropping
        # physical-media operations.
        opts = re.findall(r'\$\$BT,\\"(.*?)\\",LE=(\w+)\$\$', s)
        menu = []
        for label, key in opts:
            if key in (
                "FMR_INCLUDE",
                "FMR_ADAM_INCLUDE",
                "FMR_HELP",
                "FMR_DELETE",
                "FMR_RENAME",
                "FMR_MKDIR",
                "FMR_PLAIN",
                "FMR_PASTE",
                "DOCM_CANCEL",
            ):
                menu.append(
                    '$$BT,\\"' + label.rstrip(chr(31)) + '\\",LE=' + key + "$$\\n"
                )
        assert len(menu) == 9
        # Expose the already linked Adam commands in this modal view.
        # Preserve existing button order, including INCLUDE at index zero.
        for label, number, ch in EXTRA_ACTIONS:
            menu.insert(-1, f'$$BT,\\"{label}\\",LE={number}$$\\n')
        # Preserve the original ISO action code and its FMRightClick case.
        menu.insert(-1, r'$$BT,\"OPEN DATA ARCHIVE (i)\",LE=FMR_MOUNT_REDSEA_ISO_C$$' + "\\n")
        menu.insert(-1, r'$$BT,\"UNMOUNT M: (u)\",LE=FMR_UNMOUNT$$' + "\\n")
        menu.insert(-1, r'$$BT,\"WRITE ISO TO EMPTY M: (B)\",LE=FMR_BURN_ISO$$' + "\\n")
        s = (
            s[: s.index('  DocPrint(doc,"$$CM')]
            + '  DocPrint(doc,"'
            + "".join(menu)
            + '");\n'
            + s[s.index("  if (footer)") :]
        )
    if f.name == "FMRightClick":
        # The text viewport binds FileMgr help to the F1 handler.
        s = s.replace("CH_CTRLM,0x43200000432", "0,SC_F1")
        for label, number, ch in EXTRA_ACTIONS:
            s = s.replace("    case FMR_HELP:", f"    case {number}:Msg(MSG_KEY_DOWN,'{ch}',0);break;\n    case FMR_HELP:")
        return s
    if f.name == "FMFinalScrnUpdate":
        # Outside the live manager no previous hook may be installed.
        return s.replace(
            "  (*fp_old_final_scrn_update)(dc);",
            "  if(fp_old_final_scrn_update && fp_old_final_scrn_update!=&FMFinalScrnUpdate) (*fp_old_final_scrn_update)(dc);",
        )
    if f.name == "FileMgr":
        return manager(s)
    return s


EXTRA_ACTIONS = (
    ("COPY CURRENT (C)", 100, "C"),
    ("MERGE FROM CLIP (M)", 101, "M"),
    ("ZIP (Z)", 102, "Z"),
    ("UNZIP (U)", 103, "U"),
    ("NEW FILE (N)", 104, "N"),
    ("REDSEA DATA ARCHIVE (m)", 105, "m"),
)


def find_row(manager):
    # FileMgr forwards unclaimed keys to DocPutKey. Its GetMsg viewport
    # displays CDirEntry rows rather than editable text, so perform the
    # DocFind.HC scan one row at a time, starting after the current row.
    # A search must include children of collapsed directories. DocCenter
    # would move back to the nearest visible ancestor before we open it.
    from pathlib import Path

    doc = Path("T/Adam/DolDoc")
    keys = (doc / "DocPutKey.HC").read_text("latin1")
    find = (doc / "DocFind.HC").read_text("latin1")
    find = find[find.index("public U0 EdFindNext("):find.index("public U0 EdSelAll(")]
    direction = keys[keys.index("doc->find_replace->scan_fwd=!(sc&SCF_SHIFT);"):]
    step = find[find.index("    if (doc->find_replace->scan_fwd)", find.index("fn_skip:")):]
    step = step[:step.index("  } while")]
    test = find[find.index("if (ptr=StrFind("):find.index("doc->cur_col=ptr-")]
    reveal = manager[manager.index("  while (tmpde1) {"):manager.index("  do {\n    DocUnlock(doc);")]
    # Keep the needle separate from the CDoc. Actions such as rename
    # rebuild the entire document and invalidate the old entry pointers.
    return """
    if((ch==CH_CTRLF && !(sc&(SCF_SHIFT|SCF_ALT))) ||
        ((sc&255)==SC_F3 && !(sc&(SCF_CTRL|SCF_ALT)))){
      if(ch==CH_CTRLF || !fm_find){
        DocUnlock(doc);
        PortFormPaint(doc,origin,TRUE);
        st=GetStr("Find file or folder (Enter, Shift-Esc cancel) > ");
        DocLock(doc);
        if(!st || !*st){Free(st);continue;}
        Free(fm_find);
        fm_find=st;
      }
      """ + direction.split(";")[0] + """;
      sf_flags=SFF_IGNORE_CASE;
      fm_start=doc_e;
      do {
""" + step + """
        if(doc_e!=doc && (doc_e->type_u8==DOCT_TREE || doc_e->type_u8==DOCT_MENU_VAL)){
          tmpde=doc_e->user_data;
          if(tmpde->parent)ptr=tmpde->name;else ptr=tmpde->full_name;
          """ + test.replace("doc->find_replace->find_text","fm_find") + """
            tmpde1=tmpde->parent;
""" + reveal + """
            break;
          }
        }
      } while(doc_e!=fm_start);
      if(!ptr){
        DocUnlock(doc);
        PortFormPaint(doc,origin,TRUE);
        PopUpOk("No matching file or folder");
        DocLock(doc);
      }
      continue;
    }
"""


def manager(s):
    start = s[: s.index("  SettingsPush;")]
    rebuild = s[s.index("  FMRebuildDoc(&doc") : s.index("  do {\n    DocUnlock(doc);")]
    get = s[s.index("msg_code=GetMsg(") : s.index("    while (Fs!=sys_focus_task);")]
    # Keep V5.03's real menu file and matching pop. A manager can run
    # inside an editor, and can open another editor. Install its menu
    # only while its own GetMsg owns the foreground. Reuse the parsed
    # CMenu across events, preserving a lazily loaded editor menu too.
    push = s[s.index("  MenuFilePush("):s.index("  FMRebuildDoc(&doc")].strip()
    pop = s[s.index("  MenuPop;"):s.index("  return res;")].strip()
    assert push.endswith(");") and pop=="MenuPop;"
    drag = drag_drop(s)
    press = s[s.index("doc_ce=doc->cur_entry;", s.index("case MSG_MS_L_DOWN:")):]
    press = press[:press.index("break;")]
    # All cancellation paths must detach the tag before an edit, tree
    # rebuild, or cleanup can free the original CDocEntry.
    restore = "gr.fp_final_scrn_update=fp_old_final_scrn_update;fm_ms_str=NULL;"
    select = s[
        s.index("  case CH_ESC:") : s.index("  default:\n\t    if (sc.u8[0]==SC_INS")
    ]
    close = s[s.index("  DocDel(doc);") : s.index("  MenuPop;")]
    # Their file/program names are resolved before dismantling the tree.
    # A foreground include must own the terminal so its GetKey, timers
    # and graphics may suspend after the manager releases its document.
    return (
        start
        + """  I64 origin,line;
  U8 *launch=NULL,*follow,*fm_find=NULL,*ptr;
  CDocEntry *fm_start;
  I64 sf_flags;
  Bool send_adam=FALSE;
  CDocEntry *clip;
  I64 changed;
  CDoc *saved_clip=sys_clip_doc,*help;
  CMenu *fm_menu=NULL,*caller_menu;
  if(mode<FM_NORMAL || mode>FM_PICK_DIR)throw('FMMode');
  sys_clip_doc=DocNew;
  fp_old_final_scrn_update=gr.fp_final_scrn_update;
  fm_ms_str=NULL;
  // FileMgr paints a DOCF_FORM. The caller may have a graphics
  // checkpoint above the low 32-bit text offset in its saved origin.
  origin=PortFormPaint(old_put_doc,-1)&0xFFFFFFFF;
"""
        + rebuild
        + """
  try {
    fm_menu="""
        + push
        + """
    Fs->cur_menu=fm_menu->next;
  } catch {
    Fs->catch_except=TRUE;
  }
  do {
    DocUnlock(doc);
    PortFMPage(doc,origin);
    caller_menu=Fs->cur_menu;
    Fs->cur_menu=fm_menu;
    """
        + get
        + """
    Fs->cur_menu=caller_menu;
    DocLock(doc);
    ch=0;sc=0;
    if(doc_ce){"""
        + restore
        + """}
    if(msg_code==MSG_KEY_DOWN){
      doc_ce=NULL;
      ch=arg1;
      sc=arg2;
      if((sc&255)==SC_DELETE && !(sc&(SCF_SHIFT|SCF_CTRL)))ch=CH_CTRLY;
    }else{
      if(!PortFMHit(doc,arg1,arg2)){doc_ce=NULL;continue;}
      if(msg_code==MSG_MS_L_DOWN){
        """
        + press
        + """
        continue;
      }
      if(msg_code==MSG_MS_R_UP)ch='\\n';
      else if(doc_ce==doc->cur_entry)ch=CH_SPACE;
      else if(doc_ce && msg_code==MSG_MS_L_UP){
        doc_e=doc->cur_entry;
        """
        + drag
        + """
        doc_ce=NULL;
        continue;
      }
      doc_ce=NULL;
    }
    if(ch=='\\n'){
      DocUnlock(doc);
      PortFormPaint(doc,origin,TRUE);
      FMRightClick;
      DocLock(doc);
      continue;
    }
    doc_e=doc->cur_entry;
    tmpde=doc_e->user_data;
    if(ch=='C' || ch==CH_CTRLC || (sc&255)==SC_INS && sc&SCF_CTRL){
      if(ch=='C')EdSelAll(doc,FALSE);
      clip=doc->head.next;
      while(clip!=doc && !(clip->type&DOCET_SEL))clip=clip->next;
      if(clip==doc)doc_e->type|=DOCET_SEL;
      ClipCopy(doc);
      continue;
    }
    """
        + find_row(s)
        + file_actions()
        + """
    if((sc&255)==SC_INS && sc&SCF_SHIFT)ch=CH_CTRLV;
    if((sc&255)==SC_F1){
      DocUnlock(doc);
      PortFormPaint(doc,origin,TRUE);
      help=DocRead("::/Doc/FileMgr.DD");
      if(help){DocEd(help);DocDel(help);}
      DocLock(doc);
      continue;
    }
    if((sc&255)==SC_F5 && doc_e->type_u8==DOCT_MENU_VAL && mode==FM_NORMAL){
      if(FilesFindMatch(tmpde->full_name,FILEMASK_JIT)){
        send_adam=ToBool(sc&SCF_SHIFT);
        launch=StrNew(tmpde->full_name);
        break;
      }
      continue;
    }
    if(ch==CH_SPACE || ch==CH_SHIFT_SPACE){
      if(doc_e->type_u8==DOCT_TREE){
        doc_e->de_flags^=DOCEF_CHECKED_COLLAPSED;
      }else if(doc_e->type_u8==DOCT_MENU_VAL){
        DocUnlock(doc);
        PortFormPaint(doc,origin,TRUE);
        line=1;
        if(ch==CH_SPACE)DocFileEd(LK_FILE,tmpde->full_name,NULL,&line,0);
        else DocFileEd(LK_PLAIN,tmpde->full_name,NULL,&line,0);
        DocLock(doc);
      }
      continue;
    }
    if(ch==CH_CTRLV || ch=='r' || ch=='d' || ch==CH_CTRLY){
      if((ch==CH_CTRLY || ch=='r') && (!tmpde->parent || !StrCmp(tmpde->full_name,"T:/Home") ||
         (tmpde->attr&RS_ATTR_DIR && !StrNCmp(old_cur_dir,tmpde->full_name,StrLen(tmpde->full_name)) &&
          (!old_cur_dir[StrLen(tmpde->full_name)] || old_cur_dir[StrLen(tmpde->full_name)]=='/'))))continue;
      DocUnlock(doc);
      PortFormPaint(doc,origin,TRUE);
      switch(ch){
        case CH_CTRLV:FMCopy(doc);break;
        case 'r':FMRename(doc);break;
        case 'd':FMMkDir(doc);break;
        case CH_CTRLY:FMDelete(doc);break;
      }
      FMRebuildDoc(&doc,&head,mode);
      continue;
    }
    switch(ch){
    """
        + select
        + """
      default:PortFMMove(doc,sc);break;
    }
  } while (ch!=CH_ESC && ch!=CH_SHIFT_ESC);
  PortFormPaint(doc,origin,TRUE);
  DocUnlock(doc);
  """
        + restore
        + """
  fp_old_final_scrn_update=NULL;
  PortFMPage(doc,-1);
  Free(fm_find);
  DocDel(sys_clip_doc);
  sys_clip_doc=saved_clip;
"""
        + close
        + """
  if(fm_menu){
    fm_menu->next=Fs->cur_menu;
    Fs->cur_menu=fm_menu;
    """
        + pop
        + """
  }
  if(launch){
    if(send_adam)AdamFile(launch,FALSE);
    else {
      InStr("#include \\"%Q\\";",launch);
      if(macro_editor_doc && !(macro_editor_doc->flags&DOCF_FORM))
        PopUpOk("F5 queued. Close the editors to run the selected source.");
    }
    Free(launch);
  }
  return res;
}"""
    )


def term_menu(s):
    # Keep the supported mounted-drive entries of the ISO menu and retain
    # its action constants. Each button occupies a line in the viewport.
    pairs = re.findall(r'\$\$BT,\\"(.*?)\\",LE=(\w+)\$\$', s)
    view, extra, mount = [], [], []
    for label, action in pairs:
        # Preserve the existing indices and restore Mount before Cancel.
        section = extra if action in ("RIGHT_AINCLUDE", "RIGHT_INFILE") else view
        if action == "RIGHT_MOUNT":
            section = mount
        section.append('$$BT,\\"' + label.rstrip(chr(31)) + '\\",LE=' + action + "$$\\n")
    assert len(view) == 8 and len(extra) == 2 and len(mount) == 1
    view[-1:-1] = extra + mount
    return (
        s[: s.index('  DocPrint(doc,"\\n\\n"')]
        + '  DocPrint(doc,"\\n'
        + "".join(view)
        + '");\n'
        + s[s.index("  i=PopUpMenu") :]
    )


def term_link(s):
    # Original invocation is for file links only. Reject directories and
    # masks before a move/delete, and use the resumable guest document
    # editor for both view modes.
    s = s.replace('FilesFindMatch(st,"*.ISO.C")','FilesFindMatch(st,"*.ISO;*.ISO.C")')
    s = s.replace(
        "MountFile(st);\n\t    res=TRUE;",
        'if(MountFile(st)){res=TRUE;"Mounted M:\\n";}else "Mount failed. Check archive or unmount M: first.\\n";',
    )
    s = s.replace("  I64 i;", "  I64 i,line=1,kind;U8 *warning;")
    # DocLinkFile returns only a filename. Keep the original line in
    # FL and source-symbol links when opening the file in either editor.
    s = s.replace(
        "    if (st=DocLinkFile(st2)) {",
        "    if (st=DocLinkFile(st2)) {\n      if(EdLinkCvt(st2,,,&line)!=LK_FILE_LINE || line<1)line=1;",
    )
    s = s.replace(
        "if ((i=PopUpTermRight(st))>=0)",
        'if (StrLen(st)<STR_LEN && !StrFirstOcc(st,"*?;") && FileFind(st,,FUF_JUST_FILES) && (i=PopUpTermRight(st))>=0)',
    )
    # Dispatch Include only after the popup has relinquished input. The
    # new command can own a keyboard loop and run a full graphics program.
    a = s.index('    "#include ')
    b = s.index("ExeFile(st,CCF_CMD_LINE);", a) + len("ExeFile(st,CCF_CMD_LINE);")
    s = s[:a] + r'    InStr("#include \"%Q\";",st);' + s[b:]
    s = s.replace(
        "res=Ed(st);", "kind=LK_FILE;if(line>1)kind=LK_FILE_LINE;res=DocFileEd(kind,st,NULL,&line,EDF_WAS_WRITE);"
    )
    s = s.replace(
        "res=Plain(st);", "kind=LK_PLAIN;if(line>1)kind=LK_PLAIN_LINE;res=DocFileEd(kind,st,NULL,&line,EDF_WAS_WRITE);"
    )
    s = s.replace(
        "res=ToBool(Del(st));",
        'warning=MStrPrint("Delete %s?",st);if(PopUpCancelOk(warning))res=ToBool(Del(st));Free(warning);',
    )
    s = s.replace(
        "if (DocForm(&fn))",
        'if (DocForm(&fn) && !StrFirstOcc(fn.name,"*?;") && !FileFind(fn.name,,FUF_Z_OR_NOT_Z))',
    )
    s = s.replace("res=Type(st);", "Type(st);res=TRUE;")
    return s


def drag_drop(s):
    start = s.index("st2=NULL;", s.index("  case MSG_MS_L_UP:"))
    drag = s[start : s.index("FlushMsgs;", start)].strip()
    # No move onto an existing destination, no ancestor/self move. Never
    # delete a source tree unless the guarded full copy succeeded.
    drag = drag.replace(
        "Move(tmpde->full_name,st2);",
        """if (*tmpde1->name)
          st=MStrPrint("%s/%s",tmpde1->full_name,tmpde->name);
        else st=MStrPrint("%s%s",tmpde1->full_name,tmpde->name);
        if(*tmpde->full_name!='M' && !FileFind(st))Move(tmpde->full_name,st);
        Free(st);""",
    )
    drag = drag.replace(
        "okay=TRUE;",
        """okay=*tmpde->full_name!='M' && tmpde->parent && StrCmp(tmpde->full_name,"T:/Home") &&
      StrNCmp(old_cur_dir,tmpde->full_name,StrLen(tmpde->full_name));""",
    )
    drag = drag.replace(
        "CopyTree(tmpde->full_name,st);",
        "if(!FileFind(st) && CopyTree(tmpde->full_name,st))",
    )
    return drag


def file_actions():
    # The clipboard entries retain their CDirEntry back-pointers until
    # FMRebuildDoc frees the old tree and resets the manager's clipboard.
    # Keep the whole comparison in that interval, across modal key waits.
    return r"""
    if((ch=='c' || ch=='f') && mode==FM_NORMAL){
      DocUnlock(doc);
      PortFormPaint(doc,origin,TRUE);
      if(ch=='c')FMChgDsk(doc);
      else if(*tmpde->full_name=='A')FMFmtDrv(doc);
      else {PopUpOk("Only an idle A: RAM disk can be formatted");continue;}
      FMRebuildDoc(&doc,&head,mode);
      continue;
    }
    if(ch=='u' && mode==FM_NORMAL && *tmpde->full_name=='M'){
      DocUnlock(doc);
      PortFormPaint(doc,origin,TRUE);
      FMUnmount(doc);
      if(Let2Drv('M',FALSE))PopUpOk("Drive in use");
      FMRebuildDoc(&doc,&head,mode);
      continue;
    }
    if(*tmpde->full_name=='M' && (ch=='m' || ch=='N' || ch=='Z' || ch=='U' ||
        ch=='M' || ch==CH_CTRLV || ch=='r' || ch=='d' || ch==CH_CTRLY ||
        (sc&255)==SC_INS && sc&SCF_SHIFT)){
      DocUnlock(doc);
      PortFormPaint(doc,origin,TRUE);
      PopUpOk("Read-only archive. Copy to T: to edit");
      DocLock(doc);
      continue;
    }
    if(ch=='i' || ch=='B' || ch=='m' || ch=='N' || ch=='Z' || ch=='U' || ch=='M') {
      DocUnlock(doc);
      PortFormPaint(doc,origin,TRUE);
      follow=NULL;
      if(mode!=FM_NORMAL){
        PopUpOk("Run FileMgr outside the picker for this command");
        continue;
      }
      if(StrFirstOcc(tmpde->full_name,"*?;")){
        PopUpOk("Choose an unambiguous name");
        continue;
      }
      if(ch=='i'){
        FMMountISO(doc);
      }else if(ch=='B'){
        FMBurnISO(doc);
      }else if(ch=='m'){
        FMMakeISO(doc);
      }else if(ch=='N'){
        tmpde1=tmpde;
        if(doc_e->type_u8==DOCT_MENU_VAL)tmpde1=tmpde->parent;
        if(!tmpde1)continue;
        st=FileNameForm(NULL,DOF_SIZE_MIN,Fs);
        if(!st)continue;
        if(!FileNameChk(st) || *st=='.' || !StrCmp(st,"~") || StrFirstOcc(st,"/:*?;")){
          Free(st);
          PopUpOk("Enter one valid filename");
          continue;
        }
        if(*tmpde1->name)follow=MStrPrint("%s/%s",tmpde1->full_name,st);
        else follow=MStrPrint("%s%s",tmpde1->full_name,st);
        Free(st);
        if(StrLen(follow)>=STR_LEN || FileFind(follow,,FUF_Z_OR_NOT_Z)){
          PopUpOk("Name already used or too long");
          Free(follow);
          continue;
        }
        line=1;
        if(!DocFileEd(LK_FILE,follow,NULL,&line,EDF_WAS_WRITE)){
          Free(follow);
          continue;
        }
        tmpde1->user_data(CDocEntry *)->de_flags&=~DOCEF_CHECKED_COLLAPSED;
      }else if(ch=='M'){
        clip=sys_clip_doc->head.next;
        if(clip==sys_clip_doc || clip->next!=sys_clip_doc ||
           clip->type_u8!=doc_e->type_u8) {
          PopUpOk("Copy one file or one directory first");
          continue;
        }
        tmpde1=clip->user_data;
        if(!tmpde1 || !tmpde1->parent || !tmpde->parent || tmpde==tmpde1){
          PopUpOk("Select a different destination");
          continue;
        }
        if(StrFirstOcc(tmpde1->full_name,"*?;")){
          PopUpOk("Choose an unambiguous name");
          continue;
        }
        if(doc_e->type_u8==DOCT_TREE){
          tmpde2=tmpde;
          while(tmpde2 && tmpde2!=tmpde1)tmpde2=tmpde2->parent;
          if(!tmpde2){
            tmpde2=tmpde1;
            while(tmpde2 && tmpde2!=tmpde)tmpde2=tmpde2->parent;
          }
          if(tmpde2){
            PopUpOk("Choose two separate directory trees");
            continue;
          }
          st=MStrPrint("%s/*",tmpde->full_name);
          st2=MStrPrint("%s/*",tmpde1->full_name);
          "FILE1 %s\nFILE2 %s\n",st,st2;
          Merge(st,st2,"+d");
          Free(st2);
          Free(st);
        }else{
          if(!FileFind(tmpde->full_name,,FUF_JUST_FILES) ||
             !FileFind(tmpde1->full_name,,FUF_JUST_FILES) ||
             !FilesFindMatch(tmpde->full_name,FILEMASK_TXT) ||
             !FilesFindMatch(tmpde1->full_name,FILEMASK_TXT)){
            PopUpOk("Merge requires text files");
            continue;
          }
          "FILE1 %s\nFILE2 %s\n",tmpde->full_name,tmpde1->full_name;
          Diff(tmpde->full_name,tmpde1->full_name);
        }
        PopUpOk("Merge review finished");
      }else{
        if(!tmpde->parent){
          PopUpOk("Select a file or subdirectory");
          continue;
        }
        if(doc_e->type_u8==DOCT_TREE){
          if(ch=='Z')st=MStrPrint("Zip files recursively in %s?",tmpde->full_name);
          else st=MStrPrint("Unzip files recursively in %s?",tmpde->full_name);
          okay=PopUpCancelOk(st);
          Free(st);
          if(!okay)continue;
          st=MStrPrint("%s/*",tmpde->full_name);
          if(ch=='Z')changed=Zip(st);
          else changed=Unzip(st);
          Free(st);
        }else {
          if(ch=='Z')changed=Zip(tmpde->full_name,"-r");
          else changed=Unzip(tmpde->full_name,"-r");
          if(changed)follow=ToggleZorNotZ(tmpde->full_name);
        }
        st=MStrPrint("Files changed: %d",changed);
        PopUpOk(st);
        Free(st);
      }
      FMRebuildDoc(&doc,&head,mode);
      if(follow){
        if(tmpde1=Cd2DirEntry(head,follow))doc->cur_entry=tmpde1->user_data;
        Free(follow);
      }
      continue;
    }
"""


def archive_view(s):
    # Keep FileMgr's selected menu entry. Use the same DirFileDoc and
    # key/mouse viewport as the outer manager. Reopen and validate for
    # each extraction after all prompts and check both .Z spellings.
    return s[:s.index("    MountFile(")] + r"""  {
    CDoc *view;
    CDirEntry *head,*item;
    I64 origin,event,x,y,count;
    U8 *name,*buf,*path,*note;
    head=RedSeaISOFilesFind(tmpde->full_name,"*",FUF_RECURSE);
    if(!head){PopUpOk("Invalid, empty or oversized data archive");return;}
    view=DocNew;
    view->desc='ISOView';
    view->flags|=DOCF_FORM;
    DocPrint(view,"$$PURPLE$$RedSea data archive\n");
    DirFileDoc(view,head);
    DocTop(view);
    origin=PortFormPaint(DocPut,-1)&0xFFFFFFFF;
    while(TRUE){
      PortFMPage(view,origin);
      event=GetMsg(&x,&y,1<<MSG_KEY_DOWN|1<<MSG_MS_L_UP);
      if(event==MSG_MS_L_UP){
        if(!PortFMHit(view,x,y))continue;
      }else{
        if(x==CH_ESC || x==CH_SHIFT_ESC)break;
        if(x!='\n' && x!=CH_SPACE){
          PortFMMove(view,y);
          continue;
        }
      }
      doc_ce=view->cur_entry;
      if(doc_ce->type_u8==DOCT_TREE){
        doc_ce->de_flags^=DOCEF_CHECKED_COLLAPSED;
        continue;
      }
      item=doc_ce->user_data;
      PortFormPaint(view,origin,TRUE);
      name=FileNameForm(item->name,DOF_SIZE_MIN,Fs);
      if(!name)continue;
      if(!FileNameChk(name) || *name=='.' || !StrCmp(name,"~") || StrFirstOcc(name,"/:*?;")){
        Free(name);
        PopUpOk("Enter one valid filename");
        continue;
      }
      path=FileNameAbs(name);
      Free(name);
      if(!path || StrLen(path)>=STR_LEN || FileFind(path,,FUF_Z_OR_NOT_Z)){
        Free(path);
        PopUpOk("Name already used or too long");
        continue;
      }
      buf=RedSeaISORead(tmpde->full_name,item->full_name,&count);
      if(buf && FileWrite(path,buf,count,item->datetime))
        note=MStrPrint("Extracted %d bytes to %$$Q",count,path);
      else note=StrNew("Extraction failed");
      Free(buf);
      Free(path);
      PopUpOk(note);
      Free(note);
    }
    PortFormPaint(view,origin,TRUE);
    PortFMPage(view,-1);
    DocDel(view);
    DirTreeDel(head);
  }else PopUpOk("Select a RedSea data archive");
}"""
