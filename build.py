#!/usr/bin/env python3
"""Build the keypad for ESP32-C6 with the project-local Espressif 4.0.0 SDK,
then create the signed file for BLE updates (build/keypad/keypad.c6up)."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import update_ble

root = Path(__file__).resolve().parent
sketch = root/'firmware/IPhoneRemote'
out = root/'build/keypad'

if __name__ == '__main__':
    update_ble.ensure_key(root/'libraries/PanelLink/src/UpdateKey.h')
    local = root/'toolchain/cli/arduino-cli'
    cli = str(local) if local.exists() else shutil.which('arduino-cli') or '/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli'
    env = dict(os.environ, ARDUINO_DIRECTORIES_USER=str(root),
               ARDUINO_DIRECTORIES_DATA=str(root/'toolchain/arduino-data'),
               ARDUINO_DIRECTORIES_DOWNLOADS=str(root/'downloads'))
    # min_spiffs = two 1.9 MB application slots; NVS stays at 0x9000.
    cmd = [cli, 'compile', '--fqbn', 'espressif:esp32:esp32c6:CDCOnBoot=default,FlashMode=dio,FlashSize=4M,PartitionScheme=min_spiffs',
           '--build-path', str(out), '--jobs', '0', '--warnings', 'default']
    for name in ['esp-rv32','esp32c6-libs','esptool_py']:
        cmd += ['--build-property', f'runtime.tools.{name}.path={root/"toolchain"/name}']
    code = subprocess.call(cmd+[str(sketch)], env=env)
    if code: raise SystemExit(code)
    version = re.search(r'kVersion = "([^"]+)"', (sketch/'IPhoneRemote.ino').read_text()).group(1)
    package = update_ble.package((out/'IPhoneRemote.ino.bin').read_bytes(), 'keypad', version, update_ble.load_key())
    (out/'keypad.c6up').write_bytes(package)
    print(f'BLE update file: {out/"keypad.c6up"} (firmware {version})')
