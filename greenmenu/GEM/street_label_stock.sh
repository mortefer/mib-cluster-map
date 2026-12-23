#!/bin/sh
# Green menu switch: the car's street label at the bottom of the cockpit map
# as stock draws it. The jar reads it again within a few seconds.
. "`dirname "$0"`/common.sh"
sh "$PKG/scripts/menu_switch.sh" CLUSTERMAP_STREET_LABEL stock now "Car's street label: as stock"
exit 0
