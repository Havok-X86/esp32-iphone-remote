"""One explicitly requested media test; no retries of media actions."""
import json
from pathlib import Path
import time
from remote import exchange

root = Path(__file__).resolve().parent
before = exchange('status')
assert before['connected'] >= 1 and before['subscribers'] >= 1, 'Phone must be connected'
peers = exchange('peers')['devices']
assert any(p['role']=='phone' and p['encrypted'] and p['subscribed'] for p in peers), 'Bound phone must be ready before any key is sent'
sequence = ['pause','play','next','prev','voldown','volup','mute','mute']
records = []
try:
    for index, command in enumerate(sequence):
        print(f'TEST {index+1}/{len(sequence)}: {command}', flush=True)
        response = exchange(command)
        records.append({'command':command,'response':response})
        if response.get('type') != 'sent':
            print('STOPPED: command not confirmed by firmware', flush=True)
            break
        time.sleep(3)
finally:
    after = exchange('status')
    result = {'before':before,'commands':records,'after':after,
              'firmware_accepted':sum(r['response'].get('type')=='sent' for r in records),
              'iphone_observed_effect':'WAITING_FOR_USER_CONFIRMATION'}
    path = root/'audio-system-test.json'
    path.write_text(json.dumps(result,indent=2))
    print(json.dumps(result,indent=2),flush=True)
