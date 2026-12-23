"""Negative BLE update tests on the real keypad (must be in update mode).
Nothing here can activate an image: every transfer must be rejected."""
import asyncio
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import update_ble as u
from cryptography.hazmat.primitives.asymmetric import ec

async def main():
    image = u.PACKAGE.read_bytes()[u.HEADER_SIZE:][:16384]
    key = u.load_key()
    good = u.package(image,'keypad','test',key)
    cases = [
        ('foreign key',u.package(image,'keypad','test',ec.generate_private_key(ec.SECP256R1())),0x81),
        ('changed header',good[:44]+bytes([good[44]^1])+good[45:],0x81),
        ('other device',u.package(image,'radio_module','test',key),0x82),
        ('too large',u.package(b'\xe9'*0x1E0001,'keypad','test',key),0x83),
        ('corrupted image',good[:-1]+bytes([good[-1]^1]),0x86),
    ]
    for name,blob,code in cases:
        try:
            await u.send(blob,20)
        except u.UpdateError as exc:
            assert str(exc)==u.ERRORS[code],(name,str(exc))
            print('PASS rejected:',name,'->',exc,flush=True)
        else:
            raise AssertionError(name+' was accepted')
asyncio.run(main())
