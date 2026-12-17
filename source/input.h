// Resume the one foreground HolyC activation on V5.03 input. The user queue
// is real guest CJob storage. The tab never busy-waits for the next message.
static struct {
  U32 fp, doc, entry;
} docAction;
#include "editorpeer.h"
static void returnToParkedEditor(void);
// The desktop can keep another terminal live while an ordinary command
// waits for input or a deadline. A modal or direct-screen owner retains
// the keyboard and hit testing until its control loop returns.
static int exclusiveWait(void) {
  if (switchableEditor()) return 0;
  return J.modalStart || fmOwner || macroEditor() || docAction.fp ||
         (question == -1 && formButtons.doc) || screenRaw;
}
API int inputWaiting(void) { return play.active ? 3 : question < 0 ? -question : 0; }
static int resumeShortcut(void);
static void resumeForeground(void) {
  revokeCaption();
  question = 0;
  // Mouse samples arrive relative to the application surface. Expose the
  // same pixel geometry as draw_it, keeping desktop text row and column
  // offsets for ms.pos_text and grid programs.
  U8 *owner = (U8 *)J.drawOwner;
  int local = owner && graphicActive && getWorld(owner + OFF_tasks_draw_it, 8);
  U64 saved[GX_PIXELS];
  if (local)
    gxWindowEnter(owner, &demo, saved, GX_PIXELS);
  I64 answer = memoryFault ? 0 : docAction.fp
      ? svc(CB_CALL + docAction.fp, docAction.doc, docAction.entry, 0, 0, 0, 0)
      : resumeEditorEntry();
  if (local)
    gxWindowLeave(owner, saved, GX_PIXELS);
  if (docAction.fp) {
    if (question && !trap && !memoryFault) return;
    docAction.fp = 0;
    question = 0;
    if (!trap && !memoryFault && !exceptionPending)
      commitWorld();
    else {
      message("Document callback failed");
      exceptionPending = 0;
    }
    return;
  }
  sourceDone(answer);
  if (!question) debugStepping=0;
  if (!question)
    clearPeer();
  else if (peerTyping() && exclusiveWait()) {
    WinFocus(activeCommand.owner);
    clearPeer();
    invalidate();
  }
  if (!question && !anim && !editing) {
    if(!resumeShortcut())finish();
    if (!question && parkedEditorHeap) returnToParkedEditor();
    deliverMessages();
  }
  updateAC();
}
API double wakeDelay(void) {
  if(play.active){
    double now=clockms(), t=play.deadline;
    if(question==-3&&taskClock.deadline<t)t=taskClock.deadline;
    return t>now?t-now:0;
  }
  if (question != -3)
    return -1;
  double delay = taskClock.deadline - clockms();
  return delay > 0 ? delay : 0;
}
API int debugContinue(int step) {
  if (!debugArmed || !activeCommand.owner || activeWorker || jitDepth ||
      (question!=DEBUG_STOP && question!=-3)) return 0;
  debugStepping=!!step;
  if (question==DEBUG_STOP) {
    Fs=activeCommand.owner;
    fuel=2000000;
    resumeForeground();
  }
  return 1;
}
API void wakeTask(void) {
  if(play.active && play.deadline<=clockms()){
    playDispatch();
    // A frame can outlast the playback interval. A simultaneous
    // foreground Refresh or Sleep still gets its own continuation.
    if (!play.active || question!=-3 || taskClock.deadline>clockms()) return;
  }
  if(question!=-3)return;
  if (wakeDelay() != 0)
    return;
  Fs = activeCommand.owner;
  fuel = 2000000;
  // SleepUntil restores the pre-yield value of TASKf_IDLE.
  if (taskClock.savedIdle >= 0) {
    U8 *flags = guestTask() + OFF_tasks_task_flags;
    *flags = (*flags & ~8) | (taskClock.savedIdle ? 8 : 0);
  }
  // Browser pointer events often arrive much faster than the application
  // calls ScanMsg. Publish the most recent motion once per clock wake.
  if (J.pendingMove) {
    J.pendingMove = 0;
    if (!isoRoutine("TaskMsg", taskPtr(Fs), 0, 4, mx, my, 0))
      memoryFault = 1;
  }
  sampleButton = 0;
  taskClock.ready = 1;
  resumeForeground();
}
static void sendInput(I64 type, I64 a, I64 b) {
  CTask *owner = activeCommand.owner;
  if (question == DEBUG_STOP || question >= 0 || !owner || (question == -1 && type != 2))
    return;
  Fs = owner;
  fuel = 2000000;
  I64 job = isoRoutine("TaskMsg", taskPtr(owner), 0, type, a, b, 0);
  if (!job)
    memoryFault = 1;
  // Sleep may receive events but does not end before its deadline.
  if (question != -3 || memoryFault)
    resumeForeground();
}
// The low 32 bits of the TempleOS value contain the normalized key. The
// upper 32 bits hold the unnormalized browser physical key and flags.
API void releaseKeys(void) {
  gxEndGrab();
  U8 *scan = world.kbd[0] + OFF_kbd_scan_code;
  // Preserve lock state, key identity and mouse levels. Clear Shift,
  // Ctrl, Alt, Delete and Insert in both halves of the TempleOS code.
  const U64 held = 0xE00 | (3U << 18);
  putWorld(scan, getWorld(scan,8) & ~(held | held << 32), 8);
  memset(world.kbd[0] + OFF_kbd_down_bitmap, 0, 32);
  memset(world.kbd[0] + OFF_kbd_down_bitmap2, 0, 32);
}
#include "keyboard.h"
API int readerWaiting(void);
static void readerKey(int ch,int scan);
API void keyEvent(int ch, int physical, int flags, int up) {
  if(playExternal()){
    if(!up && ((physical&127)==1 || ch==27 || ch==CH_SHIFT_ESC ||
        ((flags&0xc00)==0xc00 && (physical==0x2e || physical==0x2d))))tourCancel();
    return;
  }
  if (readerWaiting()) {
    if (!up) readerKey(ch,(physical&127)|flags);
    return;
  }
  if (question == DEBUG_STOP || question >= 0 || peerTyping())
    return;
  Fs = activeCommand.owner;
  fuel = 2000000;
  // ACDPopUpDef owns the next key while a foreground quiz waits for
  // an answer. Scroll or dismiss the definition before resuming GetKey.
  if(question==-1 && docViewing(Fs) && docViewer(Fs)->definition){
    if(!up)svc(3859,(ch==10 || ch==13)?27:ch,physical|flags,0,0,0,0);
    return;
  }
  // A key/message wait must be interrupted at the suspended call site,
  // just as a timed wait is. The guest's try/catch owns the cleanup.
  if (!up && (flags & 0xc00) == 0xc00 && physical == 0x2e) {
    // TASKf_BREAK_LOCKED and TASKf_PENDING_BREAK from KernelA.HH.
    U8 *flagsByte = guestTask() + OFF_tasks_task_flags + 1;
    if (*flagsByte & 4) {
      *flagsByte |= 8;
      return;
    }
    if (question != -3) {
      if (*flagsByte & 16) { // TASKf_BREAK_TO_SHIFT_ESC
        isoRoutine("Break",0,0,0,0,0,0);
      } else {
        taskClock.interrupted = 1;
      }
      resumeForeground();
      taskClock.interrupted = 0;
      return;
    }
    taskClock.deadline = clockms();
    taskClock.interrupted = 1;
    wakeTask();
    return;
  }
  if (ch == 13)
    ch = 10;
  U32 scan = physical;
  if (!scan && ch > 0 && ch < 256)
    scan = isoRoutine("Char2ScanCode", ch, 0, 0, 0, 0, 0);
  if (!(flags & GX_SCF_CTRL)) gxEndGrab();
  browserCharacter=ch;
  keyboardSample(scan | flags | (up ? 0x100 : 0));
  I64 message=isoRoutine("KbdMsgsQue",0,0,0,0,0,0);
  browserCharacter=-1;
  if(memoryFault || (message && question!=-3))
    resumeForeground();
}
// Feed local pixel samples into the same speed calculation and logical
// coordinate conversion used by WinMsUpdate. No browser device packets.
static void guestMouseSample(int x, int y, int wheel) {
  Fs = activeCommand.owner;
  fuel = 2000000;
  U8 *ms = world.ms[0];
  pointerSample.x = x;
  pointerSample.y = y;
  pointerSample.wheel = wheel;
  pointerSample.buttons = !!mouseDown | (!!mouseRight << 1);
  if (!++pointerSample.token) ++pointerSample.token;
  pointerSample.pending = 1;
  isoRoutine("KbdMsHndlr", 0, 1, 0, 0, 0, 0);
  pointerSample.pending = 0;
  mx = getWorld(ms + OFF_ms_pos, 8);
  my = getWorld(ms + OFF_ms_pos + 8, 8);
}
// WinMgr normally keeps walking the control list while a task is blocked
// on a key. Each browser sample resumes one step of a captured drag.
API int drawingWait(void) {
  return question == -1 && J.drawOwner && graphicActive && !memoryFault && !trap;
}
// Control hooks run while the foreground command is parked. A callback
// uses this same Wasm module and must finish before the next sample.
static void gxControlCall(U8 *c,int member,int count,I64 a,I64 b,I64 d) {
  I64 fp=getWorld(c+member,8);
  if (!fp || trap || memoryFault || exceptionPending) return;
  if ((U64)fp-CB_PACKED<ITEMS(guestExpressions)) {
    PackedSignature *sig=packedSignatures+(fp-CB_PACKED);
    if (!sig->record || sig->result!=1 || sig->argc!=count || pfLookup(sig->record)!=sig) return;
  } else if (!gxValidCallback(fp,programHeap,count)) return;
  U64 saved[GX_GEOMETRY];
  U8 *owner=(U8 *)J.drawOwner;
  gxWindowEnter(owner,&demo,saved,GX_GEOMETRY);
  svc(CB_CALL+fp,(U32)c,a,b,d,0,0);
  gxWindowLeave(owner,saved,GX_GEOMETRY);
}
#include "graphicscontrols.inc"
static int gxControlMouse(int type) {
  int right=type==9 || type==10;
  if (type==4) {
    if (!J.capturedCtrl) return 0;
    right=J.capturedRight;
  } else if (!right && type!=5 && type!=6) return 0;
  // WinMgr stays in its current button loop until that button is up.
  if (J.capturedCtrl && J.capturedRight!=right) return 1;
  U8 *owner=(U8 *)J.drawOwner;
  if (!J.capturedCtrl && !gxControlsEnabled(owner)) return 0;
  U8 *head=owner+OFF_tasks_next_ctrl;
  I64 cur=getWorld(head,8);
  for (int i=0; i<512 && cur && cur!=(U32)head; ++i) {
    U8 *c=checked(cur,GX_CTRL_SIZE,0);
    if (!c) break;
    if (getWorld(c+GX_CTRL_win_task,8)==J.drawOwner &&
        (J.capturedCtrl ? cur==J.capturedCtrl : isoRoutine("CtrlInside",cur,mx,my,0,0,0))) {
      I64 flags=getWorld(c+GX_CTRL_flags,8);
      int down=right ? mouseRight : mouseDown;
      J.capturedCtrl=down && (flags&gxCaptureBit(right)) ? cur : 0;
      J.capturedRight=right;
      gxClickControl(c,flags,right,down,mx,my);
      return 1;
    }
    cur=getWorld(c+GX_CTRL_next,8);
  }
  J.capturedCtrl=0;
  return 0;
}
static void gxControlWheel(U64 oldZ) {
  U8 *owner=(U8 *)J.drawOwner, *ms=world.ms[0];
  U64 z=getWorld(ms+OFF_ms_pos+16,8);
  if (!owner || J.modalStart || J.capturedCtrl || !ms[OFF_ms_has_wheel] ||
      !TaskValidate(sys_focus_task) || taskPtr(sys_focus_task)!=J.drawOwner ||
      z==oldZ || !localPointer) return;
  if (gxBars.grabActive) {
    if (gxBars.grabbing) putWorld(owner+OFF_tasks_scroll_z,z-gxBars.originZ,8);
    return;
  }
  if (!gxControlsEnabled(owner)) return;
  // The first wheel hook of the focused window owns the change.
  U8 *head=owner+OFF_tasks_next_ctrl;
  I64 cur=getWorld(head,8);
  for(int i=0; i<512 && cur && cur!=(U32)head; ++i) {
    U8 *c=checked(cur,GX_CTRL_SIZE,0);
    if (!c) return;
    if (getWorld(c+GX_CTRL_win_task,8)==J.drawOwner && getWorld(c+GX_CTRL_wheel_chg,8)) {
      gxWheelControl(c,z,oldZ);
      return;
    }
    cur=getWorld(c+GX_CTRL_next,8);
  }
}
// A plain GetKey or GetMsg leaves the owner terminal's border live.
// WinMgrTask handles drags until left release, even outside the border.
// Only the two caption buttons post a key to ScanKey or ScanMsg.
static int waitCaptionPointer(int x,int y,int type) {
  if (waitingCaption==WIN_HELD_DRAG && (type==4 || type==6)) {
    if (drag && drag==activeCommand.owner && drag==sys_focus_task)
      dragSample(x/FONT_WIDTH,y/FONT_HEIGHT,type==6);
    else revokeCaption();
    if (type==6) waitingCaption=0;
    return 1;
  }
  if (type==4) return waitingCaption<WIN_HIT_NONE;
  if (type!=5 && (type!=6 || !waitingCaption)) return 0;
  int pressed=waitingCaption;
  waitingCaption=0;
  CTask *t=activeCommand.owner;
  if ((question!=-1 && question!=-2) || graphicActive || anim || editing ||
      exclusiveWait() || waitingMenuOpen() || J.capturedCtrl || mouseDown || mouseRight ||
      trap || memoryFault || exceptionPending || !t || t!=sys_focus_task ||
      !TaskValidate(t) || t->servant || docViewing(t) || x<0 || y<0 ||
      !windowHit(t,x/FONT_WIDTH,y/FONT_HEIGHT)) return type==6;
  U8 *task=(U8 *)taskPtr(t);
  U32 mask=getWorld(task+OFF_tasks_win_inhibit,4);
  int hit=WinBorderRegion(t,x/FONT_WIDTH,y/FONT_HEIGHT,mask,mask,task[OFF_tasks_display_flags]);
  if (type==5) {
    if (hit==WIN_HIT_NONE) return 0;
    if (hit>=0) {
      beginWindowDrag(t,hit,x/FONT_WIDTH,y/FONT_HEIGHT);
      waitingCaption=WIN_HELD_DRAG;
    } else waitingCaption=hit;
  } else if (pressed!=WIN_HIT_NONE && pressed==hit) {
    Fs=t;
    fuel=2000000;
    I64 addr=WinCaptionPost((U32)task,hit);
    GQueue *job=addr && !memoryFault ? queueNeighbors(addr) : NULL;
    // A filtered key belongs to the filter. A failed post must not
    // manufacture a key or start a new command.
    if (memoryFault || (job && job->next==(U32)(task+OFF_tasks_srv_ctrl)))
      resumeForeground();
  }
  return 1;
}
API void pointerEvent(int x, int y, int type) {
  if(playExternal())return;
  screenPoint(&x,&y);
  if (peerTyping() || waitCaptionPointer(x,y,type)) return;
  int polling = question == -3 && (graphicActive || (J.scanMask & 0x1ff0));
  int watching = drawingWait();
  if (watching) polling = 1;
  if ((!polling && question != -2) || type < 4 || type > 12)
    return;
  if (graphicActive) {
    int u = x - drawingWin.x, v = y - drawingWin.y;
    localPointer = (unsigned)u < 640 && (unsigned)v < 480;
    if (drawingWin.held) {
      if (type == 4 || type == 6)
        positionDrawing(x - drawingWin.grabX, y - drawingWin.grabY, 1);
      if (type == 6)
        drawingWin.held = 0;
      return;
    }
    if (!J.capturedCtrl && type == 5 && drawingWin.framed && v >= -8 && v < 0 && u >= -8 && u < 648) {
      if (u >= 616 && u < 640) {
        if (watching) {
          keyEvent(27, 1, 0, 0);
          if (question < 0) keyEvent(27, 1, 0, 1);
          return;
        }
        if (polling) {
          keyEvent('c', 0x2e, 0xc00, 0);
          return;
        }
        keyEvent(27, 1, 0, 0);
        if (question == -2)
          keyEvent(27, 1, 0, 1);
      } else {
        drawingWin.held = 1;
        drawingWin.grabX = u;
        drawingWin.grabY = v;
      }
      return;
    }
    // Border coordinates lie outside the bitmap. Preserve the raw
    // position throughout the capture, including movement past an end.
    if (J.drawOwner && !J.modalStart &&
        (type==5 || type==6 || type==9 || type==10 || type==4) &&
        ((J.capturedCtrl && (!localPointer || J.capturedCtrl==gxBars.created[0] ||
                             J.capturedCtrl==gxBars.created[1])) ||
         (!localPointer && drawingWin.framed && gxBorderVisible))) {
      int savedDown=mouseDown, savedRight=mouseRight, oldX=mx, oldY=my;
      if (type==5 || type==6) mouseDown=type==5;
      if (type==9 || type==10) mouseRight=type==9;
      mx = u;
      my = v;
      int handled = gxControlMouse(type);
      mx = oldX;
      my = oldY;
      if (handled) return;
      mouseDown = savedDown;
      mouseRight = savedRight;
    }
    if (((unsigned)u >= 640 || (unsigned)v >= 480) && type != 6 && type != 10)
      return;
    mx = ClampI64(u, 0, 639);
    my = ClampI64(v, 0, 479);
    if (type == 5 || type == 6) {
      mouseDown = type == 5;
      if (polling && !watching && mouseDown) pressPending |= 1;
    } else if (type == 9 || type == 10) {
      mouseRight = type == 9;
      if (polling && !watching && mouseRight) pressPending |= 2;
    }
    guestMouseSample(mx, my, 0);
    if (polling)
      J.pendingMove = 0;
    if (gxGrabEvent(type,mx,my)) {
      if (polling && (type == 5 || type == 9))
        pressPending &= ~(type == 5 ? 1 : 2);
      return;
    }
    if (J.drawOwner && !J.modalStart && gxControlMouse(type)) {
      if (polling && (type==5 || type==9)) pressPending &= ~(type==5 ? 1 : 2);
      return;
    }
    if (watching)
      return;
    // The browser already classifies button and double-click events.
    // For immediate moves let WinMgr compare presnap positions, subtract
    // the task scroll, and enqueue a real MSG_MS_MOVE via TaskMsg.
    if (type == 4 && !polling && !J.modalStart && activeCommand.owner == sys_focus_task) {
      U64 saved[GX_PIXELS];
      U8 *owner = guestTask();
      gxWindowEnter(owner, &demo, saved, GX_PIXELS);
      I64 msg = isoRoutine("WinQueIPMsgs", 1, 0, 0, 0, 0, 0);
      gxWindowLeave(owner, saved, GX_PIXELS);
      if (msg || memoryFault)
        resumeForeground();
      return;
    }
    if (polling && (type == 6 || type == 10)) {
      int button = type == 10;
      releasePending |= 1 << button;
      releaseX[button] = mx;
      releaseY[button] = my;
    }
    if (polling && type == 4 && (J.scanMask & (1U << type)))
      J.pendingMove = 1;
    else if (!polling || (J.scanMask & (1U << type)))
      sendInput(type, mx, my);
  } else {
    CTask *t = activeCommand.owner;
    if(polling){
      if(!(J.scanMask & (1U<<type)))return;
      if(type==4){
        mx=x-t->pix_left;
        my=y-t->pix_top;
        J.pendingMove=1;
        return;
      }
    }
    if (fmOwner) {
      desktopPointer = 1;
      // The file manager hit tests use window-local pixels. Its final
      // draw callback uses the desktop pointer even between messages.
      if (type == 5 || type == 6) mouseDown = type == 5;
      if (type == 9 || type == 10) mouseRight = type == 9;
      guestMouseSample(x, y, 0);
      if (type == 4)
        return;
    }
    sendInput(type, x - t->pix_left, y - t->pix_top);
  }
}

