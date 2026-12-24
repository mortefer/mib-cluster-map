#!/bin/sh
# Green menu switch for the touchpad cursor in CarPlay (AaTouch with CpTouch,
# in ClusterMapAaTouch.jar, started by ClusterMapStart.jar), which reads its
# line again within 2 s. The iPhone is told of a touchscreen when it
# connects, so it counts from the next connection.
. "`dirname "$0"`/common.sh"
sh "$PKG/lsd_jar.sh" loaded ClusterMapAaTouch.jar ||
    echo "Note: the cursor's jar (ClusterMapAaTouch.jar) is not loaded yet. Install (ClusterMap > 2) and reboot."
sh "$PKG/scripts/menu_switch.sh" CLUSTERMAP_CP_TOUCH_CURSOR 1 phone "CarPlay touchpad cursor: ON (/tmp/clustermap-aatouch.log). In CarPlay swipes move a cursor and a tap touches, with the cursor's speed, edge and drag settings; OFF is 20"
exit 0
