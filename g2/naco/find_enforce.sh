#!/system/bin/sh
# find_enforce.sh - locate the kernel's SELinux "enforcing" flag on the Goggles 2, READ ONLY. Own device.
# Prints the symbol, its kernel address, and the byte currently there, and checks it matches `getenforce`.
# It does NOT write anything. The poke (set to 0 = permissive) is a separate, explicit step the user approves.
# Needs a root adb shell (su domain may read/write /dev/mem = kmem_device; here we only read).
KS=/proc/kallsyms
say() { echo "[find_enforce] $*"; }
cur=$(getenforce 2>/dev/null); say "getenforce = $cur"
[ -r "$KS" ] || { say "kallsyms not readable (kptr_restrict); need the on-device scan fallback"; exit 3; }
# Android 9 kernels: a global 'selinux_enforcing', or 'selinux_state' (flag at a small offset). Try both.
sym=$(busybox awk '$3=="selinux_enforcing"{print $1" "$3; found=1} END{if(!found) exit 1}' $KS) \
  || sym=$(busybox awk '$3=="selinux_state"{print $1" "$3}' $KS)
[ -n "$sym" ] || { say "no selinux_enforcing/selinux_state symbol in kallsyms"; exit 4; }
addr=0x${sym%% *}; name=${sym##* }
say "symbol: $name @ $addr"
if [ "$name" = selinux_enforcing ]; then
  byte=$(busybox devmem $addr 8 2>/dev/null)
  say "byte at $name = $byte  (expect 1 when Enforcing, 0 when Permissive)"
  say "ENFORCE_ADDR=$addr   # one byte; poke to 0 for permissive, 1 to restore"
else
  say "newer layout: selinux_state struct; the 'enforcing' bool is at a small offset (often +0). Read a few bytes:"
  for off in 0 1 2 3 4; do a=$(printf '0x%x' $(( addr + off ))); say "  +$off ($a) = $(busybox devmem $a 8 2>/dev/null)"; done
  say "pick the offset whose byte is 1 while Enforcing / 0 after 'setenforce 0' (verify live before trusting it)."
fi
