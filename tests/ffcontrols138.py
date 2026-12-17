"""Native Firefox BiDi proof of the 640x480 prompt and fullscreen Escape fallbacks.

Run from the package root with URL pointing to the running launcher.
"""
from pathlib import Path
from statistics import median

# Share ff138's disposable profile, WebDriver BiDi connection and ISO font.
# Expose that same connection for trusted pointer and bracket input.
prefix = Path(__file__).with_name("ff138.py").read_text().split("\nwith tempfile.TemporaryDirectory() as folder,",1)[0]
assert prefix.count("yield session")==1 and "with tempfile.TemporaryDirectory() as folder," not in prefix
# Firefox's initial headless tab can lack focus even after activation.
# A fresh BiDi window receives focus without disabling fullscreen safeguards.
prefix=prefix.replace('ctx = call("browsingContext.getTree")["contexts"][0]["context"]','ctx = call("browsingContext.create",type="window")["context"]')
exec(prefix.replace("yield session","session.bidi=call; session.ctx=ctx; yield session"))

canvas = 'document.querySelector("iframe").contentDocument.querySelector("canvas")'
def screen(f):
    data=f.evaluate(canvas+'.toDataURL()')
    image=Image.open(io.BytesIO(base64.b64decode(data.split(",")[1])))
    assert image.size==(640,480),image.size
    return read_screen(image)

def click(f,id):
    x,y=json.loads(f.evaluate("""(() => {
        const el=document.getElementById(%s);
        const r=el.getBoundingClientRect();
        const x=Math.floor(r.x+r.width/2),y=Math.floor(r.y+r.height/2);
        if(!el.contains(document.elementFromPoint(x,y)))throw Error('Obscured '+el.id);
        return JSON.stringify([x,y]);
    })()""" % json.dumps(id)))
    f.bidi("input.performActions",context=f.ctx,actions=[dict(type="pointer",id="mouse",
        parameters=dict(pointerType="mouse"),actions=[
            dict(type="pointerMove",origin="viewport",x=x,y=y,duration=50),
            dict(type="pointerDown",button=0),dict(type="pointerUp",button=0)])])

def bracket(f):
    keys=["\ue009","["]
    actions=[dict(type="keyDown",value=k) for k in keys]+[dict(type="keyUp",value=k) for k in reversed(keys)]
    f.bidi("input.performActions",context=f.ctx,actions=[dict(type="key",id="kbd",actions=actions)])

def blink(f):
    # The terminal occupies the left half. The right pane blinks independently.
    frames=json.loads(f.evaluate("""(async()=>{
        const ctx=%s.getContext('2d'), t=performance.now(), frames=[];
        do {
            const pix=ctx.getImageData(0,0,640,480).data, hits=[];
            for(let y=8;y<480;y+=8)for(let x=8;x<320;x+=8){
                const i=(y*640+x)*4;
                if(pix[i]===255&&pix[i+1]===255&&pix[i+2]===85)hits.push([x,y]);
            }
            frames.push([Math.round(performance.now()-t),hits]);
            await new Promise(r=>setTimeout(r,36));
        }while(performance.now()-t<2100);
        return JSON.stringify(frames);
    })()""" % canvas))
    counts={}
    for _,hits in frames:
        for x,y in hits: counts[x,y]=counts.get((x,y),0)+1
    cells=[list(pos) for pos,n in counts.items() if .24<n/len(frames)<.76]
    assert len(cells)==1,(len(frames),counts)
    pos=cells[0]
    transitions=[b[0] for a,b in zip(frames,frames[1:]) if (pos in a[1])!=(pos in b[1])]
    assert 8<=len(transitions)<=11,(pos,transitions)
    half=median([b-a for a,b in zip(transitions,transitions[1:])])
    assert 150<=half<=250,(pos,transitions)
    print("PASS 640x480 yellow cursor",pos,len(transitions),"transitions over 2.1s, median half period",half,"ms",flush=True)
    return pos

def verify(f):
    ev=f.evaluate
    f.bidi("browsingContext.activate",context=f.ctx)
    until(lambda:ev("document.hasFocus()"))
    until(lambda:ev("!document.querySelector('#launch').disabled"))
    click(f,'launch')
    until(lambda:ev("document.title==='TempleOS · Live CD'"))
    until(lambda:'T:/Home>' in screen(f))
    a=blink(f)
    f.send("24")
    b=blink(f)
    assert b==[a[0]+16,a[1]],(a,b)
    f.send(";\n")
    until(lambda:"=24" in screen(f))
    ev("""window.trustedClicks=[];
        document.addEventListener("click",e=>{
            if(e.isTrusted)trustedClicks.push(e.target.closest('button')?.id);
        },true);
        window.fullscreenHistory=[];
        document.addEventListener('fullscreenchange',()=>fullscreenHistory.push(!!document.fullscreenElement))""")
    click(f,'expand')
    mode=until(lambda:ev("document.fullscreenElement && document.querySelector('#session').dataset.escape"),4)
    assert mode=="fallback",mode
    assert ev("trustedClicks[0]==='expand' && !document.querySelector('#escape').hidden")
    print("PASS fullscreen via trusted click with Firefox native fallback",flush=True)
    for name,action,n in [("Ctrl+[",bracket,13),("Esc button",lambda f:click(f,"escape"),17)]:
        f.send("GetKey;\n")
        time.sleep(.25)
        before=screen(f).count("=27")
        action(f)
        time.sleep(.28)
        result=screen(f)
        assert result.count("=27")==before+1,(name,result[:1000])
        assert ev("!!document.fullscreenElement"),name
        f.send(f"{n}*7;\n")
        until(lambda:f"={n*7}" in screen(f))
        assert ev("!!document.fullscreenElement"),name
        print("PASS",name,"delivered 27, stayed fullscreen, prompt returned",n*7,flush=True)
    assert ev("trustedClicks.join(',')==='expand,escape' && fullscreenHistory.join(',')==='true'")
    click(f,"expand")
    until(lambda:ev("!document.fullscreenElement && !document.querySelector('#session').dataset.escape"),4)
    until(lambda:ev("fullscreenHistory.join(',')==='true,false'"))
    print("PASS left fullscreen and cleared Escape fallback",flush=True)

if __name__=="__main__":
    with firefox(os.getenv("URL","http://127.0.0.1:8101/")) as f:
        verify(f)
