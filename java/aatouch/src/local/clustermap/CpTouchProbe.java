package local.clustermap;

import java.lang.reflect.Field;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.util.List;

/**
 * mib-cluster-map: log-only probe for a touchpad cursor in CarPlay
 * (docs/research/carplay_cursor.md). Part of the input log
 * (CLUSTERMAP_AA_INPUT_LOG=1): AaInputLog calls round() every 10 s while it
 * is on, and stop() when it goes off. It changes nothing CarPlay sees:
 *
 *  1. the screen id and the phone kind (choice model 1122, 2 = Android
 *     Auto), when they change, so the CarPlay screen's numbers are known;
 *  2. the CarPlay controller (CarplayDSILifecycleController), found as the
 *     terminal app's diagnosis command provider under id 0. The terminal
 *     app's IContext is not an OSGi service on K3663 (input logs of drives
 *     21-23), so it is taken from the controller's own DSI listener
 *     (CarplayDSILifecycleController$DSICarplayListenerImpl, field context),
 *     which is registered in OSGi under org.dsi.ifc.carplay.DSICarplayListener.
 *     The controller's fields are logged once, for trains where they are
 *     named otherwise;
 *  3. its DSICarplaySafeProxy's service field (dsi, volatile, not final) is
 *     set to a Proxy of org.dsi.ifc.carplay.DSICarplay that hands every call
 *     to the stock service unchanged, and logs startService's configuration
 *     (inputFeatures, resolutions, offsets) and the first POST_LINES touch
 *     and button events stock sends (source, finger count, first point). The
 *     configuration is sent at each phone connection, so it shows after the
 *     iPhone connects once with the log on.
 *
 * Off: the stock service is put back (when the field still holds ours). The
 * proxy sets the field again itself when the service comes back; the next
 * round wraps that one.
 *
 * Log: AaInputLog's (/tmp/clustermap-aainput.log), lines start "carplay".
 */
public final class CpTouchProbe implements InvocationHandler {
    private static final String CONTROLLER = "de.audi.app.terminalmode.dsi.carplay.CarplayDSILifecycleController";
    private static final String DSI = "org.dsi.ifc.carplay.DSICarplay";
    private static final String LISTENER = "org.dsi.ifc.carplay.DSICarplayListener";
    private static final int POST_LINES = 200;

    private static int lastScreen = -2, lastPhone = -2;
    private static Object controller, proxyHolder;
    private static Field dsiField;
    private static Object wrapper, wrapped;
    private static String lastFind, listenerNames = "(none looked up)";
    private static boolean fieldsLogged, noField;
    private static int posts;

    private final Object stock;

    private CpTouchProbe(Object stock) {
        this.stock = stock;
    }

    /** From AaInputLog's thread, every round while the log is on. */
    static void round() {
        screen();
        try {
            find();
            wrap();
        } catch (Throwable t) {
            note(cat("carplay probe failed: ", t));
        }
    }

