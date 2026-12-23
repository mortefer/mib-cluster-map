#!/bin/sh
# Green menu switch for the route tile (scripts/menu_switch.sh). Puts back
# what ON changed: the Android Auto version (from the next start) and the
# hardware decoder's direct drawing, the latter only while the speed badge,
# which needs it off as well, is off too.
. "`dirname "$0"`/common.sh"
CONF=/mnt/app/eso/lib/gal_dualscreen/gal_dualscreen.conf
MINOR_MARK="$PKG/GEM/route_tile_minor.mark"
DIRECT_MARK="$PKG/GEM/route_tile_direct.mark"
sh "$PKG/scripts/menu_switch.sh" CLUSTERMAP_ROUTE_TILE 0 now "Route tile: OFF"
if grep -q '^[ 	]*GAL_NAV_ROUTE_STATE[ 	]*=[ 	]*1' "$CONF" 2>/dev/null; then
    sh "$PKG/scripts/menu_switch.sh" GAL_NAV_ROUTE_STATE 0 reboot "Route data for the tile: off"
fi
if [ -f "$MINOR_MARK" ]; then
    OLD=`sed -n '1p' "$MINOR_MARK" 2>/dev/null`
    case "$OLD" in [2-5]) ;; *) OLD=5 ;; esac
    sh "$PKG/scripts/menu_switch.sh" GAL_DUALSCREEN_AAP_MINOR "$OLD" reboot "Android Auto 1.$OLD again, as before the route tile"
    case $? in 0|3) rm -f "$MINOR_MARK" ;; esac
fi
if [ -f "$DIRECT_MARK" ]; then
    BADGE=`sed -n 's/^[ 	]*CLUSTERMAP_SPEED_BADGE[ 	]*=[ 	]*\([0-9]*\).*/\1/p' "$CONF" 2>/dev/null | sed -n '1p'`
    if [ "$BADGE" = 1 ]; then
        # the badge needs it too: its OFF puts it back
        mv -f "$DIRECT_MARK" "$PKG/GEM/speed_badge_direct.mark"
    else
        sh "$PKG/scripts/menu_switch.sh" GAL_PLAYER_NVSS_DIRECT 1 phone "Hardware decoder: draws straight to the cockpit again"
        case $? in 0|3) rm -f "$DIRECT_MARK" ;; esac
    fi
fi
exit 0
