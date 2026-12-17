const fs = require("node:fs");
const assert = require("node:assert/strict");
const called = new Set();
function tracedSvc(...args) {
  called.add(Number(args[0]));
  return os.svc(...args);
}
let os, mem, current, result, ticks = 1000;
const run = fn => fn(0n, 0n, 0n, 0n, 0n, 0n, 0n);
function resume() { return result = run(current); }
let depth = 0, peak = 0, modules = 0;
function execute(ptr, size) {
  const caller = current;
  peak = Math.max(peak, ++depth);
  modules++;
  try {
    const mod = new WebAssembly.Module(mem.subarray(ptr, ptr + size));
    current = new WebAssembly.Instance(mod, {h : {svc : tracedSvc}}).exports.f;
    return resume();
  } finally {
    if (--depth || os.workerModule(ptr))
      current = caller;
  }
}
const moduleBytes = fs.readFileSync("temple.wasm");
const browser = {
  sin : Math.sin,
  cos : Math.cos,
  clock : () => ticks,
  date : () => 719527n << 32n,
  execute,
  resume
};
const wasm = new WebAssembly.Module(moduleBytes);
function boot() {
  ticks = 1000;
  os = new WebAssembly.Instance(wasm, {browser, math : Math}).exports;
  mem = new Uint8Array(os.memory.buffer);
  mem.set(fs.readFileSync("volume.dat"), os.mount());
  os.resize(1280, 776);
  os.key(110);
  os.key(110);
  os.key(323);
  frame = os.paint(0);
}
let frame;
boot();
function cmd(source, expected) {
  result = undefined;
  for (const ch of source)
    os.key(ch.charCodeAt(0));
  os.key(13);
  assert.notEqual(result, undefined, "No JIT module for " + source);
  if (expected !== undefined)
    assert.equal(result, BigInt(expected), source);
  return result;
}
function advance(ms, expected) {
  ticks += ms;
  const count = os.wakeWorkers();
  if (expected !== undefined)
    assert.equal(count, expected);
  if (os.wakeDelay() === 0)
    os.wakeTask();
  os.paint(1);
}
function step(n = 1, dt = 34) {
  for (let i = 0; i < n; i++)
    advance(dt);
}
function point(x, y, msg) {
  os.pointerEvent(320 + x, 148 + y, msg);
  step();
}
function key(ch, sc) {
  os.keyEvent(ch, sc, 0, 0);
  step();
  os.keyEvent(ch, sc, 0, 1);
  step();
}
function sample(x, y) { return mem[frame + (148 + y) * 1280 + 320 + x]; }
function colors() {
  const h = new Array(16).fill(0);
  for (let r = 0; r < 480; r++)
    for (let c = 0; c < 640; c++)
      h[sample(c, r)]++;
  return h;
}
const bytes = new DataView(mem.buffer);

const grid = Number(cmd('gr.text_base;'));
const fontPtr = Number(cmd('&text.font;'));
const old = bytes.getBigUint64(fontPtr, true);
const panPtr = Number(cmd('&gr.pan_text_x;'));
const cell = (x, y) => bytes.getUint32(grid + 4 * (x + y * 160), true);
const label = (x, y, n) =>
    Array
        .from({length : n}, (_, i) => String.fromCharCode(cell(x + i, y) & 255))
        .join('');
cmd('U8 dims[TEXT_ROWS][TEXT_COLS];sizeof(dims);', 160 * 97);
cmd('Clear;');
cmd('#include "::/Demo/Games/Maze";');
step(2);
assert.equal(os.inputWaiting(), 3);
assert.equal(label(0, 0, 27), 'Draw a maze with left bttn.');
assert.equal(label(0, 1, 35), 'Solve maze starting at right click.');
assert.equal(sample(72, 80), 0);
point(72, 80, 5);
point(72, 80, 6);
os.pointerEvent(0, 0, 4); // Move the pointer off the maze before checking the new cell.
os.paint(0);
assert.equal(cell(9, 10), 0x20000f20);
assert.equal(sample(72, 80), 15);
assert.equal(sample(71, 80), 0);
assert.equal(sample(80, 80), 0);
point(88, 96, 9);
point(88, 96, 10);
step(2, 110);

assert.equal(label(11, 12, 1), '*');
assert.equal(label(11, 13, 1), '.');
assert.equal(label(11, 14, 1), '.');
key(27, 1);
step(5, 110);
assert.equal(os.inputWaiting(), 0);
cmd('1+2;', 3);
console.log(
    "PASS Maze.HC, TextPrint, painted cells, right click solver steps and escape");
