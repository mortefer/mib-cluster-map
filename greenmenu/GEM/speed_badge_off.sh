#!/bin/sh
# Green menu switch for the speed badge (scripts/menu_switch.sh). Puts the
# hardware decoder back to drawing straight to the cockpit only when 1
# or 2 changed it (an Audi TT keeps its GAL_PLAYER_NVSS_DIRECT=0), and only
# while the route tile, which needs it too, is off.
. "`dirname "$0"`/common.sh"
MARK="$PKG/GEM/speed_badge_direct.mark"
sh "$PKG/scripts/menu_switch.sh" CLUSTERMAP_SPEED_BADGE 0 now "Speed badge: OFF"
if [ -f "$MARK" ]; then
    TILE=`sed -n 's/^[ 	]*CLUSTERMAP_ROUTE_TILE[ 	]*=[ 	]*\([0-9]*\).*/\1/p' /mnt/app/eso/lib/gal_dualscreen/gal_dualscreen.conf 2>/dev/null | sed -n '1p'`
    if [ "$TILE" = 1 ]; then
        # the route tile needs it too: its OFF puts it back
        mv -f "$MARK" "$PKG/GEM/route_tile_direct.mark"
    else
        sh "$PKG/scripts/menu_switch.sh" GAL_PLAYER_NVSS_DIRECT 1 phone "Hardware decoder: draws straight to the cockpit again"
        case $? in 0|3) rm -f "$MARK" ;; esac
    fi
fi
exit 0
