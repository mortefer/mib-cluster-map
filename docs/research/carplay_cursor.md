# The touchpad cursor for CarPlay: study (2026-12-24)

Can the Android Auto touchpad cursor (`ClusterMapAaTouch.jar`, PR #334) work
in CarPlay too? Studied on K3663 (`MHI2_ER_AU57x_K3663_1`, MU1425), the A6/A7
C7.5. Built (2026-12-24, `CpTouch`, `CLUSTERMAP_CP_TOUCH_CURSOR`) before the
log-only drive, so the first CarPlay drive tests it and logs what the probe
would have.

**Car-tested (2026-12-25, K3663, iPhone on a cable; drives 25 and 26):** it
works. The iPhone took the touchscreen (`input features 9 -> 13`), the cursor
shows over CarPlay, taps land under it, a drag pans the map and lists scroll,
edge taps move CarPlay's focus, and the soft-key D-pad works in CarPlay too.
Still to try: plugging the iPhone in again mid-drive, and OFF (menu 20) taking
CarPlay back to stock. Wireless CarPlay: not tried (the car has none).

**Answer: yes, it looks possible without replacing a stock class.** The
cursor's drawing and pad handling carry over. Two things are new: telling
the iPhone that the car has a touchscreen, and sending the taps through
CarPlay's interface instead of Android Auto's.

## What Android Auto needs, and what CarPlay has instead

| | Android Auto (done) | CarPlay (K3663) |
|---|---|---|
| Tell the phone of a touchscreen | `ServiceConfiguration` from our replaced `DSIAndroidAuto2TransferObjectFactory` (`AaTouchConfig`) | `org.dsi.ifc.carplay.ServiceConfiguration.inputFeatures`, built with `new` inside the stock `CarplayDSILifecycleController$CarplayDSIController.startService`: no factory to step in |
| Send a tap | `DSIAndroidAuto2.postTouchEvent` | `DSICarplay.postTouchEvent(source, fingers, TouchEvent[])` |
| Screen | 240000, phone kind (model 1122) 2 | to check: the same screen with another phone kind is likely |

### The start configuration

- `inputFeatures` bits: 1 knob, 2 low-fidelity touch, 4 high-fidelity touch,
  8 touchpad (`DSICarplay.INPUTFEATURE_*`).
- The stock code sets them from the terminal app's `ITerminalModeConfiguration`.
  On K3663 its answers are hardcoded: knob yes, touchpad yes, touchscreen
  high and low no (`AbstractTerminalModeConfiguration`,
  `TerminalModeConfigurationImpl`). So stock CarPlay always gets 9.
- The iPhone's touch handling needs bit 4.

### The taps

- Stock already sends the touchpad's fingers to CarPlay as touchpad input:
  `TerminalModeDSIKeyEventsController.updateTouchEvent` →
  `postTouchEvent(source, count, points)`.
- source: 0 touchpad, 1 touchscreen. count: the number of fingers, 0 =
  lifted. Points: one `TouchEvent(x, y)` per finger.
- A cursor tap would be `postTouchEvent(1, 1, {(x, y)})`, then
  `postTouchEvent(1, 0, {(x, y)})`.
- A drag is the same, with moves while count is 1.

### The native side

- K3663's `libairplay.so` (in `unit_sim_units/`) has a single-touch
  touchscreen HID device (`HIDSingleTouchScreenCreateDescriptor`, `...FillReport`)
  next to the knob's.
- So with bit 4 the stock receiver should create a touchscreen for the
  iPhone. One finger only: there's no multi-touch device in it, so no pinch.

## Prior art: luka-dev's MHI2Q touch cursor

[luka-dev/mib2q-carplay-rgi](https://github.com/luka-dev/mib2q-carplay-rgi)
(GPL-3.0, docs/reference/MMI_TOUCH_CURSOR.md) has a working CarPlay cursor
on an Audi B9 MHI2Q (`MHI2Q_US_AUG22_P5087`, MU1316, circular touchwheel).

What they found:

- They add bit 4 to the stock bits and send single touches as source 1,
  through the same stock `postTouchEvent`. iOS accepts it on a unit without
  a real touchscreen.
- They do it by replacing the whole stock `CarplayDSILifecycleController`.
- Their pinch goes through their own native HID code. We'd leave it out.
- They don't use iOS's trackpad focus mode (features 0x10 plus
  primaryInputDevice 2), because in it Apple Music on an iOS beta aborts on
  any pad input. Our way doesn't use it either.
- Their cursor is a QNX Screen overlay. Ours already draws in the HMI
  (`AaTouchView`), which is to be checked over the CarPlay video.

Nothing of their code is used here. It's a different platform, and only
the facts above were taken.

## How it could be done here, without replacing a stock class

1. **Find the CarPlay controller.**
   - The terminal app's `IContext` is **not** an OSGi service on K3663:
     `AaInputLog` looks it up and gets "not registered" (drives 21-23).
   - But the controller's DSI listener (`…$DSICarplayListenerImpl`, a
     static nested class) is in OSGi, and it holds the `IContext` in its
     field `context`. Stock's `ServiceManagerImpl.registerDSIListener`
     registers it as `org.dsi.ifc.base.DSIListener`, with
     `DEVICE_NAME=org.dsi.ifc.carplay.DSICarplayListener`, maybe inside a
     logging decorator (field `wrappee`). Drive 24 looked under the
     interface's own name and found none.
   - The controller registers itself as a diagnosis command provider:
     `IContext.getDiagnosisManager().addCommandProvider`. Its keys are
     "postButton(CarplayId)" and "requestUI", so `getCommandProvider`
     returns it.
2. **Wrap the CarPlay service.**
   - The controller's `DSICarplaySafeProxy` holds the real service in
     `private volatile DSICarplay dsi`. It isn't final, and `DSICarplay`
     is an interface.
   - Our jar sets it to a `java.lang.reflect.Proxy` that passes every call
     through and, in `startService`, adds bit 4 to `inputFeatures`, only
     while the cursor is on.
   - `ServiceConfiguration`'s fields are public, so nothing else is needed.
     `CarClock` already uses `InvocationHandler` on this J9.
   - The proxy sets `dsi` again when the service comes back, so our thread
     re-wraps it while the cursor is on.
   - `startService` runs at each phone connection. So the wrap only has to
     be in place before the iPhone connects, and switching the cursor on
     takes effect at the next connection.
3. **Send the taps** through the same wrapped service (or the stock
   proxy): `postTouchEvent(1, ...)` in the window's pixels.
   - `xResolution`/`yResolution` are set only for screen resolution 3
     (custom). Otherwise it's the screen enum: 0 is 800x480.
4. **On the CarPlay screen,** do what `AaTouch` does on Android Auto's:
   - keypanel mode 6;
   - pad events kept from the HMI (so stock's touchpad path to CarPlay
     stops while the cursor shows);
   - cursor drawn by `AaTouchView`;
   - an edge tap as an arrow: `postButtonEvent(BUTTON_LEFT…)` (5 to 8), or
     left to the knob;
   - the knob, BACK and the soft keys stay stock.

Kept as is: the touchpad bit (8) and the knob bit (1). luka-dev keeps both
(13), and iOS then still takes the knob.

## Other trains (2026-12-27)

The installer adds the cursor's jar on ten builds. All ten can start the
CarPlay cursor; they keep the service in one of two places:

| Trains | Where the service is | How the controller is found |
|---|---|---|
| K3663, P3634, K1006, P5088, P5089, P5098 | `DSICarplaySafeProxy.dsi`, in the controller's `dsiCarplayProxy` | listener's `context`, then the diagnosis manager |
| K3341, K3346, P3241, K3331 | the controller's own `dsiCarplay` | the listener's outer instance (`this$0`) |

In the second group the controller sets its field without a lock, so
`NullDSICarplay`, its stand-in while there is no service, is never wrapped:
otherwise the real service could be overwritten in the moment it comes. The
phone kind (1 CarPlay, 2 Android Auto), `inputFeatures` and `startService`
are the same in both.

Checked on a computer against each of the ten interfaces' own classes:
stock `startService` hands the iPhone 13 instead of 9, a tap reaches the
service, and OFF puts the stock service back. In a car: only K3663. On
P5089 (an A3/RS3) the logs of three runs without an iPhone show the
controller found and the stand-in service wrapped.

The Chinese K0730 has the class of the first group, but the installer does
not know its `lsd.jxe`, so nothing is added there.

## Open questions (to answer before or during the first car test)

Answered on the first drive (2026-12-25): phone kind 1 on screen 240000; J9
lets the field be set (the service was wrapped); the touch space is a custom
resolution (3) of 780x468, mapped from the display; iOS took the touches
with knob and touchpad still announced; the HMI cursor draws over the
CarPlay video. The notes below are kept as they were asked.

- **Phone kind:** the phone kind number (model 1122) and screen id while
  CarPlay shows. `AaInputLog` can log them on one drive with CarPlay.
- **J9 proxy:** whether J9 lets us set the `dsi` field (volatile, private,
  not final: it should).
- **Window:** the touch coordinate space. Is the CarPlay window the full
  800x480, or narrower (status bar)? The first tap test shows it.
- **iOS version:** does iOS on a current iPhone take touches when the
  car also says knob and touchpad? luka-dev's unit says yes, on a newer iOS.
- **Drawing:** the HMI cursor over the CarPlay video. Is the HMI layer
  above the CarPlay layer, as it is above Android Auto?

## The cost

One more class pair in `ClusterMapAaTouch.jar` (the wrapper and its
finder), `AaTouch` taught a second screen, and one setting
(`CLUSTERMAP_CP_TOUCH_CURSOR`, or the one cursor setting for both: to
decide). The installer is unchanged: the jar is already added with the
cursor on.
