#!/usr/bin/env python3
"""Host-only update regressions: synthetic images, temporary packaging, real ota.c with ESP-IDF stubs.

No firmware build, serial access, GUI, esptool, network or prebuilt firmware is required.
"""
import hashlib
import importlib.machinery
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import types
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
PROJECT = 'openbaitpilot_wifi_bridge'
VERSION = '0.22.0-obp1'


def load(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    module = importlib.util.module_from_spec(spec)
    loader.exec_module(module)
    return module


PACKAGE = load('obp_make_update', ROOT / 'tools/make_update.py')
EXE = load('obp_make_exe', ROOT / 'tools/flasher/make_exe.py')
# Import the actual GUI module without requiring Tk or creating a window.
tk = types.ModuleType('tkinter')
tk.filedialog = types.ModuleType('filedialog')
tk.ttk = types.ModuleType('ttk')
with patch.dict(sys.modules, {'tkinter': tk}):
    FLASHER = load('obp_flasher', ROOT / 'tools/flasher/kogger_wifi_flasher.pyw')


def image(project=PROJECT, chip=5):
    """Descriptor/hash fixture for the host preflight checks; it is not executable firmware."""
    data = bytearray(384)
    data[0] = 0xE9
    data[23] = 1
    struct.pack_into('<H', data, 12, chip)
    struct.pack_into('<I', data, 32, 0xABCD5432)
    data[48:48 + len(VERSION)] = VERSION.encode()
    data[80:80 + len(project)] = project.encode()
    data[-32:] = hashlib.sha256(data[:-32]).digest()
    return bytes(data)


class ImageTests(unittest.TestCase):
    def reject(self, data):
        for validator in (PACKAGE.inspect, FLASHER.inspect_image):
            with self.subTest(validator=validator.__name__):
                with self.assertRaises(ValueError):
                    validator(data)

    def test_current_project_matches_build_and_is_accepted(self):
        cmake = (ROOT / 'firmware/CMakeLists.txt').read_text()
        self.assertEqual(re.search(r'project\((\w+)\)', cmake).group(1), PROJECT)
        self.assertEqual(PACKAGE.inspect(image()), (VERSION, PROJECT))
        self.assertEqual(FLASHER.inspect_image(image()), VERSION)

    def test_upstream_and_unrelated_projects_are_refused(self):
        for project in ('headunit_wifi_bridge', 'unrelated_firmware'):
            with self.subTest(project=project):
                self.reject(image(project))

    def test_other_chip_is_refused(self):
        self.reject(image(chip=2))

    def test_invalid_header_and_descriptor_are_refused(self):
        for offset in (0, 32):
            bad = bytearray(image())
            bad[offset] ^= 1
            bad[-32:] = hashlib.sha256(bad[:-32]).digest()
            self.reject(bytes(bad))
        self.reject(b'not firmware')

    def test_missing_or_invalid_hash_is_refused(self):
        for offset in (23, 320, 383):
            bad = bytearray(image())
            bad[offset] ^= 1
            self.reject(bytes(bad))

    def test_packaging_uses_current_application_filename(self):
        with tempfile.TemporaryDirectory() as tmp:
            build, out = Path(tmp) / 'build', Path(tmp) / 'out'
            build.mkdir()
            (build / (PROJECT + '.bin')).write_bytes(image())
            subprocess.run([sys.executable, str(ROOT / 'tools/make_update.py'),
                            '--build', str(build), '--out', str(out)], check=True,
                           stdout=subprocess.PIPE, text=True)
            self.assertEqual([p.name for p in out.iterdir()], ['OpenBaitPilot_' + VERSION + '.ufww'])
            self.assertEqual((out / ('OpenBaitPilot_' + VERSION + '.ufww')).read_bytes(), image())

    def test_parts_exclude_the_application(self):
        with tempfile.TemporaryDirectory() as tmp:
            build, out = Path(tmp) / 'build', Path(tmp) / 'parts'
            build.mkdir()
            parts = {'bootloader.bin': '0x0', 'partition-table.bin': '0x8000', 'ota_data_initial.bin': '0xf000'}
            for name in parts:
                (build / name).write_bytes(name.encode())
            (build / (PROJECT + '.bin')).write_bytes(image())
            args = '--flash_mode dio --flash_freq 80m --flash_size 4MB\n'
            args += ''.join(f'{offset} {name}\n' for name, offset in parts.items())
            args += '0x20000 ' + PROJECT + '.bin\n'
            (build / 'flash_args').write_text(args)
            subprocess.run([sys.executable, str(ROOT / 'tools/flasher/make_parts.py'),
                            '--build', str(build), '--out', str(out)], check=True,
                           stdout=subprocess.PIPE, text=True)
            manifest = json.loads((out / 'manifest.json').read_text())
            self.assertEqual(manifest['app_offset'], '0x20000')
            self.assertEqual(set(manifest['files']), set(parts))
            self.assertFalse((out / (PROJECT + '.bin')).exists())
            for name, offset in parts.items():
                self.assertEqual(manifest['files'][name]['offset'], offset)
                self.assertEqual(manifest['files'][name]['sha256'], hashlib.sha256(name.encode()).hexdigest())

    def test_flasher_finds_version_suffix(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(EXE, 'DIST', tmp):
            for name in ('OpenBaitPilot_0.22.0-obp1.ufww', 'OpenBaitPilot_0.23.0-obp1.ufww',
                         'KoggerWiFi_9.99.0.ufww', 'OpenBaitPilot_invalid.ufww'):
                (Path(tmp) / name).write_bytes(b'')
            self.assertEqual(Path(EXE.newest_ufww()).name, 'OpenBaitPilot_0.23.0-obp1.ufww')


class OtaTests(unittest.TestCase):
    def test_real_ota_finalization_and_recovery(self):
        compiler = os.environ.get('CC') or next((shutil.which(c) for c in ('cc', 'gcc', 'clang') if shutil.which(c)), None)
        self.assertIsNotNone(compiler, 'A host C compiler is required; OTA checks are never silently skipped')
        with tempfile.TemporaryDirectory() as tmp:
            include = Path(tmp)
            for name in ('esp_app_desc.h', 'esp_app_format.h', 'esp_log.h', 'esp_ota_ops.h',
                         'esp_system.h', 'esp_timer.h', 'sdkconfig.h', 'freertos/FreeRTOS.h', 'freertos/task.h'):
                header = include / name
                header.parent.mkdir(parents=True, exist_ok=True)
                header.write_text('#include "ota_host_stubs.h"\n')
            exe = include / 'test_ota'
            subprocess.run([compiler, '-std=c11', '-Wall', '-Wextra', '-Werror',
                            '-I' + str(include), '-I' + str(ROOT / 'tests'), '-I' + str(ROOT / 'firmware/main'),
                            str(ROOT / 'tests/test_ota.c'), str(ROOT / 'firmware/main/ota.c'), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == '__main__':
    unittest.main(verbosity=2)
