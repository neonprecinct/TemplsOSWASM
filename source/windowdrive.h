// Window geometry is computed in the packed CTask by V5.03. Apply the
// calculated values to the compositor's private task without overwriting
// unrelated edits in guest memory during the command.
static int tilingWindows;
static void syncWindowGeometry(I64 addr, int update) {
  CTask *t = guestOwner(addr);
  if (!t || !TaskValidate(t))
    return;
  U8 *task = (U8 *)(U32)addr;
  // The application surface temporarily borrows the task record during a
  // draw callback. Keep those local bounds off the desktop terminal.
  if (J.inDraw && addr == J.drawOwner)
    return;
#define FIELD(name) ((I64)getWorld(task + OFF_tasks_##name, 8))
  // Keep malformed guest coordinates out of screen indexing.
  if (FIELD(win_left) < -4096 || FIELD(win_top) < -4096 || FIELD(win_right) > 4096 ||
      FIELD(win_bottom) > 4096 || FIELD(win_width) <= 0 || FIELD(win_height) <= 0 ||
      FIELD(win_left) > FIELD(win_right) || FIELD(win_top) > FIELD(win_bottom))
    return;
#define COPY_COORD(name) t->name = FIELD(name)
  COPY_COORD(win_left);
  COPY_COORD(win_right);
  COPY_COORD(win_top);
  COPY_COORD(win_bottom);
  COPY_COORD(win_width);
  COPY_COORD(win_height);
  COPY_COORD(pix_left);
  COPY_COORD(pix_right);
  COPY_COORD(pix_top);
  COPY_COORD(pix_bottom);
  COPY_COORD(pix_width);
  COPY_COORD(pix_height);
#undef COPY_COORD
#undef FIELD
  // SettingsPop2 and explicit WinHorz/WinVert calls can restore a
  // smaller rectangle. Do not maximize it again at the next resize.
  // Retiling itself has intermediate rectangles before WinMax runs.
  if (t==maximized && !tilingWindows) {
    int border=!(task[OFF_tasks_display_flags] & (1<<DISPLAYf_NO_BORDER));
    if (t->win_left!=border || t->win_top!=1+border ||
        t->win_right!=text.cols-1-border || t->win_bottom!=text.rows-1-border)
      maximized=NULL;
  }
  if (update && !tilingWindows)
    WinZBufUpdate();
}
// DrawCtrls performs both geometry changes in the source. Only its
// temporary alias may change size. A borderless window has no extra cells.
static void gxSyncBorder(I64 addr, I64 handle) {
  if (!J.inDraw || addr != J.drawOwner || !drawingWin.framed)
    return;
  CDC *dc = gxLookup(handle);
  if (!dc || !gxMeta(dc)->alias || dc->depth_buf)
    return;
  U8 *task = (U8 *)(U32)addr;
  if (dc->body == demo.body &&
      getWorld(task + OFF_tasks_pix_width, 8) == GX_FRAME_W &&
      getWorld(task + OFF_tasks_pix_height, 8) == GX_FRAME_H) {
    if (!gxBorderVisible) {
      gxClearBorder();
      gxBorderVisible = 1;
    }
    dc->body = gxBorderPixels;
    dc->width_internal = dc->width = GX_FRAME_W;
    dc->height = GX_FRAME_H;
  } else if (dc->body == gxBorderPixels) {
    dc->body = demo.body;
    dc->width_internal = dc->width = demo.width;
    dc->height = demo.height;
  }
}
// The mounted volume has no device sector cache. Compare the scanned
// record with the live directory entry before releasing its clusters.
static int releaseRecord(I64 dv, I64 cluster, I64 index, I64 copy, I64 dirname) {
  if(dv==GD_F && index==-1) {
    U8 *dir=gdDirNameAt(dv,dirname);
    char *name=literal(copy);
    return dir && !memoryFault && cluster>0 && diskDirectory(&fatDrive,(char*)dir)==cluster &&
           fatDelete(cluster,name);
  }
  CDrv *disk=gdBacking(dv);
  if (!disk || disk==&archiveDrive || cluster < disk->data_area || cluster >= disk->size || index < 2)
    return 0;
  U8 *dir = gdDirNameAt(dv,dirname);
  if (!dir || diskDirectory(disk,(char *)dir) != cluster)
    return 0;
  CDirEntry *base = (CDirEntry *)(driveBytes(disk) + cluster * BLK_SIZE);
  if (base->size > disk->size * BLK_SIZE - cluster * BLK_SIZE ||
      (U64)index >= base->size / sizeof(CDirEntry))
    return 0;
  CDirEntry *d = base + index;
  U8 *old = checked(copy, sizeof(CDirEntry), 0);
  if (!old || !*d->name || *d->name == '.' || (d->attr & RS_ATTR_DELETED))
    return 0;
  for (int i = 0; i < sizeof(CDirEntry); i++)
    if (old[i] != ((U8 *)d)[i])
      return 0;
  if (d->size && (d->clus < disk->data_area || d->clus >= disk->size ||
                  d->size > disk->size * BLK_SIZE - d->clus * BLK_SIZE))
    return 0;
  if (d->attr & RS_ATTR_DIR) {
    if (d->clus == disk->root_clus || !d->size)
      return 0;
    for (int i = 0; i < TASK_SLOTS; i++)
      if (TaskValidate(tasks + i) && gdCurrentDrive(tasks+i)==dv && readDirectory(tasks[i].dir) == d->clus)
        return 0;
    CDirEntry *sub = (CDirEntry *)(driveBytes(disk) + d->clus * BLK_SIZE);
    for (int i = 2; i < d->size / sizeof(CDirEntry) && *sub[i].name; i++)
      if (!(sub[i].attr & RS_ATTR_DELETED))
        return 0;
  }
  release(disk,d);
  return 1;
}

