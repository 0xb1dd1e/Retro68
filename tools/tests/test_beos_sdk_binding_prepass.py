import importlib.util
from pathlib import Path
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / 'beos-sdk-binding-prepass.py'
SPEC = importlib.util.spec_from_file_location('beos_sdk_binding_prepass', SCRIPT)
PREPASS = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PREPASS)


def declaration(**overrides):
    row = {
        'external': True,
        'inline': False,
        'has_body': False,
        'weak': False,
        'template': False,
        'kind': 'function',
        'mangled': '_Z3foov',
        'signature_keys': ['foo()'],
    }
    row.update(overrides)
    return row


def inventory(*exports):
    return {'libraries': {
        provider: {'sha256': 'a' * 64, 'exports': symbols}
        for provider, symbols in exports
    }}


class ResolveDeclarationTests(unittest.TestCase):
    def test_attribute_is_only_needed_when_gcc_and_mw_names_differ(self):
        self.assertFalse(PREPASS.needs_import_attribute(
            declaration(mangled='readv')))
        self.assertTrue(PREPASS.needs_import_attribute(
            declaration(mangled='_Z4readvPKv')))

    def test_resolves_unique_signature_to_exact_manifest_provider(self):
        exports = [{'name': 'foo__Fv', 'class': 2, 'architecture': 'pwpc',
                    'member': 'libbe.so'}]
        inv = inventory(('libbe.so', exports))
        result, reason = PREPASS.resolve_declaration(
            declaration(), {'foo()': [('foo__Fv', 'libbe.so')]}, inv)
        self.assertEqual(reason, '')
        self.assertEqual(result[0], 'foo__Fv')
        self.assertEqual(result[1][0]['provider'], 'libbe.so')

    def test_preserves_duplicate_provider_candidates(self):
        symbol = {'name': 'foo__Fv', 'class': 2, 'architecture': 'pwpc',
                  'member': 'libbe.so'}
        inv = inventory(('libbe.so', [symbol]),
                        ('libroot.so', [dict(symbol, member='libroot.so')]))
        result, reason = PREPASS.resolve_declaration(
            declaration(), {'foo()': [('foo__Fv', 'libbe.so'),
                                      ('foo__Fv', 'libroot.so')]}, inv)
        self.assertEqual(reason, '')
        self.assertEqual({row['provider'] for row in result[1]},
                         {'libbe.so', 'libroot.so'})

    def test_rejects_different_mw_names_for_same_signature(self):
        result, reason = PREPASS.resolve_declaration(
            declaration(), {'foo()': [('foo__Fv', 'libbe.so'),
                                      ('other__Fv', 'libroot.so')]},
            inventory(('libbe.so', []), ('libroot.so', [])))
        self.assertIsNone(result)
        self.assertEqual(reason, 'ambiguous normalized export signature')

    def test_rejects_inline_or_defined_declarations(self):
        for row in (declaration(inline=True), declaration(has_body=True),
                    declaration(weak=True), declaration(template=True),
                    declaration(external=False)):
            with self.subTest(row=row):
                result, reason = PREPASS.resolve_declaration(
                    row, {'foo()': [('foo__Fv', 'libbe.so')]},
                    inventory(('libbe.so', [{'name': 'foo__Fv', 'class': 2,
                                             'architecture': 'pwpc'}])))
                self.assertIsNone(result)
                self.assertEqual(reason,
                                 'inline, defined, weak, or template declaration')

    def test_data_import_requires_exact_data_class_export(self):
        row = declaration(kind='data', mangled='be_app')
        inv = inventory(('libbe.so', [{'name': 'be_app', 'class': 1,
                                       'architecture': 'pwpc'}]))
        result, reason = PREPASS.resolve_declaration(row, {}, inv)
        self.assertEqual(reason, '')
        self.assertEqual(result[0], 'be_app')
        wrong_class = inventory(('libbe.so', [{'name': 'be_app', 'class': 2,
                                               'architecture': 'pwpc'}]))
        result, reason = PREPASS.resolve_declaration(row, {}, wrong_class)
        self.assertIsNone(result)
        self.assertEqual(reason, 'no exact pwpc data export')

    def test_static_data_resolves_scoped_name_and_requires_data_class(self):
        row = declaration(kind='data', mangled='_ZN12media_source4nullE',
                          signature_keys=['media_source::null'])
        database = {'media_source::null': [('null__12media_source', 'libmedia.so')]}
        for symbol_class in (1, 2):
            inv = inventory(('libmedia.so', [{
                'name': 'null__12media_source', 'class': symbol_class,
                'architecture': 'pwpc',
            }]))
            result, reason = PREPASS.resolve_declaration(row, database, inv)
            if symbol_class == 1:
                self.assertEqual(result[0], 'null__12media_source')
            else:
                self.assertIsNone(result)
                self.assertEqual(reason, 'no exact pwpc data export')

    def test_c_function_uses_only_an_exact_tvector_export(self):
        row = declaration(mangled='readv', signature_keys=['readv'])
        inv = inventory(('libroot.so', [{
            'name': 'readv', 'class': 2, 'architecture': 'pwpc',
            'member': 'libroot.so',
        }]))
        result, reason = PREPASS.resolve_declaration(row, {}, inv)
        self.assertEqual(reason, '')
        self.assertEqual(result[0], 'readv')
        self.assertEqual(result[1][0]['provider'], 'libroot.so')

        wrong_name = inventory(('libroot.so', [{
            'name': 'readv64', 'class': 2, 'architecture': 'pwpc',
            'member': 'libroot.so',
        }]))
        result, reason = PREPASS.resolve_declaration(row, {}, wrong_name)
        self.assertIsNone(result)
        self.assertEqual(reason, 'no exact pwpc TVector export')


class DeclarationInsertionTests(unittest.TestCase):
    def test_finds_semicolon_after_nested_declarators_and_comments(self):
        data = b'void f(int (*callback)(int, int)) /* ; */;'
        self.assertEqual(data[PREPASS.find_semicolon(data, 0)], ord(';'))

    def test_does_not_insert_into_a_definition(self):
        self.assertIsNone(PREPASS.find_semicolon(b'void f() { return; }', 0))

    def test_scan_prelude_supplies_common_and_header_specific_context(self):
        common = PREPASS.scan_prelude('drivers/USB_spec.h')
        self.assertIn('#include <SupportDefs.h>', common)
        driver = PREPASS.scan_prelude('drivers/tty/barrier.h')
        self.assertIn('#include <drivers/KernelExport.h>', driver)
        tty = PREPASS.scan_prelude('drivers/tty/tty.h')
        self.assertIn('#include <drivers/tty/dd.h>', tty)
        shelf = PREPASS.scan_prelude('interface/Shelf.h')
        sound = PREPASS.scan_prelude('media/SoundPlayer.h')
        for prelude in (common, shelf, sound):
            self.assertIn('#include <SupportDefs.h>', prelude)
            self.assertNotIn('class _TContainerViewFilter_;', prelude)
            self.assertNotIn('class _SoundPlayNode;', prelude)
            self.assertNotIn('class exception {', prelude)


if __name__ == '__main__':
    unittest.main()
