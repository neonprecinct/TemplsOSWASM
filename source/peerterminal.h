// A suspended task keeps its command module, timer, key wait and draw_it.
// WinFocus changes the keyboard recipient independently. Never retain a
// terminal pointer past close/reuse or transfer a task's pending input.
static struct {
  CTask *owner, *peer;
  U64 ownerId, peerId;
} peerInput;
API int peerTyping(void) {
  return question < 0 && peerInput.owner && peerInput.peer &&
         peerInput.owner == activeCommand.owner && peerInput.peer == sys_focus_task &&
         peerInput.ownerId == peerInput.owner->task_num &&
         peerInput.peerId == peerInput.peer->task_num &&
         TaskValidate(peerInput.owner) && TaskValidate(peerInput.peer);
}
static void clearPeer(void) {
  peerInput.owner = peerInput.peer = NULL;
}
static int peerCandidate(CTask *t) {
  return (!parkedEditorHeap || parkedEditorOwner(t)) &&
         t >= tasks + 2 && t < tasks + 2 + MAX_USERS && TaskValidate(t) &&
         !t->closed && !t->servant && !suspended(t) && !docViewing(t) &&
         !(t->win_inhibit & (1 << WIf_SELF_FOCUS));
}
// A bare Ctrl or Alt is a complete MSG_KEY_DOWN, even during GetKey.
// The browser can collect the two leading presses of the focus shortcut
// only when the task would consume one before the chord is complete.
API int focusShortcutWait(void) {
  if ((question != -1 && question != -2) || peerTyping() || exclusiveWait() ||
      waitingCaption<WIN_HIT_NONE || waitingMenuOpen() || J.capturedCtrl || mouseDown || mouseRight ||
      !activeCommand.owner || activeCommand.owner != sys_focus_task ||
      (sys_focus_task->win_inhibit & (1 << WIf_SELF_FOCUS))) return 0;
  for (CTask *t = tasks + 2; t < tasks + 2 + MAX_USERS; t++)
    if (t != sys_focus_task && peerCandidate(t)) return 1;
  return 0;
}
// Select a terminal on a click in its exposed client, or cycle through
// interactive terminals. Menus and captured drag operations retain input.
API int focusWaitingTerminal(int x, int y, int cycle) {
  if(playExternal())return 0;
  CTask *owner = activeCommand.owner, *next = NULL;
  if (question >= 0 || anim || editing || exclusiveWait() || !owner ||
      owner < tasks + 2 || owner >= tasks + 2 + MAX_USERS || owner->servant ||
      !TaskValidate(owner) || waitingCaption<WIN_HIT_NONE || waitingMenuOpen() || (owner->win_inhibit & (1 << WIf_SELF_FOCUS)) || (owner != sys_focus_task && !peerTyping()) ||
      trap || memoryFault || exceptionPending || J.capturedCtrl ||
      drawingWin.held || mouseDown || mouseRight)
    return 0;
  if (cycle) {
    next = sys_focus_task;
    for (int i = 0; i < MAX_USERS; ++i) {
      next = nextTerminal(next);
      if (next == sys_focus_task) return 0;
      if (next == owner || peerCandidate(next)) break;
    }
  } else {
    screenPoint(&x, &y);
    if (x < 0 || y < 0 || x >= frame.width_internal || y >= frame.height)
      return 0;
    if (peerTyping() && windowHit(sys_focus_task, x / 8, y / 8)) return 1;
    int edge = drawingWin.framed ? 8 : 0;
    // The graphics child is absent for plain GetKey/GetMsg/Sleep.
    // An old drawing origin must never obscure either text terminal.
    int child = graphicActive &&
                (unsigned)(x - drawingWin.x + edge) < 640 + 2 * edge &&
                (unsigned)(y - drawingWin.y + edge) < 480 + 2 * edge;
    if (child || (!graphicActive && windowHit(owner, x/8, y/8))) {
      if (!peerTyping()) return 0;
      next = owner;
    } else {
      for (CTask *t = tasks + 2; t < tasks + 2 + MAX_USERS; t++)
        if (peerCandidate(t) && windowHit(t, x / 8, y / 8)) {
          next = t;
          break;
        }
    }
  }
  if (!next || next == sys_focus_task || (next != owner && !peerCandidate(next)))
    return 0;
  releaseKeys();
  if (WinFocus(next) != next) return 0;
  clearPeer();
  if (parkedEditorOwner(next)) {
    exchangeEditor();
    invalidate();
    return 1;
  }
  if (next != owner) {
    peerInput.owner = owner;
    peerInput.ownerId = owner->task_num;
    peerInput.peer = next;
    peerInput.peerId = next->task_num;
  }
  Fs = owner;
  invalidate();
  return 1;
}

