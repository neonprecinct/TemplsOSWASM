// Original ISO DolDoc widgets, JIT callback dispatch and text effects.
const fs = require("node:fs");
const assert = require("node:assert/strict");

let os, mem, current, result, clock = 1000;
const run = fn => fn(0n, 0n, 0n, 0n, 0n, 0n, 0n);
function resume() {
  depth++;
  try {
    return result = run(current);
  } finally {
    depth--;
  }
}
let depth = 0, modules = 0;
function execute(ptr, size) {
  const caller = current;

  modules++;
  try {
    const mod = new WebAssembly.Module(mem.subarray(ptr, ptr + size));
    current = new WebAssembly.Instance(mod, {h : {svc : os.svc}}).exports.f;
    return resume();
  } finally {
    if (depth || os.workerModule(ptr))
      current = caller;
  }
}
const moduleBytes = fs.readFileSync("temple.wasm");
let dateTicks = 0n;
const browser = {
  sin : Math.sin,
  cos : Math.cos,
  clock : () => clock,
  date : () => (719527n << 32n) + dateTicks,
  execute,
  resume
};
os = new WebAssembly.Instance(new WebAssembly.Module(moduleBytes), {browser, math : Math})
         .exports;
mem = new Uint8Array(os.memory.buffer);
mem.set(fs.readFileSync("volume.dat"), os.mount());
os.resize(1280, 776);
os.key(110);
os.key(110);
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
function textAt(addr) {
  assert.ok(addr > 0n);
  const start = Number(addr), end = mem.indexOf(0, start);
  assert.ok(end >= start);
  return Buffer.from(mem.subarray(start, end)).toString("latin1");
}
const font = fs.readFileSync("screen.inc", "latin1")
                 .match(/0x[0-9A-Fa-f]{16}/g)
                 .slice(0, 256)
                 .map(BigInt);
const glyph = new Map();
for (let c = 32; c < 127; c++)
  glyph.set(font[c], String.fromCharCode(c));
