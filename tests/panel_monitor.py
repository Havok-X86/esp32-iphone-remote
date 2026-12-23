"""Stream live panel events from the real board (one serial session)."""
import json, sys, time
from pathlib import Path
import serial
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from remote import find_port

seconds = float(sys.argv[1]) if len(sys.argv) > 1 else 10
commands = sys.argv[2:]
c = serial.Serial(); c.port = find_port(); c.baudrate = 115200; c.timeout = 0.1; c.dtr = True; c.rts = True
c.open()
events = []; snaps = []; other = []
try:
    c.reset_input_buffer()
    for cmd in commands:
        c.write((cmd + '\n').encode()); c.flush(); time.sleep(0.15)
    end = time.monotonic() + seconds; nextsnap = 0
    while time.monotonic() < end:
        if time.monotonic() >= nextsnap:
            c.write(b'panel\n'); c.flush(); nextsnap = time.monotonic() + 0.5
        line = c.readline().decode('utf-8', 'replace').strip()
        if not line: continue
        try: m = json.loads(line)
        except json.JSONDecodeError: other.append(line); continue
        t = m.get('type')
        if t == 'panel_event': events.append(m)
        elif t == 'panel': snaps.append(m)
        else: other.append(m)
finally:
    c.close()
sw = [e for e in events if e['kind'] == 'switch']
pot = [e['value'] for e in events if e['kind'] == 'pot']
raws = [s['pot_raw'] for s in snaps]
print(json.dumps({
    'snapshots': len(snaps),
    'pot_raw_min_max': [min(raws), max(raws)] if raws else None,
    'pot_events': len(pot), 'pot_event_range': [min(pot), max(pot)] if pot else None,
    'switch_events': [(e['channel'], e['value']) for e in sw],
    'last': snaps[-1] if snaps else None,
    'other': other[-8:],
}, ensure_ascii=False, indent=1))
