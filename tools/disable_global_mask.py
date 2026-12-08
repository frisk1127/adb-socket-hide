#!/usr/bin/env python3
"""Back up and stop DuckUSB's property watchdog, preserving real ADB operation."""
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import signal
import subprocess
import time

SOURCE = Path('/data/adb/service.d/duckusb-usbprop.sh')
RESETPROP = '/data/adb/ksu/bin/resetprop'
KEYS = ('init.svc.adbd', 'sys.usb.state', 'persist.sys.usb.config')


def output(*args):
    return subprocess.check_output(args, text=True).strip()


def identity(pid):
    try:
        p = Path('/proc') / str(pid)
        fields = (p / 'stat').read_text().rsplit(')', 1)[1].split()
        return int(fields[1]), fields[19], (p / 'cmdline').read_bytes().split(b'\0')
    except (OSError, ValueError):
        return None


def main():
    if os.getuid() != 0:
        raise SystemExit('Root required')
    if not SOURCE.is_file():
        raise SystemExit('Global watchdog script is already absent; no action taken')
    daemon = output('/system/bin/pidof', 'adbd')
    before = {key: output('/system/bin/getprop', key) for key in KEYS}
    functions = output('/system/bin/getprop', 'sys.usb.config')
    persisted = output(RESETPROP, '-P', 'persist.sys.usb.config')
    if not daemon or not functions or not persisted:
        raise SystemExit('Cannot establish the real ADB/USB state')
    desired = {'init.svc.adbd': 'running', 'sys.usb.state': functions,
               'persist.sys.usb.config': persisted}
    backup = Path('/data/adb/adb-socket-hide-backup') / datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%SZ')
    backup.mkdir(parents=True, mode=0o700)
    saved_script = SOURCE.read_bytes()
    processes = {}
    for entry in Path('/proc').iterdir():
        if entry.name.isdigit() and (item := identity(int(entry.name))):
            processes[int(entry.name)] = item
    parents = {pid for pid, item in processes.items() if str(SOURCE).encode() in item[2]}
    targets = set(parents)
    while children := {pid for pid, item in processes.items() if item[0] in targets} - targets:
        targets |= children
    state = {'before': before, 'restored': desired, 'adbd_pid': daemon,
             'watchdog_pids': sorted(targets), 'script_sha256': hashlib.sha256(saved_script).hexdigest()}
    (backup / 'state.json').write_text(json.dumps(state, indent=2) + '\n')
    SOURCE.rename(backup / SOURCE.name)
    try:
        for sig in (signal.SIGTERM, signal.SIGKILL):
            for pid in sorted(targets):
                now = identity(pid)
                if now and now[1] == processes[pid][1]:
                    try: os.kill(pid, sig)
                    except ProcessLookupError: pass
            time.sleep(0.3)
        for key, value in desired.items():
            subprocess.run([RESETPROP, '-n', key, value], check=True)
        if output('/system/bin/pidof', 'adbd') != daemon:
            raise RuntimeError('adbd PID changed during migration')
        actual = {key: output('/system/bin/getprop', key) for key in KEYS}
        if actual != desired:
            raise RuntimeError('Properties changed again after restoration')
        state['verified'] = actual
        (backup / 'state.json').write_text(json.dumps(state, indent=2) + '\n')
        print(json.dumps({'backup': str(backup), 'stopped_watchdogs': sorted(targets),
                          'real_properties': actual, 'adbd_pid_unchanged': True}, indent=2))
    except Exception:
        for key, value in before.items():
            subprocess.run([RESETPROP, '-n', key, value], check=False)
        if not SOURCE.exists():
            (backup / SOURCE.name).rename(SOURCE)
            subprocess.Popen(['/system/bin/sh', str(SOURCE)], start_new_session=True,
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        raise


if __name__ == '__main__':
    main()
