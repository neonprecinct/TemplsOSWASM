// DocEd's undo lists, redo ring and draft are live guest objects. Preserve
// the command continuation while the other terminal's editor is active.
// Nothing is serialized to a file or replayed to reconstruct a draft.
static struct {
  U64 serial;
  __typeof__(activeCommand) command;
  __typeof__(jitFrames[0]) frame;
  __typeof__(trial) globals;
  __typeof__(formButtons) buttons;
  __typeof__(editorView) view;
  __typeof__(editorBorder) border;
  __typeof__(taskClock) timer;
  U8 module[sizeof foregroundModule];
  int size, heap;
} parkedEditor;
static PausedChain secondEditorChain;
static int rebindEditor;
static int switchableEditor(void) {
  if (!activeCommand.directEditor || !macroEditor() || jitDepth || reentry ||
      J.modalStart || J.drawOwner || fmOwner || docAction.fp || screenRaw ||
      graphicActive || lineDoc || activeWorker || inputSink ||
      (world.semas[GUEST_RECORD_MACRO][0] & 1) || getWorld(world.macro_limit,8) ||
      formButtons.doc != getWorld(world.macro_editor_doc,8)) return 0;
  GDoc *doc = dgCheck(formButtons.doc,0);
  return doc && !(doc->flags & DOCF_FORM) && !editorMenu(doc);
}
static int parkedEditorOwner(CTask *t) {
  return parkedEditorHeap && t && parkedEditor.command.owner == t &&
         t->task_num == parkedEditor.serial && TaskValidate(t);
}
// The host keeps a single entry for resume(). Reinstall the original
// compiled command once, on its next key. WebAssembly locals at the
// checkpoint and the suspended HolyC procedure frames stay in page memory.
static I64 resumeEditorEntry(void) {
  if (!rebindEditor) return resume();
  rebindEditor = 0;
  return execute(foregroundModule,foregroundCodeSize);
}
enum { PARK_EDITOR, RESTORE_EDITOR, SWAP_EDITORS };
static void exchangeBytes(void *saved, void *live, int size, int mode) {
  if (mode==PARK_EDITOR) { memcpy(saved,live,size); return; }
  if (mode==RESTORE_EDITOR) { memcpy(live,saved,size); return; }
  U8 tmp[4096], *a=saved, *b=live;
  while (size) {
    int n = size < sizeof tmp ? size : sizeof tmp;
    memcpy(tmp,a,n);
    memcpy(a,b,n);
    memcpy(b,tmp,n);
    a+=n; b+=n; size-=n;
  }
}
static void editorState(int mode) {
#define TRANSFER(field,value) exchangeBytes(&parkedEditor.field,&(value),sizeof(value),mode)
  int n=foregroundCodeSize;
  if (mode!=PARK_EDITOR && parkedEditor.size>n) n=parkedEditor.size;
  exchangeBytes(parkedEditor.module,foregroundModule,n,mode);
  TRANSFER(size,foregroundCodeSize);
  TRANSFER(command,activeCommand);
  TRANSFER(frame,J);
  TRANSFER(globals,trial);
  TRANSFER(buttons,formButtons);
  TRANSFER(view,editorView);
  TRANSFER(border,editorBorder);
  TRANSFER(timer,taskClock);
  TRANSFER(heap,programHeap);
#undef TRANSFER
  chain = chain==&foregroundChain ? &secondEditorChain : &foregroundChain;
  parkedEditorHeap = mode==RESTORE_EDITOR ? 0 : 1U<<parkedEditor.heap;
  if (parkedEditorHeap) parkedEditor.serial = parkedEditor.command.owner->task_num;
}
static void parkEditor(void) {
  commitWorld();
  leaveScreenHooks();
  editorState(PARK_EDITOR);
  rebindEditor = question = 0;
  editorView.term = editorBorder.term = NULL;
  formButtons.doc = formButtons.count = 0;
  putWorld(world.macro_editor_doc,0,8);
}
static void activateEditor(int mode) {
  editorState(mode);
  Fs = activeCommand.owner;
  env = &trial;
  question = -1;
  rebindEditor = 1;
  putWorld(world.macro_editor_doc,formButtons.doc,8);
}
static void restoreEditor(void) {
  activateEditor(RESTORE_EDITOR);
  enterScreenHooks();
}
static void exchangeEditor(void) {
  Fs = activeCommand.owner;
  commitWorld();
  activateEditor(SWAP_EDITORS);
}
