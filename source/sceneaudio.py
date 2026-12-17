"""R07b and M01b. Load a HolyC rendering and audio test from the guest filesystem.
The page is unmodified. A parallel AudioWorklet measures PCM samples after gain.
"""
import argparse,hashlib,json,os,subprocess,time
from pathlib import Path
import heldinput as drivers

drivers.PRELOAD=r"""
(()=>{
 const o=window.scene={frames:[],errors:[],notes:[],rate:0,events:[]};
 const t=()=>performance.now();
 let os;
 const load=WebAssembly.instantiateStreaming;
 WebAssembly.instantiateStreaming=async(...args)=>{
   const result=await load(...args);os=result.instance.exports;return result;
 };
 o.state=()=>[os.inputWaiting(),os.workerDelay(),os.soundHz()];
 addEventListener('error',e=>o.errors.push(e.message));
 addEventListener('keydown',e=>o.events.push([e.code,t()]),true);
 const connect=AudioNode.prototype.connect;
 AudioNode.prototype.connect=function(...args){
   if(this instanceof GainNode && args[0]===this.context.destination){
     AudioNode.prototype.connect=connect;
     const gain=this, ctx=this.context;
     const source=`
     class Recorder extends AudioWorkletProcessor {
       process(input) {
         const data=input[0][0];
         if(data){
           const rising=[];
           let power=0;
           for(let i=0;i<data.length;i++){
             power+=data[i]*data[i];
             if(data[i]>0 && this.previous<=0)rising.push(currentFrame+i);
             this.previous=data[i];
           }
           this.port.postMessage([currentFrame,Math.sqrt(power/data.length),...rising]);
         }
         return true;
       }
     }
     registerProcessor('recorder',Recorder);`;
     const url=URL.createObjectURL(new Blob([source],{type:'application/javascript'}));
     ctx.audioWorklet.addModule(url).then(()=>{
       const tap=new AudioWorkletNode(ctx,'recorder');
       o.rate=ctx.sampleRate;
       tap.port.onmessage=e=>o.notes.push(e.data);
       gain.connect(tap);tap.connect(ctx.destination);
       URL.revokeObjectURL(url);
     }).catch(e=>o.errors.push(String(e)));
   }
   return connect.apply(this,args);
 };
 const show=CanvasRenderingContext2D.prototype.putImageData;
 CanvasRenderingContext2D.prototype.putImageData=function(image,...args){
   const value=show.call(this,image,...args);
   if(!o.capture||image.width!==1280)return value;
   const pixels=new Uint32Array(image.data.buffer);
   function edge(y,color){
     let x=320;while(x<960 && pixels[y*1280+x]!==color)x++;
     return x;
   }
   let h=2166136261;
   for(let y=188;y<510;y+=6)for(let x=340;x<938;x+=6)
     h=Math.imul(h^pixels[y*1280+x],16777619);
   const row=[t(),h>>>0,edge(548,0xff00aa00),edge(595,0xff0000aa),0];
   o.frames.push(row);
   requestAnimationFrame(()=>requestAnimationFrame(()=>{row[4]=t()}));
   return value;
 };
})();
"""

def run(browser,driver,out):
    version,nav,ev,send,down,up,snap,*_=driver
    print(browser,version,flush=True)
    def check(expr,timeout=20):
        end=time.monotonic()+timeout
        while time.monotonic()<end:
            if ev(expr):return
            time.sleep(.025)
        raise AssertionError((expr,ev('scene.errors')))
    def tap(k):
        down(k)
        up(k)
    nav()
    check('!document.querySelector("output")',60)
    send('nnClear;\n')
    src=' '.join(Path("sceneaudio.HC").read_text().split())
    for i in range(0,len(src),230):
        arg=json.dumps(src[i:i+230])
        send(('U8 *src=StrNew('+arg+'),*old;' if not i else 'old=src;src=MStrPrint("%s%s",old,'+arg+');Free(old);')+'\n')
    send('FileWrite("SceneAudio.HC",src);Free(src);\n')
    # Wake the audio context and allow the observer to attach.
    send("Snd(60);\n")
    check("scene.notes.length>12")
    send("Snd;\n")
    # Wait for the audio worklet to finish delivering the warm-up note.
    check("scene.notes.length>48 && scene.notes.slice(-40).every(n => n[1]<=.004)")
    send('Clear;\n#include "SceneAudio";\n')
    print(browser,"launched",ev("scene.state()"),flush=True)
    check("scene.state()[0]===1 && scene.state()[1]>=0")
    ev("(()=>{scene.notes=[];scene.events=[];scene.capture=true;return true})()")
    check("scene.frames.length>10")
    drivers.KEYS['t']='t'
    def note():
        tap('t')
        check('scene.state()[2]===440')
    # WebDriver key release and evaluation can take hundreds of ms under load.
    # Schedule cancellation relative to the browser's recorded keydown.
    tap('t')
    elapsed=ev('performance.now()-scene.events[0][1]')/1000
    time.sleep(max(0,.27-elapsed))
    tap('c')
    check('scene.state()[2]===0')
    time.sleep(.37)
    note()
    images=[]
    for i in range(16):
        right=i%2==0
        tap("ArrowRight" if right else "ArrowLeft")
        check(f"scene.frames.at(-1)[3]==={592 if right else 560}",3)
        if i%3==0:
            image=snap().convert('RGB')
            frames=image.crop((340,188,938,510))
            images.append(hashlib.sha256(frames.tobytes()).hexdigest())
            image.save(out/(browser+f"-scene-{i}.png"))
        time.sleep(.22)
    ev("scene.capture=false")
    state=ev("scene.state()")
    tap("Escape")
    check("scene.state()[0]===0")
    final=ev("scene.state()")
    data=ev("({frames:scene.frames,notes:scene.notes,rate:scene.rate,keys:scene.events,errors:scene.errors})")
    data.update(browser=browser,version=version,images=images,state=state,final=final,module=hashlib.sha256(Path("temple.wasm").read_bytes()).hexdigest())
    (out/(browser+"-scene.json")).write_text(json.dumps(data))
    print(browser,len(data['frames']),len(data['notes']),data['rate'],final,flush=True)
    assert final==[0,-1,0] and not data['errors']
    send("Clear;\n1+2;\n")
    time.sleep(.1)
    assert "ans=0x00000003=3" in drivers.read_screen(snap())
    analyze(data)

