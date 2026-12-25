#!/system/bin/sh
# Stop NACO and delete every file a NACO G2 release put on the goggles. Runs ON THE GOGGLES.
# Pushed and run by install.sh / the web installer before a new release is copied (so an old release never mixes with the
# new one) and by "Remove". Safe to run when nothing is installed. A power cycle alone also restores stock (RAM-only radio).
#   sh /data/local/tmp/naco/naco_uninstall_g2.sh            stop and delete, clear the touch-launch boot trigger
#   sh /data/local/tmp/naco/naco_uninstall_g2.sh --check    only print "version boot running" (boot/running 0 or 1)
D=/data/local/tmp; DIR=$D/naco; O=$D/odji; SLOT=/cache/upgrade_test; KW=/cache/naco/naco_keywatch_g2

if [ "$1" = --check ]; then
    v=$(cat $DIR/NACO_VERSION 2>/dev/null); [ -n "$v" ] || { [ -x $DIR/g2_live ] && v=unknown; }
    b=0; grep -q naco $SLOT/UP_INFO_BLK_UP_TEST_SAVED_CMD 2>/dev/null && b=1
    r=0; pgrep -x naco_view_g2 >/dev/null 2>&1 && r=1
    echo "${v:-none} $b $r"; exit 0
fi

# 1. stop NACO cleanly if it is running (restores DJI's UI and resets the radio to DJI's own)
if pgrep -x naco_view_g2 >/dev/null 2>&1 || [ -d $DIR/naco.lock ]; then
    [ -f $DIR/naco_g2.sh ] && sh $DIR/naco_g2.sh stop >> $DIR/naco.log 2>&1
fi

# 2. the touch watcher and any leftover NACO processes
stop naco_watch 2>/dev/null; pkill -x naco_keywatch_g2 2>/dev/null
pkill -x naco_touch_g2 2>/dev/null
pkill -x naco_dvr_g2 2>/dev/null          # it closes its file first
pkill -x naco_view_g2 2>/dev/null; sleep 1; pkill -9 -x naco_view_g2 2>/dev/null
pkill -x g2_live 2>/dev/null; sleep 1; pkill -9 -x g2_live 2>/dev/null

# 3. every installed file (binaries, scripts, logs, the radio folder incl. any images the user pushed)
rm -rf $DIR
rm -f $O/naco.rc; rmdir $O 2>/dev/null     # only if nothing else lives there

# 4. the touch-launch boot trigger and its watcher
rm -rf /cache/naco
if grep -q naco $SLOT/UP_INFO_BLK_UP_TEST_SAVED_CMD 2>/dev/null; then
    rm -f $SLOT/UP_INFO_BLK_UP_TEST_SAVED_CMD; : > $SLOT/upgrade_info; chmod 600 $SLOT/upgrade_info
fi
sync
echo "NACO removed"
