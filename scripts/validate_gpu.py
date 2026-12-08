#!/usr/bin/env python3
"""Run on a HIP or CUDA build with a compatible GPU. Tests numerical agreement, budgets, all modes."""
import argparse,json,pathlib,subprocess,tempfile
from compare import compare
p=argparse.ArgumentParser();p.add_argument('--exe',default='build-hip/dynamicray');p.add_argument('--device',type=int,default=0);a=p.parse_args();exe=str(pathlib.Path(a.exe).resolve())
with tempfile.TemporaryDirectory() as tmp:
 root=pathlib.Path(tmp)
 for scene in range(3):
  for policy in ['uniform','adaptive']:
   dirs={}
   for mode in ['cpu','gpu','fixed','hybrid']:
    out=root/f'{scene}_{policy}_{mode}';dirs[mode]=out
    subprocess.run([exe,'--device',str(a.device),'--scene',str(scene),'--sampling',policy,'--mode',mode,'--width','129','--height','97','--spp','32','--threads','2','--batch','16','--output',str(out)],check=True)
    m=json.loads((out/'metrics.json').read_text());assert m['samples']==129*97*32
    if mode=='cpu':assert m['gpu_samples']==0
    elif mode=='gpu':assert m['cpu_samples']==0
    elif mode=='fixed':assert m['cpu_samples']>0 and m['gpu_samples']>0
    else:assert m['gpu_samples']>0  # A tiny/fast queue may rationally stay GPU-only.
   for mode in ['gpu','fixed','hybrid']:
    error=compare(dirs[mode],dirs['cpu']);print(scene,policy,mode,error)
    # Uniform mode isolates arithmetic parity; adaptive can amplify tiny pilot changes.
    assert error['nrmse'] < (1e-4 if policy=='uniform' else .01)
print('GPU validation passed')
