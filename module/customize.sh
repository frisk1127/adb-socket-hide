#!/system/bin/sh
[ "${KSU:-false}" = true ] || [ -n "${MAGISK_VER_CODE:-}" ] || abort "Magisk or KernelSU is required."
[ "$ARCH" = arm64 ] || abort "Only arm64 is supported."
[ "$(uname -r)" = "$(cat "$MODPATH/expected-kernel.txt")" ] || abort "Kernel release mismatch."
CONFIG_DIR=/data/adb/adb_socket_hide
CONFIG_FILE=$CONFIG_DIR/uids.txt
mkdir -p "$CONFIG_DIR" || abort "Cannot create configuration directory."
if [ ! -f "$CONFIG_FILE" ]; then
    cp "$MODPATH/default-uids.txt" "$CONFIG_FILE" || abort "Cannot create UID list."
fi
set_perm "$CONFIG_DIR" 0 0 0700
set_perm "$CONFIG_FILE" 0 0 0600
set_perm_recursive "$MODPATH" 0 0 0755 0644
for name in load.sh enable.sh pause.sh service.sh uninstall.sh; do
    set_perm "$MODPATH/$name" 0 0 0755
done
set_perm "$MODPATH/bin/adbhide_insmod" 0 0 0755
set_perm "$MODPATH/bin/adbhide_probe" 0 0 0755
touch "$MODPATH/skip_mount"
ui_print "UID list: $CONFIG_FILE (one UID per line; existing entries are preserved)."
ui_print "The service loads once after boot; no global property watchdog."
ui_print "Installation itself does not reload kernel code."
