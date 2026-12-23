#!/bin/sh
# Green menu: route tile place, "Back to the built-in place and size" (speed_place.sh route reset).
. "`dirname "$0"`/common.sh"
sh "$PKG/GEM/speed_place.sh" route reset
exit 0
