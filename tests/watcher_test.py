#!/usr/bin/env python3
"""Exercise inotify save/rename behavior without loading kernel code."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile
import time

root = Path(__file__).resolve().parents[1]


def until(predicate, label):
    end = time.monotonic() + 5
    while time.monotonic() < end:
        if predicate():
            return
        time.sleep(0.03)
    raise AssertionError(label)


with tempfile.TemporaryDirectory(prefix='watch-test-', dir=root / 'out') as directory:
    folder = Path(directory)
    uidfile, applied = folder / 'uids.txt', folder / 'applied'
    script = f'''#!/system/bin/sh
. {shlex.quote(str(root / 'module/scope.sh'))}
value=$(read_uid_file "${{0%/*}}/uids.txt" 1) || exit 2
printf '%s\\n' "$value" > "${{0%/*}}/applied"
'''
    (folder / 'reload.sh').write_text(script)
    uidfile.write_text('10001\n')
    with (folder / 'watch.log').open('w') as log:
        process = subprocess.Popen([str(root / 'out/uid_watch'), directory], stdout=log, stderr=log)
        try:
            until(lambda: applied.exists() and applied.read_text() == '10001\n', 'initial reload')
            second = subprocess.run([str(root / 'out/uid_watch'), directory], capture_output=True, timeout=2)
            assert second.returncode == 0 and process.poll() is None
            uidfile.write_text('10001\n10002\n')
            until(lambda: applied.read_text() == '10001,10002\n', 'in-place save')
            temporary = folder / 'editor.tmp'
            temporary.write_text('10003\n')
            temporary.replace(uidfile)
            until(lambda: applied.read_text() == '10003\n', 'atomic editor rename')
            uidfile.write_text('invalid\n')
            until(lambda: 'Reload result=2' in (folder / 'watch.log').read_text(), 'invalid result')
            assert applied.read_text() == '10003\n'
            uidfile.write_text('# no targets\n')
            until(lambda: applied.read_text() == '\n', 'clear scope')
            uidfile.unlink()
            time.sleep(0.3)
            uidfile.write_text('10004\n')
            until(lambda: applied.read_text() == '10004\n', 'recreate file')
            (folder / 'disable').touch()
            process.wait(timeout=3)
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=3)
    assert not (folder / '.uid-watch.pid').exists()
print('PASS: watcher startup, singleton, save, rename, invalid data, clear, recreate and stop')
