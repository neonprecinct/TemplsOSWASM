// Browser-independent verification for the Adam God, Bible trees and keyboard input.
// Run from the package root after ./build with node godcheck.cjs.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const font = fs.readFileSync("screen.inc", "latin1")
                 .match(/0x[0-9A-Fa-f]{16}/g)
                 .slice(0, 256)
                 .map(BigInt);
const glyph = new Map();
for (let c = 32; c < 127; c++)
  glyph.set(font[c], String.fromCharCode(c));
let os, mem, current, testClock;
testClock = 9001.123;
let depth = 0, lastResult;
function resume() {
  depth++;
  try {
    return lastResult = current(0n, 0n, 0n, 0n, 0n, 0n, 0n);
  } finally {
    depth--;
  }
}
function execute(ptr, len) {
  const module = new WebAssembly.Module(mem.subarray(ptr, ptr + len));
  const parent = current;
  current = new WebAssembly.Instance(module, {h : {svc : os.svc}}).exports.f;
  try {
    return resume();
  } finally {
    if (depth)
      current = parent;
  }
}
const kernel = new WebAssembly.Module(fs.readFileSync("temple.wasm"));
os = new WebAssembly
         .Instance(kernel, {
           math : Math,
           browser : {
             cos : Math.cos,
             sin : Math.sin,
             clock : () => testClock ?? performance.now(),
             date : () => 0n,
             execute,
             resume
           }
         })
         .exports;
mem = new Uint8Array(os.memory.buffer);
mem.set(fs.readFileSync("volume.dat"), os.mount());
let width = 0, height = 0;
function viewport(w, h) {
  width = w;
  height = h;
  os.resize(w, h);
  os.paint(0);
}
function type(s) {
  for (const ch of s)
    os.key(ch.charCodeAt(0));
  os.paint(0);
}
function read() {
  const ptr = os.paint(0);
  let text = "";
  for (let y = 16; y + 7 < height; y += 8) {
    for (let x = 8; x + 7 < Math.floor(width / 2); x += 8) {
      let bits = 0n;
      for (let j = 0; j < 64; j++)
        if (mem[ptr + (y + (j >> 3)) * width + x + (j & 7)] !== 15)
          bits |= 1n << BigInt(j);
      text += glyph.get(bits) ?? "?";
    }
    text += "\n";
  }
  return text;
}
function visible(...expected) {
  const content = read();
  for (const token of expected)
    assert.ok(content.includes(token), "Missing " + token + " in " + content.slice(0, 650));
}
viewport(1280, 776);
type("nnClear;\r");
function cmd(s) {
  assert.equal(os.inputWaiting(), 0, s);
  type("Clear;\r" + s + "\r");
  assert.ok(
      !/Compiler error|Memory fault|Unhandled HolyC|Exception:|Invalid memory/.test(read()),
      read().slice(0, 700));
}
function answer(s, n) {
  cmd(s);
  visible("=" + n);
}
function press(ch, sc = 0) {
  assert.equal(os.inputWaiting(), 1);
  os.keyEvent(ch, sc, 0, 0);
}
function reverse(n, count) {
  let out = 0;
  while (count--) {
    out = out * 2 + (n & 1);
    n >>>= 1;
  }
  return out;
}
const words = fs.readFileSync("T/Adam/God/Vocab.DD", "latin1").trim().split(/\s+/);
const bible = fs.readFileSync("T/Misc/Bible.TXT", "latin1").split("\n");
answer("god.num_words;", words.length);
answer("GodInit(god.word_file_mask);", words.length);
const bits = Math.trunc(testClock * 1e6 / 16);
type("Clear;\r");
os.key(307);
visible("T:/Home>" + words[reverse(bits, 17) % words.length] + " ");
os.key(27);
os.key(327);
const start = reverse(bits, 21) % (100110 - 19);
visible(bible[start].slice(0, 40), bible[start + 1].slice(0, 36), "2 Kings 9:36");
cmd('FifoU8Flush(god.fifo);GodHexIns("000958");GodBiblePassage(4);');
visible("Genesis 1:1", bible[299].slice(0, 43), "1:2 And the earth");
cmd('FifoU8Flush(god.fifo);GodHexIns("00009");GodWord;');
visible("abandon ");
cmd('GodPick("Sample timer");');
visible("Sample timer", "Press OKAY", "Timer:" + bits.toString(16).toUpperCase(),
        "Latch:" + bits.toString(16).toUpperCase());
