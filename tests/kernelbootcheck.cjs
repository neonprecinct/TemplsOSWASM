const fs = require("node:fs");
const assert = require("node:assert/strict");
const called = new Set();
function tracedSvc(...args) {
  called.add(Number(args[0]));
  return os.svc(...args);
}
let os, mem, current, result;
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
    if (--depth)
      current = caller;
  }
}
const moduleBytes = fs.readFileSync("temple.wasm");
const browser = {
  sin : Math.sin,
  cos : Math.cos,
  clock : () => performance.now(),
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
assert.equal(os.kernelBootStage(), 5);
for (const level of ["RAW", "BLKDEV", "COMPILER", "DOC", "WINMGR", "AUTO_COMPLETE", "HOME",
                     "ADAM_SERVER", "ONCE_USER"])
  cmd("Bt(&sys_run_level,RLf_" + level + ");", 1);
for (const level of ["VGA", "MP", "INTERRUPTS"])
  cmd("Bt(&sys_run_level,RLf_" + level + ");", 0);
cmd("KMain;");
assert.equal(os.kernelBootStage(), 5);
const linkedBodies=JSON.parse(fs.readFileSync("aot-results.json","utf8"));
for(const [caller,...children] of [
  ["KMain","Core0Init","IntInit1","TimersInit","IntsInit","IntInit2"],
  ["Core0Init","CPUStructInit"],
  ["IntMPCrash","TaskValidate","Panic"],
  ["IntInit1","IntNop"],
  ["IntInit2","IntEntrySet","IntDivZero","IntCore0TimerHndlr"],
  ["IntDivZero","throw"]
]){
  const f=linkedBodies.find(r=>r.name===caller && r.linked);
  for(const child of children)
    assert.ok(f.dependencies.some(i=>linkedBodies[i].name===child),caller+" -> "+child);
}
// Subsequent calls cannot replace the timer or the exception channel.
cmd("U0 AfterBoot(){}");
cmd("IntEntrySet(I_DIV_ZERO,&AfterBoot);",0);
cmd("IntEntrySet(I_TIMER,&AfterBoot);",0);
const early=os.kernelEarlyTicks();
assert(early>=1);
cmd("IntInit1;IntsInit;IntNop;IntInit2;");
assert.equal(os.kernelEarlyTicks(),early);
console.log("PASS early browser timer acknowledgement and sealed event setup",early);
for(const id of [-1n,0n,32n,64n,256n])
  assert.equal(os.svc(3877n,id,0n,0n,0n,0n,0n),0n);
cmd("I64 caughtBoot=0;try{caughtBoot=1/0;}catch{caughtBoot=Fs->except_ch=='DivZero';Fs->catch_except=TRUE;}caughtBoot;",1);
const tick=cmd("cnts.jiffies;");
const previous=performance.now();
while(performance.now()-previous<3){}
assert.ok(cmd("cnts.jiffies;")>tick);
console.log("PASS KMain software event setup, sealed handlers, timer advance and caught division by zero");
cmd("rev_bits_table[3];", 192);
cmd("set_bits_table[127];", 7);
cmd("cnts.time_stamp_calibrated;", 1);
cmd("cnts.time_stamp_freq;", 1000000000);
cmd("cnts.HPET_freq;", 0);
cmd("text.font==sys_font_std;", 1);
cmd("text.aux_font==sys_font_cyrillic;", 1);
cmd("text.border_chars[12];", 12);
cmd("text.border_chars[2](I64);", 0x0908070605040302n);
cmd("text.cols*1000+text.rows;", 160097);
os.resize(808, 496);
cmd("text.cols*1000+text.rows;", 101062);
os.resize(1280, 776);
cmd("text.vga_alias==NULL&&text.vga_text_alias==NULL;", 1);
cmd("kbd.fifo!=NULL&&kbd.scan_code_fifo!=NULL;", 1);
cmd("ms_hard.fifo!=NULL;", 1);
cmd("keydev.put_key_head.next->priority;", 0x40000000);
cmd("keydev.put_key_head.last->priority;", 0x60000000);
cmd('StrMatch("Redraw screen",keydev.ctrl_alt_no_shift_descs[21])!=NULL;', 1);
cmd('acd.num_words;', 95293);
console.log(
    "PASS source KMain, run levels, guest graphics aliases, keyboard and mouse FIFOs, dictionary and clock");
function hot(c) { assert.equal(os.shortcut(c.charCodeAt(0)), 1, c); }
hot('F');
cmd("text.font==sys_font_cyrillic;", 1);
hot('F');
cmd("text.font==sys_font_std;", 1);
hot('M');
cmd("IsMute;", 1);
hot('M');
cmd("IsMute;", 0);
hot('V');
cmd("I64 window=11;");
hot('N');
cmd("I64 window=22;");
cmd("window;", 22);
hot('N');
cmd("window;", 11);
hot('T');
hot('N');
hot('N');
cmd('I64 window=33;');
cmd("window;", 33);
hot("X");
cmd("window;", 11);
assert.equal(os.shortcut(68), 0);
cmd("sys_ctrl_alt_flags[0];", 0);
cmd("I64 sc=0xc8;KbdBuildSC(0xc8,FALSE,NULL,&sc);");
cmd("sc.u8[0];", 0x48);
cmd("sc.u8[4];", 0xc8);
cmd("kbd.scan_code=30;KbdHndlr;");
cmd("Bt(kbd.down_bitmap,30);", 1);
cmd("FifoI64Rem(kbd.scan_code_fifo,&sc);", 1);
cmd("sc;", 0x1e0000001en);
cmd("kbd.scan_code=0x11e;KbdHndlr;");
cmd("Bt(kbd.down_bitmap,30);", 0);
cmd("FifoI64Rem(kbd.scan_code_fifo,&sc);", 1);
cmd("sc;", 0x11e0000011en);
console.log(
    "PASS registered V5.03 Ctrl-Alt key handlers, font and mute swaps, redraw, task switching, creation and close");

cmd("Gs==adam_task->gs && Gs->addr==Gs && Gs->seth_task==adam_task;",1);
cmd("MSize(dbg.mp_crash)==sizeof(CMPCrash);",1);
cmd("CMPCrash *diag=dbg.mp_crash;I64 fault=0;");
cmd("Core0Init;diag==dbg.mp_crash;",1);
cmd("IntMPCrash;");
cmd('diag->cpu_num=0;diag->task=Fs;diag->rip=&StrCmp;diag->msg=StrNew("Fault from terminal");diag->msg_num=74;');
cmd("try {IntMPCrash;} catch {fault=Fs->except_ch;Fs->catch_except=TRUE;}");
cmd("fault=='Panic';",1);
cmd("dbg.msg_num==74 && !StrCmp(dbg.msg,diag->msg);",1);
cmd("IsDbgMode||IsSilent||IsSingleUser;",0);
cmd("Free(diag->msg);diag->msg=dbg.msg=NULL;diag->task=NULL;");
cmd("6*7;",42);
console.log("PASS Core0Init publishes Adam's processor and guarded crash report, IntMPCrash diagnostic, caught panic and restored modes");
// The guest fault table is data, not instructions. Each pair is a V5.03
// fault number and a linked Wasm procedure handle. Boot seals the bindings.
assert.ok(linkedBodies.find(r=>r.name==="SysGlblsInit").dependencies.some(i=>linkedBodies[i].name==="IntFaultHndlrsNew"));
const faultId=linkedBodies.find(r=>r.name==="Fault2" && r.linked).id+4096;
cmd("MSize(dbg.int_fault_code);",256*8);
const faultBase=Number(cmd("dbg.int_fault_code;"));
const spare=Number(cmd("IntFaultHndlrsNew;"));
assert.ok(faultBase && spare && faultBase!==spare);
for (const addr of [faultBase,spare]){
  const table=new DataView(mem.buffer,addr,256*8);
  for(let i=0;i<256;i++){
    assert.equal(table.getUint32(i*8,true),i);
    assert.equal(table.getUint32(i*8+4,true),faultId);
  }
}
cmd("Free("+spare+");");
cmd("Fs->fault_num==I_DBG && !Fs->fault_err_code;",1);
const debugRecord=new DataView(mem.buffer,faultBase+50*8,8);
debugRecord.setUint32(4,0,true);
cmd("Fs->fault_num=9;Fs->fault_err_code=51;");
cmd('try {Panic("Test sealed binding",15);} catch {fault=Fs->except_ch;Fs->catch_except=TRUE;}');
cmd("Fs->fault_num==I_DBG && !Fs->fault_err_code && fault=='Panic';",1);
debugRecord.setUint32(4,faultId,true);
for (const index of [-1n,0n,32n,64n,256n]){
  assert.equal(os.svc(3893n,index,19n,0n,0n,0n,0n),0n);
  cmd("Fs->fault_num==I_DBG && !Fs->fault_err_code;",1);
}
os.svc(3893n,13n,29n,0n,0n,0n,0n);
cmd("Fs->fault_num*100+Fs->fault_err_code;",1329);
cmd("IsDbgMode||IsSilent||IsSingleUser;",0);
cmd("6*7;",42);
console.log("PASS 256 typed diagnostic records, scoped fault data, sealed dispatch and prompt recovery");
