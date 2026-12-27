#!/usr/bin/env python3
"""Pair the keypad with the radio module. Both must be connected over USB.
Creates a new random key, writes it to both boards and stores it nowhere else."""
import json
import secrets
import time
import serial
from serial.tools import list_ports
import remote

def module_port():
    ports = [p.device for p in list_ports.comports() if p.vid == 0x2886]
    if len(ports) != 1:
        raise SystemExit(f'Podłącz jeden moduł radia przez USB (znaleziono: {len(ports)})')
    return ports[0]

def ask(port, command, kind, timeout=5):
    link = serial.Serial(baudrate=115200, timeout=0.2, write_timeout=3)
    link.port, link.dtr, link.rts = port, True, True  # other line states restart the keypad
    link.open()
    with link:
        link.reset_input_buffer()
        link.write(command.encode()+b'\n')
        deadline = time.monotonic()+timeout
        while time.monotonic() < deadline:
            try:
                message = json.loads(link.readline())
            except ValueError:
                continue
            if message.get('type') == kind:
                return message
            if message.get('type') == 'error':
                raise SystemExit(f'Błąd urządzenia: {message["error"]}')
    raise SystemExit(f'Brak odpowiedzi z {port}')

if __name__ == '__main__':
    module, keypad = module_port(), remote.find_port()
    status = ask(module, 'status', 'status')
    if status.get('device') != 'radio_module' or not status['ble']:
        raise SystemExit('Moduł radia nie działa poprawnie')
    key = secrets.token_hex(16)
    ask(module, 'key '+key, 'key')
    ask(keypad, f'module_pair {status["address"]} {key}', 'module')
    for _ in range(20):
        if ask(keypad, 'module', 'module')['state'] == 'ready':
            print('Gotowe: keypad i moduł są sparowane i połączone.')
            break
        time.sleep(1)
    else:
        raise SystemExit('Klucz zapisany, ale urządzenia jeszcze się nie połączyły.')
