import importlib.util
import io
from pathlib import Path
import struct
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from unittest import mock


SCRIPT = Path(__file__).resolve().parents[1] / 'mw-rewrite.py'
SPEC = importlib.util.spec_from_file_location('mw_rewrite_tested', SCRIPT)
REWRITER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(REWRITER)


def make_undefined_xcoff(name):
    encoded = name.encode() + b'\0'
    name_field = struct.pack('>II', 0, 4)
    symbol = name_field + struct.pack('>IhHBB', 0, 0, 0, 0, 0)
    string_table = struct.pack('>I', 4 + len(encoded)) + encoded
    header = struct.pack('>HHIIIHH', 0x01df, 0, 0, 20, 1, 0, 0)
    return header + symbol + string_table


class RewriteAmbiguityTests(unittest.TestCase):
    def run_rewrite(self, strict):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / 'ambiguous.o'
            output = root / 'rewritten.o'
            database = root / 'symbols.txt'
            source_bytes = make_undefined_xcoff('_ZN3Foo4callEi')
            source.write_bytes(source_bytes)
            database.write_text(
                'Foo::call(int)\tCall__3FooFi\tlibbe.so\n'
                'Foo::call(int)\tOtherCall__3FooFi\tlibbe.so\n')
            stdout, stderr = io.StringIO(), io.StringIO()
            args = ['mw-rewrite.py', str(source), str(output),
                    '--database', str(database)]
            if strict:
                args.append('--strict')
            with mock.patch.object(REWRITER, 'demangle_itanium',
                                   return_value='Foo::call(int)'), \
                    redirect_stdout(stdout), redirect_stderr(stderr):
                result = REWRITER.main(args)
            output_bytes = output.read_bytes() if output.exists() else None
            return result, output_bytes, source_bytes, stdout.getvalue(), stderr.getvalue()

    def test_ambiguous_signature_is_left_unchanged_by_default(self):
        result, output_bytes, source_bytes, _stdout, stderr = self.run_rewrite(strict=False)
        self.assertEqual(result, 0)
        self.assertIn('ambiguous MW matches', stderr)
        self.assertEqual(output_bytes, source_bytes)
        symbol = REWRITER.Xcoff(output_bytes).symbols()[0]
        self.assertEqual(symbol.name, '_ZN3Foo4callEi')

    def test_strict_rewrite_fails_on_ambiguous_signature(self):
        result, output_bytes, _source, _stdout, stderr = self.run_rewrite(strict=True)
        self.assertEqual(result, 1)
        self.assertIn('ambiguous MW matches', stderr)
        self.assertIsNone(output_bytes)


if __name__ == '__main__':
    unittest.main()
