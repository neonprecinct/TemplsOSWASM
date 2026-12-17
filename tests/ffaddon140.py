"""Desktop Firefox check for the optional TempleOS fullscreen add-on.
Run from the unpacked launcher directory, with ADDON set to the add-on path.
URL must be the loopback launcher URL. SCREENSHOTS sets the output directory.
The temporary Firefox profile, Weston instance and rootful Xwayland are private.
Only BiDi installs the temporary extension. No existing displays are used.
"""
import os,sys,socket,tempfile,time,subprocess,ctypes as C,struct,base64,io,select
from pathlib import Path
from contextlib import ExitStack
from PIL import Image
if not __debug__:raise SystemExit("This test requires assertions")
url=os.getenv("URL","http://127.0.0.1:8101/")
from urllib.parse import urlsplit
import hashlib,re
assert urlsplit(url).hostname in ("127.0.0.1","localhost","::1")
addon=Path(os.environ.get("ADDON","../TempleOS-Fullscreen-140")).resolve(strict=True)
out=Path(os.getenv("SCREENSHOTS","desktop-firefox-addon")).resolve()
out.mkdir(parents=True,exist_ok=True)
sys.path.insert(0,'tests')
import heldinput as h
h.PRELOAD="""
window.expandClicks=[];
window.windowChanges=[];
for (const n of ["temple-window-changed","temple-window-error"])
 document.addEventListener(n,()=>windowChanges.push(n));
window.escapeProbe=[];
addEventListener("click",e=>{
 if (e.target.closest?.("#expand")) expandClicks.push(e.isTrusted);
},true);
for (let type of ['keydown','keyup']) addEventListener(type,e=>{
 if (e.code==='Escape') escapeProbe.push([type,e.repeat,e.isTrusted,Math.round(performance.now())]);
},true);
"""
def log(*a):print(*a,flush=True)
with tempfile.TemporaryDirectory() as temp,ExitStack() as scope:
 td=Path(temp)
 env={k:os.environ[k] for k in ('PATH','LANG','PYTHONPATH') if k in os.environ}
 env.update(XDG_RUNTIME_DIR=temp,HOME=temp,WAYLAND_DISPLAY='private140',GDK_BACKEND='x11',DBUS_SESSION_BUS_ADDRESS='unix:path='+temp+'/none',NO_AT_BRIDGE='1')
 def proc(name,*args):
  outlog=scope.enter_context((out/(name+'.log')).open('w'))
  p=subprocess.Popen([name,*args],env=env,stderr=outlog,stdout=outlog)
  def close():
   p.terminate()
   try:p.wait(4)
   except subprocess.TimeoutExpired:p.kill();p.wait()
  scope.callback(close)
  return p
 w=proc('weston','--backend=headless','--socket=private140','--width=1600','--height=1000','--no-config','--idle-time=0')
 for _ in range(100):
  if (td/'private140').is_socket():break
  time.sleep(.05)
 assert w.poll() is None and (td/'private140').is_socket()
 auth=td/'Xauth'
 field=lambda b:struct.pack('!H',len(b))+b
 auth.write_bytes(b'\xff\xff'+field(b'')+field(b'')+field(b'MIT-MAGIC-COOKIE-1')+field(os.urandom(16)))
 env['XAUTHORITY']=str(auth)
 r,fd=os.pipe()
 x=subprocess.Popen(['Xwayland','-displayfd',str(fd),'-geometry','1440x900','-auth',str(auth),'-nolisten','tcp','-noreset'],pass_fds=(fd,),env=env,stderr=scope.enter_context((out/'Xwayland.log').open('w')))
 scope.callback(x.wait);scope.callback(x.terminate);os.close(fd)
 assert select.select([r],[],[],8)[0]
 with os.fdopen(r,"rb") as display_pipe:
  line=display_pipe.readline(20)
  assert line.endswith(b"\n"),line
  dn=int(line)
 env['DISPLAY']=':'+str(dn)
 os.environ.clear();os.environ.update(env)
 lib=C.CDLL('libX11.so.6');xt=C.CDLL('libXtst.so.6')
 lib.XOpenDisplay.restype=C.c_void_p
 d=C.c_void_p(lib.XOpenDisplay(env['DISPLAY'].encode()))
 assert d
 def verify():
  assert x.poll() is None and w.poll() is None
  with socket.fromfd(lib.XConnectionNumber(d),socket.AF_UNIX,socket.SOCK_STREAM) as sock:
   assert struct.unpack('3i',sock.getsockopt(socket.SOL_SOCKET,socket.SO_PEERCRED,12))[0]==x.pid
 verify();log('Private headless Weston and rootful Xwayland confirmed via peer PID',w.pid,x.pid)
 wm=proc('metacity','--sm-disable')
 time.sleep(.7)
 assert wm.poll() is None
 with h.firefox(url,env) as drv:
  version,nav,ev,send,down,up,snap,*_=drv
  call=next(c.cell_contents for c in nav.__closure__ if callable(c.cell_contents))
  ctx=call('browsingContext.getTree')['contexts'][0]['context']
  call('browsingContext.setViewport',context=ctx,viewport=None,devicePixelRatio=None)
  log("Firefox",version)
  ext=call("webExtension.install",extensionData={"type":"path","path":str(addon)})
  log("Temporary add-on",ext)
  def click(selector):
   verify()
   assert wm.poll() is None
   xy=ev(f"(()=>{{const r=document.querySelector('{selector}').getBoundingClientRect();return [r.x+r.width/2,r.y+r.height/2]}})()")
   move,button,*_=drv[-1]
   move(int(xy[0]),int(xy[1]))
   button(True);button(False)
  nav()
  for _ in range(100):
   if ev("document.documentElement.dataset.templeWindow==='ready'"):break
   time.sleep(.05)
  assert ev("document.documentElement.dataset.templeWindow==='ready'"),ev("document.body.innerText")
  launcher=hashlib.sha256(Path('launch.js').read_bytes()).hexdigest()
  ev("""fetch('launch.js',{cache:'no-store'}).then(r=>r.arrayBuffer())
    .then(b=>crypto.subtle.digest('SHA-256',b))
    .then(h=>window.launchDigest=[...new Uint8Array(h)].map(b=>b.toString(16).padStart(2,'0')).join(''))""")
  for _ in range(100):
   served=ev("window.launchDigest")
   if served:break
   time.sleep(.05)
  assert served==launcher,(served,launcher)
  log('Served launcher SHA-256',launcher)
  for file in ([addon/name for name in ('manifest.json','window.js','click.js')] if addon.is_dir() else [addon]):
   log("Add-on SHA-256",file.name,hashlib.sha256(file.read_bytes()).hexdigest())
  for _ in range(200):
   if ev("!document.querySelector('#launch').disabled"):break
   time.sleep(.05)
  click("#launch")
  for _ in range(300):
   if ev("document.title==='TempleOS · Live CD'"):break
   time.sleep(.1)
  assert ev("document.title==='TempleOS · Live CD'")
  time.sleep(.4)
  def shot(n):
   snap().save(out/(n+'.png'))
   a=ev("[innerWidth,innerHeight,outerWidth,outerHeight,screen.width,screen.height,document.hasFocus(),document.querySelector('#fill').getAttribute('aria-pressed')]")
   log(n,a)
   return a
  def key(sym,duration=.06):
   verify();assert wm.poll() is None and ev("document.hasFocus()")
   code=lib.XKeysymToKeycode(d,sym)
   assert code>0
   for value in [1,0]:
    verify()
    verify()
    xt.XTestFakeKeyEvent(d,code,value,0);lib.XSync(d,0);time.sleep(duration if value else .06)
  def read():
   b=ev("document.querySelector('iframe').contentDocument.querySelector('canvas').toDataURL()")
   return h.read_screen(Image.open(io.BytesIO(base64.b64decode(b.split(',')[1]))))
  verify()
  def prop(*args):return subprocess.check_output(['xprop',*args],env=env,text=True)
  wins=prop('-root','_NET_CLIENT_LIST');log(wins)
  for win in re.findall(r'0x[0-9a-f]+',wins):
   title=prop('-id',win,'WM_CLASS','_NET_WM_NAME');log(title)
   if "firefox" in title.lower() and 'TempleOS' in title:
    verify();lib.XSetInputFocus(d,int(win,16),2,0);lib.XSync(d,0);time.sleep(.4);break
  else:raise AssertionError("No isolated browser window found")
  def fullscreen():
   verify()
   state=prop('-id',win,'_NET_WM_STATE')
   log(state.strip())
   wmfull='_NET_WM_STATE_FULLSCREEN' in state
   media=ev("matchMedia('(display-mode: fullscreen)').matches")
   element=ev("!!document.fullscreenElement")
   log("matchMedia('(display-mode: fullscreen)').matches",media,"document.fullscreenElement present",element)
   assert wmfull==media and not element
   return wmfull
  def expand():
   prev=ev("expandClicks.length")
   x1,y1=ev("(()=>{const r=document.querySelector('#expand').getBoundingClientRect();return [mozInnerScreenX+r.x+r.width/2,mozInnerScreenY+r.y+r.height/2]})()")
   log("Expand pointer",x1,y1)
   verify();xt.XTestFakeMotionEvent(d,0,int(x1),int(y1),0);lib.XSync(d,0)
   time.sleep(.15)
   for value in (1,0):
    verify();xt.XTestFakeButtonEvent(d,1,value,0);lib.XSync(d,0);time.sleep(.06)
   verify();xt.XTestFakeMotionEvent(d,0,480,430,0);lib.XSync(d,0)
   time.sleep(1.5)
   log("Expand clicks",ev("expandClicks"),ev("windowChanges"))
   assert ev("expandClicks.length")==prev+1 and ev("expandClicks.every(Boolean)")
   assert ev("windowChanges")==["temple-window-changed"]*(prev+1)
  verify();xt.XTestFakeMotionEvent(d,0,400,450,0);lib.XSync(d,0)
  for value in (1,0):
   verify();xt.XTestFakeButtonEvent(d,1,value,0);lib.XSync(d,0);time.sleep(.15)
  before=shot('before')
  assert not fullscreen()
  expand()
  full=shot('full')
  assert fullscreen() and full[:2]==full[4:6] and before[1]<full[1]
  assert ev("!document.fullscreenElement")
  send('Clear;\nGetKey;\n');time.sleep(.4)
  key(0xff1b);time.sleep(.55)
  after=shot('escape');log(read()[:190]);assert '=27' in read()
  assert after==full and fullscreen() and ev('!document.fullscreenElement')
  send('6*7;\n');time.sleep(.3)
  assert '=42' in read()
  log('PASS brief Escape returned 27 then 6*7 returned 42')
  assert ev("document.querySelector('#tools').hidden")
  send('Clear;\nGetKey;\n');time.sleep(.4)
  ev("document.querySelector('iframe').contentWindow.escapeProbe.length=0")
  key(0xff1b,1.75);time.sleep(.55)
  held=shot('held')
  toolbar=ev("!document.querySelector('#tools').hidden && document.querySelector('#tools').getBoundingClientRect().height>0")
  log('Toolbar visible',toolbar,'F11 dimensions unchanged',held[:6]==full[:6])
  events=ev("document.querySelector('iframe').contentWindow.escapeProbe")
  log('Escape keydowns',len(events)-1,'marked repeat',sum(e[1] for e in events))
  assert all(row[2] for row in events)
  assert events[0][0]=='keydown' and sum(row[0]=='keyup' for row in events)<=1
  assert events[-1][3]-events[0][3]>=1000
  visible=read()
  log('After hold',visible[:240])
  assert toolbar
  assert fullscreen() and held[:6]==full[:6]
  assert "GetKey;" in visible and 'ans=' not in visible
  send('q');time.sleep(.45)
  shot('resume')
  log('After q',read()[:240])
  assert '=113' in read()
  log('PASS 1.75 second Escape hold returned the toolbar, GetKey remained pending until q')
  send('Clear;\nGetKey;\n');time.sleep(.4)
  key(0xff1b);time.sleep(.45)
  assert '=27' in read(),read()[:240]
  log('PASS subsequent Escape tap delivered 27')
  expand()
  assert not fullscreen()
  assert shot("leave")[1]<full[1]
  log("PASS trusted fullscreen button entered desktop fullscreen, Escape tap and hold verified")
  call("webExtension.uninstall",extension=ext["extension"])
  log("PASS temporary add-on removed")
