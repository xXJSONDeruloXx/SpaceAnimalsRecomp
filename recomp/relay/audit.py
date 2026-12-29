"""Summarize actual rendered engine transitions separately from N64-only checks."""
from pathlib import Path
import sys,re
def audit(path):
    last=False
    intro=flight=fallback=0
    opened=False
    stages=set()
    states={}
    for line in path.read_text(errors='replace').splitlines():
        match=re.search(r'm=(\d+) st=(\d+) frame=(\d+) scroll=(\d+)',line)
        if line.startswith('probe ') and match:
            level,state,frame,scroll=map(int,match.groups())
            if frame:
                states.setdefault((level,state,scroll),[]).append(frame)
        if line.count('|')!=2:continue
        left,right,flags=line.split('|')
        fields=left.split()
        if len(fields)!=25:continue
        _,view,seq,session,stage,mode,*rest=fields
        if stage!='-1':stages.add(stage)
        active=view=='ROM'
        if active and not last:opened=int(mode)%4>=2
        if last and not active:
            if 'ready=0' in flags:fallback+=1
            elif opened:intro+=1
            else:flight+=1
        last=active
    print(path.name,','.join(stages) or 'unavailable','opening',intro,'flight',flight,'fallback',fallback,
          'states',[(k,min(v),max(v)) for k,v in states.items()])
for path in sys.argv[1:]:audit(Path(path))
