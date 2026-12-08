#!/system/bin/sh
MODDIR=${0%/*}
. "$MODDIR/internal.sh"
/system/bin/sh "$MODDIR/stop-watch.sh"
if [ -d "/sys/module/$KERNEL_NAME" ]; then
    echo 0 > "/sys/module/$KERNEL_NAME/parameters/enabled"
    echo 0 > "/sys/module/$KERNEL_NAME/parameters/mask_properties"
fi
echo "Hiding disabled. Reboot clears the kernel hooks and existing property views."
