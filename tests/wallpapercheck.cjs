// Sample the real desktop twice, during a window resize and after the
// original Term control has called User to create another terminal.
"use strict";
const fs = require("node:fs");
const assert = require("node:assert/strict");
const symbols = JSON.parse(fs.readFileSync("aot-results.json"));
const unit = symbols.filter(f => f.file === "Adam/WallPaper.HC");
assert.equal(unit.length, 5);
for (const f of unit) assert.equal(f.linked, true, f.name);
let os, mem, current, now = 0, result, depth = 0;
function resume() {
  return result = current(0n, 0n, 0n, 0n, 0n, 0n, 0n);
}
function execute(p, n) {
  const parent = current;
  const module = new WebAssembly.Module(mem.subarray(p, p+n));
  current = new WebAssembly.Instance(module, {h: {svc: os.svc}}).exports.f;
  depth++;
  try { return resume(); }
  finally { if (--depth || os.workerModule(p)) current = parent; }
}
const browser = {clock: () => now, date: () => 0n, sin: Math.sin, cos: Math.cos, execute, resume};
os = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync("temple.wasm")),
                             {browser, math: Math}).exports;
mem = new Uint8Array(os.memory.buffer);
mem.set(fs.readFileSync("volume.dat"), os.mount());
let width = 1280, height = 776;
function type(s) {
  for (const c of s) os.key(c.charCodeAt(0));
}
function cmd(code) {
  result = undefined;
  type(code + "\r");
  assert.notEqual(result, undefined, code);
  return Number(result);
}
const glyph = new Map();
fs.readFileSync("screen.inc", "latin1").match(/0x[0-9A-Fa-f]{16}/g).slice(32,127)
  .forEach((g,i) => glyph.set(BigInt(g), String.fromCharCode(i+32)));
function row(y) {
  const p = os.paint(0)+width*y*8;
  let s = "";
  for (let x = 0; x < width/8; x++) {
    let bits = 0n;
    for (let b = 0; b < 64; b++)
      if (mem[p+(b>>3)*width+x*8+(b&7)] !== 1) bits |= 1n << BigInt(b);
    s += glyph.get(bits) ?? "?";
  }
  return s;
}
function hex(n, w) { return n.toString(16).toUpperCase().padStart(w,"0"); }
function drag(x,y,tx,ty) {
  os.mouse(x,y,1);
  os.mouse(tx,ty,2);
  os.mouse(tx,ty,0);
  os.paint(0);
}
os.resize(width, height);
os.paint(0);
type("nn");
os.key(323);
const wall = unit.find(f => f.name === "WallPaper");
assert.equal(cmd("gr.fp_wall_paper;"), 4096 + wall.id);
const wm = cmd("sys_winmgr_task;");
const ctrl = cmd("sys_winmgr_task->next_ctrl;");
assert.equal(cmd("sys_winmgr_task->next_ctrl->left;"), 1240);
assert.equal(cmd("sys_winmgr_task->next_ctrl->top;"), 752);
const free = cmd("sys_code_bp->alloced_u8s-sys_code_bp->used_u8s;");
os.stats(12,16,3,800,12,60);
const sample = row(0);
assert.ok(sample.startsWith("Wed 12/16 13:20:12 FPS:60 Mem:"+hex(free,10)),sample);
assert.ok(sample.endsWith("ENTER"));
assert.ok(!sample.includes("CPU"));
now += 1000;
assert.equal(row(0),sample);
os.stats(12,16,3,800,13,59);
assert.match(row(0),/^Wed 12\/16 13:20:13 FPS:59 /);
console.log("PASS linked WallPaperInit, real pool space, right-aligned key and sampled local clock");
drag(641,769,633,321);
drag(1273,769,1265,321);
// GrUpdateTasks and GrUpdateTaskWin hold two guest CExcept records
// when the wallpaper samples WinMgr. Measure their allocation cost on
// this build and require both frames to unwind after every paint.
cmd("I64 ActiveBytes(){I64 n=TaskMemUsed(Fs);try{try{return TaskMemUsed(Fs)-n;}catch{PutExcept;}}catch{PutExcept;}return 0;}");
const frames=cmd("ActiveBytes;");
assert.ok(frames>=2*cmd("sizeof(CExcept);"),frames);
const outside=cmd("TaskMemUsed(sys_winmgr_task);");
const used=outside+frames;
const alloc = cmd("TaskMemAlloced(sys_winmgr_task);");
cmd("progress1=0x8765;progress4=0xCDEF;");
assert.match(row(88),/Description.*Task.*UsedMem.*AllocMem.*Flags/);
assert.ok(row(89).includes("Window Mgr         #"+hex(wm,8)+" "+hex(used,10)+"/"+hex(alloc,10)),row(89));
assert.equal(cmd("TaskMemUsed(sys_winmgr_task);"),outside);
assert.match(row(93),/Adam Task/);
assert.match(row(94),/^ProgressBars:0000000000008765 .*000000000000CDEF/);
assert.match(row(95),/CodeData_Heap.*Lines.*Reads.*Writes/);
assert.match(row(96),/^[0-9A-F]{10}\/0008000000 +[0-9]+ +[0-9]+ +[0-9]+/);
console.log("PASS original task ring, actual TaskMemUsed/TaskMemAlloced, progress and disk rows");
function button() {
  const ptr = os.paint(0);
  const colors = new Array(16).fill(0);
  for (let y = 752; y < 776; y++)
    for (let x = 1240; x < 1280; x++) colors[mem[ptr+y*width+x]]++;
  return colors;
}
now = 201;
const active = button();
assert.equal(active[9],434);
assert.equal(active[14],448);
assert.equal(active[15],78);
now = 401;
assert.equal(button()[1],960);
now = 601;
assert.deepEqual(button(),active);
os.mouse(1252,766,1);
os.mouse(1252,766,0);
os.paint(0);
assert.equal(cmd("Fs->win_width;"),52);
assert.equal(cmd("1+2;"),3);
assert.notDeepEqual(button(),active);
width = 640;
height = 480;
os.resize(width,height);
os.paint(0);
assert.equal(cmd("sys_winmgr_task->next_ctrl;"),ctrl);
assert.equal(cmd("sys_winmgr_task->next_ctrl->left;"),600);
assert.equal(cmd("sys_winmgr_task->next_ctrl->top;"),456);
assert.ok(row(0).endsWith("ENTER"));
console.log("PASS clipped Term sprite, Blink, click through User, prompt and resize anchoring");
