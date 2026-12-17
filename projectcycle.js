// Rebuild an entire mounted project in a disposable instance. After
// disconnecting the original compiler, do not issue any prompt commands.
export async function projectCycle(read, log, hash, negativeTarget=null) {
  const assert=(ok,msg)=>{if(!ok)throw Error(msg)};
  const hex=async b=>Array.from(new Uint8Array(await hash(b)),v=>v.toString(16).padStart(2,'0')).join('');
  const [kernel,drive,defs,order]=await Promise.all(
    ['temple.wasm','volume.dat','aot-results.json','compilerfresh.inc'].map(read));
  const records=JSON.parse(new TextDecoder().decode(defs));
  const inputs=[...new TextDecoder('latin1').decode(order).matchAll(/^\{(\d+),/gm)].map(m=>records[+m[1]]);
  const call=(fn,...args)=>fn(...args,...Array(7-args.length).fill(0n));
  let answer, active, depth=0;
  function resume(){
    depth++;
    try{return answer=call(active)}finally{depth--}
  }
  function execute(ptr,size){
    const caller=active;
    try{active=new WebAssembly.Instance(new WebAssembly.Module(mem.slice(ptr,ptr+size)),{h:{svc:os.svc}}).exports.f;return resume()}
    finally{if(depth)active=caller}
  }
  function load(bytes){
    const module=new WebAssembly.Module(bytes);
    const imports=WebAssembly.Module.imports(module);
    assert(imports.length===1 && imports[0].module==='h' && imports[0].name==='svc','unexpected import');
    return new WebAssembly.Instance(module,{h:{svc:os.svc}}).exports;
  }
  const browser={sin:Math.sin,cos:Math.cos,clock:()=>1000,date:()=>719527n<<32n,execute,resume};
  const os=new WebAssembly.Instance(new WebAssembly.Module(kernel),{browser,math:Math}).exports;
  const mem=new Uint8Array(os.memory.buffer);
  mem.set(drive,os.mount());
  os.resize(1280,776);
  os.key(110);os.key(110);
  function cmd(src,expected){
    answer=undefined;
    for(const c of src)os.key(c.charCodeAt(0));
    os.key(13);
    if(expected!==undefined)assert(answer===BigInt(expected),src+" returned "+answer);
    return answer;
  }
  cmd("AutoComplete(OFF);");
  cmd('Cd("::/Compiler");',1);
  cmd('Cmp("Compiler.PRJ",NULL,"Seed.WASM");',0);
  const at=Number(cmd('I64 bytes;U8 *image=FileRead("Seed.WASM",&bytes);image;'));
  const size=Number(cmd("bytes;"));
  assert(at&&size>8,"empty compiler");
  const seed=mem.slice(at,at+size);
  cmd('Free(image);');
  const suite=[
    ['Seven','I64 Seven(I64 x){return x*7;}Seven(6);',42,'1d252dda63f1f4dc0d8eb564dc64cb9679ae587569082f7a2797097665984f47'],
    ['Prove','I64 Prove(I64 n){if(n<2)return 1;return n*Prove(n-1);}Prove(6);',720,'4a85c805aca950b8f8dff63abdd21913c93ea28573fa52f110464a7466364404']
  ];
  const allocate=src=>{
    const bytes=new TextEncoder().encode(src+"\0");
    const ptr=cmd('CAlloc('+bytes.length+');');
    assert(ptr>0n,'input allocation failed');
    mem.set(bytes,Number(ptr));
    return ptr;
  };
  const project=allocate('#include "Compiler.PRJ"\n');
  const examples=suite.map(([,src])=>allocate(src));
  const errors=cmd("CAlloc(16);");
  const table=os.kernelSlots;
  const slots=inputs.map((x,i)=>({...x,slot:os.kernelProjectSlot(i)}));
  const original=slots.map(x=>table.get(x.slot));
  assert(new Set(slots.map(x=>x.slot)).size===269 && original.every(x=>typeof x==='function'),'slot inventory');
  const hits=new Uint8Array(mem.buffer,os.aotReturnMap(),os.aotReturnCount());
  const counters=()=>Array.from({length:5},(_,i)=>os.compilerCounter(i)>>>0);
  // LexWarn prints its own source position in raw mode. Otherwise it
  // queues AdamErr, which would re-enter the disconnected prompt.
  cmd("Raw(ON);");
  const compilerSlot=slots.find(x=>x.name==="CmpBuf");
  const view=new DataView(mem.buffer),word=p=>view.getBigUint64(Number(p),true);
  const report={moduleSha256:await hex(kernel),originalSlots:slots.length,generations:[],complete:false};
  const layout=Object.keys(load(seed)).sort().join(" ");
  const check=api=>{
    assert(slots.every(({slot,name},i)=>table.get(slot)!==original[i] && table.get(slot)===(api[name]||null)),'original compiler reachable');
  };
  function install(bytes){
    const api=load(bytes);
    assert(Object.keys(api).sort().join(" ")===layout,"export set changed");
    assert(slots.filter(x=>!api[x.name]).map(x=>x.name).sort().join(" ")==="CmpFixUpAOTAsm CmpFixUpJITAsm","missing compiler procedure");
    for(const x of slots)table.set(x.slot,null);
    assert(slots.every(x=>table.get(x.slot)===null),'slot clearing failed');
    for(const x of slots)if(api[x.name])table.set(x.slot,api[x.name]);
    check(api);
    assert(call(api.f)===0n,'compiler initialization failed');
    return api;
  }
  function compile(api,ptr,label){
    check(api);
    hits.fill(0);
    // Dispatch through the freshly installed CmpBuf slot. This applies
    // the normal outer project budget to all nested calls as well.
    assert(table.get(compilerSlot.slot)===api.CmpBuf,'unexpected CmpBuf slot');
    const result=call(os.svc,4096n+BigInt(compilerSlot.id),ptr,0n,errors,errors+8n);
    assert(hits[compilerSlot.id],'CmpBuf did not return');
    assert(result>0n && !word(errors),label+' errors '+word(errors));
    check(api);
    const data=word(result+16n),size=word(result+40n);
    const bytes=mem.slice(Number(data),Number(data+size));
    assert(WebAssembly.validate(bytes),label+' malformed output');
    return {bytes,object:result,callbacks:slots.filter(x=>hits[x.id]).map(x=>x.name),warnings:Number(word(errors+8n))};
  }
  // Run the rebuilt, standalone compiler through its own CmpBuf export.
  // No prompt calls after sealing. Reuse one input block and release each
  // CAOT as soon as its output has been copied into the verification host.
  const scratch=cmd('CAlloc(8192);');
  assert(scratch>0n,'no backend input block');
  function backend(api){
    const queDel=records.find(x=>x.file==='Kernel/KDataTypes.HC'&&x.name==='QueDel');
    assert(queDel&&queDel.linked,'missing QueDel');
    const free=ptr=>call(os.svc,177n,ptr); // program.h DEALLOC
    let programs=0,outcomes=0;
    const callbacks=new Set();
    function build(src){
      const input=new TextEncoder().encode(src+'\0');
      assert(input.length<=8192,'backend input too long');
      mem.set(input,Number(scratch));
      const out=compile(api,scratch,'probe '+programs);
      out.callbacks.forEach(x=>callbacks.add(x));
      free(word(out.object+16n));
      call(os.svc,4096n+BigInt(queDel.id),out.object+72n);
      free(out.object);
      programs++;
      return load(out.bytes).Probe;
    }
    const bits=x=>new BigInt64Array(new Float64Array([x]).buffer)[0];
    const test=(fn,expected,...args)=>{
      const actual=call(fn,...args);
      assert(actual===expected,'probe '+programs+' '+args+' gave '+actual+' expected '+expected);
      outcomes++;
    };
    const integers=[-(1n<<63n),-129n,-1n,0n,1n,127n,128n,(1n<<63n)-1n];
    const reals=[NaN,-Infinity,-1,-0,0,Number.MIN_VALUE,1,Infinity];
    for(const type of ['I64','U64','F64']){
      const raw=type==='F64'?bits:x=>x;
      const value=type==='U64'?x=>BigInt.asUintN(64,x):x=>x;
      const values=type==='F64'?reals:integers;
      for(const [op,compare] of [['<',(a,b)=>a<b],['>=',(a,b)=>a>=b],['!=',(a,b)=>a!==b]]){
        const fn=build('I64 Probe('+type+' a,'+type+' b){if(a'+op+'b)return 17;return 4;}');
        for(const a of values)for(const b of values)
          test(fn,compare(value(a),value(b))?17n:4n,raw(a),raw(b));
      }
    }
    const loop=build('I64 Probe(I64 n){I64 x=0;do x++;while(--n);return x;}');
    for(let i=1n;i<=64n;i++)test(loop,i,i);
    let dense='I64 Probe(I64 x){if(x){do x--;while(x>132);switch(x){';
    for(let i=0;i<132;i++)dense+='case '+i+':return '+(700+i)+';';
    dense+='default:break;}do x--;while(x>130);return x;}return 99;}';
    const wide=build(dense);
    for(let i=0n;i<139n;i++)test(wide,i===0n?99n:i>132n?130n:699n+i,i);
    check(api);
    log('PASS standalone compiler backend',programs,'programs',outcomes,'outcomes');
    return {programs,outcomes,callbacks:[...callbacks].sort()};
  }
  const before=counters();
  assert(os.sealCompiler()===1,'seal failed');
  let bytes=seed;
  for(let generation=0;generation<=2;generation++){
    const api=install(bytes);
    const row={bytes:bytes.length,sha256:await hex(bytes),exports:Object.keys(api).length,references:[]};
    report.generations.push(row);
    log('Mounted compiler generation',generation+1,row.exports,'exports',row.bytes,'bytes');
    for(const [i,[name,,expected,target]] of suite.entries()){
      const out=compile(api,examples[i],name);
      const sha256=await hex(out.bytes);
      const value=Number(call(load(out.bytes).f));
      assert(value===expected&&sha256===target,name+' result or hash differed '+value+' '+sha256);
      row.references.push({name,value,sha256,callbacks:out.callbacks});
      log('PASS saved',name,value,sha256);
    }
    if(negativeTarget!==null){
      // A trap can leave the packed queue active. Discard this instance
      // after the control and never continue compilation on it.
      assert(negativeTarget==="Seven" || negativeTarget==="Compiler.PRJ","unknown negative control");
      const missing=slots.find(x=>x.name==="COCCompile");
      assert(missing && table.get(missing.slot)===api.COCCompile,"missing saved selector");
      assert(row.references.every(r=>r.callbacks.includes(missing.name)),"selector never reached");
      table.set(missing.slot,null);
      const disconnected=()=>assert(slots.every(({slot,name},i)=>
        table.get(slot)!==original[i] &&
        table.get(slot)===(name===missing.name ? null : api[name]||null)),"unexpected slot change");
      disconnected();
      hits.fill(0);
      const ptr=negativeTarget==="Seven" ? examples[0] : project;
      let failure;
      try { call(os.svc,4096n+BigInt(compilerSlot.id),ptr,0n,errors,errors+8n); }
      catch(e) { failure=e; }
      assert(failure instanceof WebAssembly.RuntimeError && /null/i.test(failure.message),
             "expected null callback trap, got "+String(failure));
      disconnected();
      assert(!hits[missing.id],"removed selector returned");
      report.counters=counters().map((x,i)=>x-before[i]);
      assert(report.counters.slice(0,4).every(x=>x===0),"bootstrap fallback "+report.counters);
      report.negative={target:negativeTarget,removed:missing.name,trap:failure.message};
      log("PASS disconnected",missing.name,"trapped",negativeTarget,failure.message);
      return report;
    }
    if(generation===2)row.backend=backend(api);
    if(generation<2){
      const result=compile(api,project,'Compiler.PRJ');
      if(generation===1){
        assert(result.bytes.length===bytes.length && bytes.every((b,i)=>result.bytes[i]===b),"standalone compiler changed on repeat rebuild");
        report.repeatIdentical=true;
        log("PASS generations 2 and 3 byte-identical",bytes.length,"bytes");
      }
      bytes=result.bytes;
      row.rebuild={callbacks:result.callbacks,warnings:result.warnings};
      log('Whole project rebuilt with',result.warnings,'warnings and zero errors');
    }
  }
  report.counters=counters().map((x,i)=>x-before[i]);
  assert(report.counters.slice(0,4).every(x=>x===0),'bootstrap activity '+report.counters);
  report.complete=true;
  log('PASS mounted Compiler.PRJ rebuilt itself and ran both references with original slots disconnected');
  return report;
}