testClock += 81;
press(13, 28);
visible("=" + Math.trunc(testClock * 1e6 / 16));
cmd("FifoU8Flush(god.fifo);GodBits(9);");
visible("Press OKAY");
testClock += 15;
press(13, 28);
visible("=" + reverse(Math.trunc(testClock * 1e6 / 16), 9));
cmd("CDoc *book=BibleDoc;");
answer('DocTreeFind(book,"Genesis/1");', 1);
answer('DocTreeFind(book,"Revelation/22");', 1);
answer('DocTreeFind(book,"Genesis/99");', 0);
cmd("DocDel(book);");
for (const viaKey of [false, true]) {
  if (viaKey) {
    type("Clear;\r");
    os.key(329);
  } else
    cmd("BibleView;");
  visible("PgUp/PgDn", "Genesis", "1:1 In the beginning");
  press(-1, 77);
  press(-1, 77);
  visible("2:1 Thus the heavens");
  press(-1, 79);
  visible("22:21 The grace");
  press(-1, 71);
  visible("Genesis");
  press(-1, 81);
  visible("1:16 And God");
  press(-1, 73);
  visible("Genesis");
  press(27, 1);
  assert.equal(os.inputWaiting(), 0);
}
cmd("U8 *score=GodSongStr;");
visible("[Normal]", "Octave:4");
press(27, 1);
let dialogs = 0;
while (os.inputWaiting()) {
  assert(++dialogs < 16);
  visible("Press OKAY");
  testClock += 19;
  press(13, 28);
}
assert(dialogs > 0);
answer("StrLen(score)>6;", 1);
cmd("Free(score);");
answer("1+2;", 3);
console.log(
    "PASS GodInit, F7, Shift-F7, GodPick timing, GodBits, GodWord, GodBiblePassage, BibleDoc, BibleView, CtrlAltB and GodSongStr");

// The physical bindings in DocEd should insert into its document, with
// one undo point per command. Match the original bit sample exactly.
const shift=512, alt=2048;
function editorKey(scan,mod=0) {
  assert.equal(os.inputWaiting(),1);
  os.keyEvent(-1,scan,mod,0);
  if(os.inputWaiting())os.keyEvent(-1,scan,mod,1);
  else os.releaseKeys();
}
function saved(path){
  cmd('FileRead("'+path+'");');
  assert(lastResult>0n);
  const p=Number(lastResult);
  const value=Buffer.from(mem.subarray(p,mem.indexOf(0,p))).toString("latin1");
  cmd("Free("+p+");");
  return value;
}
testClock=9001.123;
const chosen=words[reverse(bits,17)%words.length]+" ";
cmd('Ed("Passage.DD");');
editorKey(65);
visible(chosen+"|","Undo 01");
editorKey(65,shift);
visible(chosen+"2 Kings 9:36",bible[start].slice(0,38),"Undo 02");
editorKey(14,alt);
visible(chosen+"|","Undo 01");
assert.ok(!read().includes("2 Kings 9:36"));
editorKey(14,alt|shift);
visible(chosen+"2 Kings 9:36","Undo 02");
editorKey(1);
const expected=chosen+"2 Kings 9:36\n\n"+bible.slice(start,start+20).join("\n")+"\n";
assert.equal(saved("Passage.DD"),expected);
console.log("PASS editor F7 word and Shift-F7 exact mounted passage, undo, redo and save");

// Both measures are produced by GodSongStr, each with a settings form
// and timer requests. The resulting score should remain a DolDoc song.
cmd('Ed("Score.DD");');
editorKey(64);
let settings=0,samples=0;
for(let i=0;i<32;i++){
  const view=read();
  if(view.includes("Rests")){
    settings++;
    editorKey(1);
  }else if(view.includes("Press OKAY")){
    samples++;
    testClock+=19;
    editorKey(28);
  }else break;
}
assert.equal(settings,2);
assert(samples>=2);
visible("<Song>|","Undo 01");
assert.equal(os.wakeWorkers(),1);
assert(os.soundHz()>0);
editorKey(1);
silent();
assert.match(saved("Score.DD"),/^\$SO,"<Song>",A="[A-Za-z0-9/]{24,}"\$$/);
answer("1+2;",3);
console.log("PASS editor F6 generates a saved song entry from two V5.03 settings forms");

// GodDoodleDraw belongs to Adam/God rather than an application
// library. Render a live callback through GrUpdateTasks and cancel.
cmd("GodDoodle;");
visible("until it finishes.","OKAY");
editorKey(15);
editorKey(57);
for(let i=0;i<4;i++){
  assert.equal(os.inputWaiting(),1);
  testClock+=19;
  editorKey(57);
  os.paint(1);
}
editorKey(1,shift);
assert.equal(os.inputWaiting(),0);
answer("god.doodle_dc==NULL && Fs->draw_it==NULL;",1);
answer("1+2;",3);
console.log("PASS mounted GodDoodleDraw callback, four samples, Shift-Esc and restored draw handler");

