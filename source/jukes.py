"""Drive V5.03 Psalmody playlists through guest Play and record guest AU events.

There is no debugger sampling of instruction addresses in a Wasm song. Walk the
score with PsalmodyFile's own token loop, so a pass is a whole score. Ignore
arbitrary non-score statements and select files directly from the guest list.
"""

from pathlib import Path

PUPPET = "Apps/Psalmody/JukePuppet.HC"
RECORD = "Demo/AcctExample/TOS/TOSMisc.HC"
MENU = ("JukeSongTAD", "JukeSongSup", "JukeLines", "TADHymns")


def public(f):
    return (f.path == PUPPET and f.name == "JukeSongsPuppet") or (
        f.path == RECORD and f.name in MENU
    )


def song():
    original = Path("T/Apps/Psalmody/PsalmodyFile.HC").read_text("latin1")
    part = original.split("U0 PsmLoadSong(U8 *filename,", 1)[1].split(
        "U8 *PsmCvtSong", 1
    )[0]
    tok = part[part.index("  while (Lex(cc))") : part.index("  CmpCtrlDel(cc);")]
    a = tok.index("	    tmpn=psm.head.last;")
    b = tok.index("\n\t  }", a)
    tok = tok[:a] + """            st=LexExtStr(cc);
            words=NULL;
            if(cc->token==',' && Lex(cc)==TK_STR)
              words=LexExtStr(cc);
            Play(st,words);
            Free(st);
            Free(words);
            st=words=NULL;
            if(FramePtr("JukePlaying")>1)break;""" + tok[b:]
    tok = "\n".join(
        line
        for line in tok.splitlines()
        if "tempo_state." not in line and "Round(TEMPO_RANGE" not in line
    )
    tok = tok.replace(
        "music.tempo=cc->cur_f64-0.0005;",
        "if(0.01<=cc->cur_f64<=1000.0)music.tempo=cc->cur_f64-0.0005;",
    )
    tok = tok.replace(
        "music.stacatto_factor=cc->cur_f64-0.0005;",
        "if(0.001<=cc->cur_f64<=1.0)music.stacatto_factor=cc->cur_f64-0.0005;",
    )
    return (
        r"""{
  I64 i;
  U8 *st=NULL,*words=NULL;
  CCmpCtrl *cc=NULL;
  if(!name || passes<1 || !FileFind(name))return;
  MusicSettingsRst;
  for(i=0;i<passes;i++) {
    if(FramePtr("JukePlaying")>1)break;
    cc=CmpCtrlNew(MStrPrint("#include \"%Q\"",name));
    try {
"""
        + tok
        + r"""
    } catch {
      Free(st);
      Free(words);
      CmpCtrlDel(cc);
      Snd;
    }
    CmpCtrlDel(cc);
  }
  Snd;
}"""
    )


def adapt(f, s):
    if f.path == "Adam/ASnd.HC" and f.name == "Play":
        # During a playlist only, poll the focused task's ScanKey while
        # retaining both V5.03 absolute note deadlines. Normal Play and
        # simultaneous sound workers must not consume caller input.
        s=s.replace("  Bool tie;", """  Bool tie,playlist=FramePtr("JukePlaying")==1;
  I64 key,scan;""")
        for until in ("timeout_val", "timeout_val2"):
            s=s.replace("    SleepUntil("+until+");","""
    if(playlist) {
      do {
        SleepUntil(MinI64("""+until+""",cnts.jiffies+25));
        while(ScanKey(&key,&scan)) {
          if(key==CH_ESC || key==CH_SHIFT_ESC || key==CH_SPACE ||
             (scan&127)==SC_CURSOR_RIGHT) {
            Snd;
            if(key==CH_ESC || key==CH_SHIFT_ESC)FramePtrSet("JukePlaying",3);
            else FramePtrSet("JukePlaying",2);
            return;
          }
        }
      } while(cnts.jiffies<"""+until+""");
    }else SleepUntil("""+until+""");""")
        return s
    if f.path == PUPPET and f.name == "JukeSongPuppet":
        return song()
    if f.path == PUPPET and f.name == "JukeSongsPuppet":
        # Preserve Cd, selection order, timestamps, bounds and tree lifetime.
        a = s.index("  CTask *juke_task")
        b = s.index("  tmpde1=FilesFind")
        s = s[:a] + """  F64 t0;
  if(start_song<0 || end_song<=start_song || passes<1 || !IsDir(dirname) || !Cd(dirname))return;
""" + s[b:]
        s = s.replace(
            "    JukeSongPuppet(juke_task,passes,i,tmpde->name);",
            """    FramePtrSet("JukePlaying",1);
    JukeSongPuppet(NULL,passes,i,tmpde->full_name);
    if(FramePtr("JukePlaying")==3)break;""",
        )
        # If the guest lexer raises on a malformed source, reclaim the tree.
        s = s.replace("  for (i=start_song;", '''  FramePtrAdd("JukePlaying",1);
  try {
  for (i=start_song;''')
        s = s.replace(
            "  DirTreeDel(tmpde1);",
            '''  } catch { Snd; FramePtrDel("JukePlaying");DirTreeDel(tmpde1);return; }
  Snd;
  FramePtrDel("JukePlaying");
  DirTreeDel(tmpde1);''',
        )
        return s.replace("  Kill(juke_task);", "")
    if f.path != RECORD:
        return s
    if f.name == "CopyVideo":
        # Guest audio events carry the original guest clock. No physical
        # recorder or D:/Tmp, and no host media capture or file deletion.
        a = s.index("  Bool old_silent")
        b = s.index("  QueDel(")
        return s[:a] + r"""  U8 *dst=NULL;
  I64 i=0;
  if(QueCnt(&scrncast.snd_head)>1) {
    do {
      Free(dst);
      dst=MStrPrint("~/Juke%03d.AU",i++);
    } while(FileFind(dst));
    res=AUWrite(dst,&scrncast.snd_head,scrncast.t0_now,scrncast.t0_tS);
    if(FileFind(dst)) "Saved %s\n",dst;
    Free(dst);
  }
""" + s[b : s.index("  GR2MV(")] + s[s.index("  return res;") :]
    if f.name == "FrameGrabberToggle":
        # A synchronous recording may take less than the original hotkey
        # debounce interval. Scope ownership to this recording.
        a = s.index("  static F64 last_time")
        b = s.index("    if (fg_on)")
        s = s[:a] + s[b:]
        s = s.replace('      User("CopyVideo;Exit;\\n");', "      CopyVideo;")
        s = s.replace("      DelScrnShots;", "      if(scrncast.record)return;")
        s = s.replace("ScrnCast(ON,just_audio);", "ScrnCast(ON,TRUE);")
        return s[: s.index("      if (tos_theme)")] + "    }\n}"
    if f.name in MENU[:3]:
        # Leave an existing recording alone. Preserve the V5.03 guest
        # directory conventions, filename formatting and index arithmetic.
        s = s.replace(
            "  if (!fg_on)", "  Bool own=!fg_on && !scrncast.record;\n  if (own)"
        )
        s = s.replace("  if (fg_on)", "  if (own && fg_on)")
        cleanup = "if(own && fg_on)FrameGrabberToggle(FALSE,FALSE);"
        if f.name != "JukeSongTAD":
            cleanup += "Free(st);"
        s = s.replace("  JukeSongsPuppet(", "  try { JukeSongsPuppet(")
        s = s.replace(
            "  if (own && fg_on)", "  } catch {" + cleanup + "}\n  if (own && fg_on)"
        )
    return s
