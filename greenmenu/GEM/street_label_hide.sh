#!/bin/sh
# Green menu switch: the car's street label at the bottom of the cockpit map
# goes out empty (StreetLabel in ClusterMapSpeed.jar; A6/A7 C7.5 K3663,
# P3634, K3341). The jar reads it again within a few seconds.
. "`dirname "$0"`/common.sh"
sh "$PKG/lsd_jar.sh" loaded ClusterMapSpeed.jar ||
    echo "Note: ClusterMapSpeed.jar is not loaded yet. Install (ClusterMap > 2) and reboot."
sh "$PKG/scripts/menu_switch.sh" CLUSTERMAP_STREET_LABEL hide now "Car's street label: hidden"
exit 0
