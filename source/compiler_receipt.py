"""Verify mounted compiler artifacts and print three supplemental assertions. No suite counters."""
import sys,json,hashlib
from pathlib import Path
pins=['121ed81324b489937f28a0e465bc6b463b484be5c11eb0252080dba8a67e1906','d491596d07f8cb05b3fda98cf84bd37857d3076c7302de8d74843e5fa19aab05']
refs={'Seven':(42,'1d252dda63f1f4dc0d8eb564dc64cb9679ae587569082f7a2797097665984f47'),'Prove':(720,'4a85c805aca950b8f8dff63abdd21913c93ea28573fa52f110464a7466364404')}
def need(ok,what):
 if not ok:raise ValueError(what)
def sha(b):return hashlib.sha256(b).hexdigest()
def check(root):
 root=Path(root)
 module=sha((root/'temple.wasm').read_bytes())
 need(sha((root/'volume.dat').read_bytes())=='d5a40671c34c61c1609ab27fdf8e01eb0b870cc9e704f74b8b5cab8550bb265e','drive')
 def read(f):
  d=json.loads((root/f).read_bytes())
  for row in d if type(d)==list else [d]:
   need(row['moduleSha256']==module and row['originalSlots']==269,f+' kernel or slots')
   need(row['counters'][:4]==[0]*4 and row['counters'][4]>0,f+' counters')
  return d
 node=read('project-node.json')
 for b in ('firefox','chromium'):
  need(read(f'project-evidence/{b}.json')==node,'browser agreement '+b)
 g=node['generations']
 need(node['complete'] and node['repeatIdentical'] and [r['bytes'] for r in g]==[932231,932221,932221],'size')
 need([r['sha256'] for r in g]==[pins[0],pins[1],pins[1]],'compiler bytes')
 for i,r in enumerate(g):
  need(r['exports']==273 and {v['name']:(v['value'],v['sha256']) for v in r['references']}==refs,'references')
  if i<2:need(r['rebuild']['warnings']==525 and 'COCCompile' in r['rebuild']['callbacks'],'rebuild')
 need((g[-1]['backend']['programs'],g[-1]['backend']['outcomes'])==(11,779),'backend')
 t=read('project-trace.json')
 need(t['seedSha256']==pins[0] and t['inputSha256']==pins[1] and t['inputWarnings']==525,'trace')
 for k,h in [('Compiler.PRJ',pins[1]),*[(k,v[1]) for k,v in refs.items()]]:
  r=t['entries'][k]
  need(r['sha256']==h and all(r['counts'].get(f,0)>0 for f in ('CmpBuf','Lex','LexGetChar','PrsFun','COCCompile','ICMul','AOTStoreCodeU8')),k+' trace')
 n=read('project-negative.json')
 need([r['negative']['target'] for r in n]==['Seven','Compiler.PRJ'],'negative cases')
 for r in n:need(not r['complete'] and r['negative']['removed']=='COCCompile' and 'null' in r['negative']['trap'],'removal')
 d=read('project-edit.json')
 a,b,c=d['generations']
 need(d['complete'] and d['source']['path']=='T:/Compiler/CHash.HC.Z' and d['source']['original']!=d['source']['edited'],'mounted source')
 need(a['sha256']==pins[0] and b['sha256']==c['sha256']!=pins[1] and b['markerResults']==c['markerResults']==[5,38,-7],'edit')
 sel=read('selector-source.json')
 need(sel['complete'] and [s['value'] for s in sel['generations']]==[42,13,42] and sel['programChange']==dict(offset=131,**{'from':126,'to':124}),'selector')
 return [
  f'PASS C14b mounted Compiler.PRJ matched in Node, Chromium and Firefox for kernel {module}',
  f'PASS C14b sealed rebuilds {pins[1]} with 269 slots disconnected and reference objects Seven 42 and Prove 720',
  'PASS C14b saved frontend and backend entered, optimizer removal trapped both builds, source edit survived and selector returned 42 then 13 then 42']
if __name__=='__main__':print(*check(sys.argv[1] if len(sys.argv)>1 else '.'),sep='\n')
