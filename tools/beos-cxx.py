#!/usr/bin/env python3
"""Compile and link BeOS C++ applications with the experimental ABI bridge.

Options before -- select the SDK and tools. Compiler arguments follow --.
Compilation uses compiler-emitted names by default; --rewrite-imports selects
the compatibility object rewrite. Use --compare-rewrite to report compatibility
path renames on a copy. Final links produce PEF files.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def verify_sdk_bindings(sdk):
    """Reject stale headers and bindings that no longer match exact exports."""
    path = sdk / 'native-import-bindings.json'
    if not path.is_file():
        return
    inventory = json.loads((sdk / 'native-exports.json').read_text())['libraries']
    exports = {provider: {(row.get('name'), row.get('class'), row.get('architecture'))
                          for row in library.get('exports', [])}
               for provider, library in inventory.items()}
    headers = {}
    for binding in json.loads(path.read_text()).get('bindings', []):
        relative = binding['header']
        if relative not in headers:
            headers[relative] = hashlib.sha256(
                (sdk / 'include' / relative).read_bytes()).hexdigest()
        if headers[relative] != binding.get('prepared_header_sha256'):
            raise RuntimeError('SDK binding header hash mismatch: %s; regenerate the SDK' % relative)
        for candidate in binding.get('providers') or [binding]:
            provider = candidate['provider']
            library = inventory.get(provider, {})
            if library.get('sha256') != candidate.get('provider_sha256'):
                raise RuntimeError('SDK binding provider hash mismatch: %s' % provider)
            if (binding['mw_symbol'], binding['class'], binding['architecture']) not in exports.get(provider, set()):
                raise RuntimeError('SDK binding has no exact export: %s in %s' %
                                   (binding['mw_symbol'], provider))


def verify_direct_import_support(common, work):
    """Reject compilers that silently ignore the native-import attribute."""
    source = work / 'beos-mw-import-capability.cpp'
    assembly = work / 'beos-mw-import-capability.s'
    symbol = 'retro68_beos_mw_import_capability__Fi'
    source.write_text(
        'extern int retro68_beos_mw_import_capability (int) '
        '__attribute__ ((beos_mw_import ("%s")));\n'
        'int call_capability_probe (int value) '
        '{ return retro68_beos_mw_import_capability (value); }\n' % symbol)
    result = subprocess.run(
        common + ['-Werror=attributes', '-S', str(source), '-o', str(assembly)],
        capture_output=True, text=True)
    if (result.returncode != 0 or not assembly.exists()
            or symbol not in assembly.read_text(errors='replace')):
        detail = result.stderr.strip()
        message = ('selected compiler does not emit explicit BeOS native import '
                   'names; use a GCC build with beos_mw_import support')
        if detail:
            message += ': ' + detail
        raise RuntimeError(message)


def pef_imports(path):
    """Read imported PEF symbol names, providers, and symbol classes."""
    data = Path(path).read_bytes()
    if len(data) < 40 or data[:8] != b'Joy!peff':
        raise RuntimeError('MakePEF output is not a PEF container')
    section_count = struct.unpack_from('>H', data, 32)[0]
    loader = None
    for index in range(section_count):
        offset = 40 + 28 * index
        if offset + 28 > len(data):
            raise RuntimeError('truncated PEF section table')
        section = struct.unpack_from('>iIIIII4B', data, offset)
        if section[6] == 4:
            start, size = section[5], section[4]
            if start > len(data) or size > len(data) - start:
                raise RuntimeError('invalid PEF loader section bounds')
            loader = data[start:start + size]
            break
    if loader is None or len(loader) < 56:
        raise RuntimeError('PEF output has no valid loader section')

    info = struct.unpack_from('>14I', loader, 0)
    library_count, symbol_count, strings_offset = info[6], info[7], info[10]
    libraries_end = 56 + 24 * library_count
    symbols_end = libraries_end + 4 * symbol_count
    if symbols_end > len(loader) or strings_offset > len(loader):
        raise RuntimeError('truncated PEF import table')
    strings = loader[strings_offset:]

    def get_string(offset):
        if offset >= len(strings):
            raise RuntimeError('invalid PEF import string offset')
        end = strings.find(b'\0', offset)
        if end < 0:
            raise RuntimeError('unterminated PEF import string')
        return strings[offset:end].decode('utf-8', errors='replace')

    result = []
    for index in range(library_count):
        row = struct.unpack_from('>5IBBH', loader, 56 + 24 * index)
        provider = get_string(row[0])
        count, first = row[3], row[4]
        if first > symbol_count or count > symbol_count - first:
            raise RuntimeError('invalid PEF import-library symbol range')
        for symbol_index in range(first, first + count):
            word = struct.unpack_from('>I', loader, libraries_end + 4 * symbol_index)[0]
            result.append((provider, word >> 24 & 0x7f,
                           get_string(word & 0xffffff)))
    return result


def verify_pef_import_bindings(path, sdk):
    """Ensure PEF imports retain the export class and provider in the SDK map."""
    bindings_path = Path(sdk) / 'native-import-bindings.json'
    if not bindings_path.is_file():
        return
    bindings = json.loads(bindings_path.read_text()).get('bindings', [])
    expected = {item['mw_symbol']: item for item in bindings}
    for provider, symbol_class, name in pef_imports(path):
        binding = expected.get(name)
        if binding is None:
            continue
        provider_candidates = binding.get('providers') or [binding]
        if (not any(candidate.get('provider') == provider
                    for candidate in provider_candidates)
                or symbol_class != binding['class']):
            raise RuntimeError(
                'PEF import %s has provider/class %s/%d; SDK manifest requires %s/%d'
                % (name, provider, symbol_class,
                   ','.join(candidate.get('provider', '?')
                            for candidate in provider_candidates),
                   binding['class']))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', required=True, type=Path)
    parser.add_argument('--toolchain', required=True, type=Path)
    parser.add_argument('--compiler', type=Path)
    parser.add_argument('--compiler-prefix', type=Path)
    parser.add_argument('--runtime-dir', type=Path)
    parser.add_argument('--make-pef', type=Path)
    parser.add_argument('--rewrite-imports', action='store_true',
                        help='rewrite XCOFF imports with mw-rewrite.py (compatibility mode)')
    parser.add_argument('--compare-rewrite', action='store_true',
                        help='report compatibility-path name changes on a copy')
    parser.add_argument('arguments', nargs=argparse.REMAINDER)
    config = parser.parse_args()
    args = config.arguments
    if args and args[0] == '--':
        args = args[1:]
    if config.compare_rewrite and config.rewrite_imports:
        parser.error('--compare-rewrite cannot be combined with --rewrite-imports')
    try:
        verify_sdk_bindings(config.sdk)
    except (OSError, ValueError, KeyError, RuntimeError) as error:
        parser.error(str(error))
    compiler = config.compiler or config.toolchain / 'bin/powerpc-be-beos-g++'
    prefix = config.toolchain.resolve()
    version = subprocess.run([str(compiler), '-dumpfullversion'], check=True,
                             capture_output=True, text=True).stdout.strip()
    if not version:
        version = subprocess.run([str(compiler), '-dumpversion'], check=True,
                                 capture_output=True, text=True).stdout.strip()
    if not version:
        parser.error('could not determine the compiler version')
    headers = prefix / 'powerpc-be-beos/include/c++' / version
    common = [str(compiler)]
    if config.compiler_prefix:
        common += ['-B' + str(config.compiler_prefix.resolve()) + '/']
    common += ['-mcpu=603e', '-fmetrowerks-abi', '-D__BEOS__', '-D__powerc', '-Dpowerc',
               '-Wno-multichar']
    for path in json.loads((config.sdk / 'includes.json').read_text()):
        common += ['-I', path]
    for path in (headers, headers / 'powerpc-be-beos', headers / 'backward',
                 prefix / 'powerpc-be-beos/include'):
        common += ['-isystem', str(path)]
    if any(flag in args for flag in ('-E', '--version')):
        return subprocess.run(common + args).returncode
    if not config.rewrite_imports:
        with tempfile.TemporaryDirectory(prefix='retro68-beos-probe-') as work:
            try:
                verify_direct_import_support(common, Path(work))
            except RuntimeError as error:
                parser.error(str(error))
    if any(flag in args for flag in ('-S', '-fsyntax-only')):
        return subprocess.run(common + args).returncode
    output = None
    if '-o' in args:
        index = args.index('-o')
        output = Path(args[index + 1])
        args = args[:index] + args[index + 2:]
    compile_only = '-c' in args
    shared = '-shared' in args
    args = [value for value in args if value != '-c']
    sources = [value for value in args if Path(value).suffix in ('.cc', '.cpp', '.cxx', '.C')]
    objects = [value for value in args if Path(value).suffix == '.o']
    flags = [value for value in args if value not in sources + objects]
    if compile_only and len(sources) != 1:
        parser.error('-c requires one C++ source')
    if not sources and not objects:
        parser.error('provide a C++ source or object file')
    rewriter = Path(__file__).with_name('mw-rewrite.py')
    env = dict(os.environ, CXXFILT=str(prefix / 'bin/powerpc-be-beos-c++filt'))
    with tempfile.TemporaryDirectory(prefix='retro68-beos-cxx-') as work:
        work = Path(work)
        rewritten = []
        for index, source in enumerate(sources + objects):
            original = Path(source)
            if source in sources:
                original = work / (str(index) + '.o')
                subprocess.run(common + flags + ['-c', source, '-o', str(original)], check=True)
            if not config.rewrite_imports:
                rewritten.append(str(original))
                if config.compare_rewrite:
                    comparison = work / (str(index) + '.rewrite-comparison.o')
                    subprocess.run([sys.executable, str(rewriter), str(original),
                                    str(comparison), '--database',
                                    str(config.sdk / 'mw-symbols.txt'), '--report'],
                                   env=env, check=True)
                continue
            destination = work / (str(index) + '.mw.o')
            subprocess.run([sys.executable, str(rewriter), str(original), str(destination),
                            '--database', str(config.sdk / 'mw-symbols.txt')], env=env, check=True)
            rewritten.append(str(destination))
        if compile_only:
            output = output or Path(sources[0]).with_suffix('.o')
            output.write_bytes(Path(rewritten[0]).read_bytes())
            return 0
        output = output or Path('a.out')
        libraries = ['-L' + str(config.sdk / 'lib')]
        if config.runtime_dir:
            libraries += ['-L' + str(config.runtime_dir)]
        libraries += ['-L' + str(prefix / 'powerpc-be-beos/lib'),
                      '-L' + str(prefix / 'lib/gcc/powerpc-be-beos' / version)]
        image = work / 'application.xcoff'
        link = common + rewritten + flags + libraries + ['-lbe']
        if shared:
            link += ['-lretrobeosinit', '-Wl,-e,beos_lib_init,-u,beos_lib_term,-bexpall,-bnogc']
        subprocess.run(link + ['-o', str(image)], check=True)
        make_pef = config.make_pef or prefix / 'bin/MakePEF'
        conversion = [str(make_pef)]
        if shared:
            conversion += ['-shared']
        subprocess.run(conversion + [str(image), '-o', str(output)], check=True)
        try:
            verify_pef_import_bindings(output, config.sdk)
        except RuntimeError as error:
            parser.error(str(error))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
