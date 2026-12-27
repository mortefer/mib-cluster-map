package local.clustermap;

import java.lang.reflect.Array;
import java.lang.reflect.Field;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.util.List;

/**
 * mib-cluster-map: the touchpad cursor's way into CarPlay
 * (docs/research/carplay_cursor.md), without replacing a stock class:
 *
 *  1. the CarPlay controller (CarplayDSILifecycleController) is the terminal
 *     app's diagnosis command provider under id 0. The terminal app's
 *     IContext is not an OSGi service on K3663 (input logs of drives
 *     21-23), so it is taken from the controller's own DSI listener
 *     (CarplayDSILifecycleController$DSICarplayListenerImpl, field context),
 *     which stock registers in OSGi as org.dsi.ifc.base.DSIListener with
 *     DEVICE_NAME=org.dsi.ifc.carplay.DSICarplayListener (drive 24: none
 *     under the interface's own name). Where the listener has no context
 *     (K3341, K3346, P3241, K3331) it is the controller's inner class, and
 *     the controller is taken from it (this$0).
 *     The controller's fields are logged once, for trains where they are
 *     named otherwise;
 *  2. its DSICarplaySafeProxy's service field (dsi, volatile, not final) is
 *     set to a Proxy of org.dsi.ifc.carplay.DSICarplay that hands every call
 *     to the stock service. The proxy sets the field again itself when the
 *     service comes back; the next round wraps that one. The trains just
 *     named have no such proxy: the controller holds the service itself
 *     (dsiCarplay, volatile, not final) and sets it without a lock, so there
 *     its stand-in for "no service" (NullDSICarplay) is never wrapped: the
 *     real service cannot be overwritten as it comes;
 *  3. at each phone connection the HMI sends startService: with the CarPlay
 *     cursor on (CLUSTERMAP_CP_TOUCH_CURSOR=1, AaTouch.cpWanted) the
 *     wrapper adds INPUTFEATURE_HIGHFIDELITYTOUCH (4) to the stock bits
 *     (knob 1, touchpad 8 on K3663), so the iPhone takes touches; announced
 *     says whether this connection had it. Switching the cursor on or off
 *     counts from the next connection;
 *  4. taps, drags and arrows go to the stock service: postTouchEvent(1 =
 *     touchscreen, fingers, one point), 0 fingers lifts; postButtonEvent
 *     (button, 0 pressed / 1 released).
 *
 * With the input log on (CLUSTERMAP_AA_INPUT_LOG=1) it also logs the screen
 * and phone kind, the configuration and the first POST_LINES events stock
 * sends. With the log and the cursor off, the stock service is put back.
 *
 * Rounds come from AaTouch's thread (cursor on) and AaInputLog's (log on);
 * everything here is under LOCK. Log: the cursor's
 * (/tmp/clustermap-aatouch.log) for the cursor's lines, the input log's for
 * the probe's; lines start "carplay".
 */
public final class CpTouch implements InvocationHandler {
    private static final String CONTROLLER = "de.audi.app.terminalmode.dsi.carplay.CarplayDSILifecycleController";
    private static final String DSI = "org.dsi.ifc.carplay.DSICarplay";
    private static final String LISTENER = "org.dsi.ifc.carplay.DSICarplayListener";
    private static final String DSI_LISTENER = "org.dsi.ifc.base.DSIListener";
    private static final int POST_LINES = 200, TOUCH_HIGH = 4, SOURCE_TOUCHSCREEN = 1;
    private static final int STATE_PRESSED = 0, STATE_RELEASED = 1;
    private static final Object LOCK = new Object();

    /* Whether the iPhone was told of a touchscreen at this connection. */
    static volatile boolean announced;
    /* What startService said of the window, for the touches' coordinates. */
    private static volatile int resolution = -1, windowW, windowH, offsetX, offsetY;

    private static int lastScreen = -2, lastPhone = -2;
    private static Object controller, proxyHolder;
    private static Field dsiField;
    private static Object wrapper, wrapped;
    private static String lastFind, lastFindCursor, listenerNames = "(none looked up)";
    private static boolean fieldsLogged, noField, mapLogged;
    /* The controller holds the service itself, not a DSICarplaySafeProxy. */
    private static boolean direct;
    private static int posts;
    private static Method postTouch, postButton;
    private static java.lang.reflect.Constructor point;

