static U64 gr_palette_std[16]={
0x000000000000,0x00000000AAAA,0x0000AAAA0000,0x0000AAAAAAAA,
0xAAAA00000000,0xAAAA0000AAAA,0xAAAA55550000,0xAAAAAAAAAAAA,
0x555555555555,0x55555555FFFF,0x5555FFFF5555,0x5555FFFFFFFF,
0xFFFF55555555,0xFFFF5555FFFF,0xFFFFFFFF5555,0xFFFFFFFFFFFF};
static U64 gr_palette_gray[16]={
0x000000000000,0x111111111111,0x222222222222,0x333333333333,
0x444444444444,0x555555555555,0x666666666666,0x777777777777,
0x888888888888,0x999999999999,0xAAAAAAAAAAAA,0xBBBBBBBBBBBB,
0xCCCCCCCCCCCC,0xDDDDDDDDDDDD,0xEEEEEEEEEEEE,0xFFFFFFFFFFFF};
static void GrPaletteColorSet(I64 color_num,U64 value){if((U64)color_num>=16)return; gxBGR bgr48={.v=value};

gxColors[color_num].r=bgr48.r>>10;
gxColors[color_num].g=bgr48.g>>10;
gxColors[color_num].b=bgr48.b>>10;
gxPaletteIndex(color_num);}
static U64 GrPaletteColorGet(I64 color_num){if((U64)color_num>=16)return 0; gxBGR res={0};
res.r=(0xFFFFu<<10)*gxColors[color_num].r/0xFC00;
res.g=(0xFFFFu<<10)*gxColors[color_num].g/0xFC00;
res.b=(0xFFFFu<<10)*gxColors[color_num].b/0xFC00;
return res.v;}
static U0 GrPaletteGet(U64 *bgr48)
{//16 colors
  I64 i;
  for (i=0;i<16;i++)
    bgr48[i]=GrPaletteColorGet(i);
}
static U0 GrPaletteSet(U64 *bgr48)
{//16 colors
  I64 i;
  for (i=0;i<16;i++)
    GrPaletteColorSet(i,bgr48[i]);
}
static U0 PaletteSetStd()
{//Activate std palette.
  GrPaletteSet(gr_palette_std);
}
typedef struct {
U64 next;
U64 cur_dir;
I64 left;
I64 right;
I64 top;
I64 bottom;
U64 draw_it;
U64 task_end_cb;
U64 song_task;
U64 animate_task;
I64 scroll_x;
I64 scroll_y;
I64 scroll_z;
U64 palette[16];
U32 win_inhibit;
U8 text_attr;
U8 title_src;
U8 border_attr;
U8 border_src;
U8 task_title[144];
U8 border;
U8 hide_cursor;
U8 highlight_cursor;
U8 scroll;
U8 autocomplete;
U8 pad[3];
} GXSettings; _Static_assert(sizeof(GXSettings)==392,"CTaskSettings");
static void savedWorkerFrame(U32 frame,I64 child,int song); static I64 checkedWorkerFrame(U8 *p,int field,U32 frame,I64 saved);
enum { GX_TSF_SAME_SONG=1 };
static GXSettings *gxSettingsPush(CTask *task,I64 flags){
 if(!TaskValidate(task))return NULL;
 U64 q=isoRoutine("SettingsPush",taskPtr(task),flags,0,0,0,0);
 if(!q||q>0xffffffffU||MSize((U8*)(U32)q)!=sizeof(GXSettings))return NULL;
 GXSettings *tmpse=(GXSettings*)(U32)q;
 if(!(flags&GX_TSF_SAME_SONG))
   savedWorkerFrame(q,tmpse->song_task,1);
 savedWorkerFrame(q,tmpse->animate_task,0);
 tmpse->autocomplete=acEnabled;
 return tmpse;}
static void gxSettingsPop(CTask *task,I64 flags){
 if(!TaskValidate(task))return;
 U8 *p=(U8*)taskPtr(task);
 U64 q=getWorld(p+OFF_tasks_next_settings,8);
 if(q>0xffffffffU||MSize((U8*)(U32)q)!=sizeof(GXSettings))return;
 GXSettings *tmpse=(GXSettings*)(U32)q;
 tmpse->animate_task=checkedWorkerFrame(p,OFF_tasks_animate_task,q,tmpse->animate_task);
 if(!(flags&GX_TSF_SAME_SONG))
  tmpse->song_task=checkedWorkerFrame(p,OFF_tasks_song_task,q,tmpse->song_task);
 // A temporary draw_it surface belongs to the settings frame. When
 // returning to a text task, restore any drawing that preceded it.
 // Explicit Sprite and DocSprite entries live in the document itself.
 if(J.drawOwner==(U32)p && J.hasBackdrop && !tmpse->draw_it){
   if(J.hasBackdrop==1) memcpy(demo.body,gxBackdrop,sizeof gxBackdrop);
   else graphicActive=0;
   J.hasBackdrop=0;
   gxOverlayUsed=0;
 }
 // The linked ISO code unlinks and frees the settings, restores
 // directory and callbacks, switches workers and runs both redraws.
 isoRoutine("SettingsPop",(U32)p,flags,0,0,0,0);
 task->text_attr=p[OFF_tasks_text_attr];
 task->border_attr=p[OFF_tasks_border_attr];
 task->title_src=p[OFF_tasks_title_src];
 task->border_src=p[OFF_tasks_border_src];
 task->win_inhibit=getWorld(p+OFF_tasks_win_inhibit,4);
 memcpy(task->task_title,p+OFF_tasks_task_title,sizeof task->task_title-1);
 task->task_title[sizeof task->task_title-1]=0;
 WinZBufUpdate();}