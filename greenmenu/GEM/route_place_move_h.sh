#!/bin/sh
# Green menu: route tile place, "Move horizontally with the MMI knob" (speed_place.sh route h).
. "`dirname "$0"`/common.sh"
sh "$PKG/GEM/speed_place.sh" route h
exit 0
