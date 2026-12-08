#!/system/bin/sh
MODDIR=${0%/*}
[ ! -e "$MODDIR/disable" ] || exit 0
[ ! -e "$MODDIR/remove" ] || exit 0
[ "$(getprop persist.sys.safemode)" != 1 ] || exit 0
. "$MODDIR/internal.sh"
umask 077
exec > "$MODDIR/service.log" 2>&1
count=0
while [ "$(getprop sys.boot_completed)" != 1 ]; do
    [ "$count" -lt 180 ] || { echo "Boot completion timeout"; exit 1; }
    [ ! -e "$MODDIR/disable" ] && [ ! -e "$MODDIR/remove" ] || exit 0
    sleep 1
    count=$((count + 1))
done
nohup "$MODDIR/bin/uid_watch" "$MODDIR" >> "$MODDIR/watch.log" 2>&1 </dev/null &
echo "UID file watcher started; scope: $UID_FILE"
