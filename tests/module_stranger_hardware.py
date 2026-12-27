"""A stranger's volume commands must not reach the real radio module."""
import asyncio
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import update_ble as u
from bleak import BleakClient
from bleak.exc import BleakError
LINK = '7a1c010{}-5b0e-4c36-9d2f-c6b4e1a0f001'

async def main():
    gone = asyncio.Event()
    async with BleakClient(await u.find(20,True),disconnected_callback=lambda _: gone.set()) as client:
        session = bytes(await client.read_gatt_char(LINK.format(2)))
        sequence = int.from_bytes(session[16:],'little')+1
        forged = bytes([2,5])+(487|1<<14).to_bytes(2,'little')+sequence.to_bytes(4,'little')+bytes(8)
        try: await client.write_gatt_char(LINK.format(3),forged,response=True)
        except BleakError: pass  # the module may hang up before it answers
        await asyncio.wait_for(gone.wait(),5)
    print('PASS: forged resistance command refused and the stranger disconnected')
asyncio.run(main())
