#!/system/bin/sh
set -eu
MODDIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$MODDIR/internal.sh"
. "$MODDIR/scope.sh"
[ "$(id -u)" = 0 ] || exit 1
PARAMS=/sys/module/$KERNEL_NAME/parameters
if [ -e "$MODDIR/disable" ] || [ -e "$MODDIR/remove" ]; then
    if [ -d "$PARAMS" ]; then
        echo 0 > "$PARAMS/enabled"
        echo 0 > "$PARAMS/mask_properties"
    fi
    exit 0
fi
TARGET_UIDS=$(read_uid_file "$UID_FILE" 1) || {
    echo "Invalid UID list; current kernel scope was kept" >&2
    exit 2
}
TARGET_PKGS=$(resolve_pkg_names "$TARGET_UIDS")
if [ ! -d "$PARAMS" ]; then
    [ -n "$TARGET_UIDS" ] || { echo "Empty UID list; waiting for a configured UID"; exit 0; }
    /system/bin/sh "$MODDIR/load.sh" --load || exit 1
fi
[ "$(cat "$PARAMS/ready")" = Y ] || exit 1
printf '%s\n' "$TARGET_UIDS" > "$PARAMS/target_uids"
if [ -w "$PARAMS/target_pkgs" ]; then
    printf '%s\n' "$TARGET_PKGS" > "$PARAMS/target_pkgs"
fi
/system/bin/sh "$MODDIR/enable.sh"
printf 'Applied UIDs: '
cat "$PARAMS/target_uids"
if [ -r "$PARAMS/target_pkgs" ]; then
    printf 'Applied packages: '
    cat "$PARAMS/target_pkgs"
fi
# Preserve edits made after an upgrade was staged but before the next reboot.
if [ "$MODDIR" = /data/adb/modules/adb_socket_hide ] && [ -f /data/adb/modules_update/adb_socket_hide/uids.txt ]; then
    cp "$UID_FILE" /data/adb/modules_update/adb_socket_hide/.uids.next
    chmod 0600 /data/adb/modules_update/adb_socket_hide/.uids.next
    mv /data/adb/modules_update/adb_socket_hide/.uids.next /data/adb/modules_update/adb_socket_hide/uids.txt
fi
