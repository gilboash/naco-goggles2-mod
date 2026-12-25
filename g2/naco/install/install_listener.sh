#!/system/bin/sh
# Install (or remove) the NACO touch listener persistently on the Goggles 2. Run as the adb/su shell.
#   install_listener.sh install   - remount /vendor rw, place the .so + override .rc, restart the UI
#   install_listener.sh remove    - delete them, restart the UI (full revert; a reboot also restores stock)
# The listener only DETECTS the 3 s hold and writes /data/local/tmp/naco/launch; it performs no radio bring-up
# (the dji_glasses domain cannot open the radio USB). License: MIT.
set -e
SRC=/data/local/tmp/naco
case "$1" in
  install)
    mount -o remount,rw /vendor
    mkdir -p /vendor/odji
    cp $SRC/naco_hook_g2.so /vendor/odji/naco_hook_g2.so
    chmod 644 /vendor/odji/naco_hook_g2.so
    chcon u:object_r:vendor_file:s0 /vendor/odji/naco_hook_g2.so 2>/dev/null || true
    cp $SRC/naco.rc /vendor/etc/init/naco.rc
    chmod 644 /vendor/etc/init/naco.rc
    chcon u:object_r:vendor_configs_file:s0 /vendor/etc/init/naco.rc 2>/dev/null || true
    sync; mount -o remount,ro /vendor 2>/dev/null || true
    echo "installed. restart the UI to load it:"
    echo "  setprop dji.glasses_service 0; sleep 2; setprop dji.glasses_service 1"
    ;;
  remove)
    mount -o remount,rw /vendor
    rm -f /vendor/etc/init/naco.rc /vendor/odji/naco_hook_g2.so
    rmdir /vendor/odji 2>/dev/null || true
    sync; mount -o remount,ro /vendor 2>/dev/null || true
    echo "removed. restart the UI (or reboot) to restore stock."
    ;;
  *) echo "usage: $0 install|remove"; exit 1;;
esac
