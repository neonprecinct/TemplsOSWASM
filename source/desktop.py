"""Platform lowering for window, document, console and startup units."""

import json


def win(name):
    s = (
        unlocked(fn("Adam/Win", name))
        .replace("task=NULL", "task")
        .replace("update_z_buf=TRUE", "update_z_buf")
    )
    return (
        re.sub(r"\bCLI\b", "", s)
        .replace("i&3+1", "(i&3)+1")
        .replace("i&3==3", "(i&3)==3")
        .replace("cnt- i&~3", "cnt-(i&~3)")
        .replace("TaskDerivedValsUpdate(task,FALSE)", "TaskDerivedValsUpdate(task)")
        .replace("WinToTop(task);", "WinToTop(task,TRUE);")
        .replace(
            "WinToTop(sys_focus_task=task);", "WinToTop(sys_focus_task=task,TRUE);"
        )
    )


s = win("WinToTop")
# The browser has a single CPU and no child popup queues.
s = s[: s.index("  if (res && !Bt")] + s[s.index("  res+=WinOnTopWindows;") :]
s = (
    s.replace("task->gs->num", "task->cpu")
    .replace("WinOnTopWindows;", "WinOnTopWindows();")
    .replace("WinZBufUpdate;", "WinZBufUpdate();")
)
# The popup participates in the same display order as the user tasks.
# Expand HolyC's inclusive chained comparisons before passing them to C.
inside = (
    fn("Kernel/Display", "WinInside")
    .replace("task=NULL", "task")
    .replace("border=0)", "border)")
)
inside = inside.replace("<=x<=", "<=x && x<=").replace("<=y<=", "<=y && y<=")
s = (
    "\n".join(
        (
            inside,
            win("WinRefocus"),
            win("WinOnTopWindows").replace(chr(31), " "),
            s,
            win("WinFocus"),
        )
    )
    + "\n"
)
s += "\n".join(
    win(k) for k in ("WinHorz", "WinVert", "WinTileHorz", "WinTileVert", "WinMax")
)
s += (
    fn("Adam/Gr/GrTextBase", "TextBorder")
    .replace("task=NULL", "task")
    .replace("task,,", "task,0,")
)
s += fn("Adam/Gr/GrTextBase", "TextRect").replace(
    "gr.text_base(U8 *)", "(U8*)gr.text_base"
)
# The display stack also owns pointer events. Store rank outside CTask,
# so neither the CTask layout nor the framebuffer has to change.
rank = fn("Adam/Gr/GrInitB", "WinZBufUpdate")
uncovered = rank[rank.index("    for (ptr=gr.win_z_buf") : rank.rindex("  }")]
uncovered = uncovered.replace("gr.win_z_buf", "windowOwners").replace(
    "Bts(gr.win_uncovered_bitmap,*ptr++);", "windowUncovered|=1ULL<<*ptr++;"
)
rank = rank[
    rank.index("    task1=task=") : rank.index("    MemSet(gr.win_uncovered_bitmap")
]
rank = rank.replace("task->win_z_num=z++;", "windowRank[task-tasks]=z++;").replace(
    "if (Bt(", "if (!task->closed && Bt("
)
fill = (
    fn("Adam/Gr/GrInitB", "WinZBufFill")
    .replace("gr.win_z_buf(U8 *)", "(U8*)windowOwners")
    .replace("task->win_z_num", "windowRank[task-tasks]")
    .replace("MemSetU16", "fillOwner")
)
s += (
    "\n"
    + fill
    + "\nstatic void WinUpdateOwners(void){CTask *task,*task1; U16 *ptr; I64 i,z=1;\n"
    + rank
    + "    windowUncovered=0;\n"
    + uncovered
    + "}\n"
)

# WinMgrTask's five border gestures. Each browser move resumes one
# iteration of the original held-button loops, without blocking the page.
manager = fn("Adam/WinMgr", "WinMgrTask")
moves = re.findall(
    r"while \(ms.lb && TaskValidate\(task\)\) \{\s+(Win(?:Horz|Vert)\(.*?;)\s+WinMgrSleep;",
    manager,
    re.S,
)
assert len(moves) == 5
# Match the original border regions before starting a gesture. The
# corner cells carry frame glyphs and are outside both caption buttons.
border = manager[manager.rindex("if (!Bt(&task->win_inhibit,WIf_SELF_BORDER)"):]
guard = border[:border.index("if (ms.lb")].rstrip()
# While a HolyC command is suspended its packed window fields can be
# newer than the terminal's copy. Feed both versions to the same tests.
guard = guard.replace("&sys_focus_task->win_inhibit", "&focus_mask")
guard = guard.replace("&task->win_inhibit", "&task_mask")
regions = re.findall(r"if \((task->win_.*?)\) \{", border, re.S)
assert len(regions) == 7
def position(expr):
    return expr.replace("ms.pos_text.x", "col").replace("ms.pos_text.y", "row")
title, menu, close, *edges = [
    re.sub(r"<=(col|row)<", r"<=\1 && \1<", position(expr)) for expr in regions
]
kernel_header = Path("T/Kernel/KernelA.HH").read_text("latin1")
for flag in ("WIf_SELF_BORDER", "WIf_FOCUS_TASK_BORDER", "WIF_FOCUS_TASK_BORDER",
             "MSG_KEY_DOWN", "CH_CTRLM", "CH_SHIFT_ESC"):
    s += re.search(r"(?m)^#define " + flag + r"\s+\S+", kernel_header)[0] + "\n"
