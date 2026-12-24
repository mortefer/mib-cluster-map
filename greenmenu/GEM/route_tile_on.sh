#!/bin/sh
# Green menu switch for the route tile (player/route_tile.h; the route data
# from the hook, src/nav_route.c): "Then" and the turn after the next, and the
# time left, distance left and arrival time, joined to Google's turn card, on
# the Audi A6/A7 C7.5, and on the A3 8V ("routesport" in profiles.conf) in
# its Sport view only. The player reads the switch again within a few
# seconds; the route data needs Android Auto 1.6 or later, so this raises
# GAL_DUALSCREEN_AAP_MINOR to 7 where it is lower (from the next start) and
# leaves a mark so OFF puts the old value back. Drawn with OpenGL, so the
# hardware decoder must decode into memory, as for the speed badge.
. "`dirname "$0"`/common.sh"
CONF=/mnt/app/eso/lib/gal_dualscreen/gal_dualscreen.conf
MINOR_MARK="$PKG/GEM/route_tile_minor.mark"
DIRECT_MARK="$PKG/GEM/route_tile_direct.mark"
setting()
{
    sed -n "s/^[ 	]*$1[ 	]*=[ 	]*\([^ 	]*\).*/\1/p" "$CONF" 2>/dev/null | sed -n '1p'
}
if ! route_tile_train "$PKG/profiles.conf" "$TRAIN"; then
    echo "The route tile is only for the Audi A6/A7 C7.5 and the A3 8V for now (this unit: $TRAIN). Nothing changed."
    exit 0
fi
if ! train_c75 "$TRAIN" && [ -z "`setting CLUSTERMAP_ROUTE_TILE_VIEW`" ]; then
    sh "$PKG/scripts/menu_switch.sh" CLUSTERMAP_ROUTE_TILE_VIEW sport phone "Route tile: in the Sport view only, where Google's card leaves the time out"
fi
sh "$PKG/lsd_jar.sh" loaded ClusterMapSpeed.jar ||
    echo "Note: the knob's jar (ClusterMapSpeed.jar) is not loaded yet, so the tile cannot be placed with the knob. Install (ClusterMap > 2) and reboot."
sh "$PKG/scripts/menu_switch.sh" CLUSTERMAP_ROUTE_TILE 1 now "Route tile: ON"
# The hook sees only GAL_ settings: this one makes it write the route file.
if [ "`setting GAL_NAV_ROUTE_STATE`" != 1 ]; then
    sh "$PKG/scripts/menu_switch.sh" GAL_NAV_ROUTE_STATE 1 reboot "Route data for the tile from the hook"
fi
MINOR=`setting GAL_DUALSCREEN_AAP_MINOR`
case "$MINOR" in
    [6-9])
        echo "Android Auto 1.$MINOR is set: the phone sends the route data."
        ;;
    *)
        sh "$PKG/scripts/menu_switch.sh" GAL_DUALSCREEN_AAP_MINOR 7 reboot "Android Auto 1.7 for the route tile's data (was 1.${MINOR:-2}); a test: check the cockpit's own turn arrows, the HUD and phone calls on the first route"
        if [ $? -eq 0 ]; then
            echo "${MINOR:-2}" > "$MINOR_MARK"
        fi
        ;;
esac
DIRECT=`setting GAL_PLAYER_NVSS_DIRECT`
if [ "$DIRECT" != 0 ]; then
    sh "$PKG/scripts/menu_switch.sh" GAL_PLAYER_NVSS_DIRECT 0 phone "Hardware decoder: decodes into memory, so the tile can be drawn (only matters with the hardware decoder)"
    if [ $? -eq 0 ]; then
        : > "$DIRECT_MARK"
    fi
fi
exit 0
