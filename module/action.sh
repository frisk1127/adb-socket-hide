#!/system/bin/sh
MODDIR=${0%/*}
/system/bin/sh "$MODDIR/reload.sh"
echo "Scope file: $MODDIR/uids.txt"
echo "Restart affected apps to refresh existing property views."