    private final Object stock;

    private CpTouch(Object stock) {
        this.stock = stock;
    }

    /** Every round of AaTouch (cursor) or AaInputLog (log); the probe's lines only with the log. */
    static void round(boolean probe) {
        if (probe) {
            screen();
        }
        synchronized (LOCK) {
            try {
                find(probe);
                wrap(probe);
            } catch (Throwable t) {
                note(cat("carplay: failed: ", t), probe);
            }
        }
    }

    /** The log or the cursor went off: the stock service back when neither wants it. */
    static void stop() {
        if (AaTouch.cpWanted || AaInputLog.recording) {
            return;
        }
        synchronized (LOCK) {
            try {
                if (proxyHolder != null && dsiField != null && wrapper != null) {
                    synchronized (proxyHolder) {
                        if (dsiField.get(proxyHolder) == wrapper) {
                            dsiField.set(proxyHolder, wrapped);
                            both("carplay service: stock put back");
                        }
                    }
                }
            } catch (Throwable t) {
                both(cat("carplay service: not put back: ", t));
            }
            wrapper = null;
            wrapped = null;
        }
    }

    private static void screen() {
        int screen = -1, phone = -1;
        try {
            screen = AaTouch.screen();
            phone = AaTouch.choice(AaUnit.phoneModel());
        } catch (Throwable ignored) {
            // -1: not read
        }
        if (screen != lastScreen || phone != lastPhone) {
            lastScreen = screen;
            lastPhone = phone;
            AaInputLog.log(new StringBuffer(64).append("carplay probe: screen ").append(screen)
                    .append(", phone kind ").append(phone).toString());
        }
    }

    /* The controller, through the terminal app's IContext and its diagnosis manager. */
    private static void find(boolean probe) throws Exception {
        if (controller != null) {
            return;
        }
        Object c = AaInputLog.service("de.audi.app.terminalmode.IContext");
        if (c == null) {
            c = contextFromListener();
        }
        String s;
        if (controller != null) {
            s = "carplay controller: found (by its listener)";
        } else if (c == null) {
            s = cat("carplay controller: no IContext; carplay listeners ", listenerNames);
        } else {
            Object dm = Class.forName("de.audi.app.terminalmode.IContext")
                    .getMethod("getDiagnosisManager", new Class[0]).invoke(c, new Object[0]);
            Class dmc = Class.forName("de.audi.app.terminalmode.diagnosis.IDiagnosisManager");
            Object keys = dm == null ? null : dmc.getMethod("getCommandProviderKeys", new Class[] {Integer.TYPE})
                    .invoke(dm, new Object[] {new Integer(0)});
            StringBuffer b = new StringBuffer(160).append("carplay controller: not among the providers ").append(keys);
            if (keys instanceof List) {
                List l = (List) keys;
                Method get = dmc.getMethod("getCommandProvider",
                        new Class[] {Integer.TYPE, Class.forName("java.lang.String")});
                for (int i = 0; i < l.size(); i++) {
                    Object p = get.invoke(dm, new Object[] {new Integer(0), String.valueOf(l.get(i))});
                    if (p != null && CONTROLLER.equals(p.getClass().getName())) {
                        controller = p;
                        b = new StringBuffer(96).append("carplay controller: found (key ").append(l.get(i)).append(')');
                        break;
                    }
                }
            }
            s = b.toString();
        }
        note(s, probe);
        if (controller != null && !fieldsLogged && probe) {
            fieldsLogged = true;
            logFields("carplay controller fields:", controller.getClass());
        }
    }

