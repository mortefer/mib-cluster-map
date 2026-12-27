# Testing the speed badge and the touchpad cursor

These features are being tried on as many head units and cockpits as
possible. What you send back becomes built-in places for your car, and
tells us whether your unit's firmware and touchpad work. It takes one
install and a short drive.

The install adds a feature's files (`ClusterMapStart.jar`, with
`ClusterMapSpeed.jar` for the badge and `ClusterMapAaTouch.jar` for the
cursor) only once it is switched on, and only on a
unit whose interface they were checked against; `update_result.txt` on the
card says which. If Android Auto stops working after the install, uninstall
(green menu > ClusterMap > 4) and tell us your train (first line of
`update_result.txt`).

## 1. Install

1. Switch on what you test: the badge in green menu > ClusterMap >
   ClusterMapSpeed > **1**, the cursor in ClusterMap > ClusterMapTouchpad >
   **1** (or set `CLUSTERMAP_SPEED_BADGE=1` and `CLUSTERMAP_AA_TOUCH_CURSOR=1`
   in the card's `gal_dualscreen.conf`).
2. Copy the package to the SD card as usual and install it (see
   [Install.md](Install.md)). Reboot.
3. Read `update_result.txt` on the card: the `Own features:` line says
   "added", or why not.

## 2. Speed badge

Green menu > ClusterMap > **ClusterMapSpeed**:

| Entry | What it does |
|---|---|
| 1 / 2 | Speed ON, type 1 (text) or type 2 (white circle) |
| 3 | Speed OFF |
| 4-7 | Start from a corner of the cockpit map |
| 8 / 9 | Move horizontally / vertically: turn the MMI knob, press it to save |
| 10 | Size: turn the knob, press it to save |
| 11 | Back to the built-in place and size |
| 12 / 13 | Red digits over the limit + 10: on / off |
| 14 | Status and the log's last lines |

1. Choose **1** or **2** with the phone connected and the map on the
   cockpit: once the install above has added the jars, the badge shows
   within a few seconds, and the other entries count at once too. With Audi's hardware decoder, 1 and
   2 also switch it to drawing into memory (`GAL_PLAYER_NVSS_DIRECT=0`),
   without which the badge cannot be drawn; only when that changes does
   the badge wait for the next phone connection (unplug, plug in again).
2. If it is in the wrong place, pick the nearest corner (4-7), move it (8,
   9) and size it (10) until it sits where you want it, for example over the
   traffic sign. Each save writes one line to
   `ClusterMap/run_logs/speed_badge_places.txt`: that line is what we turn
   into your car's built-in place.
3. Drive for 10 minutes or more, ideally past a few speed-limit signs. Note
   anything odd: a wrong speed, a limit that differs from the cockpit's sign,
   red digits when not speeding.

## 3. Touchpad cursor (cars with an MMI touchpad)

Green menu > ClusterMap > **ClusterMapTouchpad**:

| Entry | What it does |
|---|---|
| 1 / 2 | Cursor ON / OFF |
| 3 | Cursor speed: turn the knob, press it to save (40-200 %) |
| 4 | Cursor speed back to normal (115 %) |
| 5 | Status and the log's last lines |
| 6 / 7 / 8 | Test log of keys and touchpad: on / off / status |

1. Choose **1**, then **reboot**: the cursor moves straight away, but the
   phone only accepts taps when it was told of a touchscreen at the unit's
   start.
2. On the Android Auto screen: move a finger on the touchpad and a round
   cursor follows; a tap clicks there. The knob, BACK and the soft keys work
   as before. Try a few apps: maps, media, messages.
   A tap close to the pad's edge (up, down, left, right) moves Android
   Auto's focus instead and hides the cursor, to use with the knob; turning
   the knob hides it too. Tap nearer the middle to click.
   To drag (pan a map, scroll, move a slider): press in the middle, hold
   still for a moment, then move (held without moving it is a long press).
   On the newer interface hold for half a second, while the dot shows.
   The dot grows a little for a moment at each click, and stays bigger
   while a drag or long press holds.
   The green menu has other ways (12 to 14), and the cursor's look (15 to
   18) for a phone set to a fixed light or dark look.
3. Set a speed you like (3) and note it; tell us if it jumps, drags, or
   moves the wrong way.
4. If nothing moves at all, switch the test log on (6), swipe, tap and circle
   on the touchpad for a minute, then save the logs.

A6/A7 C7.5 is car-tested. The newer interface (A4/A5/Q5/Q7, A3, Q2) has had
one car so far: an A3/RS3 8V (`P5089`), where the cursor, taps
and drag work
([what was found](research/touchpad_newer_interface.md)). There please also tell us:
whether the dot shows over Android Auto's picture, whether it runs the same
way as your finger, whether a tap lands under the dot, and whether holding
still, then moving, drags. A control panel with only a knob, and VW, SEAT and
Skoda units, stay as they are.

## 4. The cursor in CarPlay

It has its own switch, in the same menu (**ClusterMapTouchpad**):

| Entry | What it does |
|---|---|
| 19 / 20 | CarPlay cursor ON / OFF, from the iPhone's next connection |

1. Choose **19** (or set `CLUSTERMAP_CP_TOUCH_CURSOR=1` in the card's
   `gal_dualscreen.conf`). If the Android Auto cursor does not run in this
   car yet, install again and reboot: that adds the cursor's files.
2. Plug the iPhone in and open CarPlay. If no cursor shows, unplug the
   iPhone and plug it in once more: it is told of the touchscreen only when
   it connects.
3. Swipe, tap, hold still and move to drag the map and a list, and tap the
   pad's edges, which move CarPlay's focus. The knob works as before.
4. Unplug the iPhone and plug it in again during the drive: the cursor
   should come back.
5. Choose **20** and plug the iPhone in again: CarPlay's touchpad is stock
   again.

Only an A6 C7.5 `K3663` is car-tested, with the iPhone on a cable. Every
other car is new to us, wireless CarPlay too. Please tell us which steps
worked, and send the logs even if nothing happened.

## 5. Send the logs

1. Green menu > ClusterMap > **3. Save logs to SD**, before switching off
   (the logs live in memory until then).
2. Send the newest `ClusterMap/run_logs/<number>` folder, the
   `speed_badge_places.txt` next to it and `update_result.txt`, with a photo
   of the cockpit showing the badge if you can. Say which car, which
   cockpit, which touchpad (on the console, or on top of the knob) and whether
   you use Android Auto or CarPlay.

What we read in them:

| File | Tells us |
|---|---|
| `update_result.txt` | your train and its interface build (`lsd.jxe` size) |
| `clustermap-speedbadge.log` | whether the car's speed, the camera's traffic signs and the navigation's limit reach the unit (`speed from:`, `camera sign`, `limit:` lines) |
| `speed_badge_places.txt` | where you placed the badge, on which window size |
| `clustermap-speedbadge.where` | where the player drew it |
| `clustermap-aatouch.log` | whether the touchpad gave finger moves, the cursor's speed, the taps sent, and whether the phone was told of a touchscreen (`announce:`, for CarPlay `carplay startService:`) |
| `clustermap-aainput.log` | (test log) every key and touchpad event as the unit sees it |
