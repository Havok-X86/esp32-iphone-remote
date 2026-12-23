"""Non-destructive smoke tests of the real connected ESP32-C6."""
import contextlib
import io
import json
from pathlib import Path
import sys
import time

root = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root))
from remote import exchange

first = exchange('status')
assert first['firmware'] == '1.3.1'
assert first['name'] == 'C6-iPhone-Pilot'
assert first['sleep'] is False
assert exchange('invalid')['error'] == 'unknown_command'
assert exchange('X'*100)['error'] == 'line_too_long'
second = exchange('status')
assert second['uptime_ms'] > first['uptime_ms'], 'Opening USB reset the board'
assert second['sent'] == first['sent'], 'Invalid input generated a media key'
commands = exchange('help')['commands']
for command in ['toggle','play','pause','stop','next','prev','volup','voldown','mute']:
    assert command in commands
if second['connected'] == 0:
    assert exchange('pause')['error'] in ['target_not_configured','target_not_connected']
third = exchange('status')
assert third['sent'] == first['sent']
result = {'result':'PASS','firmware':'1.3.1','checks':['live USB status','command discovery','unknown command rejected','oversize input rejected','serial reopen without reset','no unintended HID events'], 'status':third, 'iphone_media_effect':'NOT_YET_VERIFIED'}
(root/'hardware-validation.json').write_text(json.dumps(result,indent=2))
print(json.dumps(result,indent=2))