    /* The IContext the controller's DSI listener holds, or, where it holds
       none, the controller itself, set at once; listenerNames says what was
       looked at. Stock's ServiceManagerImpl.registerDSIListener puts
       a listener in OSGi as org.dsi.ifc.base.DSIListener, with its interface
       in the property DEVICE_NAME, and maybe wrapped in a logging decorator
       (which keeps it in a field: wrappee). */
    private static Object contextFromListener() throws Exception {
        Object fw = AaUnit.framework();
        Object bc = fw == null ? null : Class.forName("de.audi.atip.base.IFrameworkAccess")
                .getMethod("getBundleCxt", new Class[0]).invoke(fw, new Object[0]);
        if (bc == null) {
            listenerNames = "(no bundle context)";
            return null;
        }
        Class bcc = Class.forName("org.osgi.framework.BundleContext");
        Class str = Class.forName("java.lang.String");
        Method refsOf = bcc.getMethod("getServiceReferences", new Class[] {str, str});
        Object refs = refsOf.invoke(bc, new Object[] {DSI_LISTENER, "(DEVICE_NAME=" + LISTENER + ")"});
        String how = "by DEVICE_NAME";
        if (refs == null || Array.getLength(refs) == 0) {
            refs = refsOf.invoke(bc, new Object[] {DSI_LISTENER, null}); // every DSI listener, looked into
            how = "all DSI listeners";
        }
        int n = refs == null ? 0 : Array.getLength(refs);
        Method get = bcc.getMethod("getService", new Class[] {Class.forName("org.osgi.framework.ServiceReference")});
        StringBuffer names = new StringBuffer(160).append(how).append(", ").append(n).append(':');
        Object context = null;
        for (int i = 0; i < n && context == null && controller == null; i++) {
            Object l = get.invoke(bc, new Object[] {Array.get(refs, i)});
            Object impl = unwrap(l, 3);
            if (n <= 8 || impl != null) {
                names.append(' ').append(l == null ? "null" : l.getClass().getName());
            }
            if (impl != null) {
                Field f = field(impl.getClass(), "context");
                context = f == null ? null : f.get(impl);
                names.append(context == null ? " (impl, no context)" : " (impl)");
                Field outer = f != null ? null : field(impl.getClass(), "this$0");
                Object o = outer == null ? null : outer.get(impl);
                if (o != null && CONTROLLER.equals(o.getClass().getName())) {
                    controller = o;
                }
            }
        }
        listenerNames = names.toString();
        return context;
    }

    /* The controller's listener itself, or the one a decorator keeps in one of its fields. */
    private static Object unwrap(Object o, int depth) {
        if (o == null) {
            return null;
        }
        if (o.getClass().getName().equals(CONTROLLER + "$DSICarplayListenerImpl")) {
            return o;
        }
        if (depth == 0) {
            return null;
        }
        for (Class k = o.getClass(); k != null && !"java.lang.Object".equals(k.getName()); k = k.getSuperclass()) {
            Field[] fs = k.getDeclaredFields();
            for (int i = 0; i < fs.length; i++) {
                if (fs[i].getType().isPrimitive() || java.lang.reflect.Modifier.isStatic(fs[i].getModifiers())) {
                    continue;
                }
                try {
                    fs[i].setAccessible(true);
                    Object v = fs[i].get(o);
                    if (v != null && v != o && v.getClass().getName().indexOf("Listener") >= 0
                            || v != null && v.getClass().getName().indexOf("Decorator") >= 0) {
                        Object r = unwrap(v, depth - 1);
                        if (r != null) {
                            return r;
                        }
                    }
                } catch (Throwable ignored) {
                    // not readable: the next field
                }
            }
        }
        return null;
    }

    /* The service field (the proxy's, or the controller's own) set to ours, when it holds a stock one. */
    private static void wrap(boolean probe) throws Exception {
        if (controller == null) {
            return;
        }
        if (proxyHolder == null) {
            Field f = field(controller.getClass(), "dsiCarplayProxy");
            proxyHolder = f == null ? null : f.get(controller);
            Field d = proxyHolder == null ? null : field(proxyHolder.getClass(), "dsi");
            if (f == null) {
                d = field(controller.getClass(), "dsiCarplay");
                proxyHolder = d == null ? null : controller;
                direct = d != null;
            }
            if (d == null) {
                proxyHolder = null;
                if (!noField) {
                    noField = true;
                    both("carplay service: neither dsiCarplayProxy.dsi nor dsiCarplay on this train, CarPlay stays stock");
                }
                return;
            }
            dsiField = d;
            if (probe) {
                logFields("carplay proxy fields:", proxyHolder.getClass());
            }
        }
        synchronized (proxyHolder) { // the stock addDSIService is synchronized on it too
            Object now = dsiField.get(proxyHolder);
            if (now == null || now == wrapper) {
                return;
            }
            Class dsi = Class.forName(DSI);
            if (!dsi.isInstance(now) || direct && now.getClass().getName().endsWith(".NullDSICarplay")) {
                return; // direct: the real service is to come, and a later round takes it
            }
            Object w = Proxy.newProxyInstance(dsi.getClassLoader(), new Class[] {dsi}, new CpTouch(now));
            dsiField.set(proxyHolder, w);
            wrapper = w;
            wrapped = now;
            postTouch = null; // the service changed: look the methods up again
            both(new StringBuffer(96).append("carplay service: wrapped (stock ").append(now.getClass().getName())
                    .append(')').toString());
        }
    }

