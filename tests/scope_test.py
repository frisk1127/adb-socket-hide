#!/usr/bin/env python3
"""Validate the standalone UID data file without executing its contents."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
scope = root / 'module/scope.sh'
valid = {
    '10001\n': '10001',
    '10001\n10002\n': '10001,10002',
    '# comment\n\n10001 # first\n10001\n0010002\r\n': '10001,10002',
    ' 110001 \n99910001\n': '110001,99910001',
    '\n'.join(str(10000 + i) for i in range(32)): ','.join(str(10000 + i) for i in range(32)),
    ('10001\n' * 40): '10001',
}
invalid = ['', '# empty scope\n', '0', '1000', '2000', '9999', '101000',
           '10001,10002', '10001 10002', '-1', '4294967295', '4294967296',
           '1e5', '10001\nTARGET_UIDS="10002"', '10001\n$(exit 0)',
           '\n'.join(str(10000 + i) for i in range(33))]
with tempfile.TemporaryDirectory(prefix='uid-tests-', dir=root / 'out') as directory:
    filename = Path(directory) / 'uids.txt'
    cases = list(valid.items()) + [(value, None) for value in invalid]
    for content, expected in cases:
        filename.write_text(content)
        result = subprocess.run(['/system/bin/sh', '-c', '. "$1"; read_uid_file "$2"',
                                 'scope-test', str(scope), str(filename)], capture_output=True, text=True)
        if expected is None:
            assert result.returncode != 0 and not result.stdout, (content, result)
        else:
            assert result.returncode == 0 and result.stdout.strip() == expected, (content, result)
    filename.unlink()
    result = subprocess.run(['/system/bin/sh', '-c', '. "$1"; read_uid_file "$2"',
                             'scope-test', str(scope), str(filename)], capture_output=True, text=True)
    assert result.returncode != 0 and not result.stdout

    pkg_list = Path(directory) / 'packages.list'
    pkg_list.write_text(
        'io.github.vvb2060.mahoshojo 10501 0 /data/user/0/io.github.vvb2060.mahoshojo\n'
        'com.example.shared_a 10429 0 /data/user/0/com.example.shared_a\n'
        'com.example.shared_b 10429 0 /data/user/0/com.example.shared_b\n'
        'com.example.shared_a 10429 0 /data/user/0/com.example.shared_a\n'
        'bad/pkg 10429 0 /data/user/0/bad\n'
        'com.other.app 10999 0 /data/user/0/com.other.app\n'
    )
    res = subprocess.run(['/system/bin/sh', '-c', '. "$1"; resolve_pkg_names "$2" "$3"',
                          'pkg-test', str(scope), '110501,10429', str(pkg_list)], capture_output=True, text=True)
    assert res.returncode == 0 and res.stdout.strip() == 'io.github.vvb2060.mahoshojo,com.example.shared_a,com.example.shared_b', res
    res_empty = subprocess.run(['/system/bin/sh', '-c', '. "$1"; resolve_pkg_names "$2" "$3"',
                                'pkg-test', str(scope), '', str(pkg_list)], capture_output=True, text=True)
    assert res_empty.returncode == 0 and res_empty.stdout.strip() == '', res_empty
    res_missing = subprocess.run(['/system/bin/sh', '-c', '. "$1"; resolve_pkg_names "$2" "$3"',
                                  'pkg-test', str(scope), '10501', str(pkg_list) + '.missing'], capture_output=True, text=True)
    assert res_missing.returncode == 0 and res_missing.stdout.strip() == '', res_missing
print(f'PASS: {len(cases) + 4} standalone UID-file and package-resolution cases')
