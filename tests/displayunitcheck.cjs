// Compile the authenticated ISO file through #include and check the
// indexed, full-size screen exposed through the browser's paint API.
const fs = require("node:fs");
const assert = require("node:assert/strict");
const called = new Set();
function tracedSvc(...args) {
  called.add(Number(args[0]));
  return os.svc(...args);
}
let os, mem, current, result, ticks=1000;
const run = fn => fn(0n, 0n, 0n, 0n, 0n, 0n, 0n);
function resume() { return result = run(current); }
let depth=0;
function execute(ptr, size) {
  const caller=current;
  depth++;
  try{
    const mod = new WebAssembly.Module(mem.subarray(ptr, ptr + size));
    current = new WebAssembly.Instance(mod, {h : {svc : tracedSvc}}).exports.f;
    return resume();
  }finally{if(--depth)current=caller;}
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
os = new WebAssembly.Instance(new WebAssembly.Module(moduleBytes), {browser, math : Math})
         .exports;
mem = new Uint8Array(os.memory.buffer);
mem.set(fs.readFileSync("volume.dat"), os.mount());
if(process.argv.includes("--cold"))assert.equal(os.startFromSource(),1);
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
// Match every bit of the ISO font, including the EdLite block cursor.
const font = fs.readFileSync("screen.inc","latin1").match(/0x[0-9a-fA-F]{16}/g).slice(0,256).map(BigInt);
let width=1280;
function match(row, column, expected){
  const pixels=os.paint(0);
  for (let i=0;i<expected.length;i++){
    let bits=0n;
    for (let j=0;j<64;j++){
      const pixel=mem[pixels+(8*row+(j>>3))*width+8*(column+i)+(j&7)];
      assert.ok(pixel===0 || pixel===15, "unexpected raw color "+pixel);
      if(pixel)bits |= 1n<<BigInt(j);
    }
    assert.equal(bits,font[expected.charCodeAt(i)],"glyph at "+row+","+ (column+i)+" in "+expected);
  }
}
const bounds=new Int32Array(mem.buffer,os.changedBounds(),4);
function write(path,source) {
  const b=Buffer.from(source,'latin1');
  const p=cmd('CAlloc('+(b.length+1)+');');
  mem.set(b,Number(p));
  assert(cmd('FileWrite("'+path+'",'+p+');')>0n);
  cmd('Free('+p+');');
}

// The outer program owns the key waits. Each Display function is in
// the same mounted compilation, including the recursive RawPutChar.
write("Screen.HC",`#include "::/Kernel/Display"
I64 VerifyWindow(){
  // Direct Fs->pix_width is app-local. Use the task for desktop bounds.
  CTask *owner=Fs;WinDerivedValsUpdate(NULL);
  if(owner->pix_width!=owner->win_width*8 || owner->pix_height!=owner->win_height*8)return 1;
  if(!WinInside(owner->pix_left,owner->pix_top))return 2;
  if(!WinInside(owner->pix_right,owner->pix_bottom))return 3;
  if(WinInside(owner->pix_right+1,owner->pix_bottom))return 4;
  if(!WinInside(owner->pix_right+1,owner->pix_bottom,Fs,1))return 5;
  return 0;
}
I64 error=VerifyWindow,flags=text.raw_flags,pos=text.raw_col;
Raw(ON);
text.raw_flags=RWF_SCROLL;
text.raw_col=-1;
RawPutChar(CH_BACKSPACE);
RawPutChar(65);RawPutChar(36);RawPutChar(90);RawPutChar(36);
RawPutChar(66);RawPutChar(36);RawPutChar(36);RawPutChar(9);RawPutChar(67);
text.raw_flags|=RWF_SHOW_DOLLAR;RawPutChar(36);RawPutChar(127);text.raw_flags&=~RWF_SHOW_DOLLAR;
RawPutChar(10);RawPutChar(68);RawPutChar(CH_BACKSPACE);RawPutChar(69);
GetKey;
text.raw_col=1;RawPutChar(88);
GetKey;
VGAFlush;
GetKey;
text.raw_col=text.cols*text.rows-1;
RawPutChar(89);
GetKey;
RawPutChar(90);
GetKey;
text.raw_flags=flags;text.raw_col=pos;
Raw(OFF);
error;
`);

const units=JSON.parse(fs.readFileSync("aot-results.json"));
const display=units.filter(u=>u.file==="Kernel/Display.HC");
assert.equal(display.length,4);
const stock=fs.readFileSync("T/Kernel/Display.HC");
const original=cmd('FileRead("::/Kernel/Display.HC");');
assert.ok(original>0n);
assert(stock.equals(mem.subarray(Number(original),Number(original)+stock.length)));
cmd("Free("+original+");");
cmd("Clear;");
os.includeAdaptations(1);
cmd('#include "::/Kernel/Display";');
assert(os.includeAdaptations(0)&8,"Display was not compiled with the portable graphics boundary");
cmd('text.vga_alias==NULL && text.vga_text_alias==NULL;',1);
console.log("PASS mounted Display.HC retains ISO bytes, compiles four local functions and uses no video aliases");

function checkSurface(w,h) {
  width=w;
  os.resize(w,h);
  os.paint(0);
  const cols=w>>3,rows=h>>3;
  cmd("text.cols;",cols);
  cmd("text.rows;",rows);
  cmd("Clear;");
  called.clear();
  os.includeAdaptations(1);
  cmd('#include "Screen";');
  assert(os.includeAdaptations(0)&8);
  assert.equal(os.inputWaiting(),1);
  match(0,0,"AB$     C$\x7f");
  assert.deepEqual([...bounds],[0,0,w,h]);
  match(1,0,"E");
  assert(bounds[0]>=bounds[2] || bounds[1]>=bounds[3]);
  os.key(32);
  match(0,0,"AX$     C$\x7f");
  assert(bounds[0]>=8 && bounds[2]<=16 && bounds[0]<bounds[2]);
  assert(bounds[1]>=0 && bounds[3]<=8 && bounds[1]<bounds[3]);
  os.key(32);
  match(0,0,"AX$     C$\x7f");
  assert.deepEqual([...bounds],[0,0,w,h],"explicit invalidation");
  os.key(32);
  match(rows-1,cols-1,"Y");
  os.key(32);
  match(0,0,"E");
  match(rows-2,cols-1,"Y");
  match(rows-1,0,"Z");
  os.key(32);
  assert.equal(os.inputWaiting(),0);
  assert.equal(result,0n,"window geometry check");
  assert(called.has(1113) && called.has(1120),"PortRawCell and PortBoot");
  for (const f of display) assert(!called.has(4096+f.id),"AOT fallback: "+f.name);
  cmd("IsRaw;",0);
  cmd("1+2;",3);
  console.log("PASS "+cols+"x"+rows+" grid, exact glyphs, scrolling, dirty region, full repaint and return");
}
for (const [w,h] of [[640,480],[1280,776],[808,513]]) checkSurface(w,h);

// Prove the display-only services stay private across includes. Neither
// callers nor hand-edited copies inherit the ISO file's token markers.
function rejected(src) {
  cmd("Clear;");
  result=undefined;
  for (const c of src) os.key(c.charCodeAt(0));
  os.key(13);
  assert.equal(result,undefined,src);
  cmd("1+2;",3);
}
for (const call of ["PortRawCell(0,65);","PortBoot(5);"]) {
  rejected(call);
  write("Caller.HC",'#include "::/Kernel/Display"\n'+call);
  rejected('#include "Caller";');
}
const edited='I64 UserDisplay(){return 42;} UserDisplay;';
write("::/Kernel/Display.HC",edited.padEnd(stock.length));
os.includeAdaptations(1);
cmd('#include "::/Kernel/Display";',42);
assert.equal(os.includeAdaptations(0)&8,0);
write("::/Kernel/Display.HC","PortRawCell(0,65);".padEnd(stock.length));
rejected('#include "::/Kernel/Display";');
write("::/Kernel/Display.HC",stock);
os.includeAdaptations(1);
cmd('#include "::/Kernel/Display";');
assert(os.includeAdaptations(0)&8);
console.log("PASS private display calls, same-length ISO edits and restored source");