// Read-only instrumentation for input and scheduling checks. Sample only
// between calls into the guest. An included file may shadow a prompt name,
// so expose the current environment in declaration order. Scalar values
// are raw HolyC words, and boxed values hold their guest storage address.
static int inputGlobalSlot(int i) {
  return question<0 && (U32)i<255 && i<trial.count;
}
API U32 inputGlobalName(int i) {
  return inputGlobalSlot(i) ? (U32)trial.vars[i].name : 0;
}
API I64 inputGlobalValue(int i) {
  return inputGlobalSlot(i) ? trial.v[i] : 0;
}
API int inputGlobalBoxed(int i) {
  return inputGlobalSlot(i) && trial.vars[i].boxed;
}
API int inputHeld(int scan,int physical) {
  if ((U32)scan>=256) return 0;
  int off=physical ? OFF_kbd_down_bitmap2 : OFF_kbd_down_bitmap;
  return (world.kbd[0][off+(scan>>3)]>>(scan&7))&1;
}
API U32 inputOwner(void) {
  return question<0 && activeCommand.owner ? taskPtr(activeCommand.owner) : 0;
}
API U32 inputFocus(void) {
  return sys_focus_task ? taskPtr(sys_focus_task) : 0;
}
API int inputPending(void) {
  U32 owner=inputOwner();
  if (!owner) return 0;
  U32 head=owner+OFF_tasks_srv_ctrl;
  U64 link=getWorld((U8 *)head,8);
  int n=0;
  while (link!=head) {
    if (link>0xffffffffU || ++n>4096 ||
        heapRemaining((U8 *)(U32)link)<sizeof(GQueue)) return -1;
    link=getWorld((U8 *)(U32)link,8);
  }
  return n;
}
