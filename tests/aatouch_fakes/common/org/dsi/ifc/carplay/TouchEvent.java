package org.dsi.ifc.carplay;

/** Test stand-in: one finger's place. */
public class TouchEvent {
    private final int x, y;

    public TouchEvent(int x, int y) {
        this.x = x;
        this.y = y;
    }

    public int getX() {
        return x;
    }

    public int getY() {
        return y;
    }
}
