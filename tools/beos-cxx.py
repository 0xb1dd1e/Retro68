#!/usr/bin/env python3
"""Compile and link BeOS C++ applications with the experimental ABI bridge.

Options before -- select the SDK and tools. Compiler arguments follow --.
Compilation rewrites only native imports. Final links produce PEF files.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', required=True, type=Path)
    parser.add_argument('--toolchain', required=True, type=Path)
    parser.add_argument('--compiler', type=Path)
    parser.add_argument('--compiler-prefix', type=Path)
    parser.add_argument('--runtime-dir', type=Path)
    parser.add_argument('--make-pef', type=Path)
    parser.add_argument('arguments', nargs=argparse.REMAINDER)
    config = parser.parse_args()
    args = config.arguments
    if args and args[0] == '--':
        args = args[1:]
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
    if any(flag in args for flag in ('-E', '-S', '-fsyntax-only', '--version')):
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
        conversion = [str(make_pef), '-beos']
        if shared:
            conversion += ['-shared']
        subprocess.run(conversion + [str(image), '-o', str(output)], check=True)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
