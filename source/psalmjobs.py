"""V5.03 Psalmody score, menu and drawing adaptations."""

from pathlib import Path
import re


def units(scopes, quote):
    target = Path("sysunits.inc")
    base = len(target.read_text().splitlines())
    loader = Path("T/Apps/Psalmody/Load.HC").read_text("latin1")
    names = re.findall(r'(?m)^#include "([^"]+)"', loader)
    assert names == [
        "JukeBox",
        "JukePuppet",
        "Psalmody",
        "PsalmodyCtrls",
        "PsalmodyDraw",
        "PsalmodyFile",
        "PsalmodyMain",
    ]
    needs = 0
    with target.open("a") as out:
        for i, name in enumerate(names, base):
            path = "Apps/Psalmody/" + name + ".HC"
            data = Path("T", path).read_bytes().decode("latin1")
            # The header has only types / static initializers. The public
            # JukeSongsPuppet entry links against the score reader. Keep
            # private task and debugger helpers out of the command scope.
            scope = 0 if name in ("JukePuppet", "Psalmody") else scopes[path]
            fields = [
                "T:/Apps/Psalmody/Load.HC",
                "T:/Apps/Psalmody/Load.HC.Z",
                "T:/" + path,
                "T:/" + path + ".Z",
                data,
                "",
            ]
            out.write(
                "{"
                + ",".join(map(quote, fields))
                + f",{len(data)},{scope},{needs}}},\n"
            )
            needs |= 1 << i