# WinMgrTask releases the two caption buttons by sending keys to the
# receiving task. Preserve the original scan-code halves, including Ctrl.
caption = manager[manager.index("if (!Bt(&task->win_inhibit,WIf_SELF_BORDER)"):]
caption = caption[:caption.index("goto wmt_start;",caption.index("Kill(task,FALSE);"))]
caption_calls = re.findall(r"TaskMsg\(task,0,MSG_KEY_DOWN,CH_(?:CTRLM|SHIFT_ESC),[^;]+\)", caption)
assert len(caption_calls) == 2
menu_post, close_post = (call.replace("TaskMsg(", 'isoRoutine("TaskMsg",') for call in caption_calls)
doc_key = fn("Adam/DolDoc/DocPutKey", "DocPutKey")
help_case = doc_key[doc_key.index("case SC_F1:"):doc_key.index("case SC_F2:")]
about_file, help_file = re.findall(r'Ed\((".*?")\);', help_case)
menu_case = doc_key[doc_key.index("case CH_CTRLM:"):doc_key.index("case CH_CTRLO:")]
notes_call = re.search(r'Ed\(".*?"\);', menu_case)[0]
menu_file = re.search(r'm=DocRead\((".*?")\);', menu_case)[1]
s += f"""
enum {{ WIN_HIT_NONE=-1, WIN_HIT_MENU=-2, WIN_HIT_CLOSE=-3 }};
#define DOC_ABOUT_PATH {about_file}
#define DOC_HELP_PATH {help_file}
#define PERSONAL_MENU_PATH {menu_file}
#define PERSONAL_NOTES_COMMAND {json.dumps(notes_call)}
static I64 isoRoutine(char *,I64,I64,I64,I64,I64,I64);
static I64 WinCaptionPost(U32 task,int mode) {{
  if (mode==WIN_HIT_MENU) return {menu_post};
  if (mode==WIN_HIT_CLOSE) return {close_post};
  return 0;
}}
static int WinBorderRegion(CTask *task, int col, int row,
                           U32 task_mask, U32 focus_mask, U32 display) {{
  Bool has_border=!Bt(&display,DISPLAYf_NO_BORDER);
  {guard}
    if ({title}) {{
      if ({menu}) return WIN_HIT_MENU;
      if ({close}) return WIN_HIT_CLOSE;
      return 0;
    }}
"""
for mode, expr in enumerate(edges, 1):
    s += f"    if ({expr}) return {mode};\n"
s += """
  }
  return WIN_HIT_NONE;
}
static int WinBorderHit(CTask *task,int col,int row) {
  return WinBorderRegion(task,col,row,task->win_inhibit,
      sys_focus_task ? sys_focus_task->win_inhibit : 0,task->display_flags);
}
static void WinDragAxis(Bool vertical,I64 first,I64 last,CTask *task);
static void WinDragStep(CTask* task,int mode,int col,int row,int x,int y) {
 if(!TaskValidate(task))return;
 switch(mode) {
"""
for index, move in enumerate(moves):
    move = position(move).replace("WinHorz(", "WinDragAxis(FALSE,").replace(
        "WinVert(", "WinDragAxis(TRUE,"
    )
    s += f" case {index}: {move} break;\n"
s += " }\n}\n"
# Preserve all eight source bits until the transparent-pixel test.
transparent = re.search(r"(?m)^#define TRANSPARENT\s+(\S+)",
                        Path("T/Kernel/KernelA.HH").read_text("latin1"))[1]
save("windows", s + f"\n#define PICTURE_TRANSPARENT {transparent}\n")


def terminal_blot():
    # The terminal is a screen bitmap with no transformations. Its layout
    # already accounts for scrolling. Specialize GrBlot for the EQU path
    # with transparency and the actual window Z buffer (GrBitMap.HC).
    s = fn("Adam/Gr/GrBitMap", "GrBlot")
    clip = (s[s.index("  if (x<0)") : s.index("  if (dc->flags & DCF_LOCATE_NEAREST)")]
            + s[s.index("    if (x+w1<0)") : s.index("  if (w1<w2<=")])
    clip = (clip.replace("  if (dc->flags & DCF_SCRN_BITMAP) {", "")
            .replace("  }\n", "")
            .replace("img->width", "img->w").replace("img->height", "img->h")
            .replace("dc->width", "(TEXT_COLS*FONT_WIDTH)")
            .replace("dc->height", "(TEXT_ROWS*FONT_HEIGHT)"))
    # Recompute the first owner on each scanline, so partial first
    # and last cells never require rounding a byte stride to a word.
    equ = s[s.index("here1a:") : s.index("      case ROPB_XOR:")]
    loop = equ[equ.index("    for (j=h1;", equ.index("win_z_num")) : equ.index("      if ((j+y)&7==7)")]
    loop = (loop.replace("for (j=h1;j<h2;j++) {", """for (j=h1;j<h2;j++) {
              win_z_buf_ptr=windowOwners+((j+y)/FONT_HEIGHT*TEXT_COLS+(w1+x)/FONT_WIDTH);""")
            .replace("TRANSPARENT", "PICTURE_TRANSPARENT")
            .replace("dc->color.c0.color=c;\n\t\t    GrPlot0(dc,x+i,y+j);",
                     "dc->body[(y+j)*dc->width_internal+x+i]=c&15;"))
    assert "GrPlot0" not in loop and "win_z_buf_ptr++" in loop
    save("terminalblot", """
static void terminalBlot(CTask *win_task, Picture *img) {
  CDC *dc=&frame;
  I64 x=img->x*FONT_WIDTH+img->left, y=img->y*FONT_HEIGHT+img->top;
  I64 i,j,k,w1,h1,w2,h2;
  U16 win_z_num=windowRank[win_task-tasks], *win_z_buf_ptr;
  U8 c,color_mask;
""" + clip + """
  if(w1>=w2 || h1>=h2)return;
  if(!pictureDamage(win_z_num,x+w1,y+h1,x+w2,y+h2))return;
  if(img->mesh)personalRotate(img);
  k=h1*img->w;
""" + loop + """
      k+=img->w;
    }
}
""")


