#!/usr/bin/env python3
"""Show the real keypad and radio module live in the emulator. Local only: USB -> 127.0.0.1 -> browser pane.

For use inside Claude Code only: it starts this through .claude/launch.json.

The USB ports are held only while the emulator page is open in live mode.
"""
import argparse
import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import queue
import threading
import time
import serial
from serial.tools import list_ports
import remote

PAGE = Path(__file__).resolve().parent/'emulator'/'index.html'
# Only what the page shows. Bluetooth identities never leave this program.
FIELDS = {
    'live': ['keys','lamps','pot','level','lamp_mode','linked','phone','module','uptime_ms'],
    'status': ['firmware'], 'boot': ['firmware'],
    'media': ['state','player','volume','playing','artist','title'],
    'update_mode': ['state','ready','firmware'],
    'sent': ['command','usage'], 'error': ['error'],
    'knob_sync': ['state','level','target_level'], 'phones_reset': ['ok'],
    'module': ['state','queued','updating','syncing','call_ohms','key_ohms'], 'knob_target': ['target'],
    'call': ['state'], 'calls_setup': ['state'],
    'connected': [], 'disconnected': [], 'auth': ['success'],
}

# The radio module. Its messages reach the page with the prefix "mod_".
MODULE_FIELDS = {
    'status': ['firmware','slot','pending','ble','key','keypad','presses','ohms','uptime_ms'],
    'key2': ['key','ohms'], 'keypad': ['linked'], 'update': ['code'], 'update_confirmed': [],
}

def public(line, fields=FIELDS, prefix=''):
    """Parse one USB line and keep only the fields meant for the page."""
    try:
        message = json.loads(line)
    except ValueError:
        return None
    if not isinstance(message,dict) or message.get('type') not in fields:
        return None
    kept = {'type':prefix+message['type']}
    for name in fields[message['type']]:
        if name in message:
            value = message[name]
            # A long title may be cut inside a character.
            kept[name] = value.rstrip('\ufffd') if isinstance(value,str) else value
    return kept

class Keypad(threading.Thread):
    prefix, fields = '', FIELDS
    hello, poll = b'\nstatus\nmedia\n', b'live\n'

    def find_port(self):
        return remote.find_port()

    def __init__(self, port=None, opener=None):
        super().__init__(daemon=True)
        self.port = port
        self.opener = opener or self.open_usb
        self.clients = []
        self.lock = threading.Lock()
        self.wanted = threading.Event()
        self.refresh = threading.Event()
        self.usb = self.usb_state('missing')

    def usb_state(self, state):
        return {'type':self.prefix+'usb','state':state}

    def open_usb(self):
        connection = serial.Serial()
        connection.port = self.port or self.find_port()
        connection.baudrate = 115200
        connection.timeout = 0.2
        connection.write_timeout = 1
        connection.dtr = connection.rts = True
        connection.exclusive = True
        connection.open()
        return connection

    def subscribe(self, client):
        with self.lock:
            if self.usb['state'] == 'connected':
                client.put_nowait(self.usb)
            self.clients.append(client)
            self.refresh.set()
            self.wanted.set()

    def unsubscribe(self, client):
        with self.lock:
            self.clients.remove(client)
            if not self.clients:
                self.wanted.clear()

    def publish(self, message):
        with self.lock:
            if message['type'] == self.prefix+'usb':
                self.usb = message
            for client in self.clients:
                try:
                    client.put_nowait(message)
                except queue.Full:
                    pass  # a stalled page misses frames, never blocks the keypad

    def run(self):
        while True:
            self.wanted.wait()
            try:
                connection = self.opener()
            except (RuntimeError,OSError):
                self.publish(self.usb_state('missing'))
                time.sleep(1)
                continue
            try:
                self.stream(connection)
            except OSError:
                pass  # unplugged or restarting
            finally:
                try:
                    connection.close()
                except OSError:
                    pass
            self.publish(self.usb_state('missing'))

    def stream(self, connection):
        connection.reset_input_buffer()
        self.publish(self.usb_state('connected'))
        self.refresh.set()
        asked, pending = 0, b''
        while self.wanted.is_set():
            if self.refresh.is_set():
                self.refresh.clear()
                connection.write(self.hello)
            if time.monotonic()-asked >= 1:
                asked = time.monotonic()
                connection.write(self.poll)
            pending += connection.read(max(1,connection.in_waiting))
            *lines, pending = pending.split(b'\n')
            for line in lines:
                message = public(line.decode('utf-8',errors='replace'),self.fields,self.prefix)
                if message:
                    self.publish(message)

class Module(Keypad):
    prefix, fields = 'mod_', MODULE_FIELDS
    hello, poll = b'\n', b'status\n'

    def find_port(self):
        # The bootloader has a lower product number and does not answer.
        ports = [p.device for p in list_ports.comports() if p.vid == 0x2886 and p.pid >= 0x8000]
        if len(ports) != 1:
            raise RuntimeError(f'Expected one radio module, found {ports}')
        return ports[0]

class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        # Refuse other host names, so a web page cannot reach this server by DNS tricks.
        if self.headers.get('Host') not in self.server.hosts:
            self.send_error(403)
        elif self.path == '/':
            body = PAGE.read_bytes()
            self.send_response(200)
            self.send_header('Content-Type','text/html; charset=utf-8')
            self.send_header('Content-Length',str(len(body)))
            self.send_header('Cache-Control','no-store')
            self.end_headers()
            self.wfile.write(body)
        elif self.path == '/events':
            self.events()
        else:
            self.send_error(404)

    def events(self):
        self.send_response(200)
        self.send_header('Content-Type','text/event-stream')
        self.send_header('Cache-Control','no-store')
        self.end_headers()
        client = queue.Queue(200)
        for source in self.server.sources:
            source.subscribe(client)
        try:
            while True:
                try:
                    data = 'data: '+json.dumps(client.get(timeout=2),ensure_ascii=False)
                except queue.Empty:
                    data = ':'  # detects a closed page
                self.wfile.write((data+'\n\n').encode('utf-8'))
        except OSError:
            pass
        finally:
            for source in self.server.sources:
                source.unsubscribe(client)

def make_server(sources, port):
    server = ThreadingHTTPServer(('127.0.0.1',port),Handler)
    server.daemon_threads = True
    server.sources = sources
    server.hosts = {f'{name}:{server.server_port}' for name in ('127.0.0.1','localhost')}
    return server

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port',help='USB port of the keypad')
    parser.add_argument('--http-port',type=int,default=8765)
    parser.add_argument('--claude-code',action='store_true',help='set by .claude/launch.json')
    args = parser.parse_args()
    if not args.claude_code:
        parser.exit(2,'Emulator działa tylko w Claude Code. Poproś tam: „otwórz emulator”.\n')
    sources = [Keypad(args.port),Module()]
    try:
        server = make_server(sources,args.http_port)
    except OSError as exc:
        parser.exit(1,f'Nie można uruchomić emulatora na porcie {args.http_port}: {exc}\n')
    for source in sources:
        source.start()
    address = f'http://127.0.0.1:{args.http_port}/'
    print(f'Emulator: {address}',flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
