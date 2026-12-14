#!/usr/bin/env python3
"""Generate BeOS native-import declaration bindings from a prepared SDK.

This is an install-time prepass: it reads local SDK headers and exact PEF
exports, writes attributes only into the copied SDK, and keeps every unresolved
case in a generated report. No proprietary SDK source is required in Retro68.
"""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from collections import Counter


HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location('mw_rewrite', HERE / 'mw-rewrite.py')
MW_REWRITE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MW_REWRITE)

KIT_HEADERS = {
    'AppKit.h': ('app',),
    'DeviceKit.h': ('device', 'drivers'),
    'GameKit.h': ('game',),
    'InterfaceKit.h': ('interface',),
    'KernelKit.h': ('kernel',),
    'MailKit.h': ('mail',),
    'MediaKit.h': ('media',),
    'MidiKit.h': ('midi', 'midi2'),
    'NetKit.h': ('net',),
    'NetworkKit.h': ('net',),
    'OpenGLKit.h': ('opengl',),
    'StorageKit.h': ('storage',),
    'SupportKit.h': ('support',),
    'TranslationKit.h': ('translation',),
}


def run(command, **kwargs):
    return subprocess.run(command, **kwargs)


def build_plugin(compiler, host_cxx, destination, toolchain):
    plugin_dir = Path(subprocess.check_output(
        [str(compiler), '-print-file-name=plugin'], text=True).strip())
    plugin_include = plugin_dir / 'include'
    if not (plugin_include / 'gcc-plugin.h').is_file():
        version = subprocess.check_output(
            [str(compiler), '-dumpfullversion'], text=True).strip()
        plugin_include = (Path(toolchain) / 'lib/gcc/powerpc-be-beos' /
                          version / 'plugin/include')
    if not (plugin_include / 'gcc-plugin.h').is_file():
        raise ValueError('cross compiler has no GCC plugin headers: %s' % plugin_include)
    plugin = destination / 'beos.so'
    run([host_cxx, '-std=c++17', '-shared', '-fPIC', '-fno-rtti',
         '-I' + str(plugin_include), str(HERE / 'beos-sdk-decl-scan.cc'),
         '-o', str(plugin)], check=True)
    return plugin


def unit_command(compiler, plugin, output, source, sdk, toolchain,
                 compiler_prefix=None, header=None):
    includes = json.loads((sdk / 'includes.json').read_text())
    command = [str(compiler)]
    if compiler_prefix:
        command.append('-B' + str(compiler_prefix.resolve()) + '/')
    command += ['-mcpu=603e', '-fmetrowerks-abi', '-D__BEOS__',
                '-D__powerc', '-Dpowerc', '-Wno-multichar', '-H']
    if header.startswith('drivers/tty/'):
        # This private driver header uses the alternative-token words as macro
        # names, which is only accepted when GCC disables C++ operator names.
        command.append('-fno-operator-names')
    for include in includes:
        command.extend(['-I', include])
    version = subprocess.check_output(
        [str(compiler), '-dumpfullversion'], text=True).strip()
    cxx_headers = Path(toolchain) / 'powerpc-be-beos/include/c++' / version
    for include in (cxx_headers, cxx_headers / 'powerpc-be-beos',
                    cxx_headers / 'backward',
                    Path(toolchain) / 'powerpc-be-beos/include'):
        command.extend(['-isystem', str(include)])
    command += ['-fplugin=' + str(plugin),
                '-fplugin-arg-beos-output=' + str(output),
                '-fsyntax-only', str(source)]
    return command


def scan_prelude(header):
    lines = ['#include <SupportDefs.h>']
    if header.startswith('drivers/tty/'):
        lines.append('#include <drivers/KernelExport.h>')
    if header == 'drivers/tty/dd.h':
        lines.append('#include <drivers/tty/barrier.h>')
    if header == 'drivers/tty/tty.h':
        lines.extend(('#include <termios.h>', '#include <drivers/tty/str.h>',
                      '#include <drivers/tty/barrier.h>',
                      '#include <drivers/tty/dd.h>'))
    return '\n'.join(lines) + '\n'


