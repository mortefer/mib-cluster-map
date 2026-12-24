#!/bin/sh
# Green menu (a test): the next value of CLUSTERMAP_STREET_CAPS, the two
# capability flags the HMI sends the cockpit: stock, 10, 01, 00, then stock
# again. StreetLabel in ClusterMapSpeed.jar sends them within a few seconds;
# watch whether the street label's empty frame goes, and what else changes.
. "`dirname "$0"`/common.sh"
CONF=/mnt/app/eso/lib/gal_dualscreen/gal_dualscreen.conf
now=`sed -n "s/^[ 	]*CLUSTERMAP_STREET_CAPS[ 	]*=[ 	]*\([^ 	]*\).*/\1/p" "$CONF" 2>/dev/null | sed -n '1p'`
case "$now" in
    10) next=01; what="first off, second on" ;;
    01) next=00; what="both off" ;;
    00) next=stock; what="the car's own" ;;
    *) next=10; what="first on, second off" ;;
esac
sh "$PKG/lsd_jar.sh" loaded ClusterMapSpeed.jar ||
    echo "Note: ClusterMapSpeed.jar is not loaded yet. Install (ClusterMap > 2) and reboot."
sh "$PKG/scripts/menu_switch.sh" CLUSTERMAP_STREET_CAPS "$next" now "Street frame test: flags $next ($what)"
exit 0
