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
// No DocTermNew command should be needed after the live CD answers.
// The packed CDoc and border entries belong to each terminal's own heap.
const linkId=JSON.parse(fs.readFileSync("aot-results.json")).find(
  x=>x.file==="Adam/DolDoc/DocTerm.HC" && x.name==="TermRightClickLink" && x.linked).id;
function checkTerminal(owner){
  const doc=owner+"->put_doc",border=owner+"->border_doc";
  cmd(doc+"!=NULL && "+owner+"->display_doc=="+doc+";",1);
  cmd(doc+"->mem_task=="+owner+" && "+doc+"->win_task=="+owner+";",1);
  cmd("MHeapCtrl("+doc+")->mem_task=="+owner+" && MHeapCtrl("+border+")->mem_task=="+owner+";",1);
  cmd(doc+"->max_entries==4096 && "+doc+"->desc=='Term';",1);
  cmd(doc+"->right_click_link;",0x3100+linkId);
  cmd(border+"!=NULL && "+border+"->mem_task=="+owner+";",1);
  cmd("ToBool("+border+"->flags&DOCF_BORDER_DOC);",1);
  cmd("CDocEntry *marker="+border+"->head.next->next;marker->user_data=="+doc+";",1);
  cmd("marker->tag_cb==&EdFilterCB;",1);
  cmd("while(marker!="+border+" && marker->type_u8!=DOCT_DATA)marker=marker->next;"+
      "marker->data==&"+owner+"->task_title;",1);
  cmd("StrMatch("+owner+"->task_title,marker->tag)!=NULL;",1);
}
checkTerminal("Fs");
checkTerminal("Fs->last_task");
checkTerminal("adam_task");
const primary=cmd("DocPut;"),primaryBorder=cmd("DocBorder;");
cmd("CTask *laterTerm=User;");
checkTerminal("laterTerm");
cmd("laterTerm->put_doc!=DocPut && laterTerm->border_doc!=DocBorder;",1);
cmd("Kill(laterTerm);",1);
cmd("TaskValidate(laterTerm);",0);
cmd("laterTerm=User;");
checkTerminal("laterTerm");
cmd("Kill(laterTerm);",1);
cmd("DocPut;",primary);
cmd("DocBorder;",primaryBorder);
console.log("PASS packed terminal, border, right-click hook and task reuse before explicit DocTermNew");
cmd("DocTermNew;Fs->display_doc==DocPut;",1);
cmd("Fs->put_doc->right_click_link;",0x3100+linkId);
cmd('Fs->put_doc->max_entries;',4096);
cmd("Fs->put_doc->desc=='Term';",1);
cmd("Fs->cur_menu!=0 && Fs->border_doc!=0 && Fs->next_ctrl->next!=&Fs->next_ctrl;",1);
cmd('IsRaw;',0);
cmd('Raw(ON);text.raw_col=0;KDRawPutS("A$$FG,RED");GetOutOfDollar;KDRawPutS("B");GetKey;Raw(OFF);');
assert.equal(os.inputWaiting(),1);
match(0,0,"AB");
os.key(32);
cmd("text.raw_flags&RWF_IN_DOLLAR;",0);

