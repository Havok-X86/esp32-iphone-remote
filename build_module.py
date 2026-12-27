#!/usr/bin/env python3
"""Build the radio module (XIAO nRF52840): loader, the program for slots A and B,
signed files for BLE updates and one package for the first flash over USB.
build_module.py flash writes that package over USB."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
import update_ble

root = Path(__file__).resolve().parent
sketch = root/'firmware/RadioModule'
hang = os.environ.get('MODULE_TEST_HANG') == '1'  # deliberately broken program for the rollback test
out = root/('build/module-hang' if hang else 'build/module')
tools = root/'toolchain/nrf'
gcc = tools/'gcc/bin'
nrfutil = root/'.venv/bin/adafruit-nrfutil'
SLOTS = {'a': 0x2A000, 'b': 0x8B000}
SLOT_SIZE, LOADER = 0x61000, 0x27000

def run(*cmd, **kwargs):
    subprocess.run([str(c) for c in cmd], check=True, **kwargs)

def build_loader():
    elf, binary = out/'loader.elf', out/'loader.bin'
    run(gcc/'arm-none-eabi-g++', '-mcpu=cortex-m4', '-mthumb', '-Os', '-std=gnu++17', '-Wall', '-Wextra', '-Werror', '-Wno-register',
        '-ffreestanding', '-fno-exceptions', '-fno-rtti', '-fno-asynchronous-unwind-tables', '-nostdlib',
        '-T', sketch/'loader/loader.ld', sketch/'loader/loader.cpp', '-o', elf)
    run(gcc/'arm-none-eabi-objcopy', '-O', 'binary', elf, binary)
    return binary.read_bytes()

def start_slot(name):
    path = out/name
    path.mkdir(parents=True, exist_ok=True)
    original = (tools/'core/cores/nRF5/linker/nrf52840_s140_v7.ld').read_text()
    text, count = re.subn(r'ORIGIN = 0x27000, LENGTH = 0xED000 - 0x27000', f'ORIGIN = {SLOTS[name]:#x}, LENGTH = {SLOT_SIZE:#x}', original)
    if count != 1:
        raise SystemExit('Unexpected linker script in the board package')
    # The flash library refuses addresses below this symbol. The program must reach
    # the other slot and the slot records, but never the loader.
    common = (tools/'core/cores/nRF5/linker/nrf52_common.ld').read_text()
    common, count = re.subn(r'__flash_arduino_start = [^;]+;', '__flash_arduino_start = 0x28000;', common)
    if count != 1 or 'INCLUDE "nrf52_common.ld"' not in text:
        raise SystemExit('Unexpected linker script in the board package')
    (path/'slot_common.ld').write_text(common)
    text = text.replace('INCLUDE "nrf52_common.ld"', f'INCLUDE "{path/"slot_common.ld"}"')
    script = path/'slot.ld'
    script.write_text(text)
    env = dict(os.environ, ARDUINO_DIRECTORIES_USER=str(root), ARDUINO_DIRECTORIES_DATA=str(root/'toolchain/arduino-data'),
               ARDUINO_DIRECTORIES_DOWNLOADS=str(root/'downloads'))
    properties = {
        'runtime.tools.arm-none-eabi-gcc.path': tools/'gcc', 'runtime.tools.CMSIS-5.7.0.path': tools/'cmsis',
        'build.ldscript': script, 'compiler.cpp.extra_flags': '-std=gnu++17'+(' -DMODULE_TEST_HANG' if hang else ''),
        'compiler.c.extra_flags': '-DuECC_OPTIMIZATION_LEVEL=2 -DuECC_SUPPORTS_secp160r1=0 -DuECC_SUPPORTS_secp192r1=0 -DuECC_SUPPORTS_secp224r1=0 -DuECC_SUPPORTS_secp256k1=0',
        'recipe.objcopy.uf2.pattern': '/bin/true', 'recipe.objcopy.zip.pattern': '/bin/true'}
    cmd = [root/'toolchain/cli/arduino-cli', 'compile', '--fqbn', 'Seeeduino:nrf52:xiaonRF52840:softdevice=s140v6,debug=l0',
           '--build-path', path/'build', '--jobs', '0', '--warnings', 'default']
    for key, value in properties.items():
        cmd += ['--build-property', f'{key}={value}']
    log = open(path/'build.log', 'w')
    return subprocess.Popen([str(c) for c in cmd+[sketch]], env=env, stdout=log, stderr=subprocess.STDOUT)

def build():
    out.mkdir(parents=True, exist_ok=True)
    update_ble.ensure_key(root/'libraries/PanelLink/src/UpdateKey.h')
    loader = build_loader()
    if len(loader) > 0x1000:
        raise SystemExit('Loader too large')
    jobs = {name: start_slot(name) for name in SLOTS}
    for name, job in jobs.items():
        if job.wait():
            raise SystemExit((out/name/'build.log').read_text()[-6000:])
    version = re.search(r'kVersion="([^"]+)"', (sketch/'RadioModule.ino').read_text()).group(1)
    key, images = update_ble.load_key(), {}
    for number, name in enumerate(SLOTS, 1):
        elf, binary = out/name/'build/RadioModule.ino.elf', out/name/'program.bin'
        run(gcc/'arm-none-eabi-objcopy', '-O', 'binary', elf, binary)
        images[name] = binary.read_bytes()
        if len(images[name]) > SLOT_SIZE:
            raise SystemExit('Program too large')
        (out/f'module-{name}.c6up').write_bytes(update_ble.package(images[name], 'radio_module', version, key, number))
    full = loader.ljust(SLOTS['a']-LOADER, b'\xff')+images['a']
    (out/'full.bin').write_bytes(full)
    run(gcc/'arm-none-eabi-objcopy', '-I', 'binary', '-O', 'ihex', f'--change-addresses={LOADER:#x}', out/'full.bin', out/'full.hex')
    run(nrfutil, 'dfu', 'genpkg', '--dev-type', '0x0052', '--sd-req', '0x0123', '--application', out/'full.hex', out/'full.zip', stdout=subprocess.DEVNULL)
    print(f'Radio module {version}: loader {len(loader)} B, program {len(images["a"])} B of {SLOT_SIZE} B')

def find_port(bootloader):
    from serial.tools import list_ports
    ports = [p for p in list_ports.comports() if p.vid in (0x239A, 0x2886)]
    if len(ports) > 1:
        raise SystemExit('Connect only one XIAO nRF52840')
    if ports and (ports[0].vid == 0x2886 and ports[0].pid < 0x8000) == bootloader:
        return ports[0].device

def wait_port(bootloader, seconds):
    for _ in range(seconds*10):
        if port := find_port(bootloader):
            time.sleep(1)
            return port
        time.sleep(0.1)

def flash():
    """Enters the bootloader by itself; double-click RST when that fails."""
    import serial
    for _ in range(4):
        if find_port(True):
            break
        port = wait_port(False, 8)
        if not port:
            continue
        try:  # opening at 1200 baud and dropping DTR asks for the bootloader
            with serial.Serial(port, 1200) as link:
                time.sleep(0.5)
                link.dtr = False
        except OSError:
            pass
        wait_port(True, 5)
    port = wait_port(True, 1)
    if not port:
        raise SystemExit('Kliknij dwa razy szybko RST na module i uruchom ponownie.')
    run(nrfutil, 'dfu', 'serial', '-pkg', out/'full.zip', '-p', port, '-b', '115200', '--singlebank')
    print('Program running' if wait_port(False, 10) else 'The program did not start')

if __name__ == '__main__':
    flash() if sys.argv[1:] == ['flash'] else build()
