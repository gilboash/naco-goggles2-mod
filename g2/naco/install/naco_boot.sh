#!/system/bin/sh
# naco_boot.sh - run at boot by a one-line hook appended to /system/bin/start_dji_system.sh (start_dji_system domain,
# which sepolicy confirms has kmem_device write). It flips the kernel SELinux enforce byte to permissive (RAM only, as on
# G3) so the touch-watcher can read /dev/input/event7 and the radio bring-up gets USB; then it arms NACO (3s hold launches).
# VERIFIED address, never guessed: selinux_enforcing is at phys 0x12c85b4 (see g2/tools/find_enforce_g2.py). The byte is
# guard-read first and only written if it reads the expected 1; written back-verified. Reversible: reboot restores
# enforcing (RAM only), and removing the hook line + these files removes it entirely. Safe: does nothing if the byte is
# not the expected value (address wrong/firmware changed), and is backgrounded so it cannot delay or break boot.
D=/data/local/tmp/naco
BB=/sbin/busybox
ENFORCE_ADDR=0x12c85b4                     # phys selinux_enforcing (int; low byte is the flag on little-endian)
L=$D/boot.log
log() { echo "$(date +%H:%M:%S) $*" >> $L; }
log "naco_boot start (ctx $(cat /proc/self/attr/current 2>/dev/null))"

pre=$($BB devmem $ENFORCE_ADDR 8 2>>$L)
case "$pre" in
  0x01|0x1|1)
    $BB devmem $ENFORCE_ADDR 8 0x00
    post=$($BB devmem $ENFORCE_ADDR 8)
    log "enforce $pre -> $post (getenforce: $(getenforce 2>&1))"
    [ "$post" = 0x00 ] || { log "write did not stick ($post); aborting arm"; exit 0; }
    ;;
  0x00|0x0|0)
    log "enforce already $pre (permissive); continuing to arm" ;;
  *)
    log "enforce byte reads '$pre', not the expected 1/0 - NOT writing (address may be wrong); leaving as is, not arming"
    exit 0 ;;
esac

# arm the touch-watcher (3-second hold launches NACO). naco_g2.sh re-checks its own locks.
sh $D/naco_g2.sh arm >> $L 2>&1 && log "armed" || log "arm failed"
