#!/usr/bin/env python3
"""Build locally with AMD HIP, or a real CPU-only backend. No Slurm or CUDA needed."""
import argparse,json,os,pathlib,re,shutil,subprocess,sys
ROOT=pathlib.Path(__file__).resolve().parents[1]

def main():
 p=argparse.ArgumentParser(description=__doc__)
 p.add_argument('--backend',choices=['hip','cpu'],default='hip')
 p.add_argument('--hipcc',help='Explicit HIP compiler path (otherwise use PATH/HIP_PATH/ROCM_PATH)')
 p.add_argument('--arch',help='Optional GPU architecture, e.g. gfx1101; use the actual target, not a compatibility override')
 a=p.parse_args()
 if a.arch and not re.fullmatch(r'gfx[0-9a-z]+',a.arch):p.error('Expected a gfx architecture such as gfx1101')
 build=ROOT/('build-'+a.backend);build.mkdir(exist_ok=True)
 exe=build/('dynamicray.exe' if os.name=='nt' else 'dynamicray')
 env=os.environ.copy();commands=[]
 if a.backend=='hip':
  candidates=[a.hipcc,shutil.which('hipcc'),shutil.which('hipcc.exe'),shutil.which('hipcc.bat')]
  for base in [env.get('HIP_PATH'),env.get('ROCM_PATH'),'/opt/rocm']:
   if base:
    candidates.extend(str(pathlib.Path(base)/'bin'/name) for name in ['hipcc','hipcc.exe','hipcc.bat'])
  compiler=next((str(pathlib.Path(x).resolve()) for x in candidates if x and pathlib.Path(x).is_file()),None)
  if not compiler:
   p.error('HIP compiler not found. Install AMD ROCm/HIP SDK for a supported GPU and OS, then add hipcc to PATH or pass --hipcc. An AMD CPU alone is insufficient.')
  env['HIP_PLATFORM']='amd'
  command=[compiler,'-x','hip','-O3','-std=c++17','-fopenmp','-ffp-contract=off']
  if a.arch:command.append('--offload-arch='+a.arch)
  if os.name!='nt':command.append('-pthread')
  command += [str(ROOT/'src/main.cpp'),str(ROOT/'src/gpu_hip.cpp'),'-o',str(exe)]
  commands=[command]
 elif os.name!='nt' and shutil.which('g++'):
  commands=[[shutil.which('g++'),'-O3','-std=c++17','-fopenmp','-ffp-contract=off','-pthread',
             str(ROOT/'src/main.cpp'),str(ROOT/'src/gpu_stub.cpp'),'-o',str(exe)]]
 else:
  if not shutil.which('cmake'):p.error('CPU build requires CMake plus a C++17 compiler with OpenMP (Visual Studio Build Tools on Windows).')
  commands=[['cmake','-S',str(ROOT),'-B',str(build),'-DDR_BACKEND=CPU','-DCMAKE_BUILD_TYPE=Release'],
            ['cmake','--build',str(build),'--config','Release','--parallel','4']]
 for command in commands:
  print('Running:',subprocess.list2cmdline(command),flush=True)
  subprocess.run(command,cwd=ROOT,env=env,check=True)
 if not exe.exists() and (build/'Release'/'dynamicray.exe').exists():
  shutil.copy2(build/'Release'/'dynamicray.exe',exe)
 if not exe.exists():raise RuntimeError('Compiler completed but expected executable is missing: '+str(exe))
 (build/'build_info.json').write_text(json.dumps({'backend':a.backend,'architecture':a.arch,
                  'commands':commands,'python':sys.version,'executable':str(exe)},indent=2))
 print('\nBuilt:',exe)
 if a.backend=='hip':print('Next: python scripts/run_local.py --profile smoke')
 else:print('Next: python scripts/run_local.py --backend cpu --profile smoke')

if __name__=='__main__':
 try:main()
 except (subprocess.CalledProcessError,RuntimeError) as error:
  print('\nBuild failed:',error,file=sys.stderr)
  print('Check HIP GPU/OS support, the SDK/compiler environment and the OpenMP runtime. No CUDA installation is required for HIP.',file=sys.stderr)
  raise SystemExit(1)
