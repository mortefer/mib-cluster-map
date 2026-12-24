#!/bin/sh
# Green menu: the route tile's settings, what it shows now and the last
# lines of the car clock's log (the time zone).
. "`dirname "$0"`/common.sh"
CONF=/mnt/app/eso/lib/gal_dualscreen/gal_dualscreen.conf
setting()
{
    v=`sed -n "s/^[ 	]*$1[ 	]*=[ 	]*\([^ 	]*\).*/\1/p" "$CONF" 2>/dev/null | sed -n '1p'`
    echo "${v:-$2}"
}
echo "CLUSTERMAP_ROUTE_TILE: `setting CLUSTERMAP_ROUTE_TILE 0` (1 = on)"
echo "CLUSTERMAP_FULL_FRAME: `setting CLUSTERMAP_FULL_FRAME 0` (1 = the tile stays hidden)"
echo "Android Auto version claimed: 1.`setting GAL_DUALSCREEN_AAP_MINOR 2` (the tile needs 1.6 or later, counts after a reboot)"
echo "CLUSTERMAP_ROUTE_TILE_VIEW: `setting CLUSTERMAP_ROUTE_TILE_VIEW any` (the cockpit view the tile shows in)"
if [ -r /tmp/clustermap-view ]; then
    echo "Cockpit view now: `cat /tmp/clustermap-view`"
fi
echo "GAL_PLAYER_NVSS_DIRECT: `setting GAL_PLAYER_NVSS_DIRECT 1` (1 = no tile with the hardware decoder)"
if sh "$PKG/lsd_jar.sh" loaded ClusterMapSpeed.jar; then
    echo "Knob and clock jar: loaded (ClusterMapSpeed.jar)"
else
    echo "Knob and clock jar: not loaded; install again (ClusterMap > 2) and reboot."
fi
if [ -r /tmp/clustermap-route.state ]; then
    echo "Route data now (from the phone):"
    sed -n '1,20p' /tmp/clustermap-route.state | sed 's/^/  /'
else
    echo "Route data: none yet (only during an Android Auto route at 1.6 or later)."
fi
if [ -r /tmp/clustermap-routetile.where ]; then
    echo "Tile drawn at (window w h, x y, w h): `cat /tmp/clustermap-routetile.where`"
fi
if [ -r /tmp/clustermap-clock.state ]; then
    echo "Car's clock (h m s zone summer at): `cat /tmp/clustermap-clock.state`"
fi
f=/tmp/clustermap-clock.log
if [ -r "$f" ]; then
    echo "Last lines of $f:"
    tail -5 "$f" | sed 's/^/  /'
fi
exit 0
