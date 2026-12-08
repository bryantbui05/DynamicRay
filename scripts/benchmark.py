#!/usr/bin/env python3
"""Repeated, interleaved benchmark. Failure stops the run; no silent GPU fallback."""
import argparse,csv,json,pathlib,platform,random,statistics,subprocess
from compare import compare
p=argparse.ArgumentParser()
p.add_argument('--exe',default='build/dynamicray');p.add_argument('--out',default='results')
p.add_argument('--modes',nargs='+',default=['cpu','gpu','fixed','hybrid'],choices=['cpu','gpu','fixed','hybrid'])
p.add_argument('--policies',nargs='+',default=['uniform','adaptive'],choices=['uniform','adaptive'])
p.add_argument('--width',type=int,default=1280);p.add_argument('--height',type=int,default=720)
p.add_argument('--spp',type=int,default=64);p.add_argument('--repeats',type=int,default=5);p.add_argument('--device',type=int,default=0)
p.add_argument('--threads',type=int,default=16)
p.add_argument('--batch',type=int,default=512)
p.add_argument('--tuning',help='Frozen tuning.json from scripts/tune.py; sets per-mode batch sizes')
p.add_argument('--reference-spp',type=int,default=0,help='Optional independent CPU reference; e.g. 1024. Expensive.')
a=p.parse_args()
if a.repeats<1 or a.spp<5:p.error('Need repeats >= 1 and spp >= 5')
root=pathlib.Path(a.out);root.mkdir(parents=True,exist_ok=True);exe=str(pathlib.Path(a.exe).resolve())
tuning=json.loads(pathlib.Path(a.tuning).read_text()) if a.tuning else {}
if tuning and tuning['threads']!=a.threads:p.error('Use the same --threads as the tuning run')
def mode_options(mode):
    return ['--batch',str(tuning.get('batches',{}).get(mode,a.batch))]
base=[exe,'--device',str(a.device),'--width',str(a.width),'--height',str(a.height),'--spp',str(a.spp),'--threads',str(a.threads)]
(root/'environment.json').write_text(json.dumps({'platform':platform.platform(),'python':platform.python_version(),'arguments':vars(a)},indent=2))
# Warm each execution mode on a tiny scene; process startup/context setup are still
# recorded separately in each measured process, not hidden in render_seconds.
for mode in a.modes:subprocess.run(base+mode_options(mode)+['--mode',mode,'--width','32','--height','32','--output',str(root/'warmup'/mode)],check=True)
rows=[];jobs=[(scene,policy,mode,rep) for scene in range(3) for policy in a.policies for mode in a.modes for rep in range(a.repeats)]
random.Random(42).shuffle(jobs)
for scene,policy,mode,rep in jobs:
    out=root/f'scene{scene}_{policy}_{mode}_{rep}'
    subprocess.run(base+mode_options(mode)+['--scene',str(scene),'--sampling',policy,'--mode',mode,'--output',str(out)],check=True)
    row=json.loads((out/'metrics.json').read_text());row['repeat']=rep;row['directory']=str(out);rows.append(row)
    (root/'runs.json').write_text(json.dumps(rows,indent=2))
refs={}
if a.reference_spp:
    for scene in range(3):
        out=root/f'reference{scene}'
        subprocess.run(base+['--scene',str(scene),'--mode','cpu','--sampling','uniform','--pilot','0','--spp',str(a.reference_spp),'--seed','2027','--output',str(out)],check=True);refs[scene]=out
summary=[]
for scene in range(3):
 for policy in a.policies:
    group={mode:[r for r in rows if r['scene']==scene and r['sampling']==policy and r['mode']==mode] for mode in a.modes}
    med={mode:statistics.median(r['render_seconds'] for r in rs) for mode,rs in group.items()}
    reference=refs.get(scene)
    for mode,rs in group.items():
        s={'scene':scene,'sampling':policy,'mode':mode,'median_seconds':med[mode],
           'min_seconds':min(r['render_seconds'] for r in rs),'max_seconds':max(r['render_seconds'] for r in rs),
           'median_setup_plus_render_seconds':statistics.median(r['setup_plus_render_seconds'] for r in rs),
           'median_rays_per_second':statistics.median(r['rays_per_second'] for r in rs),
           'median_transfer_ms':statistics.median(r['transfer_ms'] for r in rs),
           'median_cpu_fraction':statistics.median(r['cpu_samples']/r['samples'] for r in rs),
           'median_cpu_tail_ms':statistics.median(r.get('cpu_tail_seconds',0)*1000 for r in rs),
           'median_gpu_wall_ms':statistics.median(r.get('gpu_wall_seconds',0)*1000 for r in rs),
           'batch':rs[0]['batch'],
           'time_reduction_vs_cpu':1-med[mode]/med['cpu'] if 'cpu' in med else None,
           'time_reduction_vs_gpu':1-med[mode]/med['gpu'] if 'gpu' in med else None}
        if reference:s['reference_nrmse']=compare(rs[0]['directory'],reference)['nrmse']
        if 'cpu' in group:s['same_policy_cpu_nrmse']=compare(rs[0]['directory'],group['cpu'][0]['directory'])['nrmse']
        summary.append(s)
(root/'summary.json').write_text(json.dumps(summary,indent=2))
keys=sorted(set().union(*(r.keys() for r in summary)))
with (root/'summary.csv').open('w',newline='') as f:
    writer=csv.DictWriter(f,fieldnames=keys);writer.writeheader();writer.writerows(summary)
print('Summary:',root/'summary.csv')
for policy in a.policies:
    passing=[s['scene'] for s in summary if s['sampling']==policy and s['mode']=='hybrid' and s['time_reduction_vs_cpu'] is not None and s['time_reduction_vs_gpu'] is not None and s['time_reduction_vs_cpu']>=.25 and s['time_reduction_vs_gpu']>=.05]
    print(policy,'scenes meeting both runtime targets:',passing,'(quality must be checked separately)')
