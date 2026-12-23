"""Exercise real firmware panel processing using USB simulation, never media keys."""
import contextlib
import io
import json
from pathlib import Path
import sys
import time
root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root))
from remote import exchange as raw_exchange

def exchange(command):
    with contextlib.redirect_stdout(io.StringIO()):
        return raw_exchange(command)

def settled(predicate):
    deadline=time.monotonic()+3
    while time.monotonic()<deadline:
        snapshot=exchange('panel')
        if predicate(snapshot): return snapshot
        time.sleep(0.02)
    raise AssertionError(f'Panel did not settle: {snapshot}')

before=exchange('status')
assert before['firmware']=='1.3.1',before
initial=exchange('panel')
assert not initial['hardware_enabled'] and not initial['media_mapping_enabled']
assert initial['switch_pins']==[1,2,21] and initial['led_pins']==[22,23] and initial['pot_pin']==0
records={}
try:
    exchange('panel_sim_off')
    exchange('panel_led 1 0');exchange('panel_led 2 0')
    exchange('panel_sim 0 2048')
    records['baseline']=settled(lambda s:s['initialized'] and s['pot_filtered']==2048 and s['switches']==[False]*3)
    assert records['baseline']['simulation']
    exchange('panel_sim 7 2048')
    records['switches_on']=settled(lambda s:s['switches']==[True]*3)
    assert records['switches_on']['event_count']>=records['baseline']['event_count']+3
    exchange('panel_sim 0 3072')
    records['switches_off_and_pot']=settled(lambda s:s['switches']==[False]*3 and s['pot_filtered']==3072)
    assert records['switches_off_and_pot']['pot_raw']==3072
    for led in [1,2]:
        state=exchange(f'panel_led {led} 1')
        assert state['leds'][led-1] and not state['hardware_enabled']
    records['logical_leds_on']=exchange('panel')
    assert records['logical_leds_on']['leds']==[True,True]
    for command in ['panel_sim 8 1','panel_sim 0 4096','panel_led 0 1','panel_led 3 1','panel_led 1 2','panel_sim -1 10','panel_sim 0 1 extra']:
        response=exchange(command)
        assert response['type']=='error' and response['error']=='invalid_panel_command',response
    records['after_invalid']=exchange('panel')
    assert records['after_invalid']==records['logical_leds_on'],'Invalid command changed panel state'
finally:
    exchange('panel_led 1 0');exchange('panel_led 2 0');exchange('panel_sim_off')

final=exchange('panel')
assert not final['hardware_enabled'] and not final['simulation'] and final['leds']==[False,False]
after=exchange('status')
assert after['sent']==before['sent'],'Panel emitted an unintended media key'
result={'result':'PASS','firmware':'1.3.1','physical_components_tested':False,
        'gpio_enabled':False,'simulation_tests':['three debounced switches on/off','filtered ADC change',
        'two logical LED channels','invalid inputs rejected','simulation cleanup','no media keys emitted'],
        'observations':records,'final_panel':final,'device_status':after}
(root/'panel-validation.json').write_text(json.dumps(result,indent=2))
print(json.dumps(result,indent=2))
