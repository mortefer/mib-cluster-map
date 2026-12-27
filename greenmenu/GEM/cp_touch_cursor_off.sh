#!/bin/sh
# Green menu switch for the touchpad cursor in CarPlay (scripts/menu_switch.sh).
. "`dirname "$0"`/common.sh"
sh "$PKG/scripts/menu_switch.sh" CLUSTERMAP_CP_TOUCH_CURSOR 0 phone "CarPlay touchpad cursor: OFF (CarPlay's touchpad stock again from the iPhone's next connection)"
exit 0
