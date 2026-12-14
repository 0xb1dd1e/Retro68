import contextlib
import importlib.util
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest import mock


SCRIPT = Path(__file__).resolve().parents[1] / 'gen-mw-symbols.py'
SPEC = importlib.util.spec_from_file_location('gen_mw_symbols', SCRIPT)
GEN = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(GEN)


class SymbolManifestTests(unittest.TestCase):
    def write_manifest(self, path, libraries):
        path.write_text(json.dumps({'format': 1, 'libraries': libraries}))
        return path

    def test_reports_duplicate_exact_export_providers(self):
        export = {'name': 'shared_export', 'class': 2, 'member': 'lib.so'}
        libraries = {
            'libbe.so': {'sha256': 'a' * 64, 'exports': [export]},
            'libroot.so': {'sha256': 'b' * 64, 'exports': [export]},
        }
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            manifest = self.write_manifest(root / 'exports.json', libraries)
            output = io.StringIO()
            with mock.patch.object(GEN.rewriter.mw, 'demangle',
                                   return_value='Shared::call (void)'), \
                    contextlib.redirect_stderr(output):
                result = GEN.main(['gen-mw-symbols.py', str(root / 'symbols.txt'),
                                   '--manifest', str(manifest)])

            self.assertEqual(result, 0)
            self.assertIn('exact exports occur in multiple providers', output.getvalue())
            self.assertIn('signature/symbol pairs have multiple providers',
                          output.getvalue())
            self.assertEqual(len((root / 'symbols.txt').read_text().splitlines()), 2)

    def test_preserves_distinct_symbols_that_normalize_to_one_signature(self):
        libraries = {
            'libbe.so': {'sha256': 'a' * 64, 'exports': [
                {'name': 'long_form', 'class': 2, 'member': 'libbe.so'}]},
            'libroot.so': {'sha256': 'b' * 64, 'exports': [
                {'name': 'unsigned_form', 'class': 2, 'member': 'libroot.so'}]},
        }
        demangled = {
            'long_form': 'Foo::method (long unsigned)',
            'unsigned_form': 'Foo::method (unsigned long)',
        }
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            manifest = self.write_manifest(root / 'exports.json', libraries)
            output = io.StringIO()
            with mock.patch.object(GEN.rewriter.mw, 'demangle',
                                   side_effect=demangled.get), \
                    contextlib.redirect_stderr(output):
                result = GEN.main(['gen-mw-symbols.py', str(root / 'symbols.txt'),
                                   '--manifest', str(manifest)])

            self.assertEqual(result, 0)
            self.assertIn('signatures have distinct MW candidates', output.getvalue())
            lines = (root / 'symbols.txt').read_text().splitlines()
            self.assertEqual(len(lines), 2)
            self.assertEqual(lines[0].split('\t', 1)[0], lines[1].split('\t', 1)[0])
            self.assertNotEqual(lines[0].split('\t')[1], lines[1].split('\t')[1])


if __name__ == '__main__':
    unittest.main()
