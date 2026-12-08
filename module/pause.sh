#!/system/bin/sh
set -eu
MODDIR=${0%/*}
. "$MODDIR/internal.sh"
[ "$(id -u)" = 0 ] || exit 1
/system/bin/sh "$MODDIR/stop-watch.sh" || exit 1
if [ -d "/sys/module/$KERNEL_NAME" ]; then
    echo 0 > "/sys/module/$KERNEL_NAME/parameters/enabled"
    echo 0 > "/sys/module/$KERNEL_NAME/parameters/mask_properties"
fi
echo "Hiding paused. Reboot is required to remove the kernel hooks."
