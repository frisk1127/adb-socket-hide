#!/system/bin/sh
set -eu
MODDIR=${0%/*}
. "$MODDIR/internal.sh"
[ "$(id -u)" = 0 ] || exit 1
echo 0 > "/sys/module/$KERNEL_NAME/parameters/enabled"
echo 0 > "/sys/module/$KERNEL_NAME/parameters/mask_properties"
echo "Hiding paused. Reboot is required to remove the kernel hooks."
