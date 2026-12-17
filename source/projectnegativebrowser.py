"""Exercise both saved compiler negative controls in disposable Web Workers."""
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
import threading, time, json, hashlib, sys
import heldinput as drivers

drivers.PRELOAD=''
worker=b"""
import {projectCycle} from './projectcycle.js';
const read=async path=>{
 const response=await fetch(path);
 if(!response.ok)throw Error('Failed to read '+path);
 return new Uint8Array(await response.arrayBuffer());
};
self.onmessage=async ({data:target})=>{
 try {
  const report=await projectCycle(read,()=>{},buf=>crypto.subtle.digest('SHA-256',buf),target);
  self.postMessage({report});
 } catch(e) {self.postMessage({error:String(e),stack:e.stack});}
};
"""
files={'/':('text/html',b'<!doctype html><title>Compiler controls</title>'),
       '/probe.js':('text/javascript',worker)}
for name in ['projectcycle.js','temple.wasm','volume.dat','aot-results.json','compilerfresh.inc']:
    files['/'+name]=('text/javascript' if name.endswith('.js') else 'application/octet-stream',Path(name).read_bytes())
class Server(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        if self.path not in files:
            return self.send_error(404)
        mime,data=files[self.path]
        self.send_response(200)
        self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(data)))
        self.send_header('Cache-Control','no-store')
        self.end_headers()
        self.wfile.write(data)
def check(url,kind):
    runs=[]
    with getattr(drivers,kind)(url) as driver:
        version,nav,ev,*_=driver
        print(kind,version,flush=True)
        nav()
        for target in ('Seven','Compiler.PRJ'):
            ev('''(()=>{window.done=null;
                const w=new Worker('/probe.js',{type:'module'});
                w.onerror=e=>{window.done={error:e.message};w.terminate()};
                w.onmessage=e=>{window.done=e.data;w.terminate()};
                w.postMessage('''+json.dumps(target)+''');return true;})()''')
            deadline=time.monotonic()+300
            while not (message:=ev('window.done')):
                assert time.monotonic()<deadline, (kind,target,'worker timed out')
                time.sleep(.2)
            assert 'report' in message, message
            r=message['report']
            assert not r['complete'] and r['originalSlots']==269
            assert r['moduleSha256']==hashlib.sha256(files['/temple.wasm'][1]).hexdigest()
            assert r['negative']['target']==target and r['negative']['removed']=='COCCompile'
            assert not any(r['counters'][:4])
            assert [sample['value'] for sample in r['generations'][0]['references']]==[42,720]
            print('PASS',kind,target,r['negative']['trap'],flush=True)
            runs.append(r)
        Path('negative-'+kind+'.json').write_text(json.dumps(dict(version=version,runs=runs),indent=2)+'\n')
if __name__=='__main__':
    with ThreadingHTTPServer(('127.0.0.1',0),Server) as server:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        try:
            for kind in sys.argv[1:] or ['chromium','firefox']:
                assert kind in ['chromium','firefox']
                check('http://127.0.0.1:'+str(server.server_port)+'/',kind)
        finally:
            server.shutdown()
