#!/system/bin/sh
# naco_boot.sh - run at boot by a 2-line hook appended to /system/bin/start_dji_system.sh (start_dji_system domain,
# which may write /dev/mem). It flips the kernel's SELinux enforce byte to permissive (as on G3) so the touch-watcher,
# which must read /dev/input/event7, can run; then it arms NACO. Reversible: remove the hook lines and these files.
# The enforce address is NOT guessed - it is written here only after being found and verified live with find_enforce.sh,
# and the byte is checked to read back as expected before and after. If anything looks wrong it does nothing.
D=/data/local/tmp/naco
log() { echo "$(date +%H:%M:%S) $*"; }
ENFORCE_ADDR=__FILL_IN_AFTER_find_enforce__      # e.g. 0xffffff80.... ; one byte; verified, never guessed
[ "$ENFORCE_ADDR" = "__FILL_IN_AFTER_find_enforce__" ] && { log "enforce addr not set yet; not poking, not arming"; exit 0; }
want_perm=1
if [ "$(getenforce)" = Enforcing ] && [ "$want_perm" = 1 ]; then
  pre=$(busybox devmem $ENFORCE_ADDR 8)
  if [ "$pre" = 0x01 ] || [ "$pre" = 1 ] || [ "$pre" = 0x1 ]; then
    busybox devmem $ENFORCE_ADDR 8 0x00
    log "enforce $pre -> $(busybox devmem $ENFORCE_ADDR 8); getenforce now $(getenforce)"
  else
    log "enforce byte reads $pre, not the expected 1 - NOT writing (address may be wrong); leaving Enforcing"
    exit 0
  fi
fi
# arm the touch-watcher (3-second hold launches NACO). naco_g2.sh re-checks its own locks.
sh $D/naco_g2.sh arm && log "armed"