cmd('Clear;');
cmd("Seed(47);");
cmd('#include "::/Demo/Games/CharDemo";');
step();
assert.equal(os.inputWaiting(), 1);
const map = colors();
assert.ok(map[1] > 12000 && map[2] > 400 && map[9] > 4000 && map[14] > 1000);
const custom = Number(bytes.getBigUint64(fontPtr, true));
const waves = () => bytes.getBigUint64(custom + 94 * 8, true);
assert.notEqual(BigInt(custom), old);
assert.equal(waves(), 0x0011AA440011AA44n);
assert.equal(bytes.getBigUint64(custom + 42 * 8, true), 0x18187E7E3C3C18n);
const oldPixels = mem.slice(frame + 148 * 1280, frame + 628 * 1280);
step(3, 101);
assert.equal(waves(), 0x0022558800225588n);
assert.ok(!oldPixels.every((x, i) => x === mem[frame + 148 * 1280 + i]));
const pan = () => bytes.getInt32(panPtr, true);
assert.equal(pan(), 7);
key(0, 0xcd);
assert.notEqual(pan(), 7);
step(75, 40);
assert.equal(pan(), 7);
key(27, 1);
assert.equal(pan(), 0);
assert.equal(os.inputWaiting(), 0);
assert.equal(os.workerDelay(), -1);
assert.equal(bytes.getBigUint64(fontPtr, true), old);
cmd('1+2;', 3);
console.log(
    "PASS CharDemo.HC, worker font animation, right key scroll, pan and font restoration");
const file =
    'RegDft("Test/Marker","I64 stageMarker=11;\\n");RegExe("Test/Marker");I64 Value(){return stageMarker*3;} Value();';
cmd('FileWrite("LayerTest.HC",' + JSON.stringify(file) + ');');
cmd('#include "LayerTest";', 33);
cmd('RegWrite("Test/Marker","I64 stageMarker=61;\\n");', 1);
cmd('#include "LayerTest";', 183);
cmd('U64 high=0xFFFFFFFFFFFFFFFF;high%32;', 31);
cmd('high>>60;', 15);
cmd('high/16;', 0x0fffffffffffffffn);
cmd('high>0&&high>=1&&high!=1;', 1);

cmd("I64 i;Bool range_ok=TRUE;for(i=0;i<128;i++)if(RandU64%24<0)range_ok=FALSE;range_ok;",
    1);
console.log(
    "PASS registry re-execution picks up changed values and unsigned U64 operations");
const book = fs.readFileSync("screen.inc", "latin1")
                 .match(/0x[0-9A-Fa-f]{16}/g)
                 .slice(0, 256)
                 .map(BigInt);
function title(bg = 15) {
  let txt = "";
  for (let i = 0; i < 61; i++) {
    let bits = 0n;
    for (let k = 0; k < 64; k++)
      if (sample(i * 8 + (k & 7), k >> 3) !== bg)
        bits |= 1n << BigInt(k);
    const id = book.findIndex((x, j) => j >= 32 && x === bits);
    txt += id < 0 ? "?" : String.fromCharCode(id)
  }
  return txt;
}

function game(name) {
  boot();
  cmd('Clear;');
  cmd('#include "::/Demo/Games/' + name + '";');
  if (name === "FlapBat")
    key(32, 0x39);
  step(4, 25);
}
function leave() {
  key(27, 1);
  step(3, 25);
  assert.equal(os.inputWaiting(), 0);
  assert.equal(os.running(), 0);
  cmd('6*7;', 42);
}
game("BlackDiamond");
assert.equal(os.inputWaiting(), 3);
assert.ok(title().startsWith("Penalty:0 Best:9999"));
const before = colors();
key(0, 0xcd);
step(3, 25);
assert.notDeepEqual(colors(), before);
key(32, 0x39);
step(3, 25);
leave();
cmd('RegExe("TempleOS/BlackDiamond");');
cmd("best_score;", 9999);
console.log(
    "PASS BlackDiamond.HC frame movement, direction, restart, exit and registry score");
game("DunGen");
assert.equal(os.drawingMessages(), 1);
assert.ok(title(0).startsWith("Enemy:10 Time:") &&
          title(0).includes("Best:9999.00"));
assert.ok(colors()[8] > 1000);
const initial = title(0);
key(0, 0xcd);
step(3, 25);
key(32, 0x39);
step(3, 25);
assert.notEqual(title(0), initial);
leave();
console.log(
    "PASS DunGen.HC random map, elapsed time in GetMsg, arrow and space key events, exit");
game("FlapBat");
assert.equal(os.inputWaiting(), 2);
assert.ok(title(7).startsWith("Bugs:") && title(7).includes("Best:9999.00"));
const beforeFlap = colors();
key(32, 0x39);
step(3, 25);
assert.notDeepEqual(colors(), beforeFlap);
leave();
console.log(
    "PASS FlapBat.HC instructions, animation during key wait, space and exit");
