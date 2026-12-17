// Test-only preload. Capture times at DOM dispatch, guest return, upload
// and the following animation frames, and check displayed browser images
// independently from Python. Production input and scheduler are unchanged.
(()=>{
 const o=window.inputWatch={events:[],frames:[],calls:[],errors:[],running:false};
 const t=()=>performance.now();
 const log=(list,...args)=>list.push([Math.round(t()*10)/10,...args]);
 let raw,mem,view,slots={},game,seq=0;
 const f64=new Float64Array(1), i64=new BigInt64Array(f64.buffer);
 const read=name=>{
   const id=slots[name];
   if(id===undefined)throw Error('Missing HolyC global '+name);
   let bits=raw.inputGlobalValue(id);
   if(raw.inputGlobalBoxed(id))bits=view.getBigInt64(Number(bits),true);
   return bits;
 };
 const real=name=>{i64[0]=read(name);return +f64[0].toFixed(4)};
 const num=name=>Number(read(name));
 const storage=(name,off)=>view.getFloat64(Number(raw.inputGlobalValue(slots[name]))+off,true);
 function state(){
   if(!game||!raw.inputWaiting())return [];
   switch(game){
   case 'BreakTest':return [num("passes"),num("audit")];
   case 'Readers':return [];
   case 'PointerDrag':return [num("wheel_z")];
   case 'Halogen':return [num("car_x"),real("speed"),num("road_ptr"),num("crash")];
   case 'Varoom':return [storage("c",20),storage("c",28),storage("c",12),view.getInt32(Number(raw.inputGlobalValue(slots.c)),true),view.getInt32(Number(raw.inputGlobalValue(slots.c))+8,true)];
   case 'Talons':return [real("roll"),real("pitch"),real("heading")];
   case 'Pressure':return Array.from({length:8},(_,i)=>Number(view.getBigInt64(Number(raw.inputGlobalValue(slots.meters))+i*8,true)));
   }
 }
 const held=()=>[72,75,77,80].reduce((v,sc,i)=>v|raw.inputHeld(sc,0)<<i|raw.inputHeld(sc+128,1)<<(i+4),0);
 o.info=()=>[t(),raw.inputWaiting(),raw.inputOwner(),raw.inputFocus(),held(),raw.inputPending(),raw.soundHz(),state()];
 o.start=name=>{
   slots={};game=name;
   for(let i=0,p;p=raw.inputGlobalName(i);i++)
     slots[String.fromCharCode(...mem.slice(p,mem.indexOf(0,p)))]=i;
   o.pointer=[];o.sounds=[];o.events=[];o.frames=[];o.calls=[];o.running=true;
   return [Object.keys(slots),o.info()];
 };
 o.stop=()=>{o.running=false;game=null};
 o.peer=()=>raw.readerWaiting();
 for(const ev of ['pointermove','gotpointercapture','lostpointercapture','pointercancel'])addEventListener(ev,e=>{
   if(o.running)log(o.pointer,ev,e.clientX,e.clientY,+e.isTrusted,+!!e.target.hasPointerCapture?.(e.pointerId));
 },true);
 o.workerDelay=()=>raw.workerDelay();
 const set=AudioParam.prototype.setValueAtTime;
 AudioParam.prototype.setValueAtTime=function(hz,time){
   if(o.running)log(o.sounds,hz,time);
   return set.call(this,hz,time);
 };
 for(const ev of ['blur','focus','keydown','keyup'])addEventListener(ev,e=>{
   if(o.running)log(o.events,ev,e.code||'',+!!e.repeat,+e.isTrusted,e.timeStamp);
 },true);
 document.addEventListener("visibilitychange",e=>{if(o.running)log(o.events,document.hidden?"hidden":"visible","",+document.hasFocus(),+e.isTrusted,e.timeStamp)});
 addEventListener("error",e=>o.errors.push(e.message));
 const load=WebAssembly.instantiateStreaming;
 WebAssembly.instantiateStreaming=async(...a)=>{
   const {instance,module}=await load(...a);
   raw=instance.exports;
   mem=new Uint8Array(raw.memory.buffer);view=new DataView(mem.buffer);
   const exports={...raw};
   for(const name of ["keyEvent","releaseKeys","wakeTask","wakeWorkers","paint"]){
     exports[name]=(...args)=>{
       const begin=t();
       const r=raw[name](...args);
       if(o.running)log(o.calls,name,+begin.toFixed(2),name==="keyEvent"?args[1]:0,held(),raw.inputPending(),state(),raw.soundHz());
       return r;
     };
   }
   return {instance:{exports},module};
 };
 const upload=CanvasRenderingContext2D.prototype.putImageData;
 CanvasRenderingContext2D.prototype.putImageData=function(...a){
   const r=upload.apply(this,a);
   if(!o.running||this.canvas.width!==1280)return r;
   const [buffer]=a;
   const pixels=new Uint32Array(buffer.data.buffer);
   let h=2166136261;
   if(game==="Pressure"){
     // Read exact sprite edges. Subsampling every 8px would alias
     // a 5px move on consecutive timer ticks.
     const edge=(y,color)=>{
       let x=330;
       while(x<950&&pixels[1280*y+x]!==color)x++;
       return x;
     };
     h=edge(310,0xff00aa00)*1280+edge(410,0xff0000aa);
   }else for(let y=248;y<614;y+=8)for(let x=332;x<950;x+=8)h=Math.imul(h^pixels[y*1280+x],16777619);
   const frame=[t(),++seq,h>>>0,state(),0,0];
   o.frames.push(frame);
   requestAnimationFrame(()=>{frame[4]=t();requestAnimationFrame(()=>{frame[5]=t()})});
   return r;
 };
})();
