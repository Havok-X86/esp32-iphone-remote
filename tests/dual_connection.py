"""Verify two real BLE links and that missing radio never redirects volume to phone."""
import json
from pathlib import Path
import subprocess
import sys
import time
root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root))
import contextlib
import io
from remote import exchange as raw_exchange

def exchange(command):
    with contextlib.redirect_stdout(io.StringIO()):
        return raw_exchange(command)

before=exchange('status')
assert before['firmware'] in ['1.2.0','1.3.0','1.3.1'] and before['connected']==1
initial=exchange('peers')['devices']
assert len(initial)==1 and initial[0]['role']=='phone' and initial[0]['encrypted'] and initial[0]['subscribed']
# Volume now targets the phone; this connection-only test sends no media keys.
assert exchange('bindradio')['error']=='no_eligible_peer', 'Phone could be misassigned as radio'

proc=subprocess.Popen([str(root/'build/second-central')],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
observations=[]
try:
    deadline=time.monotonic()+18
    while proc.poll() is None and time.monotonic()<deadline:
        status=exchange('status')
        peers=exchange('peers')['devices']
        observations.append({'status':status,'peers':peers})
        if status['connected']==2:
            assert any(p['role']=='phone' and p['encrypted'] and p['subscribed'] for p in peers)
            break
        time.sleep(1)
    native_output=proc.communicate(timeout=22)[0]
finally:
    if proc.poll() is None:
        proc.terminate()
        proc.wait(timeout=5)
print(native_output,flush=True)
after=exchange('status')
final_peers=exchange('peers')['devices']
cleanup_deadline=time.monotonic()+40
while after['connected']!=1 and time.monotonic()<cleanup_deadline:
    time.sleep(0.5)
    after=exchange('status')
    final_peers=exchange('peers')['devices']
assert after['sent']==before['sent'], 'Unexpected media events'
assert after['connected']==1 and final_peers[0]['role']=='phone'
verified=any(o['status']['connected']==2 for o in observations)
result={'two_ble_links_verified':verified,'first_host':'iPhone (bound, encrypted, subscribed)',
        'second_host':'Mac CoreBluetooth temporary central, not Q8MAX',
        'volume_destination':'phone (covered by routing unit test)','after':after,'peers_after':final_peers,
        'observations':observations,'native_probe':native_output,'q8max_compatibility':'NOT_YET_VERIFIED'}
(root/'dual-connection-test.json').write_text(json.dumps(result,indent=2))
print(json.dumps(result,indent=2))
assert verified,'A second simultaneous link was not observed'
