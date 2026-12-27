package org.dsi.ifc.carplay;

/** Test stand-in: what a controller holds while there is no CarPlay service. */
public class NullDSICarplay implements DSICarplay {
    public void startService(ServiceConfiguration configuration) {
    }

    public void postTouchEvent(int source, int fingers, TouchEvent[] points) {
    }

    public void postButtonEvent(int button, int state) {
    }

    public void postRotaryEvent(int steps) {
    }
}