def adapt(f, s):
    if f.name in ("PsmRecalcNoteXY", "PsmCvtSong"):
        s = s.replace("{", "{\n  U8 *spelling;", 1).replace(
            "note=music.note_map[*LstSub(note,psm_note_lst)-'A'];",
            "spelling=LstSub(note,psm_note_lst);note=music.note_map[*spelling-'A'];",
        )
    if f.name == "PsmLoadSongStr":
        # A malformed Play string must not stall the event loop.
        s = s.replace("  I64 note,i=0;", "  U8 *start_note; I64 note,i=0;")
        s = s.replace("      if (*st=='M')", "      start_note=st; if (*st=='M')")
        s = s.replace(
            "st=PsmMusicSetNoteLen(st,psm_duration);",
            """st=PsmMusicSetNoteLen(st,psm_duration);
      if(st==start_note){
        PsmNoteDel(tmpn);
        throw('BadNote');
      }""",
        )
    if f.name == "PsmLoadSong":
        # LexExtStr transfers ownership. Release each complete token even
        # when a malformed note in the middle of a later Play raises.
        s = s.replace("  U8 *st;", """  U8 *st,*words=NULL,*notes=NULL;
  I64 word_bytes;
  Bool found=FALSE;""")
        # A score editor reads the selected file as text. Expanding
        # #include or #exe here could import notes or run unrelated code.
        a = s.index("  CCmpCtrl *cc=")
        b = s.index("  if (FileOcc",a)
        s = s[:a] + """  U8 *source=FileRead(filename);
  if(!source)throw('NoSong');
  CCmpCtrl *cc=CmpCtrlNew(source,CCF_NO_DEFINES);
  if(!cc){Free(source);throw('NoSong');}
  try {
""" + s[b:]
        s = s.replace(
            "st=LexExtStr(cc);\n\t    PsmLoadSongStr(st,psm_octave,psm_duration);",
            """notes=LexExtStr(cc);
            if(!notes)throw('NoSong');
            PsmLoadSongStr(notes,psm_octave,psm_duration);
            Free(notes);notes=NULL;
            found=TRUE;""",
        )
        s = s.replace(
            "st=LexExtStr(cc);\n\t\tdo {",
            "words=st=LexExtStr(cc,&word_bytes);if(!words)throw('NoWords');\n\t\tdo {",
        ).replace(
            "} while (*st);",
            "} while (tmpn!=&psm.head && st<words+word_bytes && *st); Free(words);words=NULL;",
        )
        s = s.replace("  CmpCtrlDel(cc);", """  if(!found || cc->error_cnt)throw('NoSong');
  } catch {
    Free(notes);Free(words);
    CmpCtrlDel(cc);
  }
  CmpCtrlDel(cc);""")
    if f.name == "PsmSaveSong":
        # Copy the lyric for the ISO space conversion. A canceled file
        # dialog must leave the original word bytes and filename intact.
        s = s.replace("  U8 *ptr;", "  U8 *ptr,*word,*data,*old,*dest,*fresh,*merged; I64 size,len; Bool saved;")
        s = s.replace("if (ptr=tmpn1->word) {", """if (tmpn1->word) {
              ptr=word=StrNew(tmpn1->word);
              if(!ptr){DocDel(doc);return NULL;}""")
        s = s.replace(r'DocPrint(doc,"%Q\\0",tmpn1->word);', r'DocPrint(doc,"%Q\\0",word); Free(word);')
        assert s.count("Free(word);")==2
        s = s.replace("  if (full_filename)\n    Free(full_filename);\n  else", """  if (!full_filename) {
    if(StrLen(dirname)+10>=STR_LEN){DocDel(doc);return NULL;}""")
        s = s.replace("  DocWrite(doc,TRUE);", """  }
  if(!DocForm(&doc->filename)){
    DocDel(doc);psm.head.word="Save canceled. Shift-Esc discards the score.";
    return NULL;
  }
  if(FileFind(doc->filename.name)){
    data=FileRead(doc->filename.name,&size);
    if(!data || StrLen(data)!=size){
      Free(data);DocDel(doc);
      psm.head.word="Binary data present. Ctrl-A to save to another file.";
      return NULL;
    }
    old=NULL;
    if(full_filename)old=FileNameAbs(full_filename);
    dest=FileNameAbs(doc->filename.name);
    merged=NULL;
    if(old && dest && !StrCmp(old,dest)){
      fresh=DocSave(doc,&len);
      if(fresh)merged=PortPsmMerge(data,size,fresh,len,
          tempo_state.tempo!=psm.head.meter_top,
          tempo_state.stacatto!=psm.head.meter_bottom);
      Free(fresh);
    }
    Free(old);Free(dest);Free(data);
    if(!merged){
      DocDel(doc);
      psm.head.word="Cannot safely replace this file. Ctrl-A to save a new score.";
      return NULL;
    }
    saved=ToBool(FileWrite(doc->filename.name,merged,StrLen(merged),0,doc->file_attr));
    Free(merged);
  } else saved=DocWrite(doc);
  if(!saved){
    DocDel(doc);
    psm.head.word="Song not saved. Check the path and free space.";
    return NULL;
  }""")
    if f.name == "DrawIt" and f.path.endswith("/PsalmodyDraw.HC"):
        # Sprite writes normally go to the document layer. Keep the
        # keyboard on the application's local CDC at PsmDownKey's origin.
        s = s[: s.rindex("}")] + r"""
  dc->color=BLACK;
  Sprite3(dc,0,12*FONT_HEIGHT,0,__binary_17);
  GrPrint(dc,8,168,"<SPACE>         Rest");
  GrPrint(dc,8,180,"<BACKSPACE>     Deletes Last Note");
  GrPrint(dc,8,192,"Left Mouse      Drag note or shift word");
  GrPrint(dc,8,204,"Right Mouse     Change duration or set word");
  Sprite3(dc,16,228,0,__binary_6);
  if(psm.playing)Sprite3(dc,72,228,0,__binary_9);
  else Sprite3(dc,72,228,0,__binary_8);
  if(psm.record_entry->checked)Sprite3(dc,128,228,0,__binary_10);
  else Sprite3(dc,128,228,0,__binary_11);
  Sprite3(dc,184,228,0,__binary_7);
  GrPrint(dc,8,256,"Ctrl-Left      X Play      Z Record      Ctrl-Right");
  if(psm.head.word){dc->color=RED;GrPrint(dc,8,296,"%s",psm.head.word);dc->color=BLACK;}
  GrPrint(dc,8,272,"Ctrl-O Open    Ctrl-A Save As    Esc Save and exit    Shift-Esc Abort");
}"""
    if f.name == "PsmMenu":
        s = (
            s[: s.index("  DocClear;")]
            + "  DocClear;\n  DrawDC2;\n"
            + s[s.index("  PsmSetOctave(") :]
        )
    if f.name == "JukeBox":
        # Modal score chooser. DocMenu returns the selected CDirEntry
        # directly instead of launching a separate song preview task.
        a = s.index("    doc->user_put_key=")
        b = s.index("    while (tmpde)", a)
        s = (
            s[:a]
            + r"""    DocPrint(doc,"Tab selects song, Esc opens, Shift-Esc cancels.\n");
    if (_filename)
      DocPrint(doc,"Only the score and words are loaded. Save graphics separately.\n");
"""
            + s[b:]
        )
        # Browsing a directory must not rewrite files to update ratings.
        a = s.index('    if (FileOcc(',s.index('StrMatch("no nothing"'))
        b = s.index('\n\t  }',a)
        s = s[:a] + s[b:]
        a = s.index("      st2=StrNew(tmpde->name);")
        b = s.index("    DocDel(doc);", a)
        s = s[:a] + """      if (_filename) {
        Free(*_filename);
        *_filename=StrNew(tmpde->full_name);
      } else
        InStr("#include \\"%Q\\";",tmpde->full_name);
      break;
    }
""" + s[b:]
    if f.name == "Psalmody":
        # The live CD has not run the optional app installer.
        install = Path("T/Apps/Psalmody/Install.HC").read_text("latin1")
        s = s.replace(
            "  MusicSettingsRst;",
            '  if(!StrCmp(dirname,"~/Psalmody")){\n'
            + install
            + "  }\n  MusicSettingsRst;",
        )
        # The modal MenuNew parser runs outside the app's lexical scope.
        # Substitute its two private constants inside the nested menu text.
        body = Path("T", f.path).read_text("latin1")
        for name, value in re.findall(r"(?m)^#define (PSMF_\w+)\s+([0-9]+)", body):
            s = s.replace("MSG_CMD," + name + ")", "MSG_CMD," + value + ")")
        # The head sentinel never owns a note or a lyric. Borrow its word
        # slot for a static, non-modal status under the staff.
        s = s.replace("case '.':", "case '.':psm.head.word=NULL;")
        # Parse with a separate queue. Preserve the old cursor, lyrics
        # and tempo until the entire score has been accepted.
        s = s.replace("  U8 *filename=NULL,*st,*st2;", """  U8 *filename=NULL,*st,*st2;
  PsmNote old_score,*old_cursor;
  Bool opened,old_incomplete;
  I64 old_tempo,old_stac,new_octave;
  F64 old_speed,old_factor,new_duration;""")
        a = s.index("RegOneTimePopUp(ARf_PSALMODY_JUKEBOX")
        b = s.index("PsmPushMode(", a)
        s = s[:a] + """st2=NULL;
                JukeBox(dirname,&st2);
                if(st2){
                  old_cursor=psm.cur_note;
                  old_incomplete=psm.incomplete_entry->checked;
                  old_tempo=tempo_state.tempo;old_stac=tempo_state.stacatto;
                  old_speed=music.tempo;old_factor=music.stacatto_factor;
                  QueInit(&old_score);
                  if(psm.head.next!=&psm.head){
                    old_score.next=psm.head.next;
                    old_score.last=psm.head.last;
                    old_score.next->last=&old_score;
                    old_score.last->next=&old_score;
                  }
                  QueInit(&psm.head);
                  psm.cur_note=&psm.head;
                  new_octave=4;new_duration=1.0;
                  opened=FALSE;
                  try {
                    PsmLoadSong(st2,&new_octave,&new_duration);
                    opened=TRUE;
                  } catch {Fs->catch_except=TRUE;}
                  if(opened){
                    PsmSongDel(&old_score);
                    Free(filename);filename=st2;psm.head.word=NULL;
                    psm.scrn_x=0;
                    psm_octave=new_octave;psm_duration=new_duration;
                    psm.record_entry->checked=FALSE;
                    psm.cur_note=psm.head.next;
                  }else{
                    PsmSongDel(&psm.head);
                    if(old_score.next!=&old_score){
                      psm.head.next=old_score.next;
                      psm.head.last=old_score.last;
                      psm.head.next->last=&psm.head;
                      psm.head.last->next=&psm.head;
                    }
                    psm.cur_note=old_cursor;
                    psm.incomplete_entry->checked=old_incomplete;
                    tempo_state.tempo=old_tempo;tempo_state.stacatto=old_stac;
                    music.tempo=old_speed;music.stacatto_factor=old_factor;
                    Free(st2);
                    psm.head.word="Cannot read this song. The current score is unchanged.";
                  }
                }
                """ + s[b:]
        # Both Ctrl-A and Esc retain the current score on cancellation
        # or failure. Only a successful Esc save falls through to exit.
        s = s.replace("filename=PsmSaveSong(dirname,filename);", """st2=PsmSaveSong(dirname,filename);
                if(!st2){PsmPushMode(psm_octave);break;}
                Free(filename);filename=st2;psm.head.word=NULL;""")
        # Save the last accepted slider positions on the non-playing
        # PSMT_HEAD sentinel. Only PSMT_METER uses these as a meter.
        s = s.replace("Free(filename);filename=st2;psm.head.word=NULL;", """Free(filename);filename=st2;psm.head.word=NULL;
                psm.head.meter_top=tempo_state.tempo;
                psm.head.meter_bottom=tempo_state.stacatto;""")
        # Deliver the four embedded DolDoc LM commands through the task
        # queue when a button on the local CDC is pressed. The old y=18
        # cutoff allowed the separate document layer to receive those.
        a = s.index("      if (ms.pos_text.y-Fs->win_top<18)")
        b = s.index("      else", a)
        c = s.index("mo_got_msg:", b)
        s = s[:a] + s[s.index("msg_code=GetMsg", a) : b] + s[c:]
        s = s.replace(
            "PsmDownKey(arg1,arg2);",
            """if(228<=arg2<248) {
            if(16<=arg1<37) Msg(MSG_KEY_DOWN,0,SCF_CTRL|SC_CURSOR_LEFT);
            if(72<=arg1<93) Msg(MSG_KEY_DOWN,'x',0);
            if(128<=arg1<149) Msg(MSG_KEY_DOWN,'z',0);
            if(184<=arg1<205) Msg(MSG_KEY_DOWN,0,SCF_CTRL|SC_CURSOR_RIGHT);
            break;
          }
          PsmDownKey(arg1,arg2);""",
        )
        # The ISO app owns the optional previous filename string.
        s = s.replace(
            "  Free(dirname);\n  MenuPop;",
            "  Free(filename); Free(dirname);\n  MenuPop;",
        )
    return s
