#!/usr/bin/env python3
"""Copy BeOS kit headers into a separate GCC compatibility SDK.

Usage: beos-prepare-sdk.py EXTRACTED_HEADERS DESTINATION
The source must contain be/ and posix/endian.h. Newlib supplies POSIX headers.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import os
import subprocess
import sys
from collections import Counter


REVIEWED_IMPORTS = (
    {
        'header': 'support/String.h',
        'pattern': re.compile(r'((?<!~)\bBString\(const char \*\))\s*;'),
        'declaration': 'BString::BString(const char*)',
        'mw_symbol': '__ct__7BStringFPCc',
        'provider': 'libbe.so',
    },
    {
        'header': 'support/String.h',
        'pattern': re.compile(r'(~BString\(\))\s*;'),
        'declaration': 'BString::~BString()',
        'mw_symbol': '__dt__7BStringFv',
        'provider': 'libbe.so',
    },
    {
        'header': 'app/Message.h',
        'pattern': re.compile(
            r'(\bstatus_t\s+AddInt32\(const char \*name, int32 val\))\s*;'),
        'declaration': 'BMessage::AddInt32(const char*, int32)',
        'mw_symbol': 'AddInt32__8BMessageFPCcl',
        'provider': 'libbe.so',
    },
    {
        'header': 'app/Message.h',
        'pattern': re.compile(
            r'(\bstatus_t\s+FindInt32\(const char \*name, int32 \*value\)\s+const)\s*;'),
        'declaration': 'BMessage::FindInt32(const char*, int32*) const',
        'mw_symbol': 'FindInt32__8BMessageCFPCcPl',
        'provider': 'libbe.so',
    },
    {
        'header': 'app/Message.h',
        'pattern': re.compile(
            r'(\bstatus_t\s+AddPoint\(const char \*name, BPoint a_point\))\s*;'),
        'declaration': 'BMessage::AddPoint(const char*, BPoint)',
        'mw_symbol': 'AddPoint__8BMessageFPCc6BPoint',
        'provider': 'libbe.so',
    },
    {
        'header': 'app/Application.h',
        'pattern': re.compile(
            r'(\bextern\s+_IMPEXP_BE\s+BApplication\s*\*\s*be_app)\s*;'),
        'declaration': 'be_app',
        'mw_symbol': 'be_app',
        'provider': 'libbe.so',
        'class': 1,
    },
    {
        'header': 'app/Message.h',
        'pattern': re.compile(
            r'(\bstatus_t\s+AddString\(const char \*name, const char \*a_string\))\s*;'),
        'declaration': 'BMessage::AddString(const char*, const char*)',
        'mw_symbol': 'AddString__8BMessageFPCcPCc',
        'provider': 'libbe.so',
    },
    {
        'header': 'app/Message.h',
        'pattern': re.compile(
            r'(\bstatus_t\s+AddString\(const char \*name, const BString& a_string\))\s*;'),
        'declaration': 'BMessage::AddString(const char*, const BString&)',
        'mw_symbol': 'AddString__8BMessageFPCcRC7BString',
        'provider': 'libbe.so',
    },
    {
        'header': 'app/Message.h',
        'pattern': re.compile(r'((?<!~)\bBMessage\(\))\s*;'),
        'declaration': 'BMessage::BMessage()',
        'mw_symbol': '__ct__8BMessageFv',
        'provider': 'libbe.so',
    },
    {
        'header': 'app/Message.h',
        'pattern': re.compile(r'(~BMessage\(\))\s*;'),
        'declaration': 'BMessage::~BMessage()',
        'mw_symbol': '__dt__8BMessageFv',
        'provider': 'libbe.so',
    },
    {
        'header': 'storage/File.h',
        'pattern': re.compile(r'(\bBFile\(const char \*path, uint32 open_mode\))\s*;'),
        'declaration': 'BFile::BFile(const char*, uint32)',
        'mw_symbol': '__ct__5BFileFPCcUl',
        'provider': 'libbe.so',
    },
    {
        'header': 'storage/File.h',
        'pattern': re.compile(r'(~BFile\(\))\s*;'),
        'declaration': 'BFile::~BFile()',
        'mw_symbol': '__dt__5BFileFv',
        'provider': 'libbe.so',
    },
    {
        'header': 'storage/Node.h',
        'pattern': re.compile(r'(\bstatus_t\s+InitCheck\(\)\s+const)\s*;'),
        'declaration': 'BNode::InitCheck() const',
        'mw_symbol': 'InitCheck__5BNodeCFv',
        'provider': 'libbe.so',
    },
    {
        'header': 'storage/File.h',
        'pattern': re.compile(r'(\bbool\s+IsReadable\(\)\s+const)\s*;'),
        'declaration': 'BFile::IsReadable() const',
        'mw_symbol': 'IsReadable__5BFileCFv',
        'provider': 'libbe.so',
    },
    {
        'header': 'storage/File.h',
        'pattern': re.compile(r'(\boff_t\s+Position\(\)\s+const)\s*;'),
        'declaration': 'BFile::Position() const',
        'mw_symbol': 'Position__5BFileCFv',
        'provider': 'libbe.so',
    },
)

PEF_EXPORT_CLASSES = {
    0: 'code',
    1: 'data',
    2: 'tvector',
    3: 'toc',
    4: 'glue',
}

POSIX_HEADER_OVERLAYS = (
    'be_setup.h',
    'dirent.h',
    'size_t.h',
    'termios.h',
    'sys/uio.h',
    'sys/ioctl.h',
)


def sdk_include_paths(include):
    include = Path(include)
    return [include] + sorted(path for path in include.rglob('*') if path.is_dir())


def copy_posix_header_overlays(source, include, manifest):
    for relative in POSIX_HEADER_OVERLAYS:
        source_header = source / 'posix' / relative
        if not source_header.is_file():
            continue
        destination = include / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source_header, destination)
        manifest['posix/' + relative] = hashlib.sha256(
            source_header.read_bytes()).hexdigest()

    unistd = source / 'posix/unistd.h'
    if unistd.is_file():
        text = unistd.read_text()
        match = re.search(r'extern int\s+ioctl\(int fd, unsigned long op, \.\.\.\);', text)
        if not match:
            raise ValueError('Unrecognized native ioctl declaration')
        (include / 'unistd.h').write_text(
            '#ifndef RETRO68_BEOS_UNISTD_H\n#define RETRO68_BEOS_UNISTD_H\n'
            '#include_next <unistd.h>\n'
            '#ifdef __cplusplus\nextern "C" {\n#endif\n' + match.group(0) + '\n'
            '#ifdef __cplusplus\n}\n#endif\n#endif\n')
        manifest['posix/unistd.h'] = hashlib.sha256(unistd.read_bytes()).hexdigest()

    posix_iovec = source / 'posix/iovec.h'
    if posix_iovec.is_file():
        shutil.copy2(posix_iovec, include / 'iovec.h')
        manifest['posix/iovec.h'] = hashlib.sha256(
            posix_iovec.read_bytes()).hexdigest()


def adapt_bebuild(text):
    marker = '#define _BE_BUILD_H\n'
    import_macro = (
        '#ifndef RETRO68_BEOS_MW_IMPORT\n'
        '# if defined(__GNUC__) && defined(__BEOS__)\n'
        '#  define RETRO68_BEOS_MW_IMPORT(name) \\\n'
        '             __attribute__((beos_mw_import(name)))\n'
        '# else\n'
        '#  define RETRO68_BEOS_MW_IMPORT(name)\n'
        '# endif\n'
        '#endif\n')
    if marker not in text:
        raise ValueError('Unrecognized BeBuild.h include guard')
    compat = (
        '#if defined(__GNUC__) && defined(__BEOS__) && defined(__cplusplus)\n'
        '# include <new>\n'
        'using std::nothrow_t;\n'
        'using std::nothrow;\n'
        '#endif\n')
    return text.replace(marker, marker + '\n' + import_macro + compat, 1)


def adapt_socket_header(text):
    start = text.index('#define NFDBITS 32')
    end = text.index('\n\n_IMPEXP_NET int socket', start)
    # newlib and R5 use the same 32-bit bitmap ABI on this target. Its
    # sys/select overlay sets the R5 default before either definition is read.
    return (text[:start] + '#ifndef _SYS_TYPES_FD_SET\n' + text[start:end]
            + '\n#endif /* newlib already supplies fd_set and FD_* */\n'
            + text[end:])


def adapt_shelf_header(text):
    marker = 'class BDataIO;'
    if marker not in text:
        raise ValueError('Unrecognized Shelf.h')
    return text.replace(marker, 'class _TContainerViewFilter_;\n' + marker, 1)


def adapt_soundplayer_header(text):
    # Native Metrowerks exceptions cannot be caught or instantiated by GCC.
    # Keep sound_error opaque instead of inventing a compatible exception base.
    pattern = r'class sound_error : public exception \{.*?\n\};'
    text, count = re.subn(pattern,
        '#if defined(__GNUC__) && defined(__BEOS__)\n'
        'class sound_error; /* Native exception ABI is unsupported by GCC. */\n'
        '#else\n' + r'\g<0>' + '\n#endif', text, count=1, flags=re.S)
    if count != 1:
        raise ValueError('Unrecognized SoundPlayer.h sound_error declaration')
    return text.replace('class BSound;', 'class _SoundPlayNode;\nclass BSound;', 1)


def apply_reviewed_import_bindings(destination, inventory):
    bindings = []
    source_hashes = json.loads((destination / 'source-sha256.json').read_text())
    for prototype in REVIEWED_IMPORTS:
        library = inventory['libraries'].get(prototype['provider'])
        if not library:
            raise ValueError('Missing import provider %s' % prototype['provider'])
        export_class = prototype.get('class', 2)
        exports = [entry for entry in library['exports']
                   if entry.get('name') == prototype['mw_symbol']
                   and entry.get('class') == export_class
                   and entry.get('architecture') == 'pwpc']
        provider_matches = [
            (provider_name, entry)
            for provider_name, provider_details in inventory['libraries'].items()
            for entry in provider_details['exports']
            if entry.get('name') == prototype['mw_symbol']
            and entry.get('class') == export_class
            and entry.get('architecture') == 'pwpc']
        if len(exports) != 1 or provider_matches != [(prototype['provider'], exports[0])]:
            export_kind = PEF_EXPORT_CLASSES.get(export_class, 'unknown')
            raise ValueError('Expected one unique pwpc %s export %s in %s; '
                             'provider candidates: %s' %
                             (export_kind, prototype['mw_symbol'],
                              prototype['provider'],
                              ', '.join(sorted(provider for provider, _ in provider_matches))))

        header = destination / 'include' / prototype['header']
        text = header.read_text()
        replacement = r'\1 RETRO68_BEOS_MW_IMPORT("%s");' % prototype['mw_symbol']
        text, count = prototype['pattern'].subn(replacement, text)
        if count != 1:
            raise ValueError('Expected one declaration of %s in %s; found %d' %
                             (prototype['declaration'], header, count))
        header.write_text(text)
        bindings.append({
            'declaration': prototype['declaration'],
            'header': prototype['header'],
            'source_header_sha256': source_hashes['be/' + prototype['header']],
            'prepared_header_sha256': None,
            'mw_symbol': prototype['mw_symbol'],
            'provider': prototype['provider'],
            'provider_sha256': library['sha256'],
            'architecture': exports[0].get('architecture'),
            'class': export_class,
            'class_name': PEF_EXPORT_CLASSES[export_class],
            'member': exports[0].get('member'),
        })
    for binding in bindings:
        prepared_header = destination / 'include' / binding['header']
        binding['prepared_header_sha256'] = hashlib.sha256(
            prepared_header.read_bytes()).hexdigest()
    (destination / 'native-import-bindings.json').write_text(
        json.dumps({'format': 1, 'bindings': bindings}, indent=2) + '\n')


def discover_shared_libraries(roots):
    """Find every PEF shared library under the supplied SDK library roots."""
    found = []
    seen = set()
    for root in roots:
        root = root.resolve()
        candidates = [root] if root.is_file() else sorted(root.rglob('*'))
        for path in candidates:
            if (not path.is_file()
                    or not re.search(r'\.so(?:\.\d+)*$', path.name)):
                continue
            resolved = path.resolve()
            if resolved in seen:
                continue
            seen.add(resolved)
            found.append((root, path))
    if not found:
        raise ValueError('No .so libraries found under: %s' %
                         ', '.join(str(root) for root in roots))

    counts = Counter(path.name for _root, path in found)
    providers = []
    used = set()
    for root, path in found:
        if counts[path.name] == 1:
            provider = path.name
        else:
            try:
                relative = path.relative_to(root)
            except ValueError:
                relative = Path(path.parent.name) / path.name
            provider = relative.as_posix()
            if provider in used:
                provider = (root.parent.name + '/' + root.name + '/' + provider)
        if provider in used:
            raise ValueError('duplicate library provider identifier %s' % provider)
        used.add(provider)
        providers.append((provider, path))
    return sorted(providers)


def import_archive_name(provider):
    name = Path(provider).name
    stem = re.sub(r'\.so(?:\.\d+)*$', '', name)
    if name == 'libroot.so':
        stem = 'libroot-native'
    return Path(provider).parent / (stem + '.a')


def prepare(source, destination):
    if not (source / 'be/BeBuild.h').is_file():
        raise ValueError('Expected extracted headers/be/BeBuild.h')
    if source.resolve() == destination.resolve() or source.resolve() in destination.resolve().parents:
        raise ValueError('Destination must be separate from the source SDK')
    if destination.exists():
        raise ValueError('Destination already exists')
    shutil.copytree(source / 'be', destination / 'include')
    include = destination / 'include'
    # Captured SDK headers may be read-only; only the prepared copies are edited.
    for header in include.rglob('*'):
        if header.is_file():
            header.chmod(header.stat().st_mode | 0o200)
    # Preserve newlib's numeric byte-order constants and supply the
    # double-underscore names expected by Be's ByteOrder.h.
    (include / 'endian.h').write_text(
        '#ifndef RETRO68_BEOS_ENDIAN_H\n#define RETRO68_BEOS_ENDIAN_H\n'
        '#include <machine/endian.h>\n'
        '#define __BYTE_ORDER _BYTE_ORDER\n'
        '#define __BIG_ENDIAN _BIG_ENDIAN\n'
        '#define __LITTLE_ENDIAN _LITTLE_ENDIAN\n'
        '#endif\n')
    build = include / 'BeBuild.h'
    text = build.read_text()
    start = text.index('/* cpp kit */')
    end = text.index('/* support kit */', start)
    text = text[:start] + '#ifndef __GNUC__\n' + text[start:end] + '#endif\n\n' + text[end:]
    # GNU C++ uses the existing newlib/GNU runtime, not Metrowerks exports.
    text = text.replace('__declspec(dllexport)', '').replace('__declspec(dllimport)', '')
    text = adapt_bebuild(text)
    build.write_text(text)
    window = include / 'interface/Window.h'
    text = window.read_text()
    marker = 'class BWindow : public BLooper {'
    if marker not in text:
        raise ValueError('Unrecognized Window.h')
    window.write_text(text.replace(marker, 'class _CEventPort_;\n\n' + marker, 1))
    for relative, adapter in (('interface/Shelf.h', adapt_shelf_header),
                              ('media/SoundPlayer.h', adapt_soundplayer_header)):
        header = include / relative
        if header.is_file():
            header.write_text(adapter(header.read_text()))
    manifest = {str(path.relative_to(source)): hashlib.sha256(path.read_bytes()).hexdigest()
                for path in sorted((source / 'be').rglob('*')) if path.is_file()}
    manifest['posix/endian.h'] = hashlib.sha256((source / 'posix/endian.h').read_bytes()).hexdigest()
    copy_posix_header_overlays(source, include, manifest)
    socket = include / 'net/socket.h'
    if socket.is_file():
        socket.write_text(adapt_socket_header(socket.read_text()))
    (include / 'sys').mkdir(exist_ok=True)
    (include / 'sys/select.h').write_text(
        '#ifndef RETRO68_BEOS_SELECT_H\n#define RETRO68_BEOS_SELECT_H\n'
        '#ifndef FD_SETSIZE\n#define FD_SETSIZE 256\n#endif\n'
        '#include_next <sys/select.h>\n#endif\n')
    (destination / 'source-sha256.json').write_text(json.dumps(manifest, indent=2) + '\n')
    paths = sdk_include_paths(include)
    (destination / 'includes.json').write_text(json.dumps([str(path.resolve()) for path in paths], indent=2)+'\n')
    print('Prepared SDK', destination)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('headers', type=Path)
    parser.add_argument('destination', type=Path)
    parser.add_argument('--toolchain', type=Path,
                        help='Also build all PEF import archives and generate GCC bindings')
    parser.add_argument('--make-import', type=Path)
    parser.add_argument('--libraries', type=Path, action='append',
                        help='Library file or directory to scan; repeat for multiple roots')
    parser.add_argument('--compiler', type=Path,
                        help='Target GCC used by the declaration-binding prepass')
    parser.add_argument('--compiler-prefix', type=Path,
                        help='Optional -B prefix for the target compiler')
    parser.add_argument('--host-cxx', default=os.environ.get('CXX', 'g++'),
                        help='Host C++ compiler used to build the GCC scan plugin')
    args = parser.parse_args()
    prepare(args.headers, args.destination)
    if args.toolchain:
        toolchain = args.toolchain.resolve()
        library_roots = args.libraries or [args.headers.parent / 'lib']
        discovered = discover_shared_libraries(library_roots)
        importer = args.make_import or toolchain / 'bin/MakeImport'
        libdir = args.destination / 'lib'
        libdir.mkdir()
        env = dict(os.environ, MAKEIMPORT_TOOL_PREFIX=str(toolchain / 'bin/powerpc-be-beos-'))
        inputs = {}
        export_inventory = {'format': 1, 'libraries': {}}
        archives = {}
        for provider, path in discovered:
            inputs[provider] = hashlib.sha256(path.read_bytes()).hexdigest()
            output = import_archive_name(provider)
            archive_path = libdir / output
            archive_path.parent.mkdir(parents=True, exist_ok=True)
            export_rows = args.destination / (re.sub(r'[^A-Za-z0-9_.-]', '_', provider)
                                               + '.exports.jsonl')
            subprocess.run([str(importer), str(path), str(archive_path), '--no-cfrg',
                            '--exports-jsonl', str(export_rows)],
                           env=env, check=True)
            with export_rows.open(encoding='utf-8') as rows:
                exports = [json.loads(line) for line in rows if line.strip()]
            export_inventory['libraries'][provider] = {
                'sha256': inputs[provider],
                'exports': exports,
            }
            archives[provider] = output.as_posix()
        (args.destination / 'native-exports.json').write_text(
            json.dumps(export_inventory, indent=2) + '\n')
        (args.destination / 'native-import-archives.json').write_text(
            json.dumps({'format': 1, 'archives': archives}, indent=2) + '\n')
        apply_reviewed_import_bindings(args.destination, export_inventory)
        prepass = Path(__file__).with_name('beos-sdk-binding-prepass.py')
        prepass_command = [sys.executable, str(prepass), str(args.destination),
                           '--toolchain', str(toolchain), '--host-cxx', args.host_cxx]
        if args.compiler:
            prepass_command.extend(['--compiler', str(args.compiler.resolve())])
        if args.compiler_prefix:
            prepass_command.extend(['--compiler-prefix',
                                    str(args.compiler_prefix.resolve())])
        subprocess.run(prepass_command, check=True)
        env['NM'] = str(toolchain / 'bin/powerpc-be-beos-nm')
        subprocess.run([sys.executable, str(Path(__file__).with_name('gen-mw-symbols.py')),
                        str(args.destination / 'mw-symbols.txt'), '--manifest',
                        str(args.destination / 'native-exports.json')], env=env, check=True)
        (args.destination / 'libraries-sha256.json').write_text(json.dumps(inputs, indent=2)+'\n')
        content = {str(path.relative_to(args.destination)): hashlib.sha256(path.read_bytes()).hexdigest()
                   for directory in ('include', 'lib')
                   for path in sorted((args.destination / directory).rglob('*')) if path.is_file()}
        (args.destination / 'sdk-content-sha256.json').write_text(json.dumps(content, indent=2)+'\n')



if __name__ == '__main__':
    main()
