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
const shift=512, alt=2048;
function editorKey(scan,mod=0) {
  assert.equal(os.inputWaiting(),1);
  os.keyEvent(-1,scan,mod,0);
  if(os.inputWaiting())os.keyEvent(-1,scan,mod,1);
  else os.releaseKeys();
}

type("21+2;");
os.key(293);os.key(293);
os.key(306);
visible("Rests");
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

visible("GodSong;", "<Song>");
assert.equal(os.inputWaiting(),0);
type("1\r");
visible("=33");
console.log("PASS terminal F6 two forms, "+samples+" sampling prompts and restored input with caret");
type("Clear;\r21+2;");
os.key(293);os.key(293);os.key(334);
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

type("1\r");
visible("=33");
answer("god.doodle_dc==NULL && Fs->draw_it==NULL;",1);
answer("1+2;",3);
console.log("PASS terminal Shift+F6 four live samples, cancellation, released draw handler, preserved caret, prompt");