def included_sdk_headers(stderr, include_root):
    paths = set()
    for line in stderr.splitlines():
        match = re.match(r'^\.+\s+(.*)$', line)
        if not match:
            continue
        candidate = Path(match.group(1).strip())
        try:
            paths.add(candidate.resolve().relative_to(include_root.resolve()).as_posix())
        except (OSError, ValueError):
            continue
    return paths


def scan_unit(sdk, compiler, plugin, header, toolchain, compiler_prefix, temporary):
    include_root = sdk / 'include'
    source = temporary / 'scan.cpp'
    output = temporary / 'declarations.tsv'
    source.write_text(scan_prelude(header) + '#include <%s>\n' % header)
    output.unlink(missing_ok=True)
    command = unit_command(compiler, plugin, output, source, sdk, toolchain,
                           compiler_prefix, header)
    result = run(command, capture_output=True, text=True)
    included = included_sdk_headers(result.stderr, include_root)
    if result.returncode:
        return None, included, result.stderr
    rows = []
    if output.exists():
        for line in output.read_text(errors='replace').splitlines():
            fields = line.split('\t')
            if len(fields) != 10:
                continue
            (path, kind, line_number, column, is_external, is_inline,
             has_body, weak, template, mangled) = fields
            try:
                relative = Path(path).resolve().relative_to(include_root.resolve()).as_posix()
                row = {
                    'header': relative,
                    'kind': kind,
                    'line': int(line_number),
                    'column': int(column),
                    'external': bool(int(is_external)),
                    'inline': bool(int(is_inline)),
                    'has_body': bool(int(has_body)),
                    'weak': bool(int(weak)),
                    'template': bool(int(template)),
                    'mangled': mangled,
                }
            except (OSError, ValueError, TypeError):
                continue
            rows.append(row)
    return rows, included, ''


def scan_sdk(sdk, compiler, plugin, toolchain, compiler_prefix, temporary):
    include_root = sdk / 'include'
    rows = []
    failures = []
    covered = set()
    checked = set()

    def try_header(header):
        if header in checked:
            return
        checked.add(header)
        parsed, included, error = scan_unit(
            sdk, compiler, plugin, header, toolchain, compiler_prefix, temporary)
        if parsed is None:
            failures.append({'header': header, 'diagnostic': error.strip()})
        else:
            covered.update(included)
            rows.extend(parsed)

    for kit_header, subdirs in KIT_HEADERS.items():
        if not (include_root / kit_header).is_file():
            continue
        before_failures = len(failures)
        try_header(kit_header)
        if len(failures) != before_failures:
            # A bad umbrella must not hide its kit. Try each physical header
            # independently and keep the successful units.
            for subdir in subdirs:
                directory = include_root / subdir
                if directory.is_dir():
                    for path in sorted(directory.rglob('*.h')):
                        try_header(path.relative_to(include_root).as_posix())

    for path in sorted(include_root.rglob('*.h')):
        relative = path.relative_to(include_root).as_posix()
        if relative not in covered and relative not in checked:
            try_header(relative)

    unique = {}
    for row in rows:
        key = (row['header'], row['line'], row['column'], row['kind'], row['mangled'])
        unique[key] = row
    return list(unique.values()), failures, len(checked)


def demangle_rows(rows, cxxfilt):
    names = [row['mangled'] for row in rows]
    if not names:
        return
    result = run([cxxfilt], input='\n'.join(names) + '\n',
                 capture_output=True, text=True, check=True)
    demangled = result.stdout.splitlines()
    if len(demangled) != len(rows):
        raise ValueError('c++filt returned a different number of declaration names')
    for row, name in zip(rows, demangled):
        row['demangled'] = name
        row['signature_keys'] = MW_REWRITE.signature_variants(name)


def export_providers(inventory, symbol, symbol_class):
    matches = []
    for provider, library in inventory.get('libraries', {}).items():
        for exported in library.get('exports', []):
            if (exported.get('name') == symbol
                    and exported.get('class') == symbol_class
                    and exported.get('architecture') == 'pwpc'):
                matches.append({
                    'provider': provider,
                    'provider_sha256': library.get('sha256'),
                    'member': exported.get('member'),
                    'architecture': 'pwpc',
                    'class': symbol_class,
                    'class_name': 'tvector' if symbol_class == 2 else 'data',
                })
    return matches


