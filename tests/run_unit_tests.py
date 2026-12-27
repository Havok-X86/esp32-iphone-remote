"""Build/run pure panel and routing tests without touching hardware."""
from pathlib import Path
import shutil
from concurrent.futures import ThreadPoolExecutor
import subprocess
import sys
root=Path(__file__).resolve().parents[1]
compiler=shutil.which('clang++') or shutil.which('g++')
if not compiler: raise SystemExit('C++ compiler not found')
names=['consumer_control_test','routing_test','panel_model_test','panel_protocol_test','volume_knob_test','update_header_test','lamp_effects_test','phone_reset_test','key_hold_test','key2_volume_test','call_guard_test','panel_link_test','radio_module_test','volume_route_test']
def check(name):
    binary=root/'build'/name
    subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-I'+str(root/'libraries/PanelLink/src'),str(root/'tests'/f'{name}.cpp'),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
with ThreadPoolExecutor() as pool: list(pool.map(check,names))
subprocess.run([sys.executable,str(root/'tests/test_remote.py')],check=True)
subprocess.run([sys.executable,str(root/'tests/test_update.py')],check=True)
subprocess.run([sys.executable,str(root/'tests/test_emulator.py')],check=True)
subprocess.run([sys.executable,str(root/'tests/test_solder_plan.py')],check=True)
print('PASS: all host unit tests')