def analyze(data):
    rate=data["rate"]
    notes=data["notes"]
    frames=data['frames']
    loud=[row for row in notes if row[1]>.004]
    groups=[]
    for row in loud:
        if not groups or row[0]-groups[-1][-1][0]>.04*rate:groups.append([])
        groups[-1].append(row)
    print("loud segments",[(g[-1][0]-g[0][0])/rate for g in groups],flush=True)
    assert len(groups)==2
    duration=lambda g:(g[-1][0]+128-g[0][0])/rate
    (key,t_start),(cancel,t_end)=data['keys'][:2]
    assert (key,cancel)==('KeyT','KeyC')
    assert abs(duration(groups[0])-(t_end-t_start)/1000)<.09
    assert .12<duration(groups[0])<.55
    assert 1.08<duration(groups[1])<1.4
    def pitch(g,lo,hi):
        crossings=[x for row in g for x in row[2:] if lo<(x-g[0][0])/rate<hi]
        return rate*(len(crossings)-1)/(crossings[-1]-crossings[0])
    hz=[pitch(groups[0],.04,.2),pitch(groups[1],.08,.48),pitch(groups[1],.74,1.1)]
    print("PCM pitch",hz,flush=True)
    assert all(abs(a-b)<1 for a,b in zip(hz,[440,440,493.883]))
    second=[x for row in groups[1] for x in row[2:]]
    switch=next(a for a,b in zip(second,second[1:]) if a-second[0]>.45*rate and rate/(b-a)>470)
    lengths=[(switch-second[0])/rate,(second[-1]-switch)/rate]
    assert all(.5<d<.74 for d in lengths),lengths
    for start,end in [(groups[0][-1][0],groups[1][0][0]),(groups[1][-1][0],notes[-1][0])]:
        quiet=[r[1] for r in notes if start+.07*rate<r[0]<end-.05*rate]
        assert len(quiet)*128>.1*rate and max(quiet)<.0001
    latencies=[]
    for key,t in data['keys']:
        if not key.startswith('Arrow'):continue
        x=592 if key=='ArrowRight' else 560
        edge=next(f for f in frames if f[0]>=t and f[3]==x and f[4])
        latencies.append(edge[4]-t)
    assert len(latencies)==16 and max(latencies)<500,latencies
    assert len(set(data['images']))==len(data['images'])
    for start in range(0,int(frames[-1][0]-frames[0][0]-999),1000):
        shown=[f for f in frames if f[4] and start<=f[0]-frames[0][0]<start+1000]
        assert len(set(f[1] for f in shown))>=5 and len(set(f[2] for f in shown))>=5
    print("PASS",data["browser"],"note durations",lengths,"worst input ms",max(latencies),flush=True)

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('browsers',nargs='*',default=['chromium','firefox'])
    parser.add_argument('--out',type=Path,default=Path("scene-evidence"))
    options=parser.parse_args()
    options.out.mkdir(exist_ok=True,parents=True)
    server=subprocess.Popen(["./start"],env=dict(os.environ,NO_OPEN="1",PORT="0"),stdout=subprocess.PIPE,text=True,stderr=subprocess.DEVNULL)
    try:
        url=server.stdout.readline().strip()
        assert url.startswith("http://127.0.0.1:"),url
        for name in options.browsers:
            with getattr(drivers,name)(url) as driver:run(name,driver,options.out)
    finally:
        server.terminate()
        server.wait()
if __name__=="__main__":main()