    /** From AaInputLog's thread when the log goes off. */
    static void stop() {
        try {
            if (proxyHolder != null && dsiField != null && wrapper != null) {
                synchronized (proxyHolder) {
                    if (dsiField.get(proxyHolder) == wrapper) {
                        dsiField.set(proxyHolder, wrapped);
                        AaInputLog.log("carplay service: stock put back");
                    }
                }
            }
        } catch (Throwable t) {
            AaInputLog.log(cat("carplay service: not put back: ", t));
        }
        wrapper = null;
        wrapped = null;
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

    /* The controller, through IContext's diagnosis manager. */
    private static void find() throws Exception {
        if (controller != null) {
            return;
        }
        Object c = AaInputLog.service("de.audi.app.terminalmode.IContext");
        if (c == null) {
            c = contextFromListener();
        }
        String s;
        if (c == null) {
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
        if (!s.equals(lastFind)) {
            lastFind = s;
            AaInputLog.log(s);
        }
        if (controller != null && !fieldsLogged) {
            fieldsLogged = true;
            logFields("carplay controller fields:", controller.getClass());
        }
    }

    /* The IContext the controller's DSI listener holds; listenerNames says what was registered. */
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
        Object refs = bcc.getMethod("getServiceReferences", new Class[] {str, str})
                .invoke(bc, new Object[] {LISTENER, null});
        int n = refs == null ? 0 : java.lang.reflect.Array.getLength(refs);
        Method get = bcc.getMethod("getService", new Class[] {Class.forName("org.osgi.framework.ServiceReference")});
        StringBuffer names = new StringBuffer(160).append(n).append(':');
        Object context = null;
        for (int i = 0; i < n; i++) {
            Object l = get.invoke(bc, new Object[] {java.lang.reflect.Array.get(refs, i)});
            String name = l == null ? "null" : l.getClass().getName();
            names.append(' ').append(name);
            if (context == null && name.equals(CONTROLLER + "$DSICarplayListenerImpl")) {
                Field f = field(l.getClass(), "context");
                context = f == null ? null : f.get(l);
            }
        }
        listenerNames = names.toString();
        return context;
    }

    /* The proxy's service field set to ours, when it holds a stock one. */
    private static void wrap() throws Exception {
        if (controller == null) {
            return;
        }
        if (proxyHolder == null) {
            Field f = field(controller.getClass(), "dsiCarplayProxy");
            proxyHolder = f == null ? null : f.get(controller);
            Field d = proxyHolder == null ? null : field(proxyHolder.getClass(), "dsi");
            if (d == null) {
                proxyHolder = null;
                if (!noField) {
                    noField = true;
                    AaInputLog.log("carplay service: no dsiCarplayProxy.dsi on this train");
                }
                return;
            }
            dsiField = d;
            logFields("carplay proxy fields:", proxyHolder.getClass());
        }
        synchronized (proxyHolder) { // the stock addDSIService is synchronized on it too
            Object now = dsiField.get(proxyHolder);
            if (now == null || now == wrapper) {
                return;
            }
            Class dsi = Class.forName(DSI);
            if (!dsi.isInstance(now)) {
                return;
            }
            Object w = Proxy.newProxyInstance(dsi.getClassLoader(), new Class[] {dsi}, new CpTouchProbe(now));
            dsiField.set(proxyHolder, w);
            wrapper = w;
            wrapped = now;
            AaInputLog.log(new StringBuffer(96).append("carplay service: wrapped, log only (stock ")
                    .append(now.getClass().getName()).append(')').toString());
        }
    }

    public Object invoke(Object proxy, Method method, Object[] args) throws Throwable {
        try {
            String name = method.getName();
            if ("startService".equals(name) && args != null && args.length == 1) {
                AaInputLog.log(cat("carplay startService: ", describe(args[0])));
            } else if ("postTouchEvent".equals(name) && args != null && args.length == 3) {
                post(new StringBuffer(96).append("carplay postTouchEvent: source ").append(args[0])
                        .append(", fingers ").append(args[1]).append(", first ").append(first(args[2])));
            } else if ("postButtonEvent".equals(name) && args != null && args.length == 2) {
                post(new StringBuffer(64).append("carplay postButtonEvent: button ").append(args[0])
                        .append(", state ").append(args[1]));
            } else if ("postRotaryEvent".equals(name) && args != null && args.length == 1) {
                post(new StringBuffer(48).append("carplay postRotaryEvent: ").append(args[0]));
            }
        } catch (Throwable ignored) {
            // logging only: the call goes on
        }
        try {
            return method.invoke(this.stock, args);
        } catch (InvocationTargetException e) {
            throw e.getTargetException();
        }
    }

    private static void post(StringBuffer b) {
        if (posts < POST_LINES) {
            posts++;
            AaInputLog.log(b.toString());
        }
    }

    private static String first(Object points) {
        if (points == null || !points.getClass().isArray() || java.lang.reflect.Array.getLength(points) == 0) {
            return "none";
        }
        Object p = java.lang.reflect.Array.get(points, 0);
        return new StringBuffer(24).append(AaTouch.intOf(p, "getX", -1)).append(',')
                .append(AaTouch.intOf(p, "getY", -1)).toString();
    }

    /* The configuration's public fields, by name. */
    private static String describe(Object cfg) {
        if (cfg == null) {
            return "null";
        }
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

    private static void note(String s) {
        if (!s.equals(lastFind)) {
            lastFind = s;
            AaInputLog.log(s);
        }
    }

    private static String cat(String a, Object b) {
        return new StringBuffer(a).append(b).toString();
    }
}
