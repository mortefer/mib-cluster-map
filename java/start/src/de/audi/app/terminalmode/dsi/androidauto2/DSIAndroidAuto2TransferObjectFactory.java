package de.audi.app.terminalmode.dsi.androidauto2;

import org.dsi.ifc.androidauto2.BluetoothServiceAnnouncement;
import org.dsi.ifc.androidauto2.ServiceConfiguration;

/**
 * mib-cluster-map: replaces the stock class of this name, which makes two
 * empty objects for Android Auto, to start the package's own Java features
 * (ClusterMapStart.jar). The stock HMI's Android Auto app creates it once per
 * start (TerminalModeApplication's injector).
 *
 * Its constructor starts each feature whose jar the installer added, by
 * name, so a missing one is skipped: local.clustermap.SpeedBadge,
 * SpeedPlace (ClusterMapSpeed.jar, the speed over the cockpit map and the
 * knob placing of it and the route tile) and CarClock (the same jar, the
 * car's clock for the route tile's time zone);
 * AaInputLog, AaTouch and AaTouchKnob (ClusterMapAaTouch.jar, the Android
 * Auto touchpad cursor); SoftkeyDpad (ClusterMapSoftkeys.jar, the soft keys
 * around the knob as a D-pad, for CarPlay too). Each but CarClock does
 * nothing until its own setting is on.
 *
 * createServiceConfiguration is as stock, except that with the touchpad
 * cursor on it is the cursor's (local.clustermap.AaTouchConfig.create(),
 * found by name): it tells the phone of a touchscreen, without which the
 * phone ignores the cursor's taps. CarPlay does not come through here.
 * Nothing here may stop Android Auto from starting.
 */
public class DSIAndroidAuto2TransferObjectFactory implements IDSIAndroidAuto2TransferObjectFactory {
    private static final String[] FEATURES = {
        "local.clustermap.SpeedBadge", "local.clustermap.SpeedPlace", "local.clustermap.CarClock",
        "local.clustermap.AaInputLog", "local.clustermap.AaTouch", "local.clustermap.AaTouchKnob",
        "local.clustermap.SoftkeyDpad",
    };
    private static boolean started;

    public DSIAndroidAuto2TransferObjectFactory() {
        start();
    }

    private static synchronized void start() {
        if (started) {
            return;
        }
        started = true;
        for (int i = 0; i < FEATURES.length; i++) {
            try {
                Class.forName(FEATURES[i]).getMethod("start", new Class[0]).invoke(null, new Object[0]);
            } catch (Throwable t) {
                // not installed, or failed: Android Auto goes on as stock
            }
        }
    }

    public ServiceConfiguration createServiceConfiguration() {
        try {
            Object c = Class.forName("local.clustermap.AaTouchConfig").getMethod("create", new Class[0])
                    .invoke(null, new Object[0]);
            if (c instanceof ServiceConfiguration) {
                return (ServiceConfiguration) c;
            }
        } catch (Throwable t) {
            // no cursor jar, or it failed: as stock
        }
        return new ServiceConfiguration();
    }

    public BluetoothServiceAnnouncement createBluetoothServiceAnnouncement() {
        return new BluetoothServiceAnnouncement();
    }
}
