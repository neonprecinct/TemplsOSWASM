// Link compiler-emitted WebAssembly directly into the main WebAssembly image.
// The input module is produced by Zig. Only the module header and sections are
// parsed. The emitter supplies exact call relocation sites in each new body.
"use strict";
const fs=require("node:fs"), assert=require("node:assert/strict");
const digest=b=>require("node:crypto").createHash("sha256").update(b).digest("hex");
const file=process.argv[2], bytes=fs.readFileSync(file), defs=JSON.parse(fs.readFileSync(0,"utf8"));
const cat=(...blocks)=>Buffer.concat(blocks.map(b=>Buffer.isBuffer(b)?b:Buffer.from(b)));
function num(n,signed=false){
  const b=[];
  do {const d=n&127;n>>>=7;b.push(d|(n||signed&&d&64?128:0));} while(b.at(-1)&128);
  return Buffer.from(b);
}
function vector(body){return cat(num(body.length),body);}
class Reader {
  constructor(b){this.b=b; this.p=0;}
  byte(){assert(this.p<this.b.length);return this.b[this.p++];}
  number(){let x=0;for(let i=0;i<35;i+=7){const b=this.byte();x+=(b&127)*2**i;if(!(b&128))return x;}throw new Error("Invalid Wasm length");}
  read(n){const pos=this.p;this.p+=n;assert(this.p<=this.b.length);return this.b.subarray(pos,this.p);}
  tail(){return this.b.subarray(this.p);}
}
const input=new Reader(bytes);
const header=input.read(8);
const sections=[];
while(input.tail().length)sections.push({id:input.byte(),body:input.read(input.number())});
const section=id=>sections.find(s=>s.id===id);
function extend(id,count,parts){
 const r=new Reader(section(id).body);
 const n=r.number();
 section(id).body=cat(num(n+count),r.tail(),Buffer.concat(parts));
}
const kernel=new WebAssembly.Module(bytes);
const browser={clock:()=>0,date:()=>0n,sin:Math.sin,cos:Math.cos,
 execute(){throw new Error("AOT must not execute a definition");},resume(){throw new Error("Unexpected continuation");}};
