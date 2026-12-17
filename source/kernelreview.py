"""Compare the activation, normalized edit, numeric dispatch and browser handoff reports."""
import hashlib,json,re
from pathlib import Path
def sha(path): return hashlib.sha256(Path(path).read_bytes()).hexdigest()
def read(path): return json.loads(Path(path).read_bytes())
if not __debug__: raise SystemExit('Run with assertions enabled')
kernel=sha('temple.wasm')
activation=read('kernelactivation.json')
source=read('kernelsourcecontrol.json')
slots=read('dualslots.json')
assert kernel==activation['kernelSha256']==source['kernelSha256']==slots['kernelSha256']
assert activation['volumeSha256']==sha('volume.dat')
assert activation['mapSha256']=='6c00382a4467c77020d1e423e5a410b22a019971cf80e643f2546c5c70ace2d4'
assert activation['projectFiles']==75 and activation['mapIdentities']==599
assert activation['configuration']==['KCfgAddDev','KCfgOptions','KCfgNew','KCfgDel']
assert activation['built']==activation['installedByIdentity']==slots['kernelSlots']==source['bodies']==603
assert slots['compilerSlots']==269 and slots['numericRoutes']==3*(603+269)
assert slots['crossProjectAliases']==slots['remainingAliases']==activation['originalAliases']==0
assert slots['otherDirectCallsToProjectBodies']==slots['projectBodyExports']==0
assert activation['unchangedOtherSlots']==slots['tableSize']-603
assert all(activation[k] is True for k in ('sameInstanceDispatcher','sameModuleBytes','promptTaskValidate','allSlotsNullDuringBuild'))
assert [(r['removed'],r['stage']) for r in activation['controls']]==[('KMain',0),('Core0Init',2)]
assert all('null' in r['trap'].lower() for r in activation['controls'])
assert activation['bootStage']==5
boot={'KMain','Core0Init','IntInit1','IntInit2','KbdInit','SysGlblsInit'}
assert boot<=set(activation['bootReturns'])
assert 'TaskValidate' in activation['throughPrompt']
assert source['normalizedBody']=='FloorU64' and source['arguments']==[11,4] and source['differences']==['FloorU64']
assert source['baseline']['result']==8 and source['modified']['result']==14
for k in ['sourceSha256','projectSha256']:assert source['baseline'][k]!=source['modified'][k]
image=activation['projectSha256']
assert source['baseline']['projectSha256']==image
defs=read('aot-results.json')
ids={int(i) for i in re.findall(rb'^\{(\d+),',Path('kernelfresh.inc').read_bytes(),re.M)}
assert ids=={d['id'] for d in defs if d['file'].startswith('Kernel/')} and len(ids)==603
cross={i:set(defs[i]['dependencies'])-ids for i in ids}
print('Kernel project has',sum(map(bool,cross.values())),'procedures referring to',len(set.union(*cross.values())),'distinct outside definitions')
print('PASS runtime',kernel,'volume',activation['volumeSha256'])
print('PASS Node',activation['projectBytes'],image,'distinct boot returns',len(set(activation['bootReturns'])))
for engine in ('chromium','firefox'):
 evidence=read('kernel-handoff/'+engine+'.json')
 assert evidence['browser']==engine and evidence['moduleSha256']==kernel and not evidence['errors']
 assert len(evidence['attempts'])==3
 for row,mode,count in zip(evidence['attempts'],('interrupt','drop','success'),(301,602,603)):
  assert row['mode']==mode and row['installed']==count and row['nullSlots']==603-count
  assert row['sha256']==image and row['bytes']==activation['projectBytes']
  assert not row['failures'] and row['aliases']==0 and row['cleared']==603
  assert row['unrelatedUnchanged'] and row['sameInstanceDispatcher'] is True
  if mode=='success':
   assert not row.get('rejected') and row['stage']==5 and boot<=set(row['returns'])
  else:
   assert row.get('rejected') and row['stage']==0 and not row['returns']
 print('PASS',engine,evidence['version'],'301, 602 and 603 entries installed, same kernel',image)
