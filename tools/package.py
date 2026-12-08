#!/usr/bin/env python3
"""Package the reviewed experimental binaries; does not install or load anything."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'out'


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    module = OUT / 'module'
    if module.exists():
        shutil.rmtree(module)
    shutil.copytree(ROOT / 'module', module, dirs_exist_ok=True)
    (module / 'bin').mkdir(exist_ok=True)
    (module / 'lib').mkdir(exist_ok=True)
    for name in ('adbhide_insmod', 'adbhide_probe', 'uid_watch'):
        shutil.copy2(OUT / name, module / 'bin' / name)
        (module / 'bin' / name).chmod(0o755)
    ko = module / 'lib/adb_socket_hide.ko'
    shutil.copy2(ROOT / 'kernel/adb_socket_hide_hot.ko', ko)
    subprocess.run(['llvm-strip', '--strip-debug', str(ko)], check=True)
    release = subprocess.check_output(['uname', '-r'], text=True).strip()
    (module / 'expected-kernel.txt').write_text(release + '\n')
    (module / 'skip_mount').write_bytes(b'')
    shutil.copy2(ROOT / 'LICENSE', module / 'LICENSE')
    shutil.copy2(ROOT / 'README.md', module / 'README.md')
    binaries = ['bin/adbhide_insmod', 'bin/adbhide_probe', 'bin/uid_watch', 'lib/adb_socket_hide.ko']
    (module / 'checksums.sha256').write_text(''.join(f'{digest(module / name)}  {name}\n' for name in binaries))
    sources = [ROOT / 'Makefile', ROOT / 'README.md', ROOT / 'LICENSE']
    sources += [ROOT / 'kernel' / name for name in
                ('Makefile', 'main.c', 'policy.h', 'patch_memory.c', 'patch_memory.h', 'symbol_resolver.h', 'property_views.c', 'property_views.h', 'uid_scope.c', 'uid_scope.h', 'uid_scope_policy.h')]
    for directory in ('tools', 'tests', 'module'):
        sources += [p for p in (ROOT / directory).rglob('*') if p.is_file() and '__pycache__' not in p.parts]
    with zipfile.ZipFile(module / 'source.zip', 'w', zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(set(sources)):
            archive.write(path, path.relative_to(ROOT))
    version = next(line.split('=', 1)[1] for line in (module / 'module.prop').read_text().splitlines()
                   if line.startswith('version='))
    output = OUT / f'adb-socket-hide-{version}-android16-6.12.zip'
    with zipfile.ZipFile(output, 'w', zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(module.rglob('*')):
            if path.is_file():
                archive.write(path, path.relative_to(module))
    validation_path = ROOT / 'diagnostics/runtime-hot-validation.json'
    validation = json.loads(validation_path.read_text()) if validation_path.exists() else {}
    verified = validation.get('passed') is True and validation.get('kernel_module_sha256') == digest(ko)
    config = (module / 'internal.sh').read_text()
    manifest = {'kernel': release, 'file': output.name, 'sha256': digest(output),
                'kernel_module_bytes': ko.stat().st_size,
                'runtime_tested': verified, 'autoload_enabled': True,
                'property_views_enabled': 'MASK_PROPERTIES=1' in config,
                'runtime_validation': validation if verified else None,
                'scope_config_file': '/data/adb/modules/adb_socket_hide/uids.txt',
                'compiled_in_target_uids': [],
                'abi_layout_checks': json.loads((OUT / 'abi-check.json').read_text())}
    (OUT / 'build-manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print(json.dumps({k: v for k, v in manifest.items() if k != 'abi_layout_checks'}, indent=2))


if __name__ == '__main__':
    main()
