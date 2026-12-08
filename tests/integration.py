#!/usr/bin/env python3
import csv,json,pathlib,subprocess,sys,tempfile
exe=str(pathlib.Path(sys.argv[1]).resolve())
project=pathlib.Path(__file__).resolve().parents[1]
def run(root,name,*args,ok=True):
    out=root/name
    p=subprocess.run([exe,'--width','19','--height','13','--spp','11','--pilot','3','--tile','8','--batch','3','--threads','2','--output',str(out),*args],cwd=project,capture_output=True,text=True)
    assert (p.returncode==0)==ok,p.stderr
    if not ok:return
    m=json.loads((out/'metrics.json').read_text())
    rows=list(csv.DictReader((out/'samples.csv').open()))
    assert len(rows)==19*13
    assert sum(int(x['production_samples'])+int(x['pilot_samples']) for x in rows)==19*13*m['spp']
    assert m['samples']==m['cpu_samples']+m['gpu_samples']==19*13*m['spp']
    assert all(int(x['production_samples'])>0 for x in rows)
    assert m['render_seconds']>0 and m['rays']>=m['samples']
    return out
with tempfile.TemporaryDirectory() as temp:
    root=pathlib.Path(temp)
    for scene in range(4):
        a=run(root,f'a{scene}','--scene',str(scene))
        b=run(root,f'b{scene}','--scene',str(scene),'--threads','1')
        assert (a/'linear.bin').read_bytes()==(b/'linear.bin').read_bytes()
        assert (a/'samples.csv').read_bytes()==(b/'samples.csv').read_bytes()
    a=run(root,'uniform','--sampling','uniform')
    assert all(int(r['production_samples'])==8 for r in csv.DictReader((a/'samples.csv').open()))
    run(root,'bad','--mode','nonsense',ok=False)
    run(root,'bad2','--spp','2',ok=False)
    run(root,'bad3','--width','0',ok=False)
    run(root,'bad4','--cpu-fraction','nan',ok=False)
    run(root,'bad5','--width','4096','--height','4096','--spp','100000',ok=False)
    run(root,'bad_scene','--scene','4',ok=False)
    run(root,'one','--pilot','0','--spp','1','--sampling','uniform')
print('Integration: 4 scenes, exact budgets, partial tiles, deterministic threads, uniform sampling, invalid arguments passed')
