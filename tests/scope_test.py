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
print(f'PASS: {len(cases) + 1} standalone UID-file cases')