terminal_blot()

s = (
    fn("Adam/AutoComplete/ACInit", "ACHashAdd")
    .replace("HashFind(w,ac.hash_table,HTT_WORD)", "HashFind(w)")
    .replace("ACAlloc(sizeof(CHashAC))", "(CHashAC*)ACAlloc(sizeof(CHashAC))")
    .replace(
        "tmpw->str=AStrNew(w);",
        "if(!tmpw)return NULL; tmpw->str=AStrNew(w); if(!tmpw->str){Free((U8*)tmpw);return NULL;}",
    )
    .replace("HashAdd(tmpw,ac.hash_table)", "HashAdd(tmpw)")
)
s += fn("Adam/AutoComplete/ACInit", "ACSingleFileAdd")
for k in ["ACSkipCrap", "ACPriorWordInStr", "ACFillInAdd"]:
    s += fn("Adam/AutoComplete/ACTask", k)
s = s.replace("Bt(char_bmp_alpha_numeric,", "alpha(")
s = s.replace("tmpw->str=AStrNew(w);", "tmpw->str=(U32)AStrNew(w);")
s = s.replace("fillin_matches[k+1]=tmpw;", "fillin_matches[k+1]=(U32)tmpw;")
r = fn("Adam/AutoComplete/ACTask", "ACPutChoices")
match = r[r.index("if (!MemCmp"):r.index("  tmpw=tmpw->next;")].strip()
match = match.replace("ac.cur_word", "buf").replace("tmpw->str", "(U8*)literal(tmpw->str)")
s += """
static void acMatch(U8 *buf){
  ac.num_fillins=0;
  if (!*buf || !ac.hash_table) return;
  if (acReindex || ac.hash_table!=indexTable) acBuildIndex();
  if (memoryFault) return;
  for (U32 i=initial[*buf];i;i=candidates[i].next) {
    CHashAC *tmpw=acEntry(candidates[i].address);
    if (!tmpw)continue;
""" + match + """
    if (memoryFault)return;
  }
}
"""
save("ac", s)
s = fn("Adam/DolDoc/DocTerm", "DocTermNew")
s = (
    s.replace("=DocNew;", "=DocNew();")
    .replace("  pdoc->right_click_link=&TermRightClickLink;", '  int link=findNative("TermRightClickLink");')
    .replace("DocBorderNew(pdoc)", "DocBorderNew(pdoc,link)")
    .replace("'Term'", "0x6d726554")
    .replace("  WinScrollsInit(Fs);", "  Fs->page=0;")
    .replace("  Raw(OFF);", "")
)
r = fn("Kernel/KTask", "UserCmdLine")
s += (
    r.replace("dummy=0", "dummy")
    .replace("no_warn dummy;", "(void)dummy;")
    .replace('CallExtStr("UserStartUp");', "UserStartUp();")
    .replace("    Dbg;", "    failBoot();")
    .replace("  UserTaskCont;", "  Fs->waiting=1;")
)
r = fn("Kernel/KTask", "User")
s += (
    r[: r.index("  TaskWait(task);")].replace("fmt=NULL,...", "fmt") + "return task;}\n"
)
r = (
    fn("HomeSys", "UserStartUp")
    + fn("HomeSys", "SrvStartUp")
    + fn("HomeSys", "StartUpTasks")
)
for a, b in [
    ("DocTermNew;", "DocTermNew();"),
    ("WinToTop;", "WinToTop(NULL,TRUE);"),
    ("WinZBufUpdate;", "WinZBufUpdate();"),
    ("  Dir;", "  Dir();"),
    ("=User;", "=User(NULL);"),
    ("WinToTop(user1);", "WinToTop(user1,TRUE);"),
    ("WinTileVert;", "WinTileVert();"),
    ('"Boot Time:%7.3fs\\n",tS;', "bootTime=now();"),
    ("Silent;", "Silent(ON);"),
]:
    r = r.replace(a, b)
