#!/usr/bin/env python3
"""Test-only CPU backend: ownership, accounting, tiny fallback, failure handling."""
import csv,json,os,pathlib,subprocess,sys,tempfile
import numpy as np
exe=str(pathlib.Path(sys.argv[1]).resolve())
with tempfile.TemporaryDirectory() as tmp:
 root=pathlib.Path(tmp)
 def run(name,mode,w=129,h=97,policy='adaptive',fraction='.1',env=None):
  out=root/name
  p=subprocess.run([exe,'--width',str(w),'--height',str(h),'--spp','19','--pilot','3','--threads','4','--batch','8','--tile','16','--scene','2','--sampling',policy,'--mode',mode,'--cpu-fraction',fraction,'--output',str(out)],capture_output=True,text=True,timeout=40,env=env)
  return p,out
 for policy in ['uniform','adaptive']:
  p,out=run('cpu'+policy,'cpu',policy=policy);assert p.returncode==0,p.stderr
  reference=np.fromfile(out/'linear.bin',dtype=np.float32)
  reference_counts=list(csv.DictReader((out/'samples.csv').open()))
  for mode in ['gpu','fixed','hybrid']:
   for repeat in range(3):
    p,out=run(mode+policy+str(repeat),mode,policy=policy);assert p.returncode==0,p.stderr
    result=np.fromfile(out/'linear.bin',dtype=np.float32)
    assert np.array_equal(result,reference),(mode,policy,'pixel mismatch')
    m=json.loads((out/'metrics.json').read_text())
    assert m['samples']==129*97*19==m['cpu_samples']+m['gpu_samples']
    assert m['gpu_batches']>0
    rows=list(csv.DictReader((out/'samples.csv').open()))
    assert [r['production_samples'] for r in rows]==[r['production_samples'] for r in reference_counts]
    for r in rows:
     assert int(r['cpu_samples'])+int(r['gpu_samples'])==int(r['production_samples'])+3
    if mode=='gpu':assert m['cpu_samples']==0
    else:assert m['cpu_samples']>0
 for fraction in ['0','1']:
  p,out=run('fixed'+fraction,'fixed',fraction=fraction);assert p.returncode==0,p.stderr
  m=json.loads((out/'metrics.json').read_text())
  assert (m['cpu_samples']==0 if fraction=='0' else m['gpu_samples']==0)
 p,out=run('tiny','hybrid',w=7,h=5);assert p.returncode==0,p.stderr
 m=json.loads((out/'metrics.json').read_text());assert m['cpu_samples']==0
 env=dict(os.environ,DR_MOCK_FAIL_AFTER='1')
 p,out=run('failed','hybrid',env=env);assert p.returncode!=0 and 'Injected mock GPU failure' in p.stderr
print('Scheduler integration passed: repeated concurrent equivalence, accounting, fixed endpoints, tiny GPU-only fallback, exception cancellation')