def resolve_declaration(row, database, inventory):
    if (not row['external'] or row['inline'] or row['has_body']
            or row['weak'] or row['template']):
        return None, 'inline, defined, weak, or template declaration'
    if row['kind'] == 'data':
        providers = export_providers(inventory, row['mangled'], 1)
        if providers:
            return (row['mangled'], providers), ''
        # Scoped static data has a GCC mangled name just like a member
        # function; resolve its fully qualified identity against data exports.
        if not row['mangled'].startswith('_Z'):
            return None, 'no exact pwpc data export'
    if row['kind'] == 'function' and not row['mangled'].startswith('_Z'):
        # C linkage already has a stable assembler spelling. Match only an
        # exact PEF TVector export; do not run these names through C++ signature
        # normalization.
        providers = export_providers(inventory, row['mangled'], 2)
        if providers:
            return (row['mangled'], providers), ''
        return None, 'no exact pwpc TVector export'
    names = set()
    for key in row.get('signature_keys', []):
        names.update(name for name, _provider in database.get(key, []))
    if not names:
        return None, 'no normalized export signature'
    if len(names) != 1:
        return None, 'ambiguous normalized export signature'
    symbol = next(iter(names))
    symbol_class = 1 if row['kind'] == 'data' else 2
    providers = export_providers(inventory, symbol, symbol_class)
    if not providers:
        return None, ('no exact pwpc data export' if symbol_class == 1
                      else 'no exact pwpc TVector export')
    return (symbol, providers), ''


def needs_import_attribute(row):
    # C linkage already produces the exact assembler spelling carried by the
    # manifest. The wrapper still validates these imports from binding records.
    return not (row['kind'] == 'function'
                and not row['mangled'].startswith('_Z'))


def find_semicolon(data, start):
    paren = bracket = brace = 0
    state = 'normal'
    index = start
    while index < len(data):
        current = data[index]
        following = data[index + 1] if index + 1 < len(data) else 0
        if state == 'line-comment':
            if current == 10:
                state = 'normal'
        elif state == 'block-comment':
            if current == 42 and following == 47:
                state = 'normal'
                index += 1
        elif state in ('string', 'char'):
            if current == 92:
                index += 1
            elif (state == 'string' and current == 34) or (state == 'char' and current == 39):
                state = 'normal'
        else:
            if current == 47 and following == 47:
                state = 'line-comment'
                index += 1
            elif current == 47 and following == 42:
                state = 'block-comment'
                index += 1
            elif current == 34:
                state = 'string'
            elif current == 39:
                state = 'char'
            elif current == 40:
                paren += 1
            elif current == 41:
                paren = max(0, paren - 1)
            elif current == 91:
                bracket += 1
            elif current == 93:
                bracket = max(0, bracket - 1)
            elif current == 123:
                if paren == 0 and bracket == 0 and brace == 0:
                    return None
                brace += 1
            elif current == 125:
                brace = max(0, brace - 1)
            elif current == 59 and paren == 0 and bracket == 0 and brace == 0:
                return index
        index += 1
    return None


def source_offset(data, line, column):
    starts = [0]
    starts.extend(index + 1 for index, value in enumerate(data) if value == 10)
    if line < 1 or line > len(starts):
        return None
    return min(starts[line - 1] + column - 1, len(data))