s += r
save("home", s)
# The entire Once.HC file is now loaded by the runtime #include path.
# Adapt the keyboard part of YorN to receive browser events.
yor = fn("Kernel/StrB", "YorN")
s = (
    "static int YorN(int ch){"
    + yor[yor.index("    if (ch==") : yor.rindex("  }")]
    + " return -1;}"
)
s = s.replace('"$$PT$$NO$$FG$$\\n";', 'printColor(2,"NO\\n");').replace(
    '"$$PT$$YES$$FG$$\\n";', 'printColor(2,"YES\\n");'
)
save("once", s)
r = fn("Compiler/CMisc", "CmdLinePmt")
s = (
    "void CmdLinePmt(){char *st;"
    + r[r.index("  if (Fs->new_answer)") : r.index("  if (IsDbgMode")]
)
s = (
    s.replace("Fs->answer_type&~1!=RT_I0", "(Fs->answer_type&~1)!=RT_I0")
    .replace("st=DirCur", "st=Fs->dir")
    .replace('    "%s",st;', "    puts1(st);")
    .replace("    Free(st);", "")
    .replace("  '>';", "  RawPutChar('>');")
)
s = re.sub(r'(".*?"),Fs->answer_time,?[^;]*;', r"printAnswer(\1);", s)
save("prompt", s + "}")
# KMain now runs from the linked V5.03 HolyC body.
s = ""
r = src("StartOS")
s += (
    "\nstatic void prepareManager(){"
    + r[r.index("DocTermNew;") : r.index("RegInit;")]
    .replace("DocTermNew;", "DocTermNew();")
    .replace("WinVert(2,10);", "WinVert(2,10,NULL);")
    .replace('Spawn(&WinMgrTask,NULL,"Window Mgr")', "SpawnMgr()")
    + "}\nvoid StartOS(){prepareManager();WallPaperInit();StartUpTasks();}"
)
save("startup", s)
s = src("Kernel/KDate").split("U0 NowDateTimeStruct")[0]
# An increment from December must start at element zero (January is mon=1).
s = (
    s.replace("CDate cdt=0;", "CDate cdt={0};")
    .replace("ds.mon=0;", "ds.mon=1;")
    .replace("res*10+b>>60", "res*10+(b>>60)")
)
s = (
    s.replace("<<21/(15*15*3*625)", "*2097152/(15*15*3*625)")
    .replace(">>21+1", ">>21)+1")
    .replace("k=(625", "k=((625")
)
s = re.sub(r"date>=(mon_start_days[12]\[k\+1\]) && k<11", r"k<11 && date>=\1", s)
s = s.replace("625*15*15*3*", "625LL*15*15*3*")
save("date", s)
r = src("Kernel/BlkDev/DskDrv")
s = r[r.index("U8 blkdev_text_attr") : r.index("U0 DrvRep")]
s = (
    s.replace("drv_let=0", "drv_let")
    .replace("Let2Let(drv_let)", "drv_let==':'?'T':drv_let")
    .replace("Let2BlkDevType(drv_let)", "5")
    .replace("'A'<=drv_let<='Z'", "'A'<=drv_let&&drv_let<='Z'")
    .replace("BLACK<<4|WHITE", "(BLACK<<4)|WHITE")
)
r = src("Kernel/KTask")
s += (
    "void InitTaskWindow(CTask *task){"
    + r[r.index("  task->text_attr") : r.index("  if (blkdev.home_dir)")].replace(
        "WHITE<<4+BLUE", "(WHITE<<4)+BLUE"
    )
    + "}"
)
save("attrs", s)
# Import binary operator precedence, packed graphics types and predefined constants.
s = src("Compiler/CInit").split("cmp.binary_ops=d=")[1].split("d['=']")[0]
extra = re.findall(r"(d\[(?:TK_\w+|'[<>]')\])\s*=(.*?)<<16\+(IC_\w+);", s)
save("operators", "\n".join(f"{a}=(({b})<<16)+{c};" for a, b, c in extra))
s = Path("T/Adam/Gr/Gr.HH").read_text("latin1")
names = "Base Color Pt PtPt PtRad T".split()


