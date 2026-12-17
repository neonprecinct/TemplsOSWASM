// A clean Compiler.PRJ rebuild bootstraps a new Wasm table. CmpBuf from
// that table builds the second generation one source definition at a time.
// After installing the accepted exports, require identical output on the
// third generation and measure which new procedures actually execute.
// Usage: node compilercycle.cjs [--report FILE] [--strict]
export async function compilerCycle(read, log, hash) {
function assert(ok, reason="Assertion failed") {
  if(!ok) throw Error(reason);
}
assert.equal=(a,b,msg="")=>assert(a===b,msg+" expected "+b+", got "+a);
assert.notEqual=(a,b,msg)=>assert(a!==b,msg);
const [moduleBytes,fresh,records,project]=await Promise.all(
  ["temple.wasm","volume.dat","aot-results.json","compilerfresh.inc"].map(read));
const text = b=>new TextDecoder("latin1").decode(b);
log("Loaded the compiler project and a private volume");
let os, mem, current, result, ticks=1000;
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
    if (depth)
      current = caller;
  }
}

const browser = {
  sin : Math.sin,
  cos : Math.cos,
  clock : () => ticks,
  date : () => 719527n << 32n,
  execute,
  resume
};
const temple = new WebAssembly.Module(moduleBytes);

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
// C14b. Distinguish replacement of compiler slots from actual use
// of the guest compiler to produce those replacements.
const defs=JSON.parse(text(records));
const compiler=defs.filter(x=>x.file.startsWith('Compiler/'));
const hitMap=()=>new Uint8Array(os.memory.buffer,os.aotReturnMap(),os.aotReturnCount());
const called=()=>compiler.filter(d=>hitMap()[d.id]).map(x=>x.name);
// Test-only Wasm forwarding thunk. It accepts the seven-word ABI,
// increments its own instance-local global, and calls the generated
// export by identity. There is no service lookup in this thunk.
const forwarding = new WebAssembly.Module(Uint8Array.from([
  0,97,115,109,1,0,0,0,
  1,12,1,96,7,126,126,126,126,126,126,126,1,126,
  2,7,1,1,104,1,102,0,0, // import h.f
  3,2,1,0,
  6,6,1,127,1,65,0,11,
  7,9,2,1,102,0,1,1,110,3,0, // export f and n
  10,27,1,25,0,
  35,0,65,1,106,36,0,
  32,0,32,1,32,2,32,3,32,4,32,5,32,6,16,0,11
]));
const traced = new Map();
function resetTrace(){
  for(const {n} of traced.values()) n.value = 0;
  hitMap().fill(0);
}
function confirmTrace(context){
  const fired = called();
  const returned = new Set(fired);
  for(const [name,{n,f}] of traced) {
    assert.equal(os.kernelSlots.get(rows[name].slot),f,context+" replaced "+name);
    assert.equal(n.value!==0, returned.has(name), context+" dispatch mismatch "+name);
  }
  return fired;
}
const counters=()=>Array.from({length:5},(_,i)=>os.compilerCounter(i)>>>0);
function counterDelta(before){
  const [beginProgram,finishProgram,aotBuild,compactLex,packedEmitter]=
    counters().map((v,i)=>(v-before[i])>>>0);
  return {beginProgram,finishProgram,aotBuild,compactLex,packedEmitter};
}
const refs=[
  ["Seven","I64 Seven(I64 x){return x*7;}Seven(6);",42],
  ["Prove","I64 Prove(I64 n){if(n<2)return 1;return n*Prove(n-1);}Prove(6);",720]
];
async function compile(name,source,expected){
 cmd('FileWrite("'+name+'.HC","'+source+'");');
 hitMap().fill(0);
 cmd('Cmp("::/Home/'+name+'.HC");',0);
 const names=called();

 for(const name of ["Cmp","CmpBuf","PrsStmt","PrsExpression","OptPass012","OptPass6","OptPass789A","COCCompile","CmpJoin","ICMul","AOTStoreCodeU8","AOTStoreCodeU8At"])assert(names.includes(name),name+" was not invoked");
 cmd('CBinFile *z=Load("'+name+'",LDF_JUST_LOAD);Call(z->org);',expected);
 cmd('Free(z);');
 const ptr=Number(cmd('I64 n;U8 *b=FileRead("'+name+'.WASM",&n);b;'));
 const bytes=Number(cmd('n;'));
 assert(ptr&&bytes>8);
 const out=mem.slice(ptr,ptr+bytes);
 assert(WebAssembly.validate(out));
 log("Cmp/Load/Call",name,expected,bytes,await digest(out));
 cmd('Free(b);');
 return {name, expected, bytes, sha256:await digest(out), invoked:names};
}

