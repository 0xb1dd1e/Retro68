import hashlib
import importlib.util
import json
from pathlib import Path
import struct
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / 'beos-cxx.py'
SPEC = importlib.util.spec_from_file_location('beos_cxx', SCRIPT)
WRAPPER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(WRAPPER)


def make_pef_import(provider, symbol, symbol_class):
    strings = (provider + '\0' + symbol + '\0').encode()
    loader_strings_offset = 56 + 24 + 4
    symbol_name_offset = len(provider.encode()) + 1
    loader_size = loader_strings_offset + len(strings)
    info = struct.pack(
        '>14I', 0xffffffff, 0, 0xffffffff, 0, 0xffffffff, 0,
        1, 1, 0, 0, loader_strings_offset, loader_size, 0, 0)
    library = struct.pack('>5IBBH', 0, 0, 0, 1, 0, 0, 0, 0)
    imported_symbol = struct.pack(
        '>I', (symbol_class << 24) | symbol_name_offset)
    loader = info + library + imported_symbol + strings
    header = struct.pack(
        '>4s4s4sIIIIIHHI', b'Joy!', b'peff', b'pwpc', 1, 0, 0, 0, 0,
        1, 0, 0)
    section = struct.pack(
        '>iIIIII4B', 0, 0, len(loader), len(loader), len(loader), 68,
        4, 0, 0, 0)
    return header + section + loader


class PEFImportClassTests(unittest.TestCase):
    def test_reads_data_import_class_and_provider(self):
        with tempfile.NamedTemporaryFile() as temporary:
            temporary.write(make_pef_import('libbe.so', 'be_app', 1))
            temporary.flush()
            self.assertEqual(WRAPPER.pef_imports(temporary.name),
                             [('libbe.so', 1, 'be_app')])

    def test_rejects_converter_class_mismatch(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            sdk = root / 'sdk'
            sdk.mkdir()
            (sdk / 'native-import-bindings.json').write_text(json.dumps({
                'format': 1,
                'bindings': [{
                    'mw_symbol': 'be_app', 'provider': 'libbe.so', 'class': 1,
                }],
            }))
            pef = root / 'stale.pef'
            pef.write_bytes(make_pef_import('libbe.so', 'be_app', 2))
            with self.assertRaisesRegex(RuntimeError, 'requires libbe.so/1'):
                WRAPPER.verify_pef_import_bindings(pef, sdk)


class SDKIntegrityTests(unittest.TestCase):
    def test_rejects_changed_header_provider_or_export(self):
        for fault in (None, 'header', 'provider', 'class'):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as temporary:
                sdk = Path(temporary)
                (sdk / 'include').mkdir()
                (sdk / 'include/Example.h').write_text('extern int foo();')
                digest = hashlib.sha256((sdk / 'include/Example.h').read_bytes()).hexdigest()
                binding = {'header': 'Example.h', 'mw_symbol': 'foo__Fv',
                           'provider': 'libbe.so', 'provider_sha256': 'a' * 64,
                           'class': 2, 'architecture': 'pwpc',
                           'prepared_header_sha256': digest}
                library = {'sha256': 'a' * 64, 'exports': [
                    {'name': 'foo__Fv', 'class': 2, 'architecture': 'pwpc'}]}
                if fault == 'header':
                    (sdk / 'include/Example.h').write_text('extern int bar();')
                elif fault == 'provider':
                    library['sha256'] = 'b' * 64
                elif fault == 'class':
                    library['exports'][0]['class'] = 1
                (sdk / 'native-import-bindings.json').write_text(json.dumps(
                    {'bindings': [binding]}))
                (sdk / 'native-exports.json').write_text(json.dumps(
                    {'libraries': {'libbe.so': library}}))
                if fault:
                    with self.assertRaises(RuntimeError):
                        WRAPPER.verify_sdk_bindings(sdk)
                else:
                    WRAPPER.verify_sdk_bindings(sdk)


if __name__ == '__main__':
    unittest.main()