game("CircleTrace");
assert.equal(os.inputWaiting(), 2);
assert.match(title(),
             /^Error: +0.000 +Time: +0.000 +Score:999.000 +Best: +999.000/);
leave();
console.log("PASS CircleTrace.HC score readout during GetMsg and escape");

// Run the original foreground and background entry points directly. The
// source stride here is 160 cells even though gr.dc2 is only 80 cells wide.
// A foreground offset can cross cells without moving the background.
boot();
ticks=2000; // Start on an even 200 ms phase of Kernel/KMisc.HC Blink.
const rasterSpecs = [
  [0x1f41, 0, 0, 0x1f],
  [0x1f41 | 0x40000000, 0, 0, 0xe0],
  [0x1f41 | 0x20000000, 0, 0, 0xf1],
  [0x1f41 | 0x10000000, 0, 0, 0x1f],
  [0x1f41 | 0x80000000, -12, 3, 0x1f],
  [0x1f41 | 0x80000000, 15, -16, 0x1f],
  [0x1f41 | 0x80000000, -16, -16, 0x1f],
];
for (const [word, dx, dy, attr] of rasterSpecs) {
  const value = (word | ((dx&31)<<16) | ((dy&31)<<21))>>>0;
  const x = 16 + dx, y = 16 + dy;
  cmd("gr.text_base[TEXT_COLS*2+2]="+value+";GrUpdateTextBG;GrPeek0(gr.dc2,16,16);",attr>>4);
  cmd("GrUpdateTextBG;GrUpdateTextFG;GrPeek0(gr.dc2,"+(x+3)+","+y+");",attr&15);
  if (word & 0x80000000)
    cmd("GrUpdateTextFG;GrPeek0(gr.dc2,"+x+","+(y+7)+");",attr&15);
}
for (const [ms, bg, fg] of [[2199,1,15], [2200,15,1], [2399,15,1], [2400,1,15]]) {
  ticks=ms;
  cmd("gr.text_base[TEXT_COLS*2+2]=0x10001F41;GrUpdateTextBG;GrPeek0(gr.dc2,16,16);",bg);
  cmd("GrUpdateTextFG;GrPeek0(gr.dc2,19,16);",fg);
}
cmd("6*7;",42);
console.log("PASS linked GrUpdateTextBG and FG, wide pitch, signed x/y offsets, inversion, selection, underline and blink");

// The linked callback uses the same passes. Clip signed offsets against
// its own 640x480 window, including the last scanline, with no writes
// into the border or the next scanline.
boot();
const cellsSource='U0 Plane(CTask *t,CDC *dc){dc->color=BLUE;GrRect(dc,0,0,640,480);gr.text_base[0]=0x801D1420;gr.text_base[1]=0x80202520;gr.text_base[79]=0x80034320;gr.text_base[59*TEXT_COLS+79]=0x80064E20;}Fs->draw_it=&Plane;GetKey;Fs->draw_it=NULL;';
cmd('FileWrite("GlyphEdges.HC",'+JSON.stringify(cellsSource)+');');
cmd('#include "GlyphEdges";');
step();
assert.equal(os.inputWaiting(),1);
for(const [x,y,color] of [[0,7,4],[4,7,4],[5,7,1],[8,7,2],[8,8,5],
                          [15,8,5],[16,8,1],[0,8,1],[634,7,4],[635,7,3],
                          [639,7,3],[637,479,4],[638,479,14],[639,479,14]]) {
  assert.equal(sample(x,y),color,[x,y].join(","));
}
assert.notEqual(sample(-1,7),4);
assert.notEqual(sample(640,7),3);
assert.notEqual(sample(640,479),14);
key(27,1);
assert.equal(os.inputWaiting(),0);
cmd("1+2;",3);
console.log("PASS live callback text shifted across cells and clipped at 640x480 child edges");

// Normal document layout must execute the recursive DOCT_CLEAR path
// before draw_it without overwriting the waiting caller's continuation.
boot();
const layered='U0 Front(CTask *t,CDC *dc){dc->color=CYAN;GrPlot(dc,0,0);}DocClear;DocPrint(DocPut,"$$BG,RED$$    $$CL$$$$BG,GREEN$$    $$BG$$\\n");Fs->draw_it=&Front;GetKey;Fs->draw_it=NULL;';
cmd('FileWrite("Front.HC",'+JSON.stringify(layered)+');');
cmd('#include "Front";');
for (let i=0;i<4;i++) {
  step();
  assert.equal(os.inputWaiting(),1);
  assert.equal(sample(0,0),3);
  assert.equal(sample(0,7),2);
  assert.equal(sample(31,7),2);
  assert.equal(sample(32,7),15);
}
key(27,1);
assert.equal(os.inputWaiting(),0);
cmd("DocPut->max_x;",4);
cmd("1+2;",3);
console.log("PASS linked document clear and background layout below draw_it across a key wait");