const width = 1280, height = 776;
function read(w = width, h = height) {
  const ptr = os.paint(0);
  let text = "";
  for (let y = 16; y + 7 < h; y += 8) {
    for (let x = 8; x + 7 < Math.floor(w / 2); x += 8) {
      let bits = 0n;
      for (let j = 0; j < 64; j++)
        if (mem[ptr + (y + (j >> 3)) * w + x + (j & 7)] !== 15)
          bits |= 1n << BigInt(j);
      text += glyph.get(bits) ?? glyph.get(bits & 0x00ffffffffffffffn) ?? "?";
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
function wait(kind) { assert.equal(os.inputWaiting(), kind, read().slice(0, 700)); }
function key(physical, mod = 0) {
  assert(os.inputWaiting() > 0);
  os.keyEvent(-1, physical, mod, 0);
  if (os.inputWaiting())
    os.keyEvent(-1, physical, mod, 1);
  else
    os.releaseKeys();
}
function locate(tag) {
  let rows = read().split("\n");
  for (let i = rows.length - 1; i >= 0; --i) {
    let n = rows[i].lastIndexOf(tag);
    if (n >= 0)
      return [ 8 + n * 8, 16 + i * 8 ];
  }
  assert.fail("Missing " + tag + " in " + rows.join("\n").slice(0, 1740));
}
function click(tag) {
  const [x, y] = locate(tag);
  os.mouse(x + 3, y + 3, 1);
  os.mouse(x + 3, y + 3, 0);
}
cmd("Clear;");
cmd('#include "::/Demo/DolDoc/ClickCallBack";');
for (let i = 3; i; --i) {
  wait(1);
  visible("Click " + i + " more times");
  os.mouse(900, 332, 1);
  wait(1);
  click("Jiffies");
  visible("Current Jiffies:" + clock);
  clock += 50;
}
wait(0);
for (let repeat = 0; repeat < 2; ++repeat) {
  click("Click Me");
  let previous = 0;
  for (let i = 0; i < 20; ++i) {
    wait(3);
    assert.ok(os.soundHz() >= previous);
    assert.ok(Math.abs(os.soundHz() - (500 + i * 25)) < (500 + i * 25) * 0.06);
    previous = os.soundHz();
    assert.equal(os.wakeDelay(), 10);
    clock += 10;
    os.wakeTask();
  }
  wait(0);
  assert.equal(os.soundHz(), 0);
}
cmd("1+2;", 3);
click("Click Me");
wait(0);
assert.equal(os.soundHz(), 0);
console.log(
    "PASS ClickCallBack, three real JIT timestamp callbacks, two complete timed tone sweeps and stale-link rejection");
cmd('I64 PickRC(CDoc *d,CDocEntry *e){if(d->cur_entry==e)return 123;return 455;} CDoc *m=DocNew; CDocEntry *k=DocPrint(m,"$$BT+RC,\\"Pick\\",LE=1$$"); k->right_cb=&PickRC; PopUpMenu(m);');
wait(1);
key(28);
wait(0);
assert.equal(result, 123n);
cmd("DocDel(m);");
console.log(
    "PASS Enter invokes the ISO right-callback path with the actual menu and selected entry");
cmd("Clear;");
cmd('#include "::/Demo/DolDoc/MenuBttn";');
wait(1);
click("Snd On");
assert.ok(os.soundHz() > 90 && os.soundHz() < 110);
click("Set Freq");
click("800 Hz");
assert.ok(os.soundHz() > 760 && os.soundHz() < 840);
click("Snd Off");
assert.equal(os.soundHz(), 0);
click("Done");
wait(0);
console.log(
    "PASS selecting ISO MenuBttn labels, nested frequency popup, speaker changes and Done");
cmd("Clear;");
cmd('#include "::/Demo/DolDoc/MenuSprite";');
wait(1);
visible("> 50 Hz", "100 Hz", "200 Hz", "CANCEL");
assert.equal(read().split("CANCEL").length, 2, "menu must replace DocPut in place");
const spriteY = locate("50 Hz")[1];
const point = (x, y) => {
  os.mouse(x, y, 1);
  os.mouse(x, y, 0);
};
function tone(hz) {
  wait(1);
  assert.ok(Math.abs(os.soundHz() - hz) < hz * 0.06, "expected " + hz + " Hz, got " + os.soundHz());
}
// The mounted 17x19-pixel bitmap has a transparent top-left pixel and
// a red pixel immediately beside it. Its caption is further to the right.
assert.equal(mem[os.paint(0) + width * spriteY + 11], 4);
point(10, spriteY);
assert.equal(os.soundHz(), 0);
point(11, spriteY);
tone(50);
key(15);
visible("> 100 Hz");
key(28);
tone(100);
click("200 Hz");
tone(200);
key(57);
tone(50);
click("CANCEL");
wait(0);
assert.equal(os.soundHz(), 0);
assert.ok(!read().includes("50 Hz"));
cmd("1+2;", 3);
console.log("PASS MenuSprite's bitmap, transparent hit test, three ISO tone actions and exit");
cmd("Clear;");
cmd("U8 *led=CAlloc(12);led[0]=SPT_COLOR;led[1]=RED;led[2]=SPT_PT;led[3]=8;led[7]=4;");
cmd("CDoc *p=DocNew;");
cmd(String.raw`DocSprite(p,led,"$$SP+X,\"Pulse\",LE=87,RE=105,BI=%d$$");`);
cmd("PopUpMenu(p);");
wait(1);
const popupY = locate("> Pulse")[1];
// Repaint more often than the number of sprite slots. A popup borrows
// the terminal and must discard its own images on repaint and close.
for (let i = 0; i < 20; i++) key(15);
const dot = () => mem[os.paint(0) + width * (popupY + 4) + 16];
assert.equal(dot(), 4);
key(28);
wait(0);
assert.equal(result, 105n);
assert.notEqual(dot(), 4);
cmd("PopUpMenu(p);");
wait(1);
key(57);
wait(0);
assert.equal(result, 87n);
cmd("DocDel(p);Free(led);");
console.log("PASS DocSprite popup repaint, separate right and left expressions, and picture cleanup");
cmd("Clear;");
cmd('#include "::/Demo/DolDoc/TextDemo";');
wait(0);
const lines = read().split("\n");
const rows = name => lines.map((s, i) => s.startsWith(name) ? 16 + 8 * i : 0).filter(Boolean);
for (const label of ["Super", "Sub", "Color", "Blink", "Invert", "UnderLine", "Link", "Bttn"])
  assert.equal(rows(label).length, 2, label);
function pixelGlyph(y, column, c, fg = 1, bg = 15, underline = false) {
  const ch = font[c.charCodeAt(0)], ptr = os.paint(0);
  for (let j = 0; j < 64; j++) {
    const on = (ch & (1n << BigInt(j))) || (underline && j >= 56);
    const color = mem[ptr + (y + (j >> 3)) * width + 8 + 8 * column + (j & 7)];
    assert.equal(color, on ? fg : bg,
                 "glyph " + c + " row " + y + " col " + column + " bit " + j);
  }
}
for (let y of rows("Super"))
  pixelGlyph(y - 3, 12, "2");
for (let y of rows("Sub"))
  pixelGlyph(y + 3, 12, "2");
for (let y of rows("Color"))
  pixelGlyph(y, 11, "T", 4);
for (let y of rows("Invert"))
  pixelGlyph(y, 11, "T", 15, 1);
for (let y of rows("UnderLine"))
  pixelGlyph(y, 11, "T", 1, 15, true);
// GrScrn swaps the foreground and background during each odd Blink phase.
for (const [ms, fg, bg] of [[2000,1,15], [2199,1,15], [2200,15,1],
                           [2399,15,1], [2400,1,15]]) {
  clock = ms;
  for (let y of rows("Blink"))
    pixelGlyph(y, 11, "T", fg, bg);
}
for (let y of rows("Bttn"))
  pixelGlyph(y, 13, "O");
for (let y of rows("Link")) {
  const x = 8 + 11 * 8;
  os.paint(0);
  os.mouse(x + 3, y + 3, 1);
  os.mouse(x + 3, y + 3, 0);
  wait(1);
  visible("1:1 In the beginning God created");
  key(1, 512);
  wait(0);
}
console.log(
    "PASS both original TextDemo forms, shifted pixels, color, blink, invert, underline, button labels and Bible links");
clock = 1000;
cmd("AutoComplete(OFF);Clear;");
cmd('#include "::/Demo/DolDoc/CallBack";');
wait(0);
function timestamps(w, h, secs) {
  const rows = read(w, h).split("\n");
  assert.ok(rows.some(line => line.startsWith("01/01/70 00:00:0" + (secs - 1))), "CurTimeCB");
  const border = rows[h / 8 - 7].trimEnd();
  assert.match(border, new RegExp("^     [0-9]+=00:00:0" + secs + "$"), "tSCB offset and time");
}
timestamps(width, height, 1);
clock += 1000;
dateTicks = 49711n;
timestamps(width, height, 2);
os.resize(640, 480);
clock += 1000;
dateTicks = 99422n;
timestamps(640, 480, 3);
os.resize(width, height);
clock += 1000;
dateTicks = 149133n;
timestamps(width, height, 4);
cmd("1+2;", 3);
clock += 1000;
assert.ok(!read().includes("=00:00:"), "no callback from a replaced module");
dateTicks = 0n;
console.log("PASS mounted CallBack.HC updates DocPut and the window-relative DocBorder at both sizes");
cmd("Clear;");
cmd(String.raw`I16 sample=-123;CDocEntry *v=DocPrint(DocPut,"$$DA-TRM+RD,RT=I16,A=\"v:%%7d\"$$!\n");v->data=&sample;`);
visible("v:   -123!");
cmd(String.raw`CDocEntry *u=DocPrint(DocPut,"$$DA-P+RD,LEN=5,A=\"Name:%%s\"$$!\n");u->data="ABCDE";`);
visible("Name:ABCDE_!");
cmd(String.raw`CDocEntry *w=DocPrint(DocPut,"$$DA-TRM+RD,RT=I16,A=\"bad:%%7d\"$$!\n");w->data=0xFFFFFFFFFFFF;`);
assert.ok(!read().includes("Invalid memory access"));
cmd("1+2;", 3);
console.log("PASS DocDataFmt signed width, string terminator, following text and invalid address");
cmd("AutoComplete(OFF);Clear;");
cmd('#include "::/Demo/DolDoc/Data";');
wait(0);
function data(value) {
  const lines = read().split("\n").map(s => s.trimEnd());
  const line = lines.indexOf("Str:Terry_");
  assert.ok(line > 0, "missing string field");
  assert.equal(lines[line - 1], String(value).padStart(7));
}
function workerTick() {
  clock += 2;
  assert.equal(os.wakeWorkers(), 1);
}
data(0);
for (let i = 1; i <= 11; ++i) {
  workerTick();
  data(i);
}
cmd("I64 nextSample=99;nextSample;", 99);
workerTick();
data(12);
cmd("Clear;");
workerTick();
assert.ok(!read().includes("Str:Terry_"));
cmd("1+2;", 3);
console.log("PASS mounted Data.HC worker, live I16 and string fields, next command and clear");
function aot(file,name,...args) {
 const row=require("./aot-results.json").find(x=>x.file===file&&x.name===name);
 assert(row?.linked,name);
 return os.svc(4096n+BigInt(row.id),...args.map(BigInt),0n,0n,0n,0n,0n,0n);
}
cmd("Clear;");
aot("Kernel/StrA.HC","PutHex",51966,4);
visible("CAFE");
aot("Demo/DolDoc/ClickCallBack.HC","ClickCallBack");
click("Click Me");
for(let i=0;i<20;i++){
  wait(3);
  const tone=500+i*25;
  assert.ok(Math.abs(os.soundHz()-tone)<tone*0.06);
  assert.equal(os.wakeDelay(),10);
  clock+=10;
  os.wakeTask();
}
wait(0);
assert.equal(os.soundHz(),0);
cmd('1+2;',3);
console.log("PASS AOT PutHex and linked DolDoc action with twenty timed tones");
