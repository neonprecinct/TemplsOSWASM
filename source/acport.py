"""Adapt the V5.03 completion task to one step per browser edit."""


def adapt(f, s):
    if f.path == "Adam/AutoComplete/ACInit.HC":
        if f.name == "ACInit":
            # The volume layer already reads compressed dictionary files.
            # Keep the mounted disk unchanged and use the boot hash size.
            s=s.replace("  CBlkDev *bd=Let2BlkDev;", """  CHashTable *next;
  if (LBts(&ac.flags,ACf_INIT_IN_PROGRESS))return;
  if (!(next=HashTableNew(16384,adam_task))) {
    LBtr(&ac.flags,ACf_INIT_IN_PROGRESS);
    return;
  }""")
            s=s[:s.index("  while (LBts(")]+s[s.index("  HashTableDel("):]
            # ac.cur_word points at the page-owned scratch area.
            return s.replace("HashTableNew(2048,adam_task)","next").replace(
                "  Free(ac.cur_word);","  ac.num_fillins=ac.partial_len=0;")
        if f.name == "ACMainFileLstTraverse":
            # Use the same compiled ACSingleFileAdd as boot. Per-character
            # service crossings would exhaust the foreground command budget.
            return s.replace("ACSingleFileAdd(buf);","if (buf) PortAC(7,buf);")
    if f.path == "Adam/AutoComplete/ACFill.HC" and f.name == "ACMan":
        # A browser viewer is a retained foreground page. The source
        # index includes routines with no browser implementation yet.
        i=s.index(" &&\n",s.index("(tmpw=ac.fillin_matches"))
        return s[:i]+""") {
    if ((tmph=HashFind(tmpw->str,Fs->hash_table,HTG_SRC_SYM)) && tmph->src_link)
      PortAC(9,tmph->src_link);
    else
      PortAC(8,tmpw->str);
  }
}"""
    if f.path == "Adam/AutoComplete/ACFill.HC" and f.name in ("ACFillIn", "ACDFillin"):
        return s.replace("In(s+ac.partial_len);", "PortAC(4,s+ac.partial_len);")
    if f.path == "Adam/AutoComplete/ACFill.HC" and f.name == "ACDPopUpDef":
        # Retain a DolDoc page instead of spawning another terminal to
        # compile and run a formatted ACDDefsPut(...);View; command.
        return s[:s.index("  U8 *buf;")]+"""  CDoc *doc=DocNew;
  if (doc) {
    ACDDefsPut(doc,st,num);
    PortAC(10,doc);
    DocDel(doc);
  }
}"""
    if f.path == "Adam/AutoComplete/ACFill.HC" and f.name == "ACDWordPtAt":
        # Keep the ISO binary search, including markers inside the I16
        # definition offsets. Walk up to eight bytes per checked iteration
        # so thousands of real lookups in WordSearch fit one command.
        # Each replacement preserves the mounted source's line numbers.
        scan="while (*r!=ACD_WORD_CHAR && r>acd.word_lst)"
        extra="if (*r==ACD_WORD_CHAR) break; r--; " * 7
        assert s.count(scan)==2
        for indent in ("\t  ","\t"):
            loop=scan+"\n"+indent+"r--;"
            assert loop in s
            s=s.replace(loop,scan+" {\n"+indent+
                "r--; if (r>=acd.word_lst+7) { "+extra+"} }")
        # Before the first record end can be one byte below the buffer.
        # Its last byte is the list terminator, never a record header.
        return s.replace("    r=(start+end)>>1;\n    while",
            "    if (end<acd.word_lst || start>=acd.word_lst+acd.word_lst_size-1) "
            "return acd.word_lst; r=(start+end)>>1;\n    while").replace(
            "  if (*r==ACD_WORD_CHAR)\n    return r;",
            "  if (r<acd.word_lst+acd.word_lst_size && *r==ACD_WORD_CHAR)\n    return r;")
    if f.path != "Adam/AutoComplete/ACTask.HC":
        return s
    if f.name == "ACDDictWordsAdd":
        return s.replace("i<ACD_FILLINS_NUM;",
            "i<ACD_FILLINS_NUM && ptr<acd.word_lst+acd.word_lst_size;")
    if f.name == "AutoComplete":
        # The window lives in a reusable slot in the single-CPU task ring.
        # Avoid blocking its own event loop performing TaskWait/DeathWait.
        return s[: s.index("  while (Bt")] + s[s.index("  if (val)") :].replace(
            'Spawn(&ACTask,NULL,"AutoComplete");', "PortAC(1,0);"
        ).replace("TaskWait(ac.task);", "").replace(
            "WinToTop(ac.task);", "PortAC(1,0);"
        ).replace(
            "Kill(ac.task);", "PortAC(2,0);"
        ).replace(
            "DeathWait(&ac.task);", "ac.task=NULL;"
        )
    if f.name == "ACTask":
        # Browser edits wake the task. The retained popup has already
        # been created by StartUpTasks. Modifier chords go to KeyDev.
        return (
            s[: s.index("  Fs->task_end_cb")]
            + s[s.index("    original_focus_task=") : s.index("    Sleep(333);")]
            + "}"
        )
    if f.name == "ACTaskNormal":
        # The prompt is a retained input line, separate from DocPut.
        return (
            s[: s.index("  if ((doc=DocPut")]
            + "  if (TaskValidate(focus_task) && original_focus_task==sys_focus_task && focus_task!=Fs)\n"
            + "    ACPutChoices(NULL,NULL,focus_task,TRUE);\n}"
        )
    if f.name == "ACPutChoices":
        # PortAC returns the current line of text, its caret, and the
        # prepared current-word buffer. Look up and rank actual CHashACs.
        return (
            s[: s.index("  src=DocScanLine")]
            + "  src=PortAC(0,focus_task); if (!src) return;\n"
            + "  data_col=PortAC(3,focus_task);buf=PortAC(5,0);\n"
            + s[s.index("  if (data_col==-1)") : s.index("  data_col=ACSkipCrap")]
            + "  ac.cur_word=buf;\n  PortAC(6,0);\n}"
        )
    return s