def apply_bindings(sdk, toolchain, compiler, host_cxx, compiler_prefix=None,
                   cxxfilt='c++filt'):
    sdk = Path(sdk).resolve()
    bindings_path = sdk / 'native-import-bindings.json'
    current = json.loads(bindings_path.read_text()) if bindings_path.is_file() else {
        'format': 1, 'bindings': []}
    existing = {entry['mw_symbol']: entry for entry in current.get('bindings', [])}
    inventory = json.loads((sdk / 'native-exports.json').read_text())
    database = MW_REWRITE.build_database_from_manifest(str(sdk / 'native-exports.json'))
    source_hashes = json.loads((sdk / 'source-sha256.json').read_text())

    with tempfile.TemporaryDirectory(prefix='beos-sdk-binding-prepass-') as temporary:
        temporary = Path(temporary)
        plugin = build_plugin(compiler, host_cxx, temporary, toolchain)
        rows, scan_failures, headers_attempted = scan_sdk(
            sdk, compiler, plugin, toolchain, compiler_prefix, temporary)
        demangle_rows(rows, cxxfilt)

    unresolved = []
    ineligible = []
    matched_exports = set()
    insertions = []
    new_bindings = []
    definitions = {row['mangled'] for row in rows
                   if row['kind'] == 'function' and row['has_body']}
    for row in rows:
        if row['external'] and row['mangled'] in definitions:
            ineligible.append({'header': row['header'], 'line': row['line'],
                               'mangled': row['mangled'],
                               'reason': 'declaration has an SDK header definition'})
            continue
        resolved, reason = resolve_declaration(row, database, inventory)
        if not resolved:
            if reason == 'inline, defined, weak, or template declaration':
                ineligible.append({key: row.get(key) for key in
                                   ('header', 'line', 'column', 'kind', 'mangled', 'demangled')}
                                  | {'reason': reason})
            elif row['mangled'].startswith('_Z') or row['kind'] == 'data':
                unresolved.append({key: row.get(key) for key in
                                   ('header', 'line', 'column', 'kind', 'mangled', 'demangled')}
                                  | {'reason': reason})
            continue
        symbol, providers = resolved
        matched_exports.add((symbol, 1 if row['kind'] == 'data' else 2))
        if symbol in existing:
            continue
        attribute_required = needs_import_attribute(row)
        if attribute_required:
            header = sdk / 'include' / row['header']
            data = header.read_bytes()
            start = source_offset(data, row['line'], row['column'])
            semicolon = find_semicolon(data, start) if start is not None else None
            if semicolon is None:
                unresolved.append({'header': row['header'], 'line': row['line'],
                                   'mangled': row['mangled'],
                                   'reason': 'no safe declaration semicolon'})
                continue
            before = data[start:semicolon]
            marker = b'RETRO68_BEOS_MW_IMPORT'
            direct = ('RETRO68_BEOS_MW_IMPORT(%s)' % json.dumps(symbol)).encode()
            if marker in before:
                if direct not in before:
                    unresolved.append({'header': row['header'], 'line': row['line'],
                                       'mangled': row['mangled'],
                                       'reason': 'conflicting existing annotation'})
                else:
                    existing[symbol] = {'mw_symbol': symbol}
                continue
            insertions.append((header, semicolon,
                               b' RETRO68_BEOS_MW_IMPORT('
                               + json.dumps(symbol).encode() + b')'))
        binding = {
            'declaration': row.get('demangled', row['mangled']),
            'header': row['header'],
            'source_header_sha256': source_hashes.get(
                'be/' + row['header'], source_hashes.get('posix/' + row['header'])),
            'prepared_header_sha256': None,
            'mw_symbol': symbol,
            'architecture': 'pwpc',
            'class': providers[0]['class'],
            'class_name': providers[0]['class_name'],
            'member': providers[0]['member'],
            'ast_mangled_name': row['mangled'],
            'attribute_applied': attribute_required,
            'signature_key': next((key for key in row.get('signature_keys', [])
                                   if any(name == symbol for name, _provider
                                          in database.get(key, []))), None),
        }
        if len(providers) == 1:
            binding.update(providers[0])
        else:
            binding['providers'] = providers
        new_bindings.append(binding)
        existing[symbol] = binding

    by_header = {}
    for header, offset, text in insertions:
        by_header.setdefault(header, []).append((offset, text))
    for header, edits in by_header.items():
        data = header.read_bytes()
        for offset, text in sorted(edits, reverse=True):
            data = data[:offset] + text + data[offset:]
        header.write_bytes(data)
    current.setdefault('bindings', []).extend(new_bindings)
    for binding in current['bindings']:
        header = sdk / 'include' / binding['header']
        if header.is_file():
            binding['prepared_header_sha256'] = hashlib.sha256(
                header.read_bytes()).hexdigest()
    bindings_path.write_text(json.dumps(current, indent=2) + '\n')

    # Reparse the annotated SDK with the same compiler. A binding must not
    # turn a previously valid header into an invalid one (e.g. a late marker
    # on a redeclaration or an annotation accidentally inserted on a body).
    with tempfile.TemporaryDirectory(prefix='beos-sdk-binding-validate-') as temporary:
        temporary = Path(temporary)
        plugin = build_plugin(compiler, host_cxx, temporary, toolchain)
        _, validation_failures, _ = scan_sdk(
            sdk, compiler, plugin, toolchain, compiler_prefix, temporary)
    baseline_failures = {failure['header'] for failure in scan_failures}
    regressions = [failure for failure in validation_failures
                   if failure['header'] not in baseline_failures]

    all_exports = []
    exported_identities = {}
    for provider, library in inventory.get('libraries', {}).items():
        for export in library.get('exports', []):
            demangled = MW_REWRITE.mw.demangle(export.get('name', ''))
            if demangled:
                identity = MW_REWRITE.normalize(demangled.split('(', 1)[0])
                exported_identities.setdefault(identity, []).append({
                    'provider': provider, 'name': export['name'],
                    'class': export.get('class'), 'declaration': demangled})
            key = (export.get('name'), export.get('class'))
            if key not in matched_exports:
                all_exports.append({
                    'provider': provider,
                    'provider_sha256': library.get('sha256'),
                    'architecture': export.get('architecture'),
                    'class': export.get('class'),
                    'name': export.get('name'),
                    'member': export.get('member'),
                })
    for row in unresolved:
        identity = MW_REWRITE.normalize(
            row.get('demangled', row['mangled']).split('(', 1)[0])
        candidates = exported_identities.get(identity, [])
        row['exported_declaration_candidates'] = candidates
        row['category'] = ('exported_name_has_different_signature' if candidates
                           else 'no_exported_declaration_name')
    report = {
        'format': 1,
        'libraries': len(inventory.get('libraries', {})),
        'headers_attempted': headers_attempted,
        'headers_with_declarations': len({row['header'] for row in rows}),
        'declarations_scanned': len(rows),
        'direct_bindings_generated': len(new_bindings),
        'attribute_bindings_generated': sum(
            1 for binding in new_bindings if binding.get('attribute_applied', True)),
        'implicit_exact_name_bindings': sum(
            1 for binding in new_bindings if not binding.get('attribute_applied', True)),
        'header_scan_failures': scan_failures,
        'annotation_validation_failures': regressions,
        'unresolved_by_reason': dict(Counter(row['reason'] for row in unresolved)),
        'unresolved_by_category': dict(Counter(row['category'] for row in unresolved)),
        'unmatched_exports_by_provider': dict(Counter(
            row['provider'] for row in all_exports)),
        'unmatched_export_name_forms': dict(Counter(
            'unparsed' if MW_REWRITE.mw.demangle(row['name']) is None else
            'exact_c_name' if MW_REWRITE.mw.demangle(row['name']) == row['name']
            else 'metrowerks_cpp' for row in all_exports)),
        'total_binding_records': len(current['bindings']),
        'ineligible_declarations': ineligible,
        'unresolved_declarations': unresolved,
        'exports_without_a_matched_header_declaration': all_exports,
    }
    (sdk / 'native-import-scan-report.json').write_text(
        json.dumps(report, indent=2) + '\n')
    if regressions:
        raise ValueError('generated annotations invalidate %d headers; see %s' %
                         (len(regressions), sdk / 'native-import-scan-report.json'))
    print('generated %d bindings from %d declarations across %d libraries' %
          (len(new_bindings), len(rows), len(inventory.get('libraries', {}))))
    print('header failures: %d; unresolved declarations: %d; unmatched exports: %d' %
          (len(scan_failures), len(unresolved), len(all_exports)))
    print('ineligible inline, defined, weak, template declarations: %d' %
          len(ineligible))
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sdk', type=Path)
    parser.add_argument('--toolchain', type=Path, required=True)
    parser.add_argument('--compiler', type=Path)
    parser.add_argument('--compiler-prefix', type=Path)
    parser.add_argument('--host-cxx', default=os.environ.get('CXX', 'g++'))
    parser.add_argument('--cxxfilt', default='c++filt')
    args = parser.parse_args()
    compiler = args.compiler or args.toolchain / 'bin/powerpc-be-beos-g++'
    try:
        apply_bindings(args.sdk, args.toolchain, compiler, args.host_cxx, args.compiler_prefix,
                       args.cxxfilt)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print('beos-sdk-binding-prepass: %s' % error, file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