const os=new WebAssembly.Instance(kernel,{browser,math:Math}).exports;
const info=os.aotInfo;
const mem=Buffer.from(os.memory.buffer);
const imports=WebAssembly.Module.imports(kernel);
assert(imports.every(i=>i.kind==="function"));
const exportsReader=new Reader(section(7).body);
const remaining=[];
let svc;
for(let i=exportsReader.number();i--;){
 const start=exportsReader.p;
 const key=exportsReader.read(exportsReader.number()).toString();
 const kind=exportsReader.byte(),index=exportsReader.number();
 if(key==="svc")svc=index;
 if(key!=="aotInfo"&&key!=="aotBuild")
   remaining.push(exportsReader.b.subarray(start,exportsReader.p));
}
remaining.push(cat(vector(Buffer.from("kernelSlots")),[1,0]));
section(7).body=cat(num(remaining.length),Buffer.concat(remaining));
const fns=new Reader(section(3).body);
const types=Array.from({length:fns.number()},()=>fns.number());
const signature=types[svc-imports.length];
const table=new Reader(section(4).body);
assert.deepEqual([table.number(),table.byte(),table.byte()],[1,112,1]);
const firstSlot=table.number();assert.equal(table.number(),firstSlot);
const firstIndex=imports.length+types.length;
const data=Buffer.alloc(info(9));
// Keep exact linked Wasm body lengths and the file length for HashEntrySize.
const lengths=info(19);
assert(lengths+(defs.length+1)*4<=info(10));
let top=info(10),nativeCount=0;
const compiled=[],indexList=[],bodies=[],locations=new Map();
assert.equal(info(13),defs.length);assert(defs.length*4<=top);
const list=(index,len)=>Array.from(new Uint32Array(mem.buffer,info(index),info(len)));
// A literal submitted to PopUp is compiled by a new HolyC activation.
// Resolve its leading function even though the caller itself only imports
// the job service. Expressions assembled at runtime still require testing.
const names=new Map();
for(const d of defs)if(d.core)names.set(d.name,d.id);
function jobDependencies(body) {
 const targets=new Set();
 for(const match of body.matchAll(/\bPopUp(?:Print)?\s*\(\s*"\s*([A-Za-z_]\w*)\s*[;(]/g)){
   const name=match[1];
   if(!names.has(name)||name.length>47)continue;
   mem.write(name+"\0",info(0),"latin1");
   if(!info(14))targets.add(names.get(name));
 }
 return [...targets];
}
// Discover suspension from compiler-recorded calls before assigning final
// Wasm indices. Mark the transitive callers, including mutual recursion.
// A procedure address is not a safe synchronous callback if it can block.
const pending=new Set(), edges=new Map(), visitors=new Map();
assert(defs.length * 4 <= info(17) && info(17)+defs.length <= info(22) &&
       info(22)+defs.length <= info(18));
for (const d of defs){
 if(!d.body||d.body.length>=65530)continue;
 mem.write(d.body+"\0",info(0),"latin1");
 if(os.aotBuild(d.id,info(10))<=0)continue;
 if(info(16))pending.add(d.id);
 if(info(21))visitors.set(d.id,info(21));
 // Deferred task addresses retain a link dependency but never transfer
 // a worker's Sleep/GetKey suspension to the code launching that task.
 edges.set(d.id,list(11,12).filter(i=>!(i & 0x80000000)));
}
for(;;){
 const old=pending.size;
 for(const [id,deps] of edges) if(deps.some(k=>pending.has(k)))pending.add(id);
 if(old===pending.size)break;
}
// Publish the conditional visitor checkpoints to the *compiler* before
// lowering callers. The final output data still requires successful
// validation of each callee. Discovery saw the direct address dependency,
// so its unconditional sleeps propagate through the usual caller graph.
for(const [id,arg] of visitors) if(!pending.has(id))
 mem[info(8)+info(22)+id]=arg;
for(const i of pending){
 const name=defs[i].name;
 const key=(name.charCodeAt(0)*31 + (name.charCodeAt(1)||0))&2047;
 for (const idx of [info(17)+i,info(18)+key]) mem[info(8)+idx]=data[idx]=1;
}
for(const d of defs){
 const body=d.body;delete d.body;
 if(!body)continue;
 d.input_sha256=digest(Buffer.from(body,"latin1"));
 if(body.length>=65530){d.error="source length";continue;}
 mem.write(body+"\0",info(0),"latin1");
 const n=os.aotBuild(d.id,top);
 if(info(15))d.warnings=info(15);
 if(n===0){d.error="unsupported definition";continue;}
 if(n<0){
   d.offset=-n-1;
   d.before=body.slice(Math.max(0,d.offset-96),d.offset).trimEnd();
   d.error=body.slice(d.offset,d.offset+52).replace(/\s+/g," ").trim()||"end of source";
   continue;
 }
 if(!WebAssembly.validate(mem.subarray(info(1),info(1)+n))){
    d.error="unvalidated body";continue;
 }
 if(info(16)){
    assert(pending.has(d.id), "suspension missing from link metadata: "+d.file+" "+d.name);
    d.resumable=true;
 }
 if (info(21)) {
    d.visitorArgument=info(21);
    assert(d.visitorArgument<=16);
    data[info(22)+d.id]=d.visitorArgument;
 }
 const literals=info(7),len=info(3),start=info(2);
 const source=mem.subarray(start,start+len);
 const idx=firstIndex+compiled.length;
 const parts=[Buffer.from([1,info(20),126])]; // Mirror the emitter, including optional Carry storage
 let p=0;
 const calls=list(4,5);
 for(const at of calls){
    assert(at>p && source[at-1]===16 && source[at]<=1);
    parts.push(source.subarray(p,at),num(source[at]===0?svc:idx));
    p=at+1;
 }
 parts.push(source.subarray(p));
 const wasm=Buffer.concat(parts);
 bodies.push(vector(wasm));
 // The compiler supplies the original instruction positions, exactly
 // as for direct calls. Widening a preceding call moves a location.
 if (info(26)) {
   const sites=list(25,26).map(addr=>{
     const pos=addr-start;
     assert(pos>=0 && pos+6<=len && source[pos]===0x42);
     let shifted=3+pos;
     for(const at of calls) {
       if(at>=pos)break;
       shifted+=num(source[at]===0?svc:idx).length-1;
     }
     return shifted;
   });
   locations.set(compiled.length,sites);
 }
 mem.copy(data,top,info(6),info(6)+literals);top+=literals;
 const jobs=jobDependencies(body);
 if(jobs.length)d.literal_job_dependencies=jobs;
 d.dependencies=Array.from(new Set([...list(11,12).map(i=>i & 0x7fffffff),...jobs]));
 d.index=idx;d.bytes=wasm.length;d.body_sha256=digest(wasm);
 indexList.push(num(idx));compiled.push(d);
}
const linked=new Set(compiled.map(d=>d.id));
for(;;){
 const before=linked.size;
 for(const d of compiled)if(d.dependencies.some(k=>!linked.has(k)))linked.delete(d.id);
 if(linked.size===before)break;
}
for(const d of compiled){
 d.linked=linked.has(d.id);
 if(!d.linked)d.unresolved=d.dependencies.filter(k=>!linked.has(k)).map(k=>defs[k].name);
 else{
  data.writeUInt32LE(d.bytes, lengths + (d.id+1)*4);
  data.writeUInt32LE(firstSlot+d.index-firstIndex,d.id*4);nativeCount++;
 }
}
assert(top<=(1<<20),"AOT literals overlap fresh kernel literals");
const size=num(firstSlot+compiled.length);
section(4).body=cat([1,112,1],size,size);
extend(3,compiled.length,compiled.map(()=>num(signature)));
extend(9,1,[cat([0,65],num(firstSlot,true),[11],num(compiled.length),Buffer.concat(indexList))]);
if(section(12))section(12).body=num(new Reader(section(12).body).number()+2);
// $$ is the file offset of the emitted i64.const. The fixed five-byte
// immediate keeps lengths stable while relocating the final image. Do
// this before hashing and packing the linked instruction listings.
if(locations.size){
 const code=section(10);
 assert(sections.indexOf(code)<sections.indexOf(section(11)));
 let fileOffset=header.length;
 for(const part of sections){
   if(part===code)break;
   fileOffset+=1+num(part.body.length).length+part.body.length;
 }
 const original=new Reader(code.body);
 const count=original.number();
 const lead=num(count+compiled.length).length+original.tail().length;
 const total=lead+bodies.reduce((n,b)=>n+b.length,0);
 fileOffset+=1+num(total).length+lead;
 for(let i=0;i<bodies.length;i++){
   const body=bodies[i],d=compiled[i];
   if(locations.has(i)){
     const prefix=body.length-d.bytes;
     for(const relative of locations.get(i)){
       const op=prefix+relative;
       assert.deepEqual([...body.subarray(op,op+6)],[0x42,128,128,128,128,0]);
       let address=fileOffset+op;
       assert(address<0x80000000);
       for(let j=1;j<=4;j++,address>>>=7)body[op+j]=128|(address&127);
       body[op+5]=address;
     }
     d.body_sha256=digest(body.subarray(prefix));
   }
   fileOffset+=body.length;
 }
}
extend(10,compiled.length,bodies);
// Retain the linked instructions for Uf, U and Ui. The browser cannot
// read a function's code via WebAssembly.Instance. Keep the private
// directory separate from nativeData, whose literals are guest-readable.
const pack=require("./listpack.cjs");
const listing=Buffer.alloc(info(24));
let used=defs.length*4;
assert(defs.length<=4096);
for(const d of compiled)if(d.linked) {
  const row=new Reader(bodies[d.index-firstIndex]);
  assert.equal(row.number(),d.bytes);
  assert.equal(row.byte(),1);
  assert(row.byte()<128);
  assert.equal(row.byte(),126);
  assert(row.tail().length<=1<<20);
  const zipped=pack(row.tail());
  assert(used+4+zipped.length<=listing.length,"AOT listing too large");
  listing.writeUInt32LE(used,d.id*4);
  listing.writeUInt32LE(zipped.length,used);
  zipped.copy(listing,used+4);
  used+=4+zipped.length;
}
extend(11,2,[cat([0,65],num(info(23),true),[11],vector(listing.subarray(0,used))),
             cat([0,65],num(info(8),true),[11],vector(data.subarray(0,top)))]);
for (let i=sections.length-1;i>=0;--i) {
  if (sections[i].id!==0) continue;
  const reader=new Reader(sections[i].body);
  if (reader.read(reader.number()).toString().startsWith(".debug_")) sections.splice(i,1);
}
const assemble=()=>cat(header,...sections.map(x=>cat([x.id],vector(x.body))));
const fileBytes=assemble().length;
section(11).body.writeUInt32LE(fileBytes,section(11).body.length-top+lengths);
const final=assemble();
assert.equal(final.length,fileBytes);
const validated=new WebAssembly.Module(final);
new WebAssembly.Instance(validated,{browser,math:Math});
fs.writeFileSync(file,final);
fs.writeFileSync("aot-results.json",JSON.stringify(defs,null,1)+"\n");
console.log("ISO definitions:",defs.length,"AOT Wasm bodies:",compiled.length,"with closed dependencies:",nativeCount,"module bytes:",final.length);
