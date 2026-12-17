// Keyboard-only replay uses the original generated HolyC transcript.
// Preserve ordering with Msg() calls embedded between quoted text runs.
static void macroKey(int ch) {
  if (!memoryFault && (unsigned)ch <= 255 &&
      !isoRoutine("TaskMsg", taskPtr(Fs), 0, 2, ch, 0, 0))
    memoryFault = 1;
}
static I64 runMacro(GDoc *doc, I64 source, Bool raw) {
  if (getWorld(world.macro_editor_doc, 8) != (U32)doc || inputSink || jitDepth)
    return 0;
  char *text = literal(source);
  if (!text || memoryFault || !*text)
    return 0;
  // Ordinary LM/RM use In, which feeds literal keys. +LIS/+RIS and
  // captured transcripts use InStr and run through the HolyC compiler.
  if (raw) {
    for (int i = 0; text[i] && !memoryFault; i++)
      macroKey((U8)text[i]);
    return !memoryFault;
  }
  FilterOutput sink = {.target = Fs, .macro = 1};
  inputSink = &sink;
  nestedCompile(text, 0, -1, NULL);
  inputSink = NULL;
  return !trap && !memoryFault && !exceptionPending;
}
// The drive menu keeps its normal shortcut outside the original editor.
API int macroEditor(void) {
  return question == -1 && getWorld(world.macro_editor_doc, 8) != 0;
}
