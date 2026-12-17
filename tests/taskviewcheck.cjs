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
let depth=0, peak=0, modules=0;
function execute(ptr, size) {
  const caller=current;
  peak=Math.max(peak,++depth);
  modules++;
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
function wake(ms){
  assert.equal(os.inputWaiting(),3);
  assert.equal(os.wakeDelay(),ms);
  ticks+=ms;
  os.wakeTask();
}
const all=JSON.parse(fs.readFileSync("aot-results.json"));
for(const name of ["TaskRegAddr","RawDr","Dr","Ui","LexGetChar","CmdLinePmt"])
  assert(all.some(x=>x.name===name && x.linked),name);
cmd("AutoComplete(OFF);");
const fields=["addr","task_num","wake_jiffy","parent_task","code_heap","data_heap","cur_dv","cur_dir",
              "hash_table","put_doc","display_doc","border_doc","win_left","win_top","win_width","win_height"];
const hex=v=>BigInt.asUintN(64,v).toString(16).toUpperCase().padStart(16,"0");
for(const [i,field] of fields.entries())
  cmd("TaskRegAddr(Fs,"+i+")==&Fs->"+field+";",1);
cmd("TaskRegAddr(NULL,0);",0);
cmd("TaskRegAddr(Fs,-1);",0);
cmd("TaskRegAddr(Fs,16);",0);
const task=cmd("Fs;"),kid=cmd("Fs->task_num;");
cmd("Raw(ON);text.raw_col=3;RawDr;GetKey;Raw(OFF);");
assert.equal(os.inputWaiting(),1);
match(0,40,"addr");
match(0,53,hex(task));
match(1,53,hex(kid));
for(const [i,field] of fields.entries()) match(i,40,field);
os.key(32);
cmd("IsRaw;",0);
cmd("RawDr;IsRaw;",0);
cmd("Dr;1+2;",3);
console.log("PASS 16 live task fields, bounds, raw display, restored mode and prompt");
function line(ptr){
  const p=Number(ptr);
  return Buffer.from(mem.subarray(p,p+128)).toString("latin1").split("\0")[0];
}
cmd("I64 AddFive(I64 n){return n+5;}");
cmd("U8 *buffer=CAlloc(128),*ip=&AddFive;I64 dst=123;");
cmd("Ui(buffer,&ip,64,&dst);");
cmd("dst;",-1);
const first=line(cmd("buffer;"));
assert.match(first,/Wasm AddFive\n00000 /);
const later=cmd("ip;");
cmd("Ui(buffer,&ip,,,TRUE);");
assert(!line(cmd("buffer;")).startsWith("000"));
assert(cmd("ip;")!==later);
cmd("ip=&AddFive;Ui(buffer,&ip,,,TRUE);");
assert.equal(line(cmd("buffer;")),first.split("00000 ")[1]);
cmd("ip=0x123456789;Ui(buffer,&ip);*buffer;",0);
cmd("ip;",0x123456789);
cmd("ip=&AddFive;Ui(buffer,&ip,32);*buffer;",0);
cmd("ip==&AddFive;",1);
cmd("Free(buffer);AddFive(37);",42);
console.log("PASS Ui single instruction, cursor, operand text, invalid handle, no flat branch destination");
// The linked V5.03 command input path must preserve the lexer's one-character
// lookahead terminator and release its task flag after the read.
cmd("U8 *entered=CmdLinePmt;");
assert.equal(os.inputWaiting(),1);
for(const ch of "6*7;  \r")os.key(ch.charCodeAt(0));
assert.equal(os.inputWaiting(),0);
cmd('StrCmp(entered,"6*7;;\\n");',0);
cmd('Free(entered);Bt(&Fs->task_flags,TASKf_CMD_LINE_PMT);',0);
cmd("entered=CmdLinePmt;");
assert.equal(os.inputWaiting(),1);
for(const ch of "#define Q 42  \r")os.key(ch.charCodeAt(0));
assert.equal(os.inputWaiting(),0);
cmd('StrCmp(entered,"#define Q 42\\n");',0);
cmd("Free(entered);6*7;",42);
console.log("PASS linked CmdLinePmt input, semicolon lookahead, trailing blanks, directive and task flags");
cmd("I64 caught=0;");
cmd('Dbg("Guest report ",42);');
cmd("dbg.msg_num;",42);
cmd("IsDbgMode||IsSilent||IsSingleUser;",0);
cmd('try {Panic("test",11);} catch {caught=Fs->except_ch;Fs->catch_except=TRUE;}');
cmd("caught=='Panic';",1);
cmd("IsDbgMode||IsSilent||IsSingleUser;",0);
cmd("DbgMode(ON);Silent(ON);SingleUser(ON);");
cmd('Dbg("Preserved flags");');
cmd("IsDbgMode&&IsSilent&&IsSingleUser;",1);
cmd("DbgMode(OFF);Silent(OFF);SingleUser(OFF);");
cmd("1+2;",3);
console.log("PASS nonfatal debug message, catchable panic, nested modes preserved and prompt");