def layout_record(name):
    m = re.search(
        r"public class CSprite" + name + r"\b(?: : CSprite(\w+))?\s*\{([^}]+)\};", s
    )
    fields = layout_record(m[1]) if m[1] else []
    return fields + [
        (n, int(t[1:]) // 8) for t, n in re.findall(r"\b(U8|I32)\s+(\w+);", m[2])
    ]


out = ""
for name in names:
    fields = layout_record(name)
    out += (
        '{"CSprite'
        + name
        + '",'
        + str(sum(t for n, t in fields))
        + ",{"
        + ",".join('"' + n + '"' for n, t in fields)
        + "},{"
        + ",".join(str(t) for n, t in fields)
        + "}},\n"
    )
save("fields", out)
save(
    "values",
    "\n".join(
        '{"' + k + '",' + k + "},"
        for k in re.findall(
            r"^#define (SPT_\w+)\b", Path("constants.inc").read_text("latin1"), re.M
        )
    ),
)
r = fn(red, "RedSeaInit")
s = (
    "Bool RedSeaInit(CDrv *dv){CRedSeaBoot br;memcpy(&br,volume,sizeof br);"
    + r[r.index("    if (br.signature") : r.index("    DrvFATBlkAlloc")]
    .replace("throw('Drv');", "return FALSE;")
    .replace("    RedSeaFreeFreeLst(dv);", "")
    + "return TRUE;}\n"
)
r = fn(red, "RedSeaAllocClus")
s += (
    r[: r.index("  if (cnt<=0)")].replace("I64_MAX", "0x7fffffffffffffffLL")
    + " if(cnt<=0)return 0;RedSeaFreeLstBuild(dv);"
    + r[r.index("    tmpf=dv->next_free;") : r.index("    for (i=0;")]
    .replace("throw('Drv');", "return 0;")
    .replace("tmpf!=&dv->next_free", "tmpf")
    + "for(i=0;i<cnt;i++)setUsed(dv,first+i,1);return first;}\n"
)
r = fn(red, "RedSeaFileWrite")
s += (
    r.replace("CDate cdt", "U64 cdt")
    .replace('PrintErr("Not RedSea Drv\\n");', "return 0;")
    .replace('PrintErr("Invalid FileName: \\"%s\\".\\n",name);', "return 0;")
    .replace(
        "RedSeaFilesDel(dv,cur_dir,de.name,0,FALSE,FALSE);",
        "if(!canWrite(dv,de.name))return 0;",
    )
    .replace("ClusAlloc(dv,0,blk_cnt,TRUE)", "RedSeaAllocClus(dv,blk_cnt)")
    .replace("de.clus=c;", "if(!c)return 0;de.clus=c;")
    .replace("de.datetime", "de.date")
    .replace("BlkWrite(dv,buf,c,blk_cnt);", "memcpy(driveBytes(dv)+c*512,buf,size);")
)
r = fn(red, "RedSeaCd")
s += "\nBool RedSeaCd(CDrv *dv,U8 *name,I64 cur_dir_clus){CDirEntry de;return RedSeaFileFind(dv,cur_dir_clus,name,&de,FUF_JUST_DIRS);}"
r = fn(red, "RedSeaMkDir")
s += (
    """
Bool RedSeaMkDir(CDrv *dv,U8 *cur_dir,U8 *name,I64 entry_cnt){
  if(entry_cnt<0||entry_cnt>8192)return FALSE;
  // Keep room for . and .. and the empty end marker. The drive does
  // not grow directories, so keep the existing eight-sector minimum.
  if(entry_cnt<61)entry_cnt=61;
  I64 cur_dir_clus=dv->dir,size=(((entry_cnt+3)<<6)+BLK_SIZE-1)&-BLK_SIZE;
  U8 *buf=CAlloc(size,NULL);
  if(!buf)return FALSE;
  CDirEntry *d_native=(CDirEntry*)buf;
  I64 c=RedSeaFileWrite(dv,cur_dir,name,buf,size,fileNow(),RS_ATTR_DIR);
  if(!c){Free(buf);return FALSE;}
"""
    + r[r.index("    d_native->attr=") : r.index("    BlkWrite(dv,buf,c,1)")]
    .replace("StrCpy(d_native->name,name);", 'StrCpy((char*)d_native->name,".");')
    .replace("d_native(U8 *)+=CDIR_SIZE;", "d_native++;")
    .replace("->datetime=Now", "->date=fileNow()")
    + "memcpy(driveBytes(dv)+c*512,buf,512);Free(buf);return TRUE;}"
)
save("drive", s)
r = fn("Kernel/BlkDev/DskDirB", "Cd")
s = (
    """static int resolveDrivePath(CDrv *dv,char*new_cur_dir,char*path,int create){
 if(StrLen(path)>510)return 0;
 if(match(path,"T:")||match(path,"::"))path+=2;
 char chg_to_buf[512],buf[512];StrCpy(chg_to_buf,path);
 if(!Fs->dir[0]||*path=='/')StrCpy(new_cur_dir,"/");
 else StrCpy(new_cur_dir,Fs->dir+2);
 int res=1;I64 cur_dir_clus;
"""
    + r[r.index("  while (*chg_to_buf") : r.index("      Free(new_cur_dir);")]
    + """
      StrCpy(new_cur_dir,"/Home");
    } else if (StrCmp((U8*)buf,(U8*)".") && *buf) {
      cur_dir_clus=diskDirectory(dv,new_cur_dir);
      if(!cur_dir_clus||StrLen(new_cur_dir)+StrLen(buf)+2>=256)return FALSE;
      res=RedSeaCd(dv,(U8*)buf,cur_dir_clus);
      if(!res && create && StrLen(buf)<=37 && !StrFirstOcc(buf,":*?;")){
        dv->dir=cur_dir_clus;
        if(canWrite(dv,(U8*)buf) && (!*slot->name || slot->attr&256))
          res=RedSeaMkDir(dv,(U8*)new_cur_dir,(U8*)buf,60);
      }
      if(res){
        if(!equal(new_cur_dir,"/"))StrCpy(new_cur_dir+StrLen(new_cur_dir),"/");
        StrCpy(new_cur_dir+StrLen(new_cur_dir),buf);
      }
    }
  }
  return res;
}
"""
)
save(
    "cd",
    s.replace('StrLastRem(new_cur_dir,"/");', 'StrLastRem(new_cur_dir,"/",NULL);')
    .replace('StrCmp(buf,"..")', '!equal(buf,"..")')
    .replace('StrCmp(buf,"~")', '!equal(buf,"~")'),
)
s = "\n".join(
    fn("Kernel/StrA", k)
    for k in ["StrOcc", "StrFirstOcc", "StrFirstRem", "StrLastOcc", "StrLastRem"]
)
s = s.replace("U8 *", "char *").replace("dst=NULL", "dst")
s += (
    fn("Kernel/StrA", "StrPrintHex")
    .replace("num;I64", "num,I64")
    .replace('"(U8 *)[', '"[')
)
s += fn("Kernel/StrA", "PutHex").replace('"%s",buf;', "puts1((char*)buf);")
save("strings", s)
s = fn("Kernel/EdLite", "EdLiteUpdate")
s = (
    s.replace("text.raw_col=0;", "edX=edY=0;")
    .replace("text.rows", "Fs->win_height")
    .replace("text.cols", "Fs->win_width")
    .replace(
        "line_start_col<=k<line_start_col+", "line_start_col<=k&&k<line_start_col+"
    )
    .replace("'' ch;", "edPrint(ch=='\\t'?32:ch);")
    .replace("'\\n';", "edX=0,edY++;")
    .replace("'<EOF>';", 'for(char*p="<EOF>";*p;p++)edPrint(*p);')
)
s = (
    s[: s.index("  text.raw_col=")]
    + """ TextChar(Fs,0,cursor_col-line_start_col,cursor_row,(0xe0<<8)|cur_line->line[cur_col]);}"""
)
r = fn("Kernel/EdLite", "EdLite")
s += (
    """\nstatic int editMove(int sc){
 CLine*tmpl;int i;switch(sc){"""
    + r[r.index("  case SC_CURSOR_UP:") : r.index("  case SC_DELETE:")]
    .replace("&head", "&edHead")
    .replace("text.rows", "Fs->win_height")
    + "default:return 0;}return 1;}"
)
save("editor", s)
math = ["FloorU64", "CeilU64", "RoundI64", "FloorI64", "CeilI64"]
groups = {
    "Kernel/KMathB": math,
    "Adam/AMath": ["DistSqrI64"],
    "Adam/ASnd": ["Ona2Note", "Ona2Octave"],
    "Kernel/KDate": [
        "YearStartDate",
        "DayOfWeek",
        "Bcd2Bin",
    ],
}
funcs = []
lib = []
calls = []
for path, keys in groups.items():
    for k in keys:
        s = fn(path, k)
        if path != "Kernel/KDate":
            funcs.append(s)
        n = s.split(")")[0].count(",") + 1
        id = 100 + len(lib)
        lib.append('{"%s",%d,%d,%d},' % (k, id, n, n))
        calls.append("case %d:return %s(%s);" % (id, k, ",".join("abcdef"[:n])))
save("math", "\n".join(funcs))
save("library", "\n".join(lib))
save("calls", "\n".join(calls))
# In-memory intermediate code, linked as in the original compiler. No native registers.
s = fn("Compiler/PrsLib", "ICAdd")
s = (
    s.replace("I64 flags=0", "...")
    .replace("MAlloc(sizeof(CIntermediateCode))", "&ir[count++]")
    .replace("opcode_and_precedence.u16[0]", "opcode_and_precedence&65535")
    .replace("opcode_and_precedence.u16[1]", "opcode_and_precedence>>16")
)
s = (
    s[: s.index("  if (cc->pass_trace)")]
    + "  I64 flags=0;\n"
    + s[s.index("  tmpi->ic_flags=flags;") :]
)
s += (
    fn("Compiler/PrsLib", "COCInit")
    .replace("QueInit(&tmpcbh->coc_head.next);", "QueInit(&tmpcbh->coc_head);")
    .replace("QueInit(&tmpcbh->coc_next_misc);", "")
)
s += fn("Compiler/OptLib", "OptLead1")
save("ir", s)
s = fn("Compiler/CMain", "LexStmt2Bin")
s = (
    s[: s.index("  Btr(")]
    + s[s.index("  COCInit") : s.index("      if (res=COCCompile")]
    + "      res=COCCompile(cc,&size,NULL,_type);\n    }\n  }\n  return res;\n}"
)
s = (
    s.replace("I64 cmp_flags=0", "I64 cmp_flags")
    .replace("I64 size,i,j,k,*res=INVALID_PTR;", "I64 size; U8 *res=NULL;")
    .replace("PrsStmt(cc,,,cmp_flags)", "PrsStmt(cc,cmp_flags)")
)
w = fn("Kernel/KTask", "ExeCmdLine")
s += (
    "\nI64 ExeCmdLine(CCmpCtrl *cc){I64 type,res=0;double t0;U8*machine_code;"
    + w[w.index("  while (cc->token") : w.index("    if (Fs->title_src")]
    + w[
        w.index("    cc->flags&=") : w.index(
            "      if (!(cc->flags&CCF_HAS_MISC_DATA))"
        )
    ]
    + "}}return res;}"
)
s = (
    s.replace("LexStmt2Bin(cc,&type)", "LexStmt2Bin(cc,&type,0)")
    .replace("INVALID_PTR", "NULL")
    .replace("=tS", "=now()")
    .replace("Call(machine_code)", "runScalar(machine_code,pos,numericFaultByte,&trap)")
)
save("exec", s)
save("wild", fn("Kernel/StrA", "WildMatch"))
r = fn(red, "RedSeaFreeLstBuild")
s = r[: r.index("  try {")] + """  dv->next_free=NULL;
  static CFreeLst list[65536]; int cnt=0;
""" + r[r.index("    while (first<max_blk)") : r.index("    if (unlock)")] + "}"
s = (
    s.replace("DrvFATBlkSet(dv,first+i);", "")
    .replace(
        "Bt(dv->cur_fat_blk,(first+i-dv->data_area)&(BLK_SIZE<<3-1))", "isUsed(dv,first+i)"
    )
    .replace("AMAlloc(sizeof(CFreeLst))", "&list[cnt++]")
    .replace(
        "QueIns(tmpf,dv->last_free);", "tmpf->next=dv->next_free;dv->next_free=tmpf;"
    )
)
save("free", s)
# Indexed, offscreen CDC paths. Clipping is in the program's own coordinates.
g = "Adam/Gr/GrPrimatives"
h = "Adam/Gr/GrMath"
s = fn(h, "ClipLine")
for op in ["GrClamp", "DCClipLine", "GrPeek", "GrPlot"]:
    r = (
        fn(g, op)
        .replace("dc=gr.dc", "dc")
        .replace("width=0,I64 height=0", "width,I64 height")
    )
    if op in ["GrClamp", "DCClipLine"]:
        i = r.index("if (dc->flags & DCF_SCRN_BITMAP)")
        r = r[:i] + r[r.index("}", i) + 1 :]
    elif op == "GrPeek":
        r = r[: r.index("  CTask")] + r[r.index("    if (!(0<=x<dc->width)") :]
    elif op == "GrPlot":
        r = (
            r[: r.index("  CTask")]
            + "dc->depth_buf=NULL;"
            + r[r.index("    if (0<=x<dc->width") :]
        )
    s += r.replace("0<=x<dc->width", "0<=x&&x<dc->width").replace(
        "0<=y<dc->height", "0<=y&&y<dc->height"
    )
r = src(g).split("class CFFRay")[1].split("public I64 GrFloodFill(")[0]
r = "typedef struct" + r.replace("};", "}CFFRay;").replace(
    "switch [f->state]", "switch (f->state)"
).replace(
    "CFFRay *f_dc=MAlloc(sizeof(CFFRay)*0x80000),*f=f_dc;",
    "static CFFRay storage[640*480+2];CFFRay *f_dc=storage+1,*f=f_dc;",
).replace(
    "Free(f_dc);", ""
).replace(
    # Desktop captures can span more rows than an original graphics surface.
    # Stop at the scratch limit even for pathological one-pixel mazes.
    "f[1].x=f->x1;",
    "if(f>=storage+640*480)return res; f[1].x=f->x1;",
)
s += r
r = (
    fn(g, "GrFloodFill")
    .replace("dc=gr.dc", "dc")
    .replace("not_color=FALSE,I64 z=0,I32 *db=NULL", "not_color,I64 z,I32 *db")
)
r = (
    r[: r.index("      if (dc->color.c1.rop")]
    + "      if(dc->color2==dc->color && gxFillSolid(dc))goto ff_done;\n"
    + r[r.index("      dc->flags&=") :]
)
r = r.replace("  old_brush=dc->brush;", """  {
    U64 bytes=((U64)dc->width_internal*dc->height+7)/8;
    if(bytes>sizeof fillSeen)return 0;
    memset(fillSeen,0,bytes);
  }
  old_brush=dc->brush;""")
r = r.replace("      res=GrFloodFillRay(dc,x,y,z,db);",
              "      {gxFilling=1;res=GrFloodFillRay(dc,x,y,z,db);gxFilling=0;}")
s += r.replace("CColorROPU32", "I64").replace("dc->color.c0.color", "dc->color")
r = fn(h, "Circle")
r = (
    r[: r.index("I64 step=1")]
    + "I64 step,F64 start_radians,F64 len_radians)\n"
    + r[r.index("{") :]
)
r = (
    r.replace("1<<GR_SCALE1_BITS*", "(1<<GR_SCALE1_BITS)*")
    .replace("cx+x>>GR_SCALE2_BITS", "cx+(x>>GR_SCALE2_BITS)")
    .replace("cy+y>>GR_SCALE2_BITS", "cy+(y>>GR_SCALE2_BITS)")
)
s += r
r = fn(g, "GrCircle")
r = (
    r[: r.index("I64 step=1")]
    + "I64 step,F64 start_radians,F64 len_radians)\n"
    + r[r.index("{") :]
)
s += r.replace("dc=gr.dc", "dc").replace("Circle(dc,", "Circle((U8*)dc,")
save("prim", s)
r = (
    Path("graphics.inc")
    .read_text("latin1")
    .replace(
        "DCClipLine((U8*)dc,&x1,&y1,&x2,&y2)", "DCClipLine(dc,&x1,&y1,&x2,&y2,0,0)"
    )
)
save("graphics", r)
s = src("Kernel/KMathB").split("#define LIN_CONGRUE_A")[1]
s = "#define LIN_CONGRUE_A" + s
s = s.replace("I64 res=Fs->rand_seed", "U64 res=Fs->rand_seed").replace(
    "LIN_CONGRUE_A*res^(res&0xFFFFFFFF0000)>>16+LIN_CONGRUE_C",
    "(LIN_CONGRUE_A*res^((res&0xFFFFFFFF0000)>>16))+LIN_CONGRUE_C",
)
s = re.sub(r"res\.[iu]\d+\[0\]", "res", s)
s = s.replace("seed=0,CTask *task=NULL", "seed,CTask *task")
# Adapt both expressions and assignments to the packed task fields.
# The ISO's random flag occupies its own bit, separate from TASK_LOCK.
rand_bit=int(re.search(r"(?m)^#define TASKf_NONTIMER_RAND\s+(\d+)",
                        Path("T/Kernel/KernelA.HH").read_text("latin1"))[1])
assert 0<=rand_bit<32 and s.count("Fs->rand_seed=res;")==7
s=(s.replace("Fs->rand_seed=res;", "taskRandomWrite(Fs,res);")
    .replace("Fs->rand_seed","taskRandomRead(Fs)")
    .replace("Bt(&Fs->task_flags,TASKf_NONTIMER_RAND)",f"taskRandomMode(Fs,{rand_bit},0)")
    .replace("LBts(&task->task_flags,TASKf_NONTIMER_RAND)",f"taskRandomMode(task,{rand_bit},1)")
    .replace("LBtr(&task->task_flags,TASKf_NONTIMER_RAND)",f"taskRandomMode(task,{rand_bit},-1)")
    .replace("task->rand_seed=seed","taskRandomWrite(task,seed)")
    .replace("task->rand_seed^=GetTSC","taskRandomWrite(task,taskRandomRead(task)^GetTSC)"))
assert "->rand_seed" not in s and "->task_flags" not in s
save("rand", s)

bootdefs = re.findall(
    r"^#define (BOOT_SRC_\w+)\s+(\d+)",
    Path("T/Kernel/KernelA.HH").read_text("latin1"),
    re.M,
)
save("bootdef", "".join(f"#define {name} {num}\n" for name, num in bootdefs))
save("bootnames", "".join(f'{{"{name}",{name}}},\n' for name, num in bootdefs))

# Source table for the supported packed elements. Their pointer arithmetic
# uses file offsets and includes no native queue links in this ABI.
s = src("Adam/Gr/SpriteNew")
sizes = {
    "Base": 1,
    "Color": 2,
    "DitherColor": 3,
    "T": 5,
    "Pt": 9,
    "PtPt": 17,
    "PtRad": 13,
    "NumPtU8s": 13,
}
base = [
    sizes.get(t, 0)
    for t in re.findall(
        r"sizeof\(CSprite(\w+)\)",
        s.split("sprite_elem_base_sizes[SPT_TYPES_NUM]={")[1].split("};")[0],
    )
]
r = fn("Adam/Gr/SpriteNew", "SpriteElemSize")
r = (
    r[: r.index("    case SPT_POLYLINE")]
    + r[r.index("    case SPT_POLYPT") : r.index("    case SPT_BSPLINE2")]
    + r[r.index("  }\n  return i;") :]
)
save(
    "element",
    "static int sprite_elem_base_sizes[SPT_TYPES_NUM]={"
    + ",".join(map(str, base))
    + "};\n"
    + r.replace("tmpg->npu.num", "tmpg->x1").replace(
        "I64 i=", "if(tmpg->type>=SPT_TYPES_NUM)return 0; I64 i="
    ),
)
# GrRect's clipping for an offscreen DC, with a plain indexed span store.
r = fn("Adam/Gr/GrBitMap", "GrRect")
s = (
    """I64 GrRect(CDC*dc,I64 x,I64 y,I64 w,I64 h){
  I64 w1,h1,w2,h2;
  if(dc->flags & DCF_LOCATE_NEAREST)gxLocateRect(dc,x,y,w,h);
  if(dc->flags & DCF_DONT_DRAW)return 0;
"""
    + r[
        r.index("  if (x<0)") : r.index(
            "  if (dc->flags & DCF_SCRN_BITMAP)", r.index("  if (x<0)")
        )
    ]
    + r[r.index("  if (x+w2>dc->width)") : r.index("  if (w1<w2<=w")]
    + """  if(w1>=w2||h1>=h2)return 0;
  for(I64 j=h1;j<h2;j++)memset(dc->body+(j+y)*dc->width_internal+x+w1,dc->color,w2-w1);
  return (w2-w1)*(h2-h1);
}
"""
)
r = fn("Adam/Gr/GrSpritePlot", "Sprite3")
s += """static int Sprite3(CDC*dc,I64 x,I64 y,I64 z,U8*elems,U8*end){
 CSprite*tmpg=(CSprite*)elems;
 I64 old_color=dc->color,i;
 while((U8*)tmpg<end && (tmpg->type&SPG_TYPE_MASK)){
  if(tmpg->type>=SPT_TYPES_NUM||tmpg->type==SPT_POLYPT)return 0;
  int bytes=SpriteElemSize(tmpg);
  if(!bytes||bytes>end-(U8*)tmpg)return 0;
  switch(tmpg->type&SPG_TYPE_MASK){
"""
for tag in [
    "COLOR",
    "PT",
    "FLOOD_FILL",
    "FLOOD_FILL_NOT",
    "SHIFT",
    "LINE",
    "CIRCLE",
    "RECT",
]:
    case = (
        r[r.index("      case SPT_" + tag + ":") :].split("break;", 1)[0] + "break;\n"
    )
    case = case.replace(
        "dc->color&~(COLORROP_COLORS_MASK|ROPF_DITHER)|tmpg->c.color",
        "((U8*)tmpg)[1]&15",
    ).replace("dc->color=dc->color.c0;", "")
    case = re.sub(r"tmpg->(?:p|pp|pr)\.", "tmpg->", case).replace(
        "tmpg->radius", "limited(tmpg->x2)"
    )
    case = (
        case.replace("GrLine3", "GrLine")
        .replace("GrCircle3", "GrCircle")
        .replace("GrPlot3", "GrPlot")
        .replace("GrRect3", "GrRect")
        .replace("GrFloodFill3", "GrFloodFill")
    )
    case = case.replace(",z,", ",").replace(",z);", ");")
    if tag == "LINE":
        case = case.replace(");", ",1,0);")
    if tag == "CIRCLE":
        case = case.replace(");", ",1,0,6.28318530718);")
    if tag.startswith("FLOOD_FILL"):
        case = case.replace(");", ",0,NULL);")
    s += case
save(
    "plot",
    s + """  default:return 0;
  }
  tmpg=(CSprite*)((U8*)tmpg+bytes);
 }
 dc->color=old_color;
 return (U8*)tmpg<end;
}""",
)
