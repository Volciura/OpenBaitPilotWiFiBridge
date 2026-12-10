"""Compile and exercise the actual STM32 transport routing on the host."""
from pathlib import Path
import os
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
fw = root / 'firmware/main'
with tempfile.TemporaryDirectory() as tmp:
    executable = str(Path(tmp) / 'test_obp')
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-Wall', '-Wextra', '-Werror',
                    '-I' + str(fw), str(root / 'tests/test_obp_transport.c'),
                    *[str(fw / name) for name in ['obp_transport.c', 'kframe.c', 'mavcrc.c']],
                    '-o', executable], check=True)
    subprocess.run([executable], check=True)
print('PASS: opaque STM32 bytes, split management frames, sonar framing, empty input')