    public Object invoke(Object proxy, Method method, Object[] args) throws Throwable {
        try {
            String name = method.getName();
            if ("startService".equals(name) && args != null && args.length == 1) {
                start(args[0]);
            } else if (AaInputLog.recording) {
                if ("postTouchEvent".equals(name) && args != null && args.length == 3) {
                    post(new StringBuffer(96).append("carplay postTouchEvent: source ").append(args[0])
                            .append(", fingers ").append(args[1]).append(", first ").append(first(args[2])));
                } else if ("postButtonEvent".equals(name) && args != null && args.length == 2) {
                    post(new StringBuffer(64).append("carplay postButtonEvent: button ").append(args[0])
                            .append(", state ").append(args[1]));
                } else if ("postRotaryEvent".equals(name) && args != null && args.length == 1) {
                    post(new StringBuffer(48).append("carplay postRotaryEvent: ").append(args[0]));
                }
            }
        } catch (Throwable ignored) {
            // ours only: the call goes on
        }
        try {
            return method.invoke(this.stock, args);
        } catch (InvocationTargetException e) {
            throw e.getTargetException();
        }
    }

    /* startService: the touch bit added while the cursor is on; the window noted. */
    private static void start(Object cfg) throws Exception {
        Class c = cfg.getClass();
        Field features = c.getField("inputFeatures");
        int before = features.getInt(cfg);
        boolean want = AaTouch.cpWanted;
        if (want) {
            features.setInt(cfg, before | TOUCH_HIGH);
        }
        announced = want;
        resolution = c.getField("screenResolution").getInt(cfg);
        windowW = c.getField("xResolution").getInt(cfg);
        windowH = c.getField("yResolution").getInt(cfg);
        offsetX = c.getField("xOffset").getInt(cfg);
        offsetY = c.getField("yOffset").getInt(cfg);
        mapLogged = false;
        String line = new StringBuffer(96).append("carplay startService: input features ").append(before)
                .append(want ? " -> " : ", stock (cursor off) ").append(want ? String.valueOf(before | TOUCH_HIGH) : "")
                .append(want ? ", touchscreen announced" : "").toString();
        AaTouch.log(line);
        if (AaInputLog.recording) {
            AaInputLog.log(cat("carplay startService: ", describe(cfg)));
        }
    }

    // ------------------------------------------------------------ what the cursor sends

    /** A finger at x, y of the display: 1 down or moved, 0 lifted (HMI thread). */
    static void touch(int fingers, int x, int y) throws Exception {
        Object s = service();
        int[] p = map(x, y);
        Object arr = Array.newInstance(point.getDeclaringClass(), 1);
        Array.set(arr, 0, point.newInstance(new Object[] {new Integer(p[0]), new Integer(p[1])}));
        postTouch.invoke(s, new Object[] {new Integer(SOURCE_TOUCHSCREEN), new Integer(fingers), arr});
    }

    /** A CarPlay button (DSICarplay.BUTTON_*) pressed and released. */
    static void button(int b) throws Exception {
        Object s = service();
        postButton.invoke(s, new Object[] {new Integer(b), new Integer(STATE_PRESSED)});
        postButton.invoke(s, new Object[] {new Integer(b), new Integer(STATE_RELEASED)});
    }

    private static Object service() throws Exception {
        synchronized (LOCK) {
            Object s = wrapped;
            if (s == null) {
                throw new IllegalStateException("no CarPlay service wrapped");
            }
            if (postTouch == null) {
                Class dsi = Class.forName(DSI);
                Class tc = Class.forName("org.dsi.ifc.carplay.TouchEvent");
                postTouch = dsi.getMethod("postTouchEvent",
                        new Class[] {Integer.TYPE, Integer.TYPE, Array.newInstance(tc, 0).getClass()});
                postButton = dsi.getMethod("postButtonEvent", new Class[] {Integer.TYPE, Integer.TYPE});
                point = tc.getConstructor(new Class[] {Integer.TYPE, Integer.TYPE});
            }
            return s;
        }
    }

