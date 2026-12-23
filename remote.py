#!/usr/bin/env python3
"""Send one command over USB. Does not pair Bluetooth or generate repeated keys."""
import argparse
import json
import time
import serial
from serial.tools import list_ports

COMMANDS = ['status','help','peers','bindphone','bindradio','toggle','play','pause','stop','next','prev','volup','voldown','mute','panel','panel_sim','panel_sim_off','panel_led','panel_call','panel_knob','knobsync','update_mode','media','like']

def expected_response(command):
    command = command.split(' ',1)[0]
    if command == 'panel' or command.startswith('panel_'):
        return 'panel'
    return {'knobsync':'knob_sync','update_mode':'update_mode','media':'media','like':'like','status':'status','help':'help','peers':'peers','bindphone':'bound','bindradio':'bound'}.get(command,'sent')

def find_port():
    ports = [p.device for p in list_ports.comports()
             if p.vid == 0x303A and p.pid == 0x1001 and
             (p.serial_number or '').replace(':','').lower() == '10bda38e965c']
    if len(ports) != 1:
        raise RuntimeError(f'Expected the specific ESP32-C6 (10:BD:A3:8E:96:5C), found {ports}')
    return ports[0]

def exchange(command, port=None, timeout=5):
    connection = serial.Serial()
    connection.port = port or find_port()
    connection.baudrate = 115200
    connection.timeout = 0.2
    connection.write_timeout = 3
    connection.dtr = True
    connection.rts = True
    connection.open()
    try:
        connection.reset_input_buffer()
        connection.write((command+'\n').encode('ascii'))
        connection.flush()
        deadline = time.monotonic()+timeout
        while time.monotonic() < deadline:
            line = connection.readline().decode('utf-8',errors='replace').strip()
            if not line:
                continue
            try:
                message = json.loads(line)
            except json.JSONDecodeError:
                print(line)
                continue
            print(json.dumps(message,ensure_ascii=False),flush=True)
            expected = expected_response(command)
            if message.get('type') == expected:
                return message
            if message.get('type') == 'update_mode':
                raise RuntimeError('Keypad is in BLE update mode; press pause briefly to leave it')
            if message.get('type') in ['error','fatal']:
                return message
        raise TimeoutError('No command response from firmware')
    finally:
        connection.close()

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command',choices=COMMANDS)
    parser.add_argument('params',nargs='*')
    parser.add_argument('--port')
    args = parser.parse_args()
    expected_params = 2 if args.command in ['panel_sim','panel_led'] else 1 if args.command in ['panel_call','panel_knob'] else 0
    if len(args.params) != expected_params or any(not p.isascii() or not p.isdigit() for p in args.params):
        parser.error('panel_sim requires MASK ADC; panel_led requires LED STATE; other commands take no parameters')
    try:
        response = exchange(' '.join([args.command]+args.params),args.port)
        raise SystemExit(2 if response.get('type') in ['error','fatal'] else 0)
    except (RuntimeError,TimeoutError,serial.SerialException) as exc:
        parser.exit(1,str(exc)+'\n')
