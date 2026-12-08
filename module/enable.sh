#!/system/bin/sh
set -eu
MODDIR=${0%/*}
. "$MODDIR/internal.sh"
[ "$(id -u)" = 0 ] || exit 1
[ "$(cat "/sys/module/$KERNEL_NAME/parameters/ready")" = Y ] || exit 1
echo "$MASK_PROPERTIES" > "/sys/module/$KERNEL_NAME/parameters/mask_properties"
echo 1 > "/sys/module/$KERNEL_NAME/parameters/enabled"
cat "/sys/module/$KERNEL_NAME/parameters/stats"