    /* Display pixels to CarPlay's: the custom window (resolution 3) by its
       offset, the fixed sizes (0 800x480, 1 960x540, 2 1024x480) scaled from
       the display. */
    private static int[] map(int x, int y) {
        int w, h, tx, ty;
        if (resolution == 3 && windowW > 0 && windowH > 0) {
            w = windowW;
            h = windowH;
            tx = x - offsetX;
            ty = y - offsetY;
        } else {
            w = resolution == 1 ? 960 : resolution == 2 ? 1024 : 800;
            h = resolution == 1 ? 540 : 480;
            int dw = AaUnit.width > 0 ? AaUnit.width : 800, dh = AaUnit.height > 0 ? AaUnit.height : 480;
            tx = x * w / dw;
            ty = y * h / dh;
        }
        tx = tx < 0 ? 0 : tx >= w ? w - 1 : tx;
        ty = ty < 0 ? 0 : ty >= h ? h - 1 : ty;
        if (!mapLogged) {
            mapLogged = true;
            AaTouch.log(new StringBuffer(96).append("carplay touch: display ").append(x).append(' ').append(y)
                    .append(" -> carplay ").append(tx).append(' ').append(ty).append(" (resolution ")
                    .append(resolution).append(", window ").append(w).append('x').append(h).append(')').toString());
        }
        return new int[] {tx, ty};
    }

    // ------------------------------------------------------------ common

    private static void post(StringBuffer b) {
        if (posts < POST_LINES) {
            posts++;
            AaInputLog.log(b.toString());
        }
    }

    private static String first(Object points) {
        if (points == null || !points.getClass().isArray() || Array.getLength(points) == 0) {
            return "none";
        }
        Object p = Array.get(points, 0);
        return new StringBuffer(24).append(AaTouch.intOf(p, "getX", -1)).append(',')
                .append(AaTouch.intOf(p, "getY", -1)).toString();
    }

    /* The configuration's public fields, by name. */
    private static String describe(Object cfg) {
        String[] names = {"inputFeatures", "screenResolution", "xResolution", "yResolution", "xOffset", "yOffset",
            "touchpadXResolution", "touchpadYResolution", "physicalDisplayWidth", "physicalDisplayHeight",
            "displayName", "useRightHandDrive", "startInNightMode"};
        StringBuffer b = new StringBuffer(256);
        for (int i = 0; i < names.length; i++) {
            if (i > 0) {
                b.append(", ");
            }
            b.append(names[i]).append(' ');
            try {
                b.append(cfg.getClass().getField(names[i]).get(cfg));
            } catch (Throwable t) {
                b.append('?');
            }
        }
        return b.toString();
    }

    private static Field field(Class c, String name) {
        for (Class k = c; k != null; k = k.getSuperclass()) {
            try {
                Field f = k.getDeclaredField(name);
                f.setAccessible(true);
                return f;
            } catch (Throwable ignored) {
                // try the superclass
            }
        }
        return null;
    }

    private static void logFields(String head, Class c) {
        StringBuffer b = new StringBuffer(512).append(head);
        for (Class k = c; k != null && !"java.lang.Object".equals(k.getName()); k = k.getSuperclass()) {
            Field[] fs = k.getDeclaredFields();
            for (int i = 0; i < fs.length; i++) {
                b.append(' ').append(fs[i].getName()).append(':').append(fs[i].getType().getName());
            }
        }
        AaInputLog.log(b.toString());
    }

    /* A finding, once per change: to the input log with the probe, to the cursor's log for the cursor. */
    private static void note(String s, boolean probe) {
        if (probe) {
            if (!s.equals(lastFind)) {
                lastFind = s;
                AaInputLog.log(s);
            }
        } else if (!s.equals(lastFindCursor)) {
            lastFindCursor = s;
            AaTouch.log(s);
        }
    }

    private static void both(String s) {
        AaTouch.log(s);
        if (AaInputLog.recording) {
            AaInputLog.log(s);
        }
    }

    private static String cat(String a, Object b) {
        return new StringBuffer(a).append(b).toString();
    }
}