const digest=async data=>Array.from(new Uint8Array(await hash(data)), x=>x.toString(16).padStart(2,"0")).join("");
const inputs = [...text(project).matchAll(/^\{(\d+),/gm)]
    .map(m => defs[Number(m[1])]);
assert.equal(inputs.length, compiler.length);
assert.equal(new Set(inputs.map(x => x.name)).size, compiler.length);
const audit = {moduleSha256:await digest(moduleBytes), procedures:{}, references:[], complete:false};
const rows = audit.procedures;
const active = new Set();
function verifyController(invoked, name) {
  for(const procedure of ["CmpCtrlNew","LexFilePush","LexFilePop","CmpCtrlDel"])
    assert(invoked.includes(procedure),name+" omitted "+procedure);
}
function emitOne(i) {
  const {name} = inputs[i];
  hitMap().fill(0);
  resetTrace();
  const before=counters();
  const size=os.guestCompilerBody(i);
  const invoked=confirmTrace(name);
  const services=counterDelta(before);
  rows[name][traced.size?"rebuildServices":"bootstrapServices"]=services;
  assert.equal(services.beginProgram+services.finishProgram+services.aotBuild,0,name);
  assert(!os.inputWaiting(), name + " suspended");
  assert(size >= 0, name + " failed with " + size);
  assert(invoked.includes("CmpBuf"), name + " did not invoke CmpBuf");
  if (!size) return {invoked};
  verifyController(invoked,name);
  const start = os.kernelProjectCode();
  const bytes = mem.slice(start,start+size);
  assert(WebAssembly.validate(bytes), name);
  const mod = new WebAssembly.Module(bytes);
  const fn = new WebAssembly.Instance(mod, {h:{svc:os.svc}}).exports[name];
  assert.equal(typeof fn, "function", name);
  assert.equal(fn.length, 7, name);
  return {bytes, fn, invoked};
}
// Exercise the guest-generated backend with the control-flow corpus from
// controlemitcheck.cjs. Check the emitted exports against independent JS
// predicates, including unordered floating-point comparisons and deep jumps.
async function backendChecks(buffer){
let programs=0, outcomes=0;
const used=new Set();
function check(actual,expected,label){
  assert.equal(actual,expected,label);
  outcomes++;
}
const cmp=os.kernelSlots.get(rows.CmpBuf.slot);
// Match guestCompilerBody ownership. Returning a retained CAOT to
// the guest releases the code and import queue before the next probe.
const queDel=defs.find(d=>d.file==="Kernel/KDataTypes.HC" && d.name==="QueDel");
assert(queDel && queDel.linked);
const service=(id,arg)=>os.svc(BigInt(id),BigInt(arg),0n,0n,0n,0n,0n);
const free=ptr=>service(177,ptr); // program.h DEALLOC
function release(ptr,obj){
  free(ptr);
  service(4096+queDel.id,obj+72); // native.h NATIVE_ID and CAOT.next_ie
  free(obj);
}
function compile(expr,mode,func='Probe'){
  const counts=()=>[os.packedFlagBranchCount(),os.packedTestBranchCount(),
    os.packedCompareBranchCount(),os.packedRealBranchCount()];
  const before=counts();
  hitMap().fill(0);
  const text=new TextEncoder().encode(expr+"\0");
  assert(text.length<=8192);
  mem.set(text,Number(buffer));
  const obj=Number(cmp(buffer,0n,0n,0n,0n,0n,0n));
  assert(obj,"sealed compile failed: "+expr);
  const ran=called();
  for(const name of ['Lex','LexGetChar','PrsStmt','OptPass789A','COCCompile']){
    assert(ran.includes(name),name+" was not invoked for "+expr);
  }
  for(const name of ran) used.add(name);
  counts().forEach((n,i)=>assert.equal(n-before[i],mode[i],expr));
  const view=new DataView(mem.buffer);
  const ptr=Number(view.getBigUint64(obj+16,true)),size=Number(view.getBigUint64(obj+40,true));
  const mod=new WebAssembly.Module(mem.slice(ptr,ptr+size));
  release(ptr,obj);
  const fn=new WebAssembly.Instance(mod,{h:{svc:os.svc}}).exports[func];
  programs++;
  return (a=0n,b=0n)=>fn(a,b,0n,0n,0n,0n,0n);
}
function build(src,mode){return compile(src,mode);}
const bits=x=>new BigInt64Array(new Float64Array([x]).buffer)[0];
const pairs = [["==",(a,b)=>a===b],["!=",(a,b)=>a!==b],["<",(a,b)=>a<b],
  [">=",(a,b)=>a>=b],[">",(a,b)=>a>b],["<=",(a,b)=>a<=b]];
const integers=[-(1n<<63n),-129n,-64n,-1n,0n,1n,63n,64n,127n,128n,0x7FFFFFFFn,0xFFFFFFFFn,(1n<<63n)-1n];
const reals=[NaN,-Infinity,-1.125,-Number.MIN_VALUE,-0,0,Number.MIN_VALUE,1.125,Infinity];
let tested=0;
for(const type of ['I64','U64','F64']){
  const real=type==='F64';
  const raw=real?bits:x=>x,val=type==='U64'?x=>BigInt.asUintN(64,x):x=>x;
  const mode=real?[1,0,0,1]:[1,0,1,0];
  const data=real?reals:integers;
  const f=build('I64 Probe('+type+' a){if(a)return 33;return 44;}',[1,1,0,0]);
  for(const a of data)check(f(raw(a)),a==0?44n:33n,String(a));
  for(const [op,cmp] of pairs) {
    const name='I64 Probe('+type+' a,'+type+' b)';
    const run=build(name+'{if(a'+op+'b)return 17;return 4;}',mode);
    const back=build(name+'{I64 n=0;do {if(n++)break;}while(a'+op+'b);return n;}',
                     [2,1,mode[2],mode[3]]);
    const fixed=build('I64 Probe('+type+' a){if('+(real?'1.125':'127')+op+'a)return 17;return 4;}',mode);
    for(const a of data) {
      check(fixed(raw(a)),cmp(real?1.125:127n,val(a))?17n:4n,type+' literal '+op+a);
      for(const b of data){
        const yes=cmp(val(a),val(b));
        const tag=type+' '+a+op+b;
        check(run(raw(a),raw(b)),yes?17n:4n,tag);
        check(back(raw(a),raw(b)),yes?2n:1n,tag);
        tested+=2;
      }
    }
  }
}
log('PASS',tested,'forward and backward comparison outcomes including NaNs, infinity and both zero signs');
for(const n of [0n,1n,63n,64n,127n,128n,32768n,1n<<24n,(1n<<31n)-1n,1n<<31n,1n<<40n]){
  const right=build('I64 Probe(I64 x){if(x<'+n+')return 17;return 5;}',[1,0,1,0]);
  const left=build('I64 Probe(I64 x){if('+n+'<=x)return 5;return 17;}',[1,0,1,0]);
  for(const x of [n-1n,n,n+1n,-1n]){
    check(left(x),x<n?17n:5n);
    check(right(x),x<n?17n:5n);
  }
}
const eq=build('I64 Probe(U64 x){if(0==x)return 3;return 5;}',[1,0,1,0]);
const ne=build('I64 Probe(I64 x){if(x!=0)return 3;return 5;}',[1,0,1,0]);
for(const x of integers){
  check(eq(x),x===0n?3n:5n);
  check(ne(x),x===0n?5n:3n);
}
const dec=build('I64 Probe(I64 n){I64 x=1;while(--n)x++;return x;}',[1,0,0,0]);
const loop=build('I64 Probe(I64 n){I64 x=0;do x++;while(--n);return x;}',[1,0,0,0]);
for(let i=1n;i<=64n;i++){
  check(dec(i),i);
  check(loop(i),i);
}
log('PASS short and wide immediates, zero predicates and prefix-decrement branches');

// Force a long forward depth and a backward loop with >127 remaining
// blocks. A loop beyond the switch needs a multibyte resume index too.
let dense='I64 Wide(I64 x){if(x){do x--;while(x>132);switch(x){';
for(let i=0;i<132;i++) dense+='case '+i+':return '+(700+i)+';';
dense+='default:break;}do x--;while(x>130);return x;}return 99;}';
const wide=compile(dense,[3,1,2,0],'Wide');
for(let i=0;i<139;i++)
  check(wide(BigInt(i)),i===0?99n:i>132?130n:699n+BigInt(i));
log("PASS long direct br_if, deep dispatcher back edges and wide resume labels");
for(const name of ['ICCmpAndBranch','ICFCmpAndBranch','ICFlagBranch','ICTestAndBranch','ICSwitch'])
  assert(used.has(name),name+" was not invoked");
free(buffer);
log("PASS sealed guest backend",programs,"programs",outcomes,"outcomes");
return {programs,outcomes,invoked:[...used].sort()};
}
// Exercise checked, guest-generated compiler slots directly. CmpCtrlNew
// must be the generated procedure, not the prompt's compact CCmpCtrl.
function testGuestLexer(generated) {
  const counts=new Map();
  function invoke(name,...args) {
    const index=inputs.findIndex(e=>e.name===name);
    assert(index>=0 && generated.has(index),name);
    const fn=os.kernelSlots.get(os.kernelProjectSlot(index));
    assert.equal(fn,traced.get(name).f,name+" is not installed");
    counts.set(name,(counts.get(name)||0)+1);
    return fn(...args,...Array(7-args.length).fill(0n));
  }
  function cstring(text){
    const bytes=Uint8Array.from(text+"\0",c=>c.charCodeAt(0));
    const ptr=cmd("MAlloc("+bytes.length+");");
    assert(ptr>0n);
    mem.set(bytes,Number(ptr));
    return ptr;
  }
  function open(text) {
    const p=invoke("CmpCtrlNew",cstring(text),0n,0n);
    assert(p>0n);
    cmd("ctx="+p+";");
    return p;
  }
  cmd("CCmpCtrl *ctx;");
  const a=open("abc\nnext42.,");
  const read=()=>invoke("LexGetChar",a);
  assert.equal(read(),97n);
  assert.equal(read(),98n);
  cmd("Bts(&ctx->flags,CCf_USE_LAST_U16);");
  assert.equal(read(),98n);
  assert.equal(read(),99n);
  assert.equal(read(),10n);
  cmd("ctx->lex_include_stk->line_num;",2);
  invoke("LexIncludeStr",a,0n,cstring("ab"),0n);
  assert.equal(read(),97n);
  invoke("LexIncludeStr",a,0n,cstring("34"),0n);
  for(const ch of "34bnext42.,")assert.equal(read(),BigInt(ch.charCodeAt(0)),ch);
  const eof=cmd("TK_EOF;");
  assert.equal(read(),eof);
  assert.equal(read(),eof);
  invoke("CmpCtrlDel",a);
  log("PASS guest-generated lexer putback, EOL, nested includes and repeated EOF");
  const target=Number(cmd("MAlloc(257);"));
  const done=cmd("MAlloc(1);");
  function chunk(addr,size,bytes,finished) {
    mem.fill(0xcd,target,target+257);
    const n=invoke("LexInStr",addr,BigInt(target),BigInt(size),done);
    assert.equal(n,BigInt(bytes.length));
    assert.equal(mem[Number(done)],finished);
    assert(bytes.every((v,i)=>v===mem[target+i]));
    assert.equal(mem[target+size],0xcd);
  }
  const quoted=open(String.raw`A\n\r\t\0\x4F\X61\d$$\\"!`);
  chunk(quoted,256,[65,10,13,9,0,79,97,36,36,92,0],1);
  assert.equal(invoke("LexGetChar",quoted),33n);
  invoke("CmpCtrlDel",quoted);
  const split=open('abcdef"');
  chunk(split,4,[97,98,99],0);
  chunk(split,5,[100,101,102,0],1);
  invoke("CmpCtrlDel",split);
  cmd("Free("+target+");Free("+done+");");
  log("PASS guest-generated lexer escapes, embedded zero, hex and split strings",Object.fromEntries(counts));

  const cc=open('abc ABC 0x2a 0b1010 1.5 /* skipped */ << >> /= ++ -- && == != :: // comment\n"word" 42;');
  const expect=[["TK_IDENT","abc"],["TK_IDENT","ABC"],["TK_I64",42],["TK_I64",10],
    ["TK_F64",1.5],"TK_SHL","TK_SHR","TK_DIV_EQU","TK_PLUS_PLUS",
    "TK_MINUS_MINUS","TK_AND_AND","TK_EQU_EQU","TK_NOT_EQU","TK_DBL_COLON",
    ["TK_STR","word"],["TK_I64",42],59,"TK_EOF"];
  for (const token of expect) {
    const [name,val]=Array.isArray(token)?token:[token];
    const want=typeof name==="number"?BigInt(name):cmd(name+";");
    assert.equal(invoke("Lex",cc),want,name);
    cmd("ctx->token;",want);
    if(name==="TK_I64")cmd("ctx->cur_i64;",val);
    if(name==="TK_F64")cmd("ctx->cur_f64=="+val+";",1);
    if(name==="TK_IDENT"||name==="TK_STR")
      cmd('!StrCmp(ctx->cur_str,'+JSON.stringify(val)+');',1);
  }
  invoke("CmpCtrlDel",cc);
  log("PASS guest-generated Lex, case, numbers, operators, comments and strings");
}


async function test(){
  const {rebuildCompiler} = await import("./browser.js");
  os = new WebAssembly.Instance(temple, {browser, math:Math}).exports;
  mem = new Uint8Array(os.memory.buffer);
  mem.set(fresh, os.mount());
  // Use the desktop command to compare every mounted project input
  // with its V5.03 source before bootstrap can use normalized definitions.
  assert.equal(os.startFromSource(),1);
  os.resize(1280,776);
  os.key(110); os.key(110);
  cmd("RebuildCompiler;",1);
  assert.equal(os.rebootPending(),3);
  log("Mounted compiler project matched the V5.03 sources");
  current=null;
  os=new WebAssembly.Instance(temple,{browser,math:Math}).exports;
  mem=new Uint8Array(os.memory.buffer);
  mem.set(fresh,os.mount());
  const initial=counters();
  const n = rebuildCompiler(os);
  audit.bootstrap=counterDelta(initial);
  for(const key of ["aotBuild","beginProgram","finishProgram"])assert.equal(audit.bootstrap[key],n,key);
  assert.equal(n, inputs.length);
  assert.equal(os.startWarm(), 1);
  os.resize(1280,776);
  os.key(110); os.key(110);
  cmd("1+2;", 3);
  log("Bootstrap complete",n,"procedures");
  audit.bootstrapReferences=[];
  for(const args of refs) audit.bootstrapReferences.push(await compile(...args));
  const generated = new Map();
  for (const [i, {name,id,file}] of inputs.entries()) {
    const slot = os.kernelProjectSlot(i);
    const row = rows[name] = {id,file,slot,generated:false,activated:false,
                             invokedByReferences:[],invokedWhenRebuilding:0,identical:null};
    if (i%50===0) log("Compiling",i,name); const {fn,bytes,invoked} = emitOne(i);
    row.firstGenerationInvoked = invoked;
    assert(fn,name+" produced no object");
    row.generated = true;
    row.bytes = bytes.length;
    row.sha256 = await digest(bytes);
    generated.set(i,{fn,bytes});
  }
  for (const [i, {fn}] of generated) {
    const {name} = inputs[i], row = rows[name];
    assert.notEqual(os.kernelSlots.get(row.slot),fn,name);
    const wrapper=new WebAssembly.Instance(forwarding,{h:{f:fn}}).exports;
    traced.set(name,wrapper);
    os.kernelSlots.set(row.slot,wrapper.f);
    assert.equal(os.kernelSlots.get(row.slot),wrapper.f);
    row.activated = true;
    active.add(name);
  }
  log("Generated",generated.size,"of",n,"and activated",active.size);
  assert.equal(active.size,n);
  if (active.has("AOTStoreCodeU8At")) {
    cmd("CCmpCtrl *ctrl=CAlloc(sizeof(CCmpCtrl));");
    cmd("CAOTCtrl *out=CAlloc(sizeof(CAOTCtrl));ctrl->aotc=out;");
    hitMap().fill(0);
    cmd("AOTStoreCodeU8At(ctrl,65534,0x11,0x22,0x33,0x44);");
    assert(called().includes("AOTStoreCodeU8At"));
    cmd("out->num_bin_U8s;",65538);
    cmd("out->bin->body[65534];",17);
    cmd("out->bin->body[65535];",34);
    cmd("out->bin->next->body[0];",51);
    cmd("out->bin->next->body[1];",68);
    cmd("out->rip;",0);
    cmd("LinkedLstDel(out->bin);Free(out);Free(ctrl);");
    log("PASS guest-generated cross-block patch and cursor preservation");
  }
  for (const r of refs) {
    const proof = await compile(...r);
    assert.equal(proof.sha256,audit.bootstrapReferences[audit.references.length].sha256,proof.name);
    audit.references.push(proof);
    for (const name of proof.invoked)
      if (active.has(name)) rows[name].invokedByReferences.push(proof.name);
  }
  // Check signed displacement boundaries on the installed guest
  // selector. Compute descriptors independently from the target ABI.
  if (active.has("ICModr1")) {
    const select = os.kernelSlots.get(rows.ICModr1.slot);
    let cases=0;
    for (const [mode,src,encoded] of [[1024,16383,0x3fff0000n],
                                     [2048,16383,0x3fff0000n],
                                     [4096,262143,0xc00000ff00ff0000n]]) {
      for (const d of mode===1024 ? [0] : [-2147483648,-65,-64,-1,0,1,63,64,2147483647]) {
        const kind=mode===1024 ? 0 : (mode===2048 ? 1 : 4)+(d===0 ? 0 : d>=-64 && d<=63 ? 1 : 2);
        const descriptor=0x3fff000000000a00n | encoded | BigInt(kind);
        const got=select(16383n,BigInt(mode+10),BigInt(src),BigInt(d),0n,0n,0n);
        assert.equal(BigInt.asUintN(64,got),descriptor,"ICModr1 "+mode+" displacement "+d);
        cases++;
      }
    }
    log("ICModr1 address cases",cases);
  }
  testGuestLexer(generated);
  const third=new Map();
  const live = new Set(), mismatches = [];
  for (const [i, {bytes:previous}] of generated) {
    const {name} = inputs[i], row = rows[name];
    if (i%50===0) log("Compiling",i,name); const {fn,bytes,invoked} = emitOne(i);
    third.set(row.slot,fn);
    row.secondGenerationInvoked = invoked.filter(k=>active.has(k));
    row.originalInvoked = invoked.filter(k=>!active.has(k));
    for (const k of row.secondGenerationInvoked) {
      rows[k].invokedWhenRebuilding++;
      live.add(k);
    }
    row.identical = !!bytes && previous.length===bytes.length && previous.every((b,i)=>b===bytes[i]);
    row.nextSha256 = bytes && await digest(bytes);
    if (!row.identical) mismatches.push(name);
  }
  audit.counts = {total:n,generated:generated.size,activated:active.size,
                  invokedWhenRebuilding:live.size,identical:generated.size-mismatches.length};
  assert(!mismatches.length,"Recompilation differed for "+mismatches.join(", "));
  for (const name of ["CmpBuf", "Lex", "LexGetChar", "LexInStr", "PrsFun", "COCCompile", "AOTStoreCodeU8"])
    assert(live.has(name), name + " was not executed from the new generation");
  log("Third generation",audit.counts.identical,"byte-identical,",live.size,
              "guest-produced procedures executed during rebuild");
  assert.equal(third.size,n);
  for(const [slot,fn] of third){
    assert.notEqual(os.kernelSlots.get(slot),fn);
    os.kernelSlots.set(slot,fn);
    assert.equal(os.kernelSlots.get(slot),fn);
  }
  audit.thirdReferences=[];
  for(const args of refs){
    const proof=await compile(...args);
    assert.equal(proof.sha256,audit.references[audit.thirdReferences.length].sha256,proof.name);
    audit.thirdReferences.push(proof);
  }
  const probeBuffer=cmd("CAlloc(8192);");
  assert(probeBuffer);
  // Reserve the inputs before the irreversible bootstrap lock. No
  // prompt commands or first-generation modules are needed after this.
  const buffers=refs.map(([,src])=>cmd('StrNew("'+src+'");'));
  cmd('DefineLoad("OuterOnly","-13");OuterOnly;',-13);
  const lexicalCases=[
    ["Private", "I64 Own(I64 OuterOnly){return OuterOnly+1;} Own(41);",42],
    ["Negative", "#define FLOOR32 (-0x80000000)\nI64 Fits(I64 n){return n>=FLOOR32;} Fits(-2147483648)+2*Fits(-2147483649);",1],
    ["Negative64", "#define FLOOR64 (-0x8000000000000000)\nFLOOR64+1;","-9223372036854775807"],
    ["Decimal", "#define MAGIC -13\nMAGIC+55;",42],
    ["Shadow", "I64 Own(I64 masked){\n#define masked (-13)\nreturn masked;} Own(42);",42],
    ["Global", "I64 Defined(){return 42;}\n#define Defined (-13)\nDefined();",42],
    ["System", 'StrLen(KERNEL_MODULE_NAME)+StrCmp(KERNEL_MODULE_NAME,"/Kernel/Kernel");',14],
    ["Quoted", '#define WORD (-7)\nStrLen("WORD")+WORD;',-3],
    ["FreshScope", "#define FLOOR32 (-1)\nFLOOR32;",-1],
    ["FreshScope2", "#define FLOOR32 (-3)\nFLOOR32;",-3],
  ];
  const lexicalBuffers=lexicalCases.map(([,src])=>{
    const bytes=new TextEncoder().encode(src+"\0");
    const ptr=cmd("MAlloc("+bytes.length+");");
    assert(ptr>0n);
    mem.set(bytes,Number(ptr));
    return ptr;
  });
  const before=counters(), finalObjects=[];
  assert.equal(os.sealCompiler(),1);
  function expectTrap(fn){
    try { fn(); } catch(e) { if(e instanceof WebAssembly.RuntimeError)return; throw e; }
    throw Error("Sealed compiler accepted a bootstrap request");
  }
  assert.equal(typeof os.aotBuild,"undefined");
  log("PASS bootstrap builder absent from linked exports");
  for(const [i,{name}] of inputs.entries()){
    hitMap().fill(0);
    const size=os.guestCompilerBody(i);
    assert(size>0,name+" failed under seal");
    verifyController(called(),name);
    const ptr=os.kernelProjectCode();
    const bytes=mem.slice(ptr,ptr+size);
    assert.equal(await digest(bytes),rows[name].sha256,name+" differed under seal");
    const instance=new WebAssembly.Instance(new WebAssembly.Module(bytes),{h:{svc:os.svc}});
    finalObjects.push([rows[name].slot,instance.exports[name]]);
  }
  for(const [slot,fn] of finalObjects){
    assert.equal(typeof fn,"function");
    os.kernelSlots.set(slot,fn);
  }
  const sealedReferences=[];
  for(const [i,[name,,expected]] of refs.entries()){
    const fn=os.kernelSlots.get(rows.CmpBuf.slot);
    hitMap().fill(0);
    const obj=Number(fn(buffers[i],0n,0n,0n,0n,0n,0n));
    assert(obj,"sealed CmpBuf failed for "+name);
    verifyController(called(),name);
    const view=new DataView(mem.buffer);
    const ptr=Number(view.getBigUint64(obj+16,true)), size=Number(view.getBigUint64(obj+40,true));
    const bytes=mem.slice(ptr,ptr+size);
    const mod=new WebAssembly.Module(bytes);
    const answer=run(new WebAssembly.Instance(mod,{h:{svc:os.svc}}).exports.f);
    assert.equal(answer,BigInt(expected),name);
    for (const proc of ["Lex","LexGetChar","PrsStmt","COCCompile","OptPass789A","AOTStoreCodeU8"]) assert(called().includes(proc),proc+" missing on "+name);
    sealedReferences.push({name,expected,bytes:size,sha256:await digest(bytes),invoked:called()});
    log("PASS sealed CmpBuf",name,expected,size);
  }
  const lexicalResults=[];
  for (const [i,[name,,expected]] of lexicalCases.entries()){
    const fn=os.kernelSlots.get(rows.CmpBuf.slot);
    hitMap().fill(0);
    const obj=Number(fn(lexicalBuffers[i],0n,0n,0n,0n,0n,0n));
    assert(obj,"sealed CmpBuf failed for "+name);
    const view=new DataView(mem.buffer);
    const ptr=Number(view.getBigUint64(obj+16,true)), size=Number(view.getBigUint64(obj+40,true));
    const bytes=mem.slice(ptr,ptr+size);
    const mod=new WebAssembly.Module(bytes);
    const answer=run(new WebAssembly.Instance(mod,{h:{svc:os.svc}}).exports.f);
    assert.equal(answer,BigInt(expected),name);
    const invoked=called();
    for(const proc of ["Lex","LexGetChar","PrsStmt","COCCompile"])
      assert(invoked.includes(proc),proc+" missing on "+name);
    lexicalResults.push({name,answer:String(answer),sha256:await digest(bytes),invoked});
  }
  log("PASS sealed lexer signed macros, shadowing, literals and isolated scopes",lexicalResults.length);
  audit.backend=await backendChecks(probeBuffer);
  const services=counterDelta(before);
  assert.equal(services.beginProgram+services.finishProgram+services.aotBuild+services.compactLex,0);
  expectTrap(()=>cmd('#include "::/Demo/Graphics/SpriteRaw";'));
  log("PASS sealed instance refused to reenter the prompt compiler");
  audit.sealed={identical:finalObjects.length,services,references:sealedReferences,lexicalResults};
  log("PASS sealed compiler reproduced",finalObjects.length,"objects");
  audit.complete=true;
  log("PASS full switch and third-generation reference programs");
}
await test();
return audit;
}
