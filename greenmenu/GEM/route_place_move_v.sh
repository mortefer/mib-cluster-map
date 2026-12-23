#!/bin/sh
# Green menu: route tile place, "Move vertically with the MMI knob" (speed_place.sh route v).
. "`dirname "$0"`/common.sh"
sh "$PKG/GEM/speed_place.sh" route v
exit 0
