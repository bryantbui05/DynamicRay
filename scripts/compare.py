#!/usr/bin/env python3
"""Compare linear RGB, never tone-mapped PPM. NRMSE uses reference RMS."""
import argparse,json,pathlib
import numpy as np

def compare(actual,reference):
    a=pathlib.Path(actual);b=pathlib.Path(reference)
    am=json.loads((a/'metrics.json').read_text());bm=json.loads((b/'metrics.json').read_text())
    for key in ['width','height','scene','bounces']:
        if am[key]!=bm[key]:raise ValueError(f'Mismatched {key}')
    x=np.fromfile(a/'linear.bin',dtype=np.float32).astype(np.float64)
    y=np.fromfile(b/'linear.bin',dtype=np.float32).astype(np.float64)
    if x.size!=am['width']*am['height']*3 or y.size!=x.size:raise ValueError('Wrong buffer size')
    if not np.isfinite(x).all() or not np.isfinite(y).all():raise ValueError('Nonfinite pixels')
    rmse=float(np.sqrt(np.mean((x-y)**2)))
    return {'rmse':rmse,'nrmse':rmse/max(float(np.sqrt(np.mean(y*y))),1e-12),'max_abs':float(np.max(np.abs(x-y)))}
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('actual');p.add_argument('reference');p.add_argument('--tolerance',type=float,default=.01);a=p.parse_args()
    result=compare(a.actual,a.reference);print(json.dumps(result,indent=2));raise SystemExit(0 if result['nrmse']<=a.tolerance else 1)
