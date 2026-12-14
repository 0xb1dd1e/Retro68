import hashlib
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / 'beos-prepare-sdk.py'
SPEC = importlib.util.spec_from_file_location('beos_prepare_sdk', SCRIPT)
SDK = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(SDK)


class ImportBindingTests(unittest.TestCase):
    def make_sdk(self, root):
        headers = {
            'support/String.h': (
                'BString(const char *);\n'
                'virtual ~BString();\n'),
            'app/Message.h': (
                'BMessage();\n'
                'virtual ~BMessage();\n'
                'status_t AddInt32(const char *name, int32 val);\n'
                'status_t FindInt32(const char *name, int32 *value) const;\n'
                'status_t AddPoint(const char *name, BPoint a_point);\n'
                'status_t AddString(const char *name, const char *a_string);\n'
                'status_t AddString(const char *name, const BString& a_string);\n'),
            'storage/File.h': (
                'BFile(const char *path, uint32 open_mode);\n'
                'virtual ~BFile();\n'
                'bool IsReadable() const;\n'
                'virtual off_t Position() const;\n'),
            'storage/Node.h': 'status_t InitCheck() const;\n',
            'app/Application.h':
                'extern _IMPEXP_BE BApplication *be_app;\n',
        }
        source_hashes = {}
        for relative, text in headers.items():
            path = root / 'include' / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
            source_hashes['be/' + relative] = hashlib.sha256(text.encode()).hexdigest()
        (root / 'source-sha256.json').write_text(json.dumps(source_hashes))
        return headers, source_hashes

    @staticmethod
    def inventory(exports_by_name=None):
        exports_by_name = exports_by_name or {}
        exports = []
        for item in SDK.REVIEWED_IMPORTS:
            exports.extend(exports_by_name.get(item['mw_symbol'], [{
                'name': item['mw_symbol'], 'class': item.get('class', 2),
                'architecture': 'pwpc', 'member': 'libbe.so'}]))
        return {'libraries': {'libbe.so': {
            'sha256': 'a' * 64, 'exports': exports}}}

    def test_marks_only_reviewed_exact_manifest_exports_and_records_provenance(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            _, source_hashes = self.make_sdk(root)
            SDK.apply_reviewed_import_bindings(root, self.inventory())

            bindings = json.loads((root / 'native-import-bindings.json').read_text())
            self.assertEqual(bindings['format'], 1)
            self.assertEqual(len(bindings['bindings']), len(SDK.REVIEWED_IMPORTS))
            for binding in bindings['bindings']:
                self.assertEqual(binding['provider'], 'libbe.so')
                self.assertEqual(binding['provider_sha256'], 'a' * 64)
                expected_class = next(item.get('class', 2)
                                      for item in SDK.REVIEWED_IMPORTS
                                      if item['mw_symbol'] == binding['mw_symbol'])
                self.assertEqual(binding['class'], expected_class)
                self.assertEqual(binding['class_name'],
                                 SDK.PEF_EXPORT_CLASSES[expected_class])
                self.assertEqual(binding['source_header_sha256'],
                                 source_hashes['be/' + binding['header']])
                prepared_header = root / 'include' / binding['header']
                self.assertEqual(
                    binding['prepared_header_sha256'],
                    hashlib.sha256(prepared_header.read_bytes()).hexdigest())
                text = prepared_header.read_text()
                self.assertIn('RETRO68_BEOS_MW_IMPORT("%s")' % binding['mw_symbol'], text)

    def test_rejects_duplicate_or_wrong_class_exports(self):
        symbol = SDK.REVIEWED_IMPORTS[0]['mw_symbol']
        for candidates in (
                [{'name': symbol, 'class': 2, 'architecture': 'pwpc',
                  'member': 'libbe.so'}] * 2,
                [{'name': symbol, 'class': 1, 'architecture': 'pwpc',
                  'member': 'libbe.so'}]):
            with self.subTest(candidates=candidates), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                self.make_sdk(root)
                with self.assertRaisesRegex(ValueError, 'Expected one unique pwpc tvector export'):
                    SDK.apply_reviewed_import_bindings(
                        root, self.inventory({symbol: candidates}))

    def test_rejects_same_export_in_multiple_providers(self):
        item = SDK.REVIEWED_IMPORTS[0]
        symbol = item['mw_symbol']
        inventory = self.inventory()
        inventory['libraries']['libroot.so'] = {
            'sha256': 'b' * 64,
            'exports': [{'name': symbol, 'class': 2, 'architecture': 'pwpc',
                         'member': 'libroot.so'}],
        }
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            self.make_sdk(root)
            with self.assertRaisesRegex(ValueError, 'provider candidates: libbe.so, libroot.so'):
                SDK.apply_reviewed_import_bindings(root, inventory)

    def test_validates_data_exports_using_the_manifest_class(self):
        symbol = 'be_app'
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            self.make_sdk(root)
            inventory = self.inventory({symbol: [
                {'name': symbol, 'class': 1, 'architecture': 'pwpc',
                 'member': 'libbe.so'}]})
            SDK.apply_reviewed_import_bindings(root, inventory)
            bindings = json.loads((root / 'native-import-bindings.json').read_text())
            binding = next(item for item in bindings['bindings']
                           if item['mw_symbol'] == symbol)
            self.assertEqual(binding['class'], 1)
            self.assertEqual(binding['class_name'], 'data')
            self.assertEqual(binding['architecture'], 'pwpc')
            self.assertIn('RETRO68_BEOS_MW_IMPORT("be_app")',
                          (root / 'include/app/Application.h').read_text())

            wrong_class_root = root / 'wrong-class'
            self.make_sdk(wrong_class_root)
            with self.assertRaisesRegex(ValueError, 'Expected one unique pwpc data export'):
                SDK.apply_reviewed_import_bindings(
                    wrong_class_root,
                    self.inventory({symbol: [
                        {'name': symbol, 'class': 2, 'architecture': 'pwpc',
                         'member': 'libbe.so'}]}))

    def test_discovers_all_nested_shared_libraries_and_skips_sidecars(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / 'libbe.so').write_bytes(b'be')
            (root / 'libroot.so').write_bytes(b'root')
            nested = root / 'add-ons'
            nested.mkdir()
            (nested / 'libgame.so').write_bytes(b'game')
            (nested / 'libgame.so.patch').write_bytes(b'patch')
            found = SDK.discover_shared_libraries([root])
            self.assertEqual({provider for provider, _ in found},
                             {'libbe.so', 'libroot.so', 'libgame.so'})
            self.assertEqual(SDK.import_archive_name('libbe.so').as_posix(),
                             'libbe.a')
            self.assertEqual(SDK.import_archive_name('libroot.so').as_posix(),
                             'libroot-native.a')

    def test_disambiguates_duplicate_library_names_from_distinct_roots(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            first = root / 'r5' / 'lib'
            second = root / 'r5-addon' / 'lib'
            first.mkdir(parents=True)
            second.mkdir(parents=True)
            (first / 'libshared.so').write_bytes(b'one')
            (second / 'libshared.so').write_bytes(b'two')
            found = SDK.discover_shared_libraries([first, second])
            providers = [provider for provider, _ in found]
            self.assertEqual(len(providers), 2)
            self.assertEqual(len(set(providers)), 2)

    def test_sdk_include_paths_include_nested_kit_directories(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / 'include'
            nested = root / 'add-ons' / 'graphics'
            nested.mkdir(parents=True)
            paths = SDK.sdk_include_paths(root)
            self.assertIn(root, paths)
            self.assertIn(root / 'add-ons', paths)
            self.assertIn(nested, paths)

    def test_copies_local_posix_overlays_with_source_hashes(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / 'headers'
            include = root / 'sdk' / 'include'
            (source / 'posix/sys').mkdir(parents=True)
            (source / 'posix/be_setup.h').write_text('/* R5 setup */\n')
            (source / 'posix/dirent.h').write_text('/* R5 dirent */\n')
            (source / 'posix/size_t.h').write_text('/* R5 size_t */\n')
            (source / 'posix/termios.h').write_text('/* R5 termios */\n')
            (source / 'posix/sys/uio.h').write_text('/* R5 uio */\n')
            (source / 'posix/iovec.h').write_text('/* R5 iovec */\n')
            hashes = {}

            SDK.copy_posix_header_overlays(source, include, hashes)

            expected = {
                'posix/be_setup.h': 'be_setup.h',
                'posix/dirent.h': 'dirent.h',
                'posix/size_t.h': 'size_t.h',
                'posix/termios.h': 'termios.h',
                'posix/sys/uio.h': 'sys/uio.h',
                'posix/iovec.h': 'iovec.h',
            }
            for source_name, destination_name in expected.items():
                source_bytes = (source / source_name).read_bytes()
                destination = include / destination_name
                self.assertEqual(destination.read_bytes(), source_bytes)
                self.assertEqual(hashes[source_name],
                                 hashlib.sha256(source_bytes).hexdigest())

    def test_copies_ioctl_header_and_adds_exact_native_unistd_declaration(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / 'headers'
            (source / 'posix/sys').mkdir(parents=True)
            unistd_text = (
                '#ifndef _UNISTD_H\n#define _UNISTD_H\n'
                'extern int ioctl(int fd, unsigned long op, ...);\n'
                '#endif\n')
            ioctl_text = '/* captured sys ioctl declarations */\n'
            (source / 'posix/unistd.h').write_text(unistd_text)
            (source / 'posix/sys/ioctl.h').write_text(ioctl_text)
            include = root / 'prepared' / 'include'
            manifest = {}

            SDK.copy_posix_header_overlays(source, include, manifest)

            unistd_overlay = (include / 'unistd.h').read_text()
            self.assertIn('#include_next <unistd.h>', unistd_overlay)
            self.assertIn('#ifdef __cplusplus\nextern "C" {\n#endif',
                          unistd_overlay)
            self.assertIn('extern int ioctl(int fd, unsigned long op, ...);',
                          unistd_overlay)
            self.assertIn('extern "C" {\n#endif\nextern int ioctl',
                          unistd_overlay)
            ioctl_overlay = include / 'sys/ioctl.h'
            self.assertEqual(ioctl_overlay.read_text(), ioctl_text)
            self.assertEqual(
                manifest['posix/unistd.h'],
                hashlib.sha256((source / 'posix/unistd.h').read_bytes()).hexdigest())
            self.assertEqual(
                manifest['posix/sys/ioctl.h'],
                hashlib.sha256((source / 'posix/sys/ioctl.h').read_bytes()).hexdigest())

    def test_bebuild_adds_gcc_native_import_and_mwerks_new_compatibility(self):
        result = SDK.adapt_bebuild('#ifndef _BE_BUILD_H\n#define _BE_BUILD_H\n')
        self.assertIn('beos_mw_import(name)', result)
        self.assertIn('# include <new>', result)
        self.assertIn('using std::nothrow_t;', result)
        self.assertIn('using std::nothrow;', result)


class HeaderCompatibilityTests(unittest.TestCase):
    def test_shelf_adapter_adds_the_missing_filter_forward_declaration(self):
        adapted = SDK.adapt_shelf_header('class BDataIO;\n')
        self.assertEqual(adapted,
                         'class _TContainerViewFilter_;\nclass BDataIO;\n')

    def test_shelf_adapter_rejects_unrecognized_header(self):
        with self.assertRaisesRegex(ValueError, 'Unrecognized Shelf.h'):
            SDK.adapt_shelf_header('class BDataIo;\n')

    def test_soundplayer_adapter_keeps_exception_native_definition_gcc_opaque(self):
        original = ('class sound_error : public exception {\n'
                    'public:\n'
                    '    virtual ~sound_error() throw();\n'
                    '};')
        adapted = SDK.adapt_soundplayer_header(original + '\nclass BSound;\n')

        self.assertIn('#if defined(__GNUC__) && defined(__BEOS__)\n'
                      'class sound_error; /* Native exception ABI is unsupported by GCC. */\n'
                      '#else\n' + original + '\n#endif', adapted)
        self.assertIn('class _SoundPlayNode;\nclass BSound;', adapted)
        self.assertEqual(adapted.count(original), 1)

    def test_soundplayer_adapter_rejects_unrecognized_exception_declaration(self):
        with self.assertRaisesRegex(ValueError,
                                    'Unrecognized SoundPlayer.h sound_error declaration'):
            SDK.adapt_soundplayer_header(
                'class sound_error : public BException {};\nclass BSound;\n')

    def test_prepare_edits_only_writable_copies_of_raw_headers(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / 'captured-headers'
            files = {
                'be/BeBuild.h': (
                    '#ifndef _BE_BUILD_H\n#define _BE_BUILD_H\n'
                    '/* cpp kit */\n#define LEGACY_CPP 1\n'
                    '/* support kit */\n#endif\n'),
                'be/interface/Window.h':
                    'class _CEventPort_;\nclass BWindow : public BLooper {\n',
                'be/interface/Shelf.h': 'class BDataIO;\n',
                'be/media/SoundPlayer.h': (
                    'class sound_error : public exception {\n'
                    'public:\n    virtual ~sound_error() throw();\n};\n'
                    'class BSound;\n'),
                'posix/endian.h': '#define _BYTE_ORDER 4321\n',
            }
            original = {}
            for relative, contents in files.items():
                path = source / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(contents)
                path.chmod(0o444)
                original[relative] = path.read_bytes()

            destination = root / 'prepared-sdk'
            SDK.prepare(source, destination)

            for relative, contents in original.items():
                raw = source / relative
                self.assertEqual(raw.read_bytes(), contents)
                self.assertEqual(raw.stat().st_mode & 0o777, 0o444)
                if relative.startswith('be/'):
                    prepared = destination / 'include' / relative.removeprefix('be/')
                else:
                    continue
                self.assertTrue(prepared.stat().st_mode & 0o200,
                                '%s should be writable in the prepared SDK' % relative)
            self.assertIn('class _TContainerViewFilter_;',
                          (destination / 'include/interface/Shelf.h').read_text())
            self.assertIn('class _SoundPlayNode;\nclass BSound;',
                          (destination / 'include/media/SoundPlayer.h').read_text())
            self.assertIn('#if defined(__GNUC__) && defined(__BEOS__)\n'
                          'class sound_error;',
                          (destination / 'include/media/SoundPlayer.h').read_text())


if __name__ == '__main__':
    unittest.main()