#include "peercompile.h"
// After the first editor exits its terminal has the prompt again. The
// remaining Ed continues to own the foreground wait until it too exits.
static void returnToParkedEditor(void) {
  CTask *peer = sys_focus_task;
  restoreEditor();
  clearPeer();
  if (peer && peer != Fs) {
    peerInput.owner = Fs;
    peerInput.ownerId = Fs->task_num;
    peerInput.peer = peer;
    peerInput.peerId = peer->task_num;
  }
  invalidate();
}
static int runPeerEditor(char *src) {
  if (!directEditorCommand(src) || !switchableEditor() || parkedEditorHeap ||
      (heldProgramHeaps() | (1U<<programHeap)) == (1U << (BACKGROUND_TASKS+1))-1)
    return 0;
  for (unsigned i=received; i!=sent; ++i)
    if (pending[i % ITEMS(pending)].target == Fs) return 0;
  CTask *peer = Fs;
  Fs = activeCommand.owner;
  parkEditor();
  clearPeer();
  Fs = peer;
  Fs->started = now();
  Fs->answer_type = 0;
  executeSource(src,0);
  Fs->used = Fs->caret = Fs->line[0] = 0;
  if (!question) {
    finish();
    returnToParkedEditor();
  }
  invalidate();
  return 1;
}

// The numeric ExeCmdLine front end owns a separate CCmpCtrl. Its modules
// have no service imports or wait points. managerCompiling asks the host
// to preserve the waiting task's Wasm entry point around execution.
static void peerEnter(void) {
  char *src = Fs->line;
  while (*src == ' ' || *src == '\t') src++;
  char *end = scalarEnd(src);
  if (end) while (*end == ' ' || *end == '\t') end++;
  int numeric = end && !*end;
  if (*src && !numeric && sent - received >= ITEMS(pending)) {
    message("Task input limit");
    return;
  }
  StrCpy(Fs->previous, Fs->line);
  printColor(2, Fs->line);
  RawPutChar(10);
  if (!numeric && runPeerEditor(src)) return;
  if (numeric) {
    int oldPos = pos, oldTrap = trap;
    managerCompiling++;
    int ran = runInteger(src);
    managerCompiling--;
    if (!ran || trap) {
      message(trap ? "Integer arithmetic trap" : "Compiler error");
      Fs->new_answer = 0;
    }
    pos = oldPos;
    trap = oldTrap;
  } else if (*src && !peerCompile(src)) {
    // Commands using the shared interactive compiler may need their own
    // continuations. Deliver these through the same queue as XTalk.
    submitProgram(Fs, src, 0);
    printColor(1, "Queued until the active program returns.\n");
    Fs->new_answer = 0;
  }
  Fs->used = Fs->caret = Fs->line[0] = 0;
  if (!readerWaiting()) CmdLinePmt();
}
static void peerKey(int ch) {
  Fs = sys_focus_task;
  Fs->page = 0;
  if (ch == 13)
    peerEnter();
  else if (ch == 27)
    Fs->used = Fs->caret = Fs->line[0] = 0;
  else
    editPrompt(ch, 0);
  Fs = activeCommand.owner;
}

// The fixed-size graphics child normally overlays the entire desktop.
// Retain only the intersection occupied by the newly focused terminal.
static U8 peerPixels[GX_FRAME_W * GX_FRAME_H];
static void drawWithPeer(void) {
  // A sleeping command owns the child, even while typing in a peer.
  U8 *owner = (U8 *)taskPtr(activeCommand.owner);
  U8 background = owner ? owner[OFF_tasks_text_attr] >> 4 : 15;
  if (!peerTyping()) {
    presentDrawing(background);
    return;
  }
  CTask *t = sys_focus_task;
  int edge = drawingWin.framed ? 8 : 0, w = frame.width_internal;
  int l = drawingWin.x-edge, r = drawingWin.x+640+edge;
  int top = drawingWin.y-edge, bot = drawingWin.y+480+edge;
  int border = !(t->display_flags & (1 << DISPLAYf_NO_BORDER));
  l = ClampI64((t->win_left-border)*8, l, r);
  r = ClampI64((t->win_right+1+border)*8, l, r);
  top = ClampI64((t->win_top-border)*8, top, bot);
  bot = ClampI64((t->win_bottom+1+border)*8, top, bot);
  for (int i = top; i < bot; i++)
    memcpy(peerPixels + (i-top)*GX_FRAME_W, frame.body + i*w + l, r-l);
  presentDrawing(background);
  for (int i = top; i < bot; i++)
    memcpy(frame.body + i*w + l, peerPixels + (i-top)*GX_FRAME_W, r-l);
}
