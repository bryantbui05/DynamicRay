#!/usr/bin/env python3
"""Validate and benchmark locally, without TACC, modules, scratch paths or sbatch."""
import argparse,datetime,json,os,pathlib,subprocess,sys
ROOT=pathlib.Path(__file__).resolve().parents[1]
PROFILES={'smoke':(320,180,32,3,64),'standard':(1280,720,64,5,256),'large':(2560,1440,256,5,512)}
def main():
 p=argparse.ArgumentParser(description=__doc__)
 p.add_argument('--backend',choices=['hip','cpu'],default='hip')
 p.add_argument('--exe',help='Override executable path')
 p.add_argument('--profile',choices=list(PROFILES),default='smoke')
 p.add_argument('--threads',type=int,default=min(8,max(1,(os.cpu_count() or 2)//2)))
 p.add_argument('--device',type=int,default=0)
 p.add_argument('--out',help='New local result directory; existing nonempty directories are rejected')
 a=p.parse_args()
 if a.threads<1:p.error('--threads must be positive')
 exe=pathlib.Path(a.exe).resolve() if a.exe else ROOT/('build-'+a.backend)/('dynamicray.exe' if os.name=='nt' else 'dynamicray')
 if not exe.is_file():p.error('Build first: python scripts/build_amd.py --backend '+a.backend)
 stamp=datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f')
 out=pathlib.Path(a.out).resolve() if a.out else ROOT/'results'/f'{a.backend}-{a.profile}-{stamp}'
 if out.exists() and any(out.iterdir()):p.error('Output folder is nonempty; choose a new --out folder')
 out.mkdir(parents=True,exist_ok=True)
 log=out/'run.log';env=os.environ.copy();env.setdefault('OMP_WAIT_POLICY','PASSIVE')
 # Avoid imposing affinity on a laptop; the OS can schedule threads normally.
 def run(args):
  print('Running:',subprocess.list2cmdline([str(x) for x in args]),flush=True)
  with log.open('a',encoding='utf-8') as f:
   proc=subprocess.Popen([str(x) for x in args],cwd=ROOT,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,errors='replace')
   for line in proc.stdout:
    print(line,end='',flush=True);f.write(line);f.flush()
   code=proc.wait()
  if code:raise subprocess.CalledProcessError(code,args)
 if a.backend=='hip':
  run([exe,'--list-devices'])
  run([sys.executable,ROOT/'scripts/validate_gpu.py','--exe',exe,'--device',a.device])
 w,h,spp,repeats,batch=PROFILES[a.profile]
 modes=['cpu'] if a.backend=='cpu' else ['cpu','gpu','fixed','hybrid']
 run([sys.executable,ROOT/'scripts/benchmark.py','--exe',exe,'--device',a.device,
      '--modes',*modes,'--width',w,'--height',h,'--spp',spp,'--threads',a.threads,
      '--batch',batch,'--repeats',repeats,'--out',out])
 rows=json.loads((out/'runs.json').read_text())
 expected='cpu' if a.backend=='cpu' else 'hip'
 if a.backend=='hip' and any(r.get('backend')!='hip' for r in rows if r['mode']!='cpu'):
  raise RuntimeError('Expected the AMD HIP backend; actual GPU records identify a different backend. Check --exe.')
 if any('TEST ONLY' in r.get('device','') for r in rows):raise RuntimeError('A test mock was used; this is not a hardware benchmark.')
 # Generate charts only, avoiding PNG conversion of every repeated render.
 charts=out/'charts';charts.mkdir(exist_ok=True)
 (charts/'summary.json').write_text((out/'summary.json').read_text())
 run([sys.executable,ROOT/'scripts/visualize.py',charts])
 (out/'performance.png').write_bytes((charts/'performance.png').read_bytes())
 print('\nFinished:',out,'\nRead summary.csv and performance.png; individual measurements are in runs.json.')
if __name__=='__main__':
 try:main()
 except (subprocess.CalledProcessError,RuntimeError) as error:
  print('Local run failed:',error,file=sys.stderr);raise SystemExit(1)
