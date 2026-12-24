# Route tile beside Google's card, and our own street name (spec)

Status: first test build (steps 1 to 3 together), not yet in a car. Branch
`eta-remaining`, on `speed-badge` (#352); the test card is built joined with
the #334 touchpad work.

## What it is for

On the cockpit map, Android Auto shows Google's turn card. When Google has
room it draws more under the card: a "Then" row with the turn after next,
and a dark strip with the time left, the distance left and the arrival time
("26 min · 21 km · 18:09", K3663 on 2026-11-21 with v1.2.9). On the A6/A7
C7.5 it mostly draws the card alone. The route tile adds the missing part,
drawn by our player, in Google's own look, as a column joined to the card's
right edge.

What decides it (found 2026-12-23, corrects an earlier note here that blamed
full frame): the room Google is given, not full frame. The K3663 car ran full
frame in every install, v1.2.9 included, with the same frame, DPI (201 sent)
and protocol (1.5). Only the owner's `GAL_SECONDARY_INSETS` changed, from
40,100,127,95 (the ETA strip drawn) to 10,110,127,95 (card alone): in full
frame the hook takes the 91-line band margin off top and bottom and scales by
the pixel aspect, so the bottom inset sent went from 14 to 31. A bigger safe
area brings Google's own strip back (#154: a bigger window), but the card
grows with it and crowds the cockpit, so the tile is kept: on the A6/A7 C7.5
only for now (`train_c75` in scripts/lib_unit.sh: the `AU57x` trains and the
Taiwanese `AUG11` ones), with full frame or without.

A second, separate feature hides the car's own street label at the bottom of
the cockpit map ("E28/Galvės gatvė"), which the MMI navigation sends in
every view, compass included, and draws the street name ourselves instead,
in the same style as the tile.

Both are off until switched on.

## 1. The route tile

### Look

As built (2026-12-24, the owner's reference mock-up): 104 x 66 on the A6/A7
C7.5, joined to the card's right edge, only the outer corners rounded.

```
 ┌──────────────────────────────┬──────────────┐
 │  ↰  5.9 km                   │ THEN       ↰ │  teal header, a third high:
 │     Veisiejų g.              ├──────────────┤  "THEN" left, icon right
 │                              │     27m      │  time left, big
 │                              │ 21km · 18:26 │  distance · arrival
 └──────────────────────────────┴──────────────┘
       Google's card (theirs)        ours
```

- Numbers in Roboto Condensed Bold, white; units ("m", "h", "km", a time
  zone, "PM") 62% of that and in Google's grey #9AA0A6; time left as
  "27min", "1h05m", "2h", "<1min" ("min" alone, as "m" reads as metres). The
  distance is the phone's text, with its unit added when the phone sends
  the number alone ("18" with unit 2 is "18 km"). Each line centred, shrunk to fit if needed.
- No next step: no header, the two lines in the middle of the tile, a
  little bigger (the phone has sent no second step on any drive so far).
- Fixed height (the knob's size), all four corners rounded: Google's card
  grows with lanes and a second line, and following it was dropped
  (2026-12-24) as the tile then had nothing more to show.
- A soft dark shadow round it (4 px, a pixel lower than the box), day and
  night, so it sits above Google's card.
- Day look: the teal is read from the picture, so it follows Google's
  colours. The strip is near-black at night and white by day (numbers
  #202124, units #5F6368), switched by the map's brightness under the card
  (the middle of five points; day above 150, night below 110). Not yet
  car-checked: the player logs the colour under its sample point and the
  map's brightness as they change, for the first day drive.

- One column, flush against the card's right edge, the card's height. Only
  the outer corners are rounded (the card's radius), so card and column
  read as one card.
- Top part: "Then" and the turn after next, on the card's teal. The teal is
  read from the live picture at a point inside the card, so it is exact and
  follows Google's day and night colours. If that point does not look like
  the card (no route, something over it), the column is not drawn.
- Bottom part: Google's near-black strip, white text, three lines: time
  left, distance left, arrival time. The minutes take Google's traffic
  colours (green, amber, red) if the phone sends a traffic state; otherwise
  white.
- Text in the units and format the phone sends: "27 min", "1 h 5 min",
  "21 km", "800 m", "13 mi", and the arrival time as the phone's own string
  ("18:26", "6:26 PM"). The unit's clock is not used (it is 1970 on the
  unit's Java side, so nothing is computed from it).
- A short column: if "Then" has nothing (no next step) or the space is too
  narrow at the chosen size, the column shows the three ETA lines only.

### When it shows

- Only during an Android Auto route (route data fresh, see Data).
- The hook takes only `GAL_` settings into its environment, so the route
  file is switched by `GAL_NAV_ROUTE_STATE=1`, which the install and the
  menu's ON set with the tile (the first drive had the tile on and no file).
- Only on the A6/A7 C7.5 for now, with full frame or without, and on a
  `routesport` train (the A3 8V, P5089): the install turns the line off on
  any other train and the green menu's switch refuses.
- The A3 8V (#329): its Virtual Cockpit's Large view gives Google room for
  the time, distance and arrival under the card; the Sport view (the map a
  strip left of the dial) does not. `CLUSTERMAP_ROUTE_TILE_VIEW=sport` (set
  there by the install and the switch) shows the tile only while the hook's
  last view sent to the phone is `sport` (`/tmp/clustermap-view`, written by
  src/gal_hook.c on every switch and at start). Its place for the 1440x455
  window hangs under the card's left end, touching it and a little further
  left; the card's colour is read just above the tile, the map's brightness
  under the tile only (across the window it would read the dial). From a
  video, not car-tested; it needs `GAL_PLAYER_NVSS_DIRECT=0` there (the
  hardware decoder at 1080p), which the switch sets and the install names.
- Not on CarPlay (no route data from the phone this way).
- Hidden 10 s after the last route data (the route ended or the phone went).

### Placing: as the speed badge

The tile is placed exactly the way the speed badge is, with its own green
menu screen and the same knob mode (player/badge.h, SpeedPlace.java):

| Entry | What it does |
|---|---|
| 1 | Route tile ON |
| 2 | Route tile OFF |
| 3-6 | Start from a corner: top left, top right, bottom left, bottom right |
| 7 | Move horizontally: turn the MMI knob, press it to save |
| 8 | Move vertically: turn the MMI knob, press it to save |
| 9 | Size: turn the MMI knob, press it to save |
| 10 | Back to the built-in place and size |
| 11 | The car's street label: hide |
| 12 | The car's street label: as stock |
| 13 | Status: what it shows now, and the logs' last lines |

The menu is ClusterMap > ClusterMapRoute. Entries 1 to 10 are numbered one
lower than first planned (3 to 6 the corners); 11 and 12 are part 2's switch.
ON also raises `GAL_DUALSCREEN_AAP_MINOR` to 7 where it is lower and full
frame is off (from the next start), leaving a mark so OFF puts the old value
back, as the badge's switch does with the hardware decoder.

- Each detent moves the tile 2 px (three times that when turned fast); the
  tile moves on the cockpit as the knob turns; the knob press or BACK saves.
  While placing, the knob's turns are kept from the HMI, as for the badge.
- Size is the tile's height in window pixels; the width follows from it.
  Limits: at least big enough to read, at most a third of the window height,
  always fully inside the window.
- Settings, as the badge's: `CLUSTERMAP_ROUTE_TILE=0|1`,
  `CLUSTERMAP_ROUTE_TILE_LEFT/_RIGHT/_TOP/_BOTTOM` (-1 the place's own),
  `CLUSTERMAP_ROUTE_TILE_SIZE` (0 the place's own). The menu's place file
  wins until reboot; a save writes the settings.
- Built-in places by cockpit window size, as `kBadgePlaces`: the
  800x298 window (A6/A7 C7.5) gets the place found in the car, joined to
  the card. Other windows start top right until a place is sent in. Every
  save appends a line to `ClusterMap/run_logs/route_tile_places.txt` (the
  window size, the place, and the card's DPI and insets), for presets.
- Placing is easiest during a route; outside one, while the menu's placing
  runs, the tile shows sample text ("Then ↖ / 27 min / 21 km / 18:26") so it
  can be placed at a standstill.

Shared code: the knob placing (SpeedPlace and its filter, the player's
place file and limits) is made general once, for any placeable item (the
speed badge, the route tile, later the street name), not copied. That
code
is in #352 (speed badge), so this work goes on top of #352: either after
it merges, or on a branch stacked on it.

### Data

The phone sends the tile's route data only from Android Auto protocol 1.6
(the tile claims 1.7, see below):
0x8006 NavigationState (the steps: manoeuvre type, roundabout exit, angle,
lanes) and 0x8007 NavigationCurrentPosition (the current step's distance and
time; the destinations, nearest first: distance, ETA string, seconds to
arrival; the current road). The package ships 1.5
(`GAL_DUALSCREEN_AAP_MINOR=5`); at 1.6 and later the hook already
translates 0x8006/0x8007 into the old turn messages for the car
(src/nav_translate.c), but that has never been car-tested.

- The hook parses, per 0x8007: seconds to arrival, metres to the
  destination, the ETA string, and the traffic state if there is one; per
  0x8006: the second step's manoeuvre (the "Then" turn).
- It (`src/nav_route.c`) writes `/tmp/clustermap-route.state` on every
  route message (0x8007 comes about once a second), as `key=value` lines
  ending in `end=<seq>`, like `/tmp/clustermap-rgd.state`: `active`,
  `status`, `left_s`, `dest_m`, `dest_text`, `dest_units`, `eta`, `step_m`,
  `step_s`, `step_text`, `steps`, `then_type`, `then_exit`, `then_angle`,
  `then_road`, `road`, `dest_name` (-1 or empty: not sent). Written in place
  (/tmp has no rename); the file older than 10 s, or `active=0`: no route.
  Deleted at a new session and when gal exits.
- The 1.7 schema (kkrvch's kombibridge `shim/src/navproto.h`, from Google's
  DHU and open-android-auto): 0x8007 `step=1 {distance=1, seconds=2}`,
  `destination=2 {distance=1, eta=2 (string), seconds=3}`, `current_road=3
  {text=1}`; distance `{meters=1, display=2, units=3}`; 0x8006 `steps=1`
  (repeated; `steps[1]` is "Then": `maneuver=1 {type=1, exit=2, angle=3}`,
  `road_info=4`), `destinations=2 {address=1}`. No traffic state in it: the
  hook logs every field number it sees (`event=nav.route.fields`), so the
  drive shows whether one comes.
- On by `CLUSTERMAP_ROUTE_TILE=1` in the hook (or `GAL_NAV_ROUTE_STATE=1`
  for the file alone).
- The player reads it four times a second, as the speed state.
- The tile claims protocol 1.7: switching the tile on raises
  `GAL_DUALSCREEN_AAP_MINOR` to 7 at the next install (a setting you can
  take back), on the A6/A7 C7.5 only; elsewhere the install keeps its own
  value. Risk: the car's own turn
  arrows and HUD then depend on the hook's translation. Step 1 below tests
  exactly that before any drawing.

Why 1.7, not 1.6 (from the firmware in `Trains`):

- Every train carries one of two receiver builds, both from the same
  2017 code (`eso1711`): `libautoreceiver.so` `b04cb5cf` (K3663, P3634,
  K1006, P4521, P4526, P4709, P5088, P5089, P5098) and
  `libautoreceiver_qnx.so.1` `c4b06d69` (K3331, K3341, K3342, K3346,
  P3241). Both are 1.2 receivers: they know 0x8003, 0x8004 and 0x8005
  only, not 0x8006/0x8007.
- 0x8005 holds only metres and seconds to the next turn. Time, distance
  and arrival at the destination, traffic and the step after next exist
  only in 0x8006/0x8007, so the unit must claim at least 1.6.
- The phone switches to 0x8006/0x8007 at 1.6 (#4: on SEAT `P4709` the
  pictograms work at 2 to 5 and stop at 6).
- Between 6 and 7 the firmware decides nothing: neither receiver reads the
  new pair, the hook's translation does at both. 7 is taken because the
  schema the hook decodes is the 1.7 one (kkrvch's kombibridge, with 1.7's
  REROUTING status), no 1.6 schema is at hand, and Google's DHU negotiates
  1.7. The map was shown at every version from 1.2 to 1.7 (#4).

The destination's time zone: the phone's arrival is the destination's
clock ("21:16") without its zone, which Google adds on its own screen
("21:16 GMT+1"). The unit's system clock starts at 1 January on every boot,
so `CarClock` (ClusterMapSpeed.jar) reads the car's clock from
DSICarTimeUnitsLanguage (attribute 3, ClockTime with its timeZone and
summerTime; the same on all 67 indexed trains) and writes
`/tmp/clustermap-clock.state` ("h m s zone summer at", at = the unit's clock
in ms). The tile adds the car's time now to the seconds left; a difference
from the phone's arrival of whole quarter hours (within 3 minutes) is the
destination's zone, shown after the arrival as "GMT+1" (our offset:
timeZone, plus an hour in summer time; the car's log lines show its values).
Same zone, no clock, or an arrival with its own zone: as the phone sends it.

Distance and time format: from the phone's own values (its units come with
them); hours from 60 min on; distances below 1 km (or 0.5 mi) in m (yd/ft
as the phone sends).

### Drawing

- In player/opengl_gpu.cc after the video, as the badge (`badge_draw`): one
  picture made again only when the text, colours or place change.
- The teal is sampled from the decoded frame at a point inside the card
  (left of the column, at its middle), the same way the cursor's look reads
  the picture.
- The "Then" icon (as built, 2026-12-24): Google's own Material Symbols
  Rounded icons, weight 600 (Apache 2.0, `thirdparty/material-symbols/
  LICENSE`), 19 of them at 48 px in `player/route_font.h`: straight, slight,
  normal and sharp turns, U-turns, forks (and keep left/right), ramps,
  merge, roundabout left/right (by the exit's side, with the exit number
  beside it), ferry, car train, destination (`route_icon_for`). A
  manoeuvre with no icon falls back to Roboto's ↑ turned to it. Shown
  whenever the phone sends a second step. (The first build turned ↑ for
  every manoeuvre; a roundabout then read as "→ 2".)
- Font (as built): Roboto Medium v2.138 (Apache 2.0,
  `thirdparty/roboto/LICENSE`), 322 glyphs at 32 px in `player/route_font.h`,
  made by `tools/make_route_font.py`; scaled down with an area average.
- Font, first planned: a clean sans close to Google's (an open font, e.g. Roboto, Apache
  2.0), turned into a glyph atlas at build time and anti-aliased by the
  player. It covers Latin, Latin Extended-A (ž, ų, ė, ...) and the digits
  and symbols the tile needs. The badge's stroke font has digits and
  "km/h mph -" only, so it cannot be used.
- On Audi's hardware decoder the player can draw only in the decoder mode
  the badge already switches to; the tile does the same.

## 2. The car's street label, and ours

### Where it comes from (K3663 firmware)

The MMI navigation's position (`de.audi.tghu.navi.app.guidance.Vehicle`)
calls `ClusterService.updateCurrentStreet(String)` on each new road. With no
route guidance active it goes on to `setKombiStreetInformation`, which sends
it two ways: `DSIKOMONavInfo.setCurrentStreet` (the cockpit's text
interface, 13 calls) and the label model `currentStreetLabel`. Same classes
on the A6/A7 C7.5 trains `K3663`, `P3634`, `K3341`. The newer Audi interface
(`K3346`, `K3331`, `P3241`, `P5088`, `P5089`, `P5098`) sends it through
`KOMOService` and has no label model; China `K1006` and VW, Skoda, SEAT use a
different navigation.

### Hiding it

`CLUSTERMAP_STREET_LABEL=stock|hide|ours` (default `stock`).

- As built: `StreetLabel` in ClusterMapSpeed.jar (started by
  ClusterMapStart.jar) puts a `java.lang.reflect.Proxy` with all the car's
  object's interfaces in front of the car's `DSIKOMONavInfo`, through
  `DSIKOMOManager.setDSIKOMONavInfo` (the ClusterService's `komoManager`):
  it passes all calls on unchanged, except that `setCurrentStreet` goes out
  blank, one space. First drive (2026-12-23, K3663): every call went out
  empty and the label showed "---", so an empty street is the cockpit's own
  placeholder; the filter itself works (one path, setCurrentStreet). Second
  drive: one space leaves an empty frame. DSIKOMONavInfo has no switch for
  the frame; the car sends either setCurrentStreet or, near a turn,
  setTurnToStreet (ClusterService.setKombiStreetInformation), and there are
  setRgSelect (RGI, KDK, compass, map) and setCapabilities. The filter now
  logs all of them as they change, to find what hides the frame. The interface
  has no call for the frame; the HMI sends `setCapabilities([true, true])`
  from `DSIKOMOManager.setDSIKOMONavInfo`, so the filter sees it whenever it
  wraps. Third drive (K3663, build 8b4650e): `10`, `01`, `00` and back to
  `stock` all went out and the frame stayed, so the flags are not it. The
  MMI's other cockpit interfaces on K3663 have no frame call either:
  DSIKOMOView (enableKomoView, notifyVisibility, setRouteInfo...,
  setKomoViewStyle) is the turn view, DSIKOMOGfxStreamSink (setFGLayer,
  fadeIn, fadeOut) the map stream. Left is `setRgSelect`, the guidance mode
  (0 RGI arrows, 1 KDK turn view, 2 compass, 3 map; the navigation sends 3
  with the map). `CLUSTERMAP_STREET_MODE` (a test, green menu
  ClusterMapRoute 14, in place of the flags test) sent `rgi`, `kdk` or
  `compass` instead. Fourth drive: `rgi` changed nothing, `kdk` and
  `compass` showed the cockpit's grid, the map gone and the frame with it,
  and `stock` brought the map back with its frame. So the frame belongs to
  the map mode and cannot be taken away from the MMI; the test is removed
  and the label stays stock (the car's street in its own frame). Written
  from the interface's signatures only (rule 9). Checked
  every 2 s: the menu's switch counts within seconds, `stock` puts the car's
  object back, and a DSI that came back with a new object is wrapped again.
  Log: `/tmp/clustermap-street.log` (every `setCurrentStreet`, and the
  ClusterService's `lastCurrentStreet` as it changes). CarPlay's GfxKeep
  sends its street the same way, so `hide` hides that one too.
- If the cockpit also draws the label from the label model, the filter
  alone will not hide it: then, after each new street, the jar sends an
  empty one through `updateCurrentStreet` as well. Step 1 finds out which.
- The street the car wanted to show is kept: the filter writes it to
  `/tmp/clustermap-street.state` for our own label.
- Off (`stock`): nothing is wrapped. Uninstall takes the jar out.
- First for the A6/A7 C7.5 trains above; the newer interface later, as a
  test.

### Our own label (`ours`)

- Drawn by the player at the bottom centre where the car's was (placeable
  as the badge and the tile, its own menu entries), in the tile's style: the
  dark strip, white text, rounded ends, the same font.
- The text is the car's own current street (from the filter), so it works
  with or without a route and without Android Auto's protocol 1.7. During a
  route the phone's current road can be shown instead (a setting, later).
- Long names are cut with "..." at the label's width.

## Order of work

1. Test build, no drawing: the street filter (`hide`), and logging of the
   phone's route data at protocol 1.7. One drive answers: does the label go,
   is the car's own turn info (cockpit and HUD) still right at 1.7, and what
   the phone really sends (ETA string, seconds, metres, traffic, steps).
2. The general knob placing (on top of #352), the font atlas, then the
   route tile's ETA part.
3. The "Then" row and its arrows.
4. Our own street label (`ours`).
5. The newer Audi interface for the street filter, as a test.

Decided 2026-12-23: steps 1 to 3 go into one test build with thorough
logging, so one drive tests them all. 1.7's late Bluetooth pairing is only
logged (`event=aap.bluetooth`), not answered.

The drive (ClusterMapRoute 1 and 11, reboot, a route of a few turns,
then Save logs):

1. The cockpit's own turn arrows and the HUD are right at 1.7
   (`event=nav.translate`, `event=nav.rgd`).
2. Phone calls and audio still work (`event=aap.bluetooth`).
3. The street label is gone (`clustermap-street.log`).
4. The tile shows the right time, distance and arrival, and "Then" when
   there is a second step (`route tile:` lines in the player's log,
   `event=nav.route` in the hook's).
5. Placing with the knob works (ClusterMapRoute 7 to 9) and saves.
6. The speed badge works as before.

## Open questions

- Does the phone send a traffic state with the ETA (for the minutes'
  colour)? The step 1 log shows it.
- Is the arrival time string always in the phone's 24 h / 12 h format, and
  does it come during the first seconds of a route?
- Does the cockpit draw the street label from the text interface, the label
  model, or both?
- The tile's built-in place on the 800x298 window: found by placing it in
  the car once.
