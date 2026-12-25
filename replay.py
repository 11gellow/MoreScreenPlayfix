from pathlib import Path
import csv, sys, subprocess
from collections import defaultdict

root = Path(__file__).resolve().parent
folder = Path(sys.argv[1])
def rows(name):
    with (folder / (name+'.csv')).open(encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f))
displays, windows = defaultdict(list), defaultdict(list)
for r in rows('displays'):
    displays[r['layout']].append(r)
for r in rows('windows'):
    if r['state'] == 'normal':
        windows[r['frame']].append(r)
frames = rows('frames')
idx = [i for i in range(1,len(frames)) if frames[i]['layout']!=frames[i-1]['layout']]
if not idx:
    sys.exit('No layout changes')
data = []
for i in [idx[0]-1]+idx:
    f = frames[i]
    screens, apps = displays[f['layout']], windows[f['frame']]
    data.append(f'{len(screens)} {len(apps)}')
    data.extend(' '.join(s[k] for k in ('monitor','x','y','w','h','dpi','primary')) for s in screens)
    data.extend(' '.join(w[k] for k in ('hwnd','x','y','w','h')) for w in apps)
subprocess.run([root/'test_fix.exe'],input='\n'.join(data)+'\n',text=True,check=True)
