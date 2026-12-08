#!/system/bin/sh
[ "${KSU:-false}" = true ] || [ -n "${MAGISK_VER_CODE:-}" ] || abort "Magisk or KernelSU is required."
[ "$ARCH" = arm64 ] || abort "Only arm64 is supported."
[ "$(uname -r)" = "$(cat "$MODPATH/expected-kernel.txt")" ] || abort "Kernel release mismatch."
CONFIG_FILE=$MODPATH/uids.txt
if [ "$MODPATH" != /data/adb/modules/adb_socket_hide ] && [ -f /data/adb/modules/adb_socket_hide/uids.txt ]; then
    cp /data/adb/modules/adb_socket_hide/uids.txt "$CONFIG_FILE" || abort "Cannot preserve UID list."
elif [ ! -f "$CONFIG_FILE" ] && [ -f /data/adb/adb_socket_hide/uids.txt ]; then
    cp /data/adb/adb_socket_hide/uids.txt "$CONFIG_FILE" || abort "Cannot migrate UID list."
elif [ ! -f "$CONFIG_FILE" ]; then
    : > "$CONFIG_FILE" || abort "Cannot create UID list."
fi
set_perm_recursive "$MODPATH" 0 0 0755 0644
set_perm "$CONFIG_FILE" 0 0 0600
for name in load.sh reload.sh action.sh stop-watch.sh enable.sh pause.sh service.sh uninstall.sh; do
    set_perm "$MODPATH/$name" 0 0 0755
done
set_perm "$MODPATH/bin/adbhide_insmod" 0 0 0755
set_perm "$MODPATH/bin/adbhide_probe" 0 0 0755
set_perm "$MODPATH/bin/uid_watch" 0 0 0755
touch "$MODPATH/skip_mount"
ui_print "UID list: $CONFIG_FILE (one UID per line; existing entries are preserved)."
ui_print "Saving uids.txt reloads the scope automatically; no global property writes."
ui_print "Installation itself does not reload kernel code."
