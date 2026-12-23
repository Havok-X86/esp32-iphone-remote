import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import update_ble
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.asymmetric.utils import encode_dss_signature

class Package(unittest.TestCase):
    def test_layout_and_signature(self):
        key = ec.generate_private_key(ec.SECP256R1())
        image = bytes(range(256))*8
        blob = update_ble.package(image,'keypad','1.8.0',key)
        self.assertEqual(update_ble.HEADER_SIZE,124)
        magic,fmt,device,reserved,size,digest,version = update_ble.HEADER.unpack(blob[:60])
        self.assertEqual((magic,fmt,device,reserved,size),(b'C6UP',1,1,0,len(image)))
        self.assertEqual(digest,hashlib.sha256(image).digest())
        self.assertEqual(version.rstrip(b'\0'),b'1.8.0')
        self.assertEqual(blob[124:],image)
        r,s = (int.from_bytes(blob[a:a+32],'big') for a in (60,92))
        key.public_key().verify(encode_dss_signature(r,s),blob[:60],ec.ECDSA(hashes.SHA256()))

    def test_key_is_private_and_never_replaced(self):
        with tempfile.TemporaryDirectory() as d:
            key,header = Path(d)/'k/key.pem',Path(d)/'Key.h'
            update_ble.ensure_key(header,key)
            self.assertEqual(key.stat().st_mode&0o777,0o600)
            before = key.read_bytes(),header.read_text()
            update_ble.ensure_key(header,key)
            self.assertEqual((key.read_bytes(),header.read_text()),before)
            key.unlink()
            with self.assertRaises(SystemExit):
                update_ble.ensure_key(header,key)

if __name__ == '__main__':
    unittest.main()
