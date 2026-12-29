"""Validate the user-visible handoffs and the two pilot rosters independently."""
import re,sys
from pathlib import Path

path=Path(sys.argv[1])
trace=path.read_text().splitlines()
hawk=path.with_name(path.stem+'-hawk.log').read_text().splitlines()
hits=[l for l in trace if 'id=197 from=' in l and ' to=0 destination=ROM' in l]
assert len(hits)==4,hits
rosters={}
for line in hawk:
    m=re.match(r'object (\d+) (\d+) 197 ',line)
    if m:
        t,p=map(int,m.groups())
        rosters.setdefault(t,set()).add(p)
start=next(t for t,r in rosters.items() if r==set(range(1,8)))
last=set(range(1,8))
for frame,team in rosters.items():
    if frame<start:continue
    assert team<=last and {1,2,3}<=team,(frame,team,last)
    last=team
assert last=={1,2,3},last
view='SAR'
switches=0
for line in trace:
    if not line.endswith('map=9'):continue
    game,rom,status=line.split('|')
    current=game.split()
    if current[1]==view:continue
    assert 'ready=1' in status and '320x240' in status
    assert current[4]=='9' and current[9:14]==rom.split()[7:12]
    assert current[10]=='204'
    switches+=1
    view=current[1]
assert switches==4 and view=='SAR'
print('PASS four final hits, four N64 removals, three allies, two tunnel round trips, score and equipment')
