#!/usr/bin/env python3
"""Send one command over USB. Does not pair Bluetooth or generate repeated keys."""
import argparse
import json
import time
import serial
from serial.tools import list_ports

COMMANDS = ['status','help','peers','bindphone','bindradio','toggle','play','pause','stop','next','prev','volup','voldown','mute','panel','panel_sim','panel_sim_off','panel_led','panel_call','panel_knob','knobsync','update_mode','media','like','calls','module','module_steps','module_hold','module_ohms','module_times','module_call','module_keys','module_wait','module_sync','module_test','module_defaults','module_stop','module_forget']

def expected_response(command):
    command = command.split(' ',1)[0]
    if command == 'panel' or command.startswith('panel_'):
        return 'panel'
    if command.startswith('module'):
        return 'module'
    return {'calls':'calls','knobsync':'knob_sync','update_mode':'update_mode','media':'media','like':'like','status':'status','help':'help','peers':'peers','bindphone':'bound','bindradio':'bound'}.get(command,'sent')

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
    if args.command == 'module_hold':
        if args.params not in (['volup'],['voldown'],['call'],['key1'],['key2'],['key3']):
            parser.error('module_hold requires volup, voldown, call, key1, key2 or key3')
        params_ok = True
    else:
        params_ok = False
    expected_params = {'module_steps':1,'module_test':1,'module_ohms':2,'module_times':3,'module_call':1,'module_keys':3,'module_wait':1}[args.command] if args.command in ['module_steps','module_test','module_ohms','module_times','module_call','module_keys','module_wait'] else 2 if args.command in ['panel_sim','panel_led'] else 1 if args.command in ['panel_call','panel_knob'] else 0
    if not params_ok and (len(args.params) != expected_params or any(not p.isascii() or not p.isdigit() for p in args.params)):
        parser.error('panel_sim requires MASK ADC; panel_led requires LED STATE; module_ohms requires UP DOWN; module_times requires STEP REST GAP; module_test and module_call require OHMS; module_keys requires K1 K2 K3; module_wait requires MS; other commands take no parameters')
    try:
        response = exchange(' '.join([args.command]+args.params),args.port)
        raise SystemExit(2 if response.get('type') in ['error','fatal'] else 0)
    except (RuntimeError,TimeoutError,serial.SerialException) as exc:
        parser.exit(1,str(exc)+'\n')