// Share individual indexed samples across the CDC boundary. The V5.03
// procedure retains the color operation and performs its own depth test.
static I64 gxSample(I64 handle,I64 x,I64 y,I64 operation,I64 value) {
  if(operation==7)return GX_MEASURE_HANDLE;
  if(operation==8) {
    if(available(x,0)<1)return 0;
    U8 *p=(U8 *)(U32)x,*end=p+available(x,0);
    return y?gxElemSize((CSprite *)p,end):SpriteSize(p,end);
  }
  if(operation>=4 && operation<=6) {
    CDC *dc=operation==5?gxTarget(handle):gxLookup(handle);
    if(!dc || !dc->body)return 0;
    U64 size=(U64)dc->width_internal*dc->height;
    if(operation==6)return (U64)x<size?dc->body[x]:0;
    // Shifted blits can read one word on either side. The V5.03
    // leading/trailing masks discard those bytes.
    if((U64)x>=size/8)return 0;
    U8 *word=dc->body+8*x;
    if(operation==5)memcpy(word,&value,8);
    else memcpy(&value,word,8);
    return value;
  }
  CDC *dc=operation?gxTarget(handle):gxLookup(handle);
  if(!dc || (U64)x>=dc->width_internal || (U64)y>=dc->height)
    return operation?0:-1;
  if(operation==1)return gxReady(dc);
  if(operation==3) {
    // GrPlot's temporary 2D mode preserves the surface's sharedDepth.
    // The ordinary public setter instead borrows a new guest buffer.
    if(value && dc->depth_buf)return 0;
    I32 *db=value?(I32 *)checked(value,4LL*dc->width_internal*dc->height,1):NULL;
    if(value && !db)return 0;
    dc->depth_buf=db;
    return 1;
  }
  U8 *p=dc->body+dc->width_internal*y+x;
  if(operation==2)*p=(U8)value;
  return *p;
}

// Project the new order only after checking every forward and back link.
// A freed, repeated or detached task invalidates the whole permutation.
static Bool syncWindowStack(I64 selected,Bool publish) {
  CTask *t=sys_winmgr_task,*ring[TASK_SLOTS],*focus=NULL;
  Bool member[TASK_SLOTS]={0};
  int count=0;
  do {
    if(!TaskValidate(t) || count==TASK_SLOTS || member[t-tasks])return FALSE;
    member[t-tasks]=TRUE;
    if (taskPtr(t)==selected)focus=t;
    count++;
    t=t->next_task;
  } while (t!=sys_winmgr_task);
  // Only live terminal tasks can become the browser keyboard owner.
  // A background task can still be moved by WinOnTopWindows.
  if (selected && (!focus || commandTarget(selected)!=focus))return FALSE;
  t=sys_winmgr_task;
  for(int i=0;i<count;i++) {
    if(!member[t-tasks])return FALSE;
    member[t-tasks]=FALSE;
    ring[i]=t;
    U8 *record=world.tasks[t-tasks];
    CTask *next=guestOwner(getWorld(record+OFF_tasks_next_task,8));
    if(!next || getWorld(world.tasks[next-tasks]+OFF_tasks_last_task,8)!=taskPtr(t))return FALSE;
    t=next;
  }
  if(t!=sys_winmgr_task)return FALSE;
  if(!publish)return TRUE;
  for (int i=0;i<count;i++){
    CTask *next=ring[(i+1)%count];
    ring[i]->next_task=next;
    next->last_task=ring[i];
  }
  if(focus)sys_focus_task=focus;
  return TRUE;
}