cmd('Raw(ON);text.raw_col=0;KDRawPutS("A$$FG,RED$$B$$$$C\\tXYZ\\nEnd");KDRawPutKey(CH_BACKSPACE,0);RawPutChar(33);GetKey;Raw(OFF);');
assert.equal(os.inputWaiting(),1);
match(0,0,"AB$C    XYZ");
match(1,0,"En!");
os.key(32);
assert.equal(os.inputWaiting(),0);
cmd("IsRaw;",0);
cmd('text.raw_col=0;RawPrint(90,"Result %d",3*14);');
match(0,0,'Result 42');
wake(90);
assert.equal(os.inputWaiting(),0);
cmd('text.raw_col=0;RawD(50,"ab",2);');
match(0,0,'00000000 61 62');
wake(50);
cmd('FileWrite("Notes.HC","one\\ntwo\\n");');
cmd('EdLite("Notes.HC",2);');
assert.equal(os.inputWaiting(),1);
match(0,0,"one");
match(1,0,"\x7fwo");
match(2,0,"<EOF>");
os.key(88);
match(1,0,"X\x7fwo");
os.keyEvent(-1,0xcd,0,0);
os.key(89);
match(1,0,"XtY\x7fo");
os.key(27);
assert.equal(os.inputWaiting(),0);
cmd('StrCmp(FileRead("Notes.HC"),"one\\nXtYwo\\n");',0);
cmd('EdLiteFileLine("FI:T:/Home/Notes.HC,1");');
match(0,0,"\x7fne");
os.key(81);
os.keyEvent(-1,1,512,0);
assert.equal(os.inputWaiting(),0);
cmd('StrCmp(FileRead("Notes.HC"),"one\\nXtYwo\\n");',0);
cmd("text.raw_flags&RWF_SCROLL;",8);
width=808;
os.resize(width,513);
cmd('Raw(ON);text.raw_col=text.cols;KDRawPutS("New top");text.raw_col=text.rows*text.cols;KDRawPutS("Bottom");GetKey;Raw(OFF);');
match(0,0,"New top");
match(63,0,"Bottom");
os.key(32);
cmd('MsSet(0,0,0,FALSE,FALSE);InSetMs(10,3,0,0,TRUE,FALSE);');
for(let i=0;i<4;i++)wake(10);
assert.equal(os.inputWaiting(),0);
cmd("ms.pos.x+10*ms.lb;",13);
cmd("InSetMs(5,1,4,0,FALSE,TRUE);");
for(let i=0;i<5;i++)wake(5);
cmd("ms.pos.x+10*ms.pos.y+100*ms.rb;",141);
cmd("1+2;",3);
console.log("PASS V5.03 DocTermNew, raw font pixels, scroll, timed output, EdLite save and abort, InSetMs");

// Explicit projection uses the task's full source pitch but the local
// 640x480 picture. The upper foreground flags control color, while bit
// 15 remains a real fourth background bit even on a bright cell.
function rawAttribute(word, expected) {
  cmd("gr.text_base[3*TEXT_COLS+2]="+word+";GrUpdateTextModeText;"+
      "GrPeek0(gr.dc2,16,24)*16+GrPeek0(gr.dc2,19,24);",expected);
}
ticks=2000;
rawAttribute(0x0000E241,0xE2);
rawAttribute(0x2000E241,0x2E);
rawAttribute(0x4000E241,0x1D);
rawAttribute(0x6000E241,0xD1);
rawAttribute(0x1000E241,0xE2);
// Blink defaults to 2.5 Hz. Check both sides of each 200 ms phase.
ticks+=199;
rawAttribute(0x1000E241,0xE2);
ticks++;
rawAttribute(0x1000E241,0x2E);
ticks+=199;
rawAttribute(0x1000E241,0x2E);
ticks++;
rawAttribute(0x1000E241,0xE2);

// Check both ISO passes on the desktop. The second wakeup must alter
// only the changed glyph. A stationary raw session has no canvas damage.
const bounds=new Int32Array(mem.buffer,os.changedBounds(),4);
os.paint(0);
cmd('Raw(ON);text.raw_col=0;KDRawPutS("ABCD");GetKey;text.raw_col=2;KDRawPutS("X");GetKey;Raw(OFF);');
match(0,0,"ABCD");
assert.deepEqual([...bounds],[0,0,808,513]);
match(0,0,"ABCD");
assert.ok(bounds[0]>=bounds[2] || bounds[1]>=bounds[3]);
os.key(32);
match(0,0,"ABXD");
assert.ok(bounds[0]>=16 && bounds[2]<=24 && bounds[0]<bounds[2] &&
          bounds[1]>=0 && bounds[3]<=8 && bounds[1]<bounds[3], [...bounds]);
os.key(32);
assert.equal(os.inputWaiting(),0);
width=4096;
os.resize(width,4096);
cmd("Raw(ON);text.raw_col=text.cols*text.rows-1;RawPutChar(90);GetKey;Raw(OFF);");
match(511,511,"Z");
match(511,511,"Z");
assert.ok(bounds[0]>=bounds[2] || bounds[1]>=bounds[3]);
os.key(32);
width=640;os.resize(width,480);
cmd("6*7;",42);
console.log("PASS linked GrUpdateTextModeText colors, blink, raw full and single-cell redraw, retained last glyph at 4096x4096");

// Exercise the same fixed-point path after compiling the mounted file.
// Track the actual wake count and prove that neither cursor procedure
// was dispatched directly to the prelinked implementation.
cmd("MsSet(0,0,0,FALSE,FALSE);");
called.clear();
cmd('FileWrite("InputWalk.HC","#include \\"::/Adam/InFile\\"\\nInSetMs(8,3,0,0,TRUE,FALSE);");');
cmd('#include "InputWalk";');
for(let i=0;i<4;i++)wake(8);
assert.equal(os.inputWaiting(),0);
for(const source of JSON.parse(fs.readFileSync("aot-results.json")))
  if(source.file==="Adam/InFile.HC" && source.name.startsWith("InSetMs"))
    assert(!called.has(4096+source.id),source.name);
