#!/usr/bin/env python3
"""Calibrate batch size on one declared training workload; never asserts a win.
Both GPU-only and hybrid receive independent tuning at identical work/core budgets.
Freeze the resulting configuration before benchmarking the three scenes.
"""
import argparse,json,pathlib,random,statistics,subprocess,platform
p=argparse.ArgumentParser()
p.add_argument('--exe',default='build-hip/dynamicray')
p.add_argument('--device',type=int,default=0)
p.add_argument('--threads',type=int,default=16)
p.add_argument('--batches',nargs='+',type=int,default=[128,256,512,1024])
p.add_argument('--repeats',type=int,default=3)
p.add_argument('--width',type=int,default=1280);p.add_argument('--height',type=int,default=720)
p.add_argument('--spp',type=int,default=64)
p.add_argument('--out',default='tuning')
a=p.parse_args()
if a.repeats<1 or a.threads<1 or any(b<1 or b>4096 for b in a.batches):p.error('Invalid tuning bounds')
root=pathlib.Path(a.out);root.mkdir(parents=True,exist_ok=True)
exe=str(pathlib.Path(a.exe).resolve())
base=[exe,'--device',str(a.device),'--threads',str(a.threads),'--width',str(a.width),'--height',str(a.height),'--spp',str(a.spp),
      '--scene','0','--sampling','uniform','--seed','12345']
jobs=[(mode,batch,r) for mode in ['gpu','hybrid'] for batch in a.batches for r in range(a.repeats)]
random.Random(73).shuffle(jobs)
rows=[]
for mode in ['gpu','hybrid']:
 subprocess.run(base+['--mode',mode,'--width','128','--height','96','--output',str(root/('warmup_'+mode))],check=True)
for mode,batch,r in jobs:
 out=root/f'{mode}_batch{batch}_{r}'
 subprocess.run(base+['--mode',mode,'--batch',str(batch),'--output',str(out)],check=True)
 row=json.loads((out/'metrics.json').read_text());row['repeat']=r;rows.append(row)
 (root/'measurements.json').write_text(json.dumps(rows,indent=2))
summary=[];selected={}
for mode in ['gpu','hybrid']:
 for batch in a.batches:
  group=[r for r in rows if r['mode']==mode and r['batch']==batch]
  summary.append({'mode':mode,'batch':batch,'median_seconds':statistics.median(r['render_seconds'] for r in group),
                  'median_cpu_fraction':statistics.median(r['cpu_fraction_actual'] for r in group),
                  'median_cpu_tail_ms':statistics.median(r['cpu_tail_seconds']*1000 for r in group)})
 best=min((r for r in summary if r['mode']==mode),key=lambda r:r['median_seconds'])
 selected[mode]=best['batch']
selected['fixed']=selected['gpu'];selected['cpu']=512
config={'implementation':'dynamicray-2-amd','threads':a.threads,'batches':selected,
        'training':{'scene':0,'sampling':'uniform','seed':12345,'width':a.width,'height':a.height,'spp':a.spp},
        'platform':platform.platform(),'summary':summary}
(root/'tuning.json').write_text(json.dumps(config,indent=2))
print('\nFrozen configuration:',root/'tuning.json')
for r in summary:print('{mode:6s} batch={batch:4d} median={median_seconds:.6f}s CPU={median_cpu_fraction:.1%} tail={median_cpu_tail_ms:.3f}ms'.format(**r))
print('Evaluate on the benchmark scenes; these training measurements do not establish the project targets.')
