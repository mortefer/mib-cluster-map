package org.dsi.ifc.carplay;

/** Test stand-in: the calls CpTouch looks at. */
public interface DSICarplay {
    void startService(ServiceConfiguration configuration);
    void postTouchEvent(int source, int fingers, TouchEvent[] points);
    void postButtonEvent(int button, int state);
    void postRotaryEvent(int steps);
}