cmd("ms.pos.x+10*ms.lb;",13);
cmd("1+2;",3);
console.log("PASS mounted InSetMs and InSetMsPlot with four timed points");
// Compile the mounted kernel sources as new procedures. Confirm that
// the tested entry points are not supplied by the prelinked library.
const entries=JSON.parse(fs.readFileSync("aot-results.json"));
function kernelLeaf(file,body,expect) {
  const source='#include "::/Kernel/'+file+'"\n'+body;
  cmd('FileWrite("KernelLeaf.HC",'+JSON.stringify(source)+');');
  called.clear();
  cmd('#include "KernelLeaf";',expect);
  for(const entry of entries) if(entry.file==="Kernel/"+file+".HC")
    assert(!called.has(4096+entry.id),entry.name);
}
kernelLeaf("KMathB",'ToI64(Pow10I64(3))+ToI64(Pow10I64(-2)*100);',1001);
kernelLeaf("KMathB",'F64 old=pow10_I64[312];pow10_I64[312]=42;'+
    'I64 current=Pow10I64(3);pow10_I64[312]=old;current;',42);
kernelLeaf("KMathB",'Pow10I64(-309)==0.0 && Pow10I64(-308)>0.0 && '+
    'Pow10I64(308)==1e308 && Pow10I64(309)>Pow10I64(308);',1);
kernelLeaf("KDate",'CDateStruct wall;NowDateTimeStruct(&wall);'+
    'wall.year*10000+wall.mon*100+wall.day_of_mon;',19700101);
kernelLeaf("KDate",'CDateStruct d;d.year=2000;d.mon=2;d.day_of_mon=1;'+
    'CDate c=Struct2Date(&d);LastDayOfMon(c.date)-c.date+1;',29);
kernelLeaf("KDate",'Now;',719527n<<32n);
cmd('FileWrite("Short.HC","one\\ntwo\\n");');
kernelLeaf("EdLite",'EdLite("Short.HC",2);');
assert.equal(os.inputWaiting(),1);
match(1,0,"\x7fwo");
os.key(88);
match(1,0,"X\x7fwo");
os.key(27);
assert.equal(os.inputWaiting(),0);
cmd('StrCmp(FileRead("Short.HC"),"one\\nXtwo\\n");',0);
cmd("1+2;",3);
console.log("PASS mounted KMathB decimal bounds, KDate browser clock and leap year, EdLite save");
// The original GetKey and GetMsg return after requesting a browser
// event. Local callers must pause too, including nested expressions.
const reads="SerialDev/Message";
function requireLocalReads() {
  for(const f of entries)
    if(f.file==="Kernel/SerialDev/Message.HC")
      assert(!called.has(4096+f.id),f.name+" used a linked body");
}
kernelLeaf(reads,'I64 n=0;I64 ReadPair(){n++;I64 a=GetChar;return a+GetKey;}'+
    'I64 total=ReadPair;n*1000+total;');
assert.equal(os.inputWaiting(),1);
os.key(65);
assert.equal(os.inputWaiting(),1);
os.key(66);
assert.equal(os.inputWaiting(),0);
assert.equal(result,1131n);
requireLocalReads();
kernelLeaf(reads,'I64 x,y;I64 code=GetMsg(&x,&y,1<<MSG_KEY_DOWN);code*1000+x;');
assert.equal(os.inputWaiting(),2);
os.keyEvent(97,30,0,0);
assert.equal(os.inputWaiting(),0);
assert.equal(result,2097n);
os.releaseKeys();
requireLocalReads();
for(const extended of ["FALSE","TRUE"]){
  kernelLeaf(reads,'U8 text[5];I64 n=GetS(text,5,'+extended+');n==4&&!StrCmp(text,"abyt");');
  assert.equal(os.inputWaiting(),1);
  for(const ch of 'az\bbyte\r')os.key(ch.charCodeAt(0));
  assert.equal(os.inputWaiting(),0);
  assert.equal(result,1n);
  requireLocalReads();
}
const prior=modules;
for(const ch of 'PortLine(5);\r')os.key(ch.charCodeAt(0));
assert.equal(modules,prior);
cmd('6*7;',42);
console.log("PASS locally compiled kernel message and keyboard waits, both line editors and private call rejection");
