#!/bin/sh
# Green menu (a test): the next value of CLUSTERMAP_STREET_MODE, the
# guidance mode sent to the cockpit: stock, rgi (arrows), kdk (turn view),
# compass, then stock again (the car's own, map). StreetLabel in
# ClusterMapSpeed.jar sends it within a few seconds; watch whether the
# street label's empty frame goes, and whether the map stays.
. "`dirname "$0"`/common.sh"
CONF=/mnt/app/eso/lib/gal_dualscreen/gal_dualscreen.conf
now=`sed -n "s/^[ 	]*CLUSTERMAP_STREET_MODE[ 	]*=[ 	]*\([^ 	]*\).*/\1/p" "$CONF" 2>/dev/null | sed -n '1p'`
case "$now" in
    rgi) next=kdk; what="turn view" ;;
    kdk) next=compass; what="compass" ;;
    compass) next=stock; what="the car's own" ;;
    *) next=rgi; what="arrows" ;;
esac
sh "$PKG/lsd_jar.sh" loaded ClusterMapSpeed.jar ||
    echo "Note: ClusterMapSpeed.jar is not loaded yet. Install (ClusterMap > 2) and reboot."
sh "$PKG/scripts/menu_switch.sh" CLUSTERMAP_STREET_MODE "$next" now "Street frame test: cockpit mode $next ($what)"
exit 0
