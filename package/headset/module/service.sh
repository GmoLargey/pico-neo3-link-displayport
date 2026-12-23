#!/system/bin/sh
# Started by Magisk at boot.
DIR=${0%/*}
(
  until [ "$(getprop sys.boot_completed)" = 1 ]; do sleep 2; done
  while [ -x "$DIR/n3ldpd" ] && [ ! -f "$DIR/disable" ] && [ ! -f "$DIR/remove" ]; do
    "$DIR/n3ldpd" >"$DIR/n3ldpd.log" 2>&1
    [ $? = 3 ] && exit 0 # already running
    sleep 3
  done
) &
