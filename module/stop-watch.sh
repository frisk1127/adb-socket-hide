#!/system/bin/sh
MODDIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PID_FILE=$MODDIR/.uid-watch.pid
[ -f "$PID_FILE" ] || exit 0
pid=$(cat "$PID_FILE")
case "$pid" in ''|*[!0-9]*) exit 1;; esac
exe=$(readlink "/proc/$pid/exe")
case "$exe" in "$MODDIR/bin/uid_watch"|"$MODDIR/bin/uid_watch (deleted)") ;; *) exit 0;; esac
kill "$pid" 2>/dev/null || exit 0
attempt=0
while [ -e "/proc/$pid/exe" ] && [ "$attempt" -lt 50 ]; do
    sleep 0.1
    attempt=$((attempt + 1))
done
[ ! -e "/proc/$pid/exe" ]
