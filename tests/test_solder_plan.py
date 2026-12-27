"""The soldering plan in the emulator must match the firmware pins and stay free of shorts."""
from pathlib import Path
import re
ROOT = Path(__file__).resolve().parents[1]
page = (ROOT/'emulator/index.html').read_text()
block = page[page.index('const PCBPINS={'):page.index('const KIND={')]
pins = dict(re.findall(r"'?([A-Z0-9]+ ?)'?:'([A-J]\d+)'",block[:block.index('};')]))
assert len(pins) == 26 and len(set(pins.values())) == 26
steps = {i:(path.split(),kind) for i,path,kind in re.findall(r"\{id:'(\w+)',.*?path:'([^']*)',kind:'([^']+)'",block)}
rc = lambda hole: (ord(hole[0])-64,int(hole[1:]))

def cells(path):
    points, out = [rc(h) for h in path], set()
    for (r1,c1),(r2,c2) in zip(points,points[1:]):
        assert r1 == r2 or c1 == c2, path
        out |= {(r,c) for r in range(min(r1,r2),max(r1,r2)+1) for c in range(min(c1,c2),max(c1,c2)+1)}
    assert all(1 <= r <= 10 and 1 <= c <= 24 for r,c in out)
    return out

ends = {'gnd':('GND','GND '),'pw0':('GND ','PW0'),'pb0':('PB0','PW0'),'v3':('3V3','VCC'),'si':('D10','SI'),'sck':('D8','SCK'),'cs':('D3','CS')}
for step,(a,b) in ends.items():
    assert (steps[step][0][0],steps[step][0][-1]) == (pins[a],pins[b]), step
assert steps['key2'][0][0] == pins['PA0']
# Same pins as in the module's program.
driver = (ROOT/'firmware/RadioModule/Key2Output.h').read_text()
assert 'CS=D3, SCK=D8, SI=D10' in driver and 'kCs=D3' in driver
net = {'gnd':'gnd','pw0':'gnd','pb0':'gnd','v3':'v3','key2':'key2','si':'si','sck':'sck','cs':'cs'}
pin_net = {'GND':'gnd','GND ':'gnd','PW0':'gnd','PB0':'gnd','3V3':'v3','VCC':'v3','PA0':'key2','D10':'si','SI':'si','D8':'sck','SCK':'sck','D3':'cs','CS':'cs'}
route = {s:cells(steps[s][0]) for s in net}
for s,cs in route.items():
    for name,hole in pins.items():
        assert rc(hole) not in cs or pin_net.get(name) == net[s], (s,name)   # no wire over a foreign pin
    assert not cs & {(r,c) for r in (8,9,10) for c in range(3,8)}, (s,'under the antenna')
bare = [s for s in net if steps[s][1] != 'izolowany']
for a in bare:
    for b in bare:
        assert net[a] == net[b] or not route[a] & route[b], (a,b)            # bare wires never cross
for s in ('si','sck','cs'):                                                 # stripped ends touch no bare wire
    for end in (steps[s][0][0],steps[s][0][-1]):
        assert not any(rc(end) in route[b] for b in bare), s
top, bottom = steps['cap'][0]
assert rc(top) in route['gnd'] and rc(bottom) in route['v3']
print('OK: soldering plan has no shorts and matches the firmware pins')
