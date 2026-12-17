// Script three V5.03 terminals with separate moving DolDoc labels. A single
// monotonic timestamp is held over each incremental/full image comparison.
const fs = require("node:fs");
const assert = require("node:assert/strict");
let os, mem, current, result;
const run = fn => fn(0n, 0n, 0n, 0n, 0n, 0n, 0n);
function resume() { return result = run(current); }
function execute(ptr, size) {
  const mod = new WebAssembly.Module(mem.subarray(ptr, ptr + size));
  current = new WebAssembly.Instance(mod, {h : {svc : os.svc}}).exports.f;
  return resume();
}
const moduleBytes = fs.readFileSync("temple.wasm");
let testClock = 1000;
const browser = {
  sin : Math.sin,
  cos : Math.cos,
  clock : () => testClock,
  date : () => 719527n << 32n,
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
os.key(323);
os.paint(0);
const w=1280,h=776;
const first=cmd("Fs;");
os.key(326);
const second=cmd("Fs;");
const third=cmd("User;");
const titles=["LEFT","MIDDLE","RIGHT"];
const boxes=[[3,6],[28,23],[53,40]];
const addresses=[first,second,third];
const positions=[0,0,0];
for(let i=0;i<3;i++){
 const [x,y]=boxes[i], id=addresses[i];
 cmd("WinHorz("+x+","+(x+59)+","+id+");WinVert("+y+","+(y+40)+","+id+");");
}
function label(i,step) {
  const indent=41+(step%5);
  const name=titles[i];
  positions[i]=indent;
  cmd('Clear;"'+' '.repeat(indent)+'$$BK,1$$'+name+'$$BK,0$$\\n";');
}
for(let i=0;i<3;i++){
  cmd("WinFocus("+addresses[i]+");");
  cmd("Fs;",addresses[i]);
  label(i,0);
}
const surface=Buffer.alloc(w*h,0xff);
const bounds=new Int32Array(mem.buffer,os.changedBounds(),4);
const seen=[new Set(),new Set(),new Set()];
const phases=[new Set(),new Set(),new Set()];
let frames=0,drags=0;
function verify(){
  // Every position contains a true three-way client intersection.
  assert(Math.max(...boxes.map(a=>a[0]))<Math.min(...boxes.map(a=>a[0]+59)));
  assert(Math.max(...boxes.map(a=>a[1]))<Math.min(...boxes.map(a=>a[1]+40)));
  const p=os.paint(0);
  let [l,t,r,b]=bounds;
  if(l<r&&t<b){
    assert(l>=0&&t>=0&&r<=w&&b<=h);
    for(let y=t;y<b;y++)surface.set(mem.subarray(p+y*w+l,p+y*w+r),y*w+l);
  }
  os.invalidate();
  const q=os.paint(0);
  const full=mem.subarray(q,q+w*h);
  if(Buffer.compare(surface,full)){
    const k=surface.findIndex((x,k)=>x!==full[k]);
    throw new Error("stale "+(k%w)+","+Math.floor(k/w)+" "+surface[k]+" expected "+full[k]+" frame "+frames+" dirty "+[l,t,r,b]);
  }
  // The right part of every title's first row remains exposed even when
  // the three client areas overlap. Track the actual blinking label pixels.
  for(let i=0;i<3;i++){
    const [x,y]=boxes[i];
    let shape=0;
    for(let dy=0;dy<8;dy++){
      const k=(y*8+dy)*w+(x+positions[i])*8;
      for(let dx=0;dx<8;dx++)shape=Math.imul(shape,31)+full[k+dx]|0;
    }
    seen[i].add(shape);
    phases[i].add(Math.floor(testClock/200)%2+":"+shape);
  }
  frames++;
}
os.invalidate();
verify();
// Kernel/KMisc.HC Blink defaults to 2.5 Hz. Check both edges before
// measuring live motion so a delayed frame cannot skip either boundary.
for(const ms of [1199,1200,1399,1400]){
  testClock=ms;
  verify();
  for(const samples of seen)assert.equal(samples.size,ms<1200?1:2);
  for(const samples of phases)assert.equal(samples.size,ms<1200?1:2);
}
const motionStart=testClock;
const start=performance.now();
function stamp(){testClock=motionStart+Math.round(performance.now()-start);}
const duration=process.argv.includes("--short")?2300:30000;
function gesture(i,step){
  const [x,y]=boxes[i];
  const from=(x+43)*8+3, top=(y-1)*8+3;
  os.mouse(from,top,1);
  os.mouse(from,top,0);
  assert.equal(os.inputFocus(),Number(addresses[i]),"drag focus "+i);
  label(i,step);
  os.mouse(from,top,1);
  verify();
  const finish=performance.now()+950;
  let frame=0;
  function move(){
    stamp();
    const offset=Math.round((Math.sin(frame++*.21)+1)*2);
    os.mouse(from+offset*8,top,2);
    boxes[i][0]=x+offset;
    verify();
    if(performance.now()<finish)return setTimeout(move,20);
    os.mouse(from,top,2);
    os.mouse(from,top,0);
    boxes[i][0]=x;
    verify();
    drags++;
    if(performance.now()-start<duration)return setTimeout(()=>gesture((i+1)%3,step+1),25);
    console.log({elapsed:performance.now()-start,frames,drags,seen,phases});
    assert(drags>=3);
    for(const samples of phases)assert.equal(samples.size,2,"blink phase aligns with the guest timer");
    for(const samples of seen)assert.equal(samples.size,2,"one glyph in two blink phases");
    console.log("PASS three animated overlapping terminals with exact full-frame comparison throughout drag");
  }
  move();
}
gesture(0,1);
