import http.client
import json
from pathlib import Path
import sys
import threading
import time
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import emulator

class FakeUsb:
    """Answers like the keypad and can be unplugged."""
    def __init__(self):
        self.out, self.written, self.closed, self.unplugged = b'', b'', False, False
    in_waiting = property(lambda self: len(self.out))
    def reset_input_buffer(self): pass
    def close(self): self.closed = True
    def write(self, data):
        self.written += data
        if b'live' in data: self.out += b'{"type":"live","keys":[1,0,0],"lamps":[255,9,0],"pot":5}\n'
        if b'status' in data: self.out += b'{"type":"peers","devices":[{"identity":"aa:bb"}]}\n{"type":"status","firmware":"9.9","name":"x"}\n'
    def read(self, size):
        if self.unplugged: raise OSError('gone')
        if not self.out: time.sleep(.01)
        data, self.out = self.out[:size], self.out[size:]
        return data

class FakeModule(FakeUsb):
    def write(self, data):
        self.written += data
        if b'status' in data: self.out += b'{"type":"status","device":"radio_module","firmware":"1.0","address":"C9:5F","keypad":true,"presses":4}\n{"type":"key2","key":"volup"}\n'

class Bridge(unittest.TestCase):
    def setUp(self):
        self.opened = []
        def opener():
            self.opened.append(FakeUsb())
            return self.opened[-1]
        self.keypad = emulator.Keypad(opener=opener)
        self.module = FakeModule()
        self.sources = [self.keypad,emulator.Module(opener=lambda: self.module)]
        for source in self.sources: source.start()
        self.server = emulator.make_server(self.sources,0)
        threading.Thread(target=self.server.serve_forever,daemon=True).start()
    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()
    def get(self, path, host=None):
        c = http.client.HTTPConnection('127.0.0.1',self.server.server_port,timeout=5)
        c.request('GET',path,headers={'Host':host} if host else {})
        return c, c.getresponse()
    def until(self, response, kind):
        for _ in range(60):
            line = response.readline().decode()
            if line.startswith('data: ') and json.loads(line[6:])['type'] == kind: return json.loads(line[6:])
        self.fail(f'no {kind}')

    def test_only_listed_fields_pass(self):
        self.assertEqual(emulator.public('{"type":"sent","command":"next","identity":"aa","usage":181}'),{'type':'sent','command':'next','usage':181})
        self.assertIsNone(emulator.public('{"type":"peers","devices":[]}'))
        self.assertIsNone(emulator.public('{"type":"li'))
        self.assertIsNone(emulator.public('[1]'))
        self.assertEqual(emulator.public('{"type":"media","title":"Za\u017c\ufffd"}')['title'],'Za\u017c')

    def test_module_is_shown_without_its_address(self):
        c, r = self.get('/events')
        self.assertEqual(self.until(r,'mod_usb')['state'],'connected')
        self.assertEqual(self.until(r,'mod_status'),{'type':'mod_status','firmware':'1.0','keypad':True,'presses':4})
        self.assertEqual(self.until(r,'mod_key2'),{'type':'mod_key2','key':'volup'})
        self.assertEqual(set(self.module.written.split()),{b'status'})  # read only: never presses KEY2
        r.close();c.close()
        for _ in range(100):
            if self.module.closed: break
            time.sleep(.1)
        self.assertTrue(self.module.closed)

    def test_page_and_host_check(self):
        c, r = self.get('/')
        self.assertEqual(r.status,200);self.assertIn(b'Emulator',r.read());c.close()
        for path,host,status in [('/','evil.example',403),('/events','evil.example',403),('/../remote.py',None,404)]:
            c, r = self.get(path,host);self.assertEqual(r.status,status);c.close()
        self.assertEqual(self.opened,[])  # USB stays free until live mode

    def test_live_stream_replug_and_release(self):
        c, r = self.get('/events')
        self.assertEqual(self.until(r,'live')['lamps'],[255,9,0])
        self.opened[0].unplugged = True
        while self.until(r,'usb')['state'] != 'missing': pass
        self.assertEqual(self.until(r,'status'),{'type':'status','firmware':'9.9'})  # reopened by itself
        r.close();c.close()
        for _ in range(100):
            if self.opened[-1].closed: break
            time.sleep(.1)
        self.assertTrue(self.opened[-1].closed)

if __name__ == '__main__':
    unittest.main()