// Validate the full histogram pass on a small odd neighborhood before
// processing a complete live image. The center noise should disappear
// and nearest-edge pixels should be clipped, preserving the drawing ink.
cmd("god.doodle_dc=DCNew(6,4);DCFill(god.doodle_dc,WHITE);");
cmd("god.doodle_dc->color=RED;GrRect(god.doodle_dc,0,0,3,4);");
cmd("god.doodle_dc->color=GREEN;GrPlot(god.doodle_dc,1,1);");
cmd("GodDoodleSmooth(1);");
answer("god.doodle_dc->color==GREEN;",1);
for(let y=0;y<4;y++)for(let x=0;x<6;x++){
  cmd("GrPeek(god.doodle_dc,"+x+","+y+");");
  assert.equal(lastResult,x<3?4n:15n);
}
cmd("DCDel(god.doodle_dc);god.doodle_dc=NULL;");
cmd("&god.doodle_done;");
const done=Number(lastResult);
cmd('Ed("Sketch.DD");');
for(const c of "Draft ")press(c.charCodeAt(0));
for(const cancel of [true,false]){
  editorKey(64,shift);
  visible("until it finishes.","OKAY");
  editorKey(15);
  editorKey(57);
  assert.equal(mem[done],0);
  for(let i=0;i<(cancel?3:128) && !mem[done];i++){
    testClock+=19;
    editorKey(57);
    if(!(i%3))os.paint(1);
  }
  assert.equal(mem[done],cancel?0:1);
  editorKey(1,cancel?shift:0);
  assert.equal(os.macroEditor(),1);
  if(cancel)visible("Draft |");
}
editorKey(1);
assert.equal(saved("Sketch.DD"),'Draft $SP,"",BI=1$');
cmd('CDoc *sketch=DocRead("Sketch.DD");');
answer("sketch->bin_head.next!=&sketch->bin_head;",1);
answer("sketch->bin_head.next->size>1000;",1);
cmd("DocDel(sketch);");
answer("god.doodle_dc==NULL && Fs->draw_it==NULL;",1);
answer("1+2;",3);
console.log("PASS source histogram, Shift-F6 cancel and complete doodle, binary attachment and clean return");

// A visible DolDoc score owns a real CurSongTask. Render a known pair
// of notes, then exercise viewport, nested editor and undo transitions.
function editorMusic(hz) {
  assert.equal(os.workerDelay(),0);
  assert.equal(os.wakeWorkers(),1);
  assert.ok(Math.abs(os.soundHz()-hz)<0.001,os.soundHz()+" Hz");
}
function silent() {
  assert.equal(os.soundHz(),0);
  assert.equal(os.workerDelay(),-1);
}
function tune(name,text) {
  cmd('FileWrite("'+name+'",'+JSON.stringify(text).split('$').join('$$')+');');
  cmd('Ed("'+name+'");');
}
// The unmodified ISO help file starts its embedded score on a G4.
cmd('Ed("::/Apps/Psalmody/Help.DD");');
visible("<Song>");
editorMusic(391.995436);
editorKey(1,shift);
silent();
tune("Sample.DD",'$SO,"Tune",A="M4/4q4A4B"$\n'+"\n".repeat(105));
visible("|Tune");
editorMusic(440);
testClock+=400;
editorMusic(0);
testClock+=100;
editorMusic(493.883301);
editorKey(59);
visible("|Help");
silent();
editorKey(1,shift);
visible("|Tune");
editorMusic(440);
for(let i=0;i<4;i++)editorKey(81);
assert(!read().includes("Tune"));
silent();
for(let i=0;i<4;i++)editorKey(73);
visible("|Tune");
editorMusic(440);
editorKey(83);
silent();
editorKey(14,alt);
visible("|Tune");
editorMusic(440);
editorKey(1,shift);
silent();
answer("music.cur_song==NULL && music.cur_song_task==NULL;",1);
// An existing background player's score and task survive editor close.
cmd('MusicSettingsRst;music.cur_song=AStrNew("q4D");');
cmd('music.cur_song_task=Spawn(&CurSongTask,NULL,"Song");');
const externalSong=lastResult;
editorMusic(293.664768);
cmd('Ed("Sample.DD");');
visible("|Tune");
editorKey(1,shift);
cmd("music.cur_song_task;");
assert.equal(lastResult,externalSong);
assert.ok(Math.abs(os.soundHz()-293.664768)<0.001);
cmd("Kill(music.cur_song_task);");
cmd("music.cur_song_task=NULL;Free(music.cur_song);music.cur_song=NULL;");
silent();
// An empty or modifier-only score would never yield inside Play.
tune("Incomplete.DD",'$SO,"No notes",A="M4/4ttt"$');
visible("|No notes");
silent();
editorKey(1,shift);
answer("1+2;",3);
console.log("PASS CurSongTask plays visible scores, pauses for Help, clipping and deletion, restores on undo and stops on exit");
