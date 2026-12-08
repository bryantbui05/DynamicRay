#!/usr/bin/env python3
import argparse,json,pathlib
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from PIL import Image,ImageDraw
p=argparse.ArgumentParser();p.add_argument('directory');a=p.parse_args();root=pathlib.Path(a.directory)
for path in root.rglob('image.ppm'):
    panels=[]
    for filename,title in [('image.ppm','Rendered image'),('samples.ppm','Samples: blue low / yellow high'),('devices.ppm','Work: red CPU / blue GPU')]:
        im=Image.open(path.parent/filename).convert('RGB');panel=Image.new('RGB',(im.width,im.height+30),'#171d29');panel.paste(im,(0,30));ImageDraw.Draw(panel).text((8,8),title,fill='white');panels.append(panel)
        im.save(path.parent/filename.replace('.ppm','.png'))
    sheet=Image.new('RGB',(sum(i.width for i in panels),panels[0].height))
    x=0
    for im in panels:sheet.paste(im,(x,0));x+=im.width
    sheet.save(path.parent/'overview.png')
summary=root/'summary.json'
if summary.exists():
    rows=json.loads(summary.read_text());policies=list(dict.fromkeys(r['sampling'] for r in rows));fig,axes=plt.subplots(1,len(policies),figsize=(6*len(policies),4),squeeze=False)
    for ax,policy in zip(axes[0],policies):
        modes=list(dict.fromkeys(r['mode'] for r in rows));width=.8/len(modes)
        for i,mode in enumerate(modes):
            data=[next(r for r in rows if r['scene']==s and r['sampling']==policy and r['mode']==mode) for s in range(3)]
            ax.bar([s-.4+width*(i+.5) for s in range(3)],[r['median_seconds'] for r in data],width,label=mode)
        ax.set_xticks(range(3));ax.set_xticklabels(['Diffuse','Mirror','Occlusion']);ax.set_ylabel('Median render time (s)');ax.set_title(policy);ax.legend()
    fig.tight_layout();fig.savefig(root/'performance.png',dpi=160)
