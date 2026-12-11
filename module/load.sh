#!/system/bin/sh
set -eu
MODDIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
[ ! -e "$MODDIR/BLOCKED_RUNTIME_TEST" ] || {
    echo "Loading blocked: previous runtime test caused a kernel panic."
    exit 1
}
[ "$(id -u)" = 0 ] || { echo "Root required"; exit 1; }
case "${1:-}" in --load|--check-config) ;; *) echo "Use --load or --check-config"; exit 2;; esac
. "$MODDIR/internal.sh"
. "$MODDIR/scope.sh"
TARGET_UIDS=$(read_uid_file "$UID_FILE" 1) || {
    echo "Invalid UID scope; write at most 32 application UIDs, one per line, in $UID_FILE"
    exit 2
}
TARGET_PKGS=$(resolve_pkg_names "$TARGET_UIDS")
case "$MASK_PROPERTIES" in 0|1) ;; *) echo "Invalid MASK_PROPERTIES"; exit 2;; esac
if [ "$1" = --check-config ]; then
    echo "uid_file=$UID_FILE"
    echo "configured_target_uids=$TARGET_UIDS"
    echo "configured_target_pkgs=$TARGET_PKGS"
    echo "mask_properties=$MASK_PROPERTIES"
    if [ -r "/sys/module/$KERNEL_NAME/parameters/target_uids" ]; then
        printf 'loaded_target_uids='
        cat "/sys/module/$KERNEL_NAME/parameters/target_uids"
    fi
    if [ -r "/sys/module/$KERNEL_NAME/parameters/target_pkgs" ]; then
        printf 'loaded_target_pkgs='
        cat "/sys/module/$KERNEL_NAME/parameters/target_pkgs"
    fi
    exit 0
fi
[ "$(uname -r)" = "$(cat "$MODDIR/expected-kernel.txt")" ] || {
    echo "Kernel release differs from the audited build; refusing to load"
    exit 1
}
if [ -d "/sys/module/$KERNEL_NAME" ]; then
    echo "adb_socket_hide is already loaded"
    cat "/sys/module/$KERNEL_NAME/parameters/target_uids"
    exit 0
fi
[ -n "$TARGET_UIDS" ] || { echo "Empty UID list; kernel module not loaded"; exit 0; }
(cd "$MODDIR" && sha256sum -c checksums.sha256) || exit 1
umask 077
KPTR_SAVED=$(cat /proc/sys/kernel/kptr_restrict)
trap 'printf "%s\n" "$KPTR_SAVED" > /proc/sys/kernel/kptr_restrict' EXIT
trap 'exit 1' HUP INT TERM
if [ -n "$TARGET_PKGS" ]; then
    timeout 30 "$MODDIR/bin/adbhide_insmod" "$MODDIR/lib/adb_socket_hide.ko" \
        "target_uids=$TARGET_UIDS" "target_pkgs=$TARGET_PKGS" "mask_properties=$MASK_PROPERTIES" enabled=0 \
        > "$MODDIR/load.log" 2>&1 || {
            cat "$MODDIR/load.log"
            exit 1
        }
else
    timeout 30 "$MODDIR/bin/adbhide_insmod" "$MODDIR/lib/adb_socket_hide.ko" \
        "target_uids=$TARGET_UIDS" "mask_properties=$MASK_PROPERTIES" enabled=0 \
        > "$MODDIR/load.log" 2>&1 || {
            cat "$MODDIR/load.log"
            exit 1
        }
fi
[ "$(cat "/sys/module/$KERNEL_NAME/parameters/ready")" = Y ] || {
    echo "Hook setup did not finish; module stays inactive until reboot"
    exit 1
}
echo "Loaded inactive. Run enable.sh after inspecting load.log."
