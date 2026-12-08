#!/usr/bin/env python3
"""Prepare pinned DDK headers and rebuild the two host tools for Termux."""
import hashlib
from pathlib import Path, PurePosixPath
import subprocess
import sys
import tarfile
from fetch_headers import DIGEST


def main():
    root = Path(sys.argv[1]).resolve()
    archive = root / 'ddk-headers.tar.gz'
    with archive.open('rb') as stream:
        if hashlib.file_digest(stream, 'sha256').hexdigest() != DIGEST:
            raise SystemExit('Header archive digest mismatch')
    src = root / 'opt/ddk/src/android16-6.12'
    kdir = root / 'opt/ddk/kdir/android16-6.12'
    if not (src / 'Makefile').exists():
        prefixes = ('opt/ddk/src/android16-6.12/', 'opt/ddk/kdir/android16-6.12/')
        with tarfile.open(archive, 'r:gz') as tar:
            for member in tar:
                if not member.name.startswith(prefixes):
                    continue
                if '..' in PurePosixPath(member.name).parts:
                    raise ValueError('Unsafe archive path')
                if member.issym() and member.linkname.startswith('/opt/ddk/'):
                    member.linkname = str(root / member.linkname.lstrip('/'))
                    tar.extract(member, root, filter='fully_trusted')
                else:
                    tar.extract(member, root, filter='data')
    (kdir / 'Makefile').write_text(f'include {src}/Makefile\n')
    dependencies = kdir / 'include/config/auto.conf.cmd'
    text = dependencies.read_text()
    if str(root) not in text:
        dependencies.write_text(text.replace('/opt/ddk/', str(root / 'opt/ddk') + '/'))
    modpost = src / 'scripts/mod/modpost.c'
    text = modpost.read_text()
    before = r'buf_printf(b, "__used __section(\"__version_ext_names\") =\n");'
    after = r'buf_printf(b, "__used __section(\"__version_ext_names\") = \"\"\n");'
    if before in text:
        modpost.write_text(text.replace(before, after))
    elif after not in text:
        raise SystemExit('Unexpected modpost source')
    arm_defines = [line for line in (src / 'arch/arm/include/asm/elf.h').read_text().splitlines()
                   if line.startswith('#define R_ARM_')]
    compat = root / 'host-elf-compat.h'
    compat.write_text('#include <elf.h>\n#undef ELF64_ST_BIND\n#undef ELF64_ST_TYPE\n'
                      '#define ELF64_ST_BIND(x) ((x) >> 4)\n#define ELF64_ST_TYPE(x) ((x) & 0xf)\n'
                      + '\n'.join(arm_defines)
                      + '\n#ifndef R_ARM_THM_JUMP19\n#define R_ARM_THM_JUMP19 51\n#endif\n')
    include = '-I' + str(src / 'scripts/include')
    subprocess.run(['clang', '-O2', include, str(src / 'scripts/basic/fixdep.c'),
                    '-o', str(kdir / 'scripts/basic/fixdep')], check=True)
    sources = [str(src / 'scripts/mod' / name) for name in
               ('modpost.c', 'file2alias.c', 'sumversion.c', 'symsearch.c')]
    subprocess.run(['clang', '-O2', '-include', str(compat), include,
                    '-I' + str(kdir / 'scripts/mod'), *sources,
                    '-o', str(kdir / 'scripts/mod/modpost')], check=True)
    print('Termux DDK host tools prepared')


if __name__ == '__main__':
    main()
