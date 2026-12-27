"""BLE update tests on the real radio module. The module must keep its program.
  module_update_hardware.py reject   files that must be refused
  module_update_hardware.py hang     a signed program that hangs: the module must return by itself
Build the second one first: MODULE_TEST_HANG=1 python build_module.py"""
import asyncio
import json
from pathlib import Path
import sys
import time
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import update_ble as u
from cryptography.hazmat.primitives.asymmetric import ec

def state():
    return json.loads(asyncio.run(u.info(30,True)))

def reject():
    slot = state()['slot']
    free = 2 if slot == 'a' else 1
    image = u.MODULE_PACKAGES[slot].read_bytes()[u.HEADER_SIZE:][:8192]
    key = u.load_key()
    good = u.package(image,'radio_module','test',key,free)
    cases = [
        ('foreign key',u.package(image,'radio_module','test',ec.generate_private_key(ec.SECP256R1()),free),0x81),
        ('changed header',good[:44]+bytes([good[44]^1])+good[45:],0x81),
        ('keypad file',u.package(image,'keypad','test',key),0x82),
        ('running slot',u.package(image,'radio_module','test',key,3-free),0x88),
        ('too large',u.package(b'\xe9'*0x61001,'radio_module','test',key,free),0x83),
        ('corrupted image',good[:-1]+bytes([good[-1]^1]),0x86),
        ('not a program',u.package(b'\xe9'*8192,'radio_module','test',key,free),0x84),
    ]
    for name,blob,code in cases:
        try:
            asyncio.run(u.send(blob,20,module=True))
        except u.UpdateError as exc:
            assert str(exc)==u.ERRORS[code],(name,str(exc))
            print('PASS rejected:',name,'->',exc,flush=True)
        else:
            raise AssertionError(name+' was accepted')
    assert state()['slot'] == slot

def hang():
    before = state()
    broken = u.ROOT/'build/module-hang'/u.MODULE_PACKAGES[before['slot']].name
    asyncio.run(u.send(broken.read_bytes(),20,module=True))
    started = time.monotonic()
    time.sleep(3)
    after = state()
    assert after == before,(before,after)
    print(f'PASS rollback after a hang: {after}, back within {time.monotonic()-started:.0f} s')

{'reject':reject,'hang':hang}[sys.argv[1]]()
