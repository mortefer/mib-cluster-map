package local.clustermap;

import java.io.File;
import java.io.FileOutputStream;
import java.lang.reflect.Field;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.util.Hashtable;

/**
 * mib-cluster-map: the car's street label at the bottom of the cockpit map
 * (A6/A7 C7.5 K3663, P3634, K3341: "E28/Galves gatve"), hidden for the route
 * tile's test (docs/research/route_tile.md, part 2).
 *
 * Where it comes from: the navigation's ClusterService.updateCurrentStreet
 * hands each new road to setKombiStreetInformation, which sends it to the
 * cockpit through the text interface DSIKOMONavInfo.setCurrentStreet (and
 * the HMI's label model). The interface is held by the ClusterService's
 * DSIKOMOManager (komoManager), which has a public setter for it.
 *
 * CLUSTERMAP_STREET_LABEL=hide puts our own object in front of the car's
 * (a java.lang.reflect.Proxy with all the car's object's interfaces, made
 * from the interface's signatures alone): every call goes on unchanged,
 * except that setCurrentStreet goes out as BLANK, one space: an empty street
 * the cockpit draws as "---" (car-tested on K3663). stock (or no
 * line) puts the car's own back. Checked every CHECK_MS, so a switch in the
 * green menu counts within seconds, and a DSI that came back with a new
 * object is wrapped again.
 *
 * The frame: the blank street keeps it. CLUSTERMAP_STREET_CAPS (a test)
 * changes the two capability flags the HMI sends the cockpit
 * (setCapabilities, [true, true] on K3663, sent from setDSIKOMONavInfo, so
 * whenever the filter wraps): stock passes the car's on, 10 / 01 / 00 send
 * the first or second off, or both. A change is sent at once. Which flag,
 * if any, takes the frame away is what the test finds out.
 *
 * The street the car wanted to show is written to STATE (one line, in place:
 * /tmp cannot rename on the units), for a label of our own later.
 *
 * The log (LOG) is the test's answer: every setCurrentStreet with its street
 * and what went out, the ClusterService's lastCurrentStreet as it changes
 * (what updateCurrentStreet was given), every other call to the cockpit as
 * its values change (setTurnToStreet, setRgSelect, setCapabilities...: the
 * blank label keeps its frame, which has no switch of its own), and every
 * wrap and unwrap. If the
 * label stays on the cockpit with every setCurrentStreet sent out blank, the
 * cockpit draws it from somewhere else.
 */
public final class StreetLabel implements Runnable, InvocationHandler {
    private static final String STATE = "/tmp/clustermap-street.state";
    /* What goes out instead of the street: "" shows as "---" on the cockpit. */
    private static final String BLANK = " ";
    private static final String LOG = "/tmp/clustermap-street.log";
    private static final long LOG_MAX = 98304L, CHECK_MS = 2000L, CALLS_LOGGED = 400L;
    private static final String IFC = "org.dsi.ifc.komonavinfo.DSIKOMONavInfo";
    private static final Object LOCK = new Object(), FILE = new Object();
    private static Thread worker;
    private static String capsMode;
    private static long t0;

    /* The car's own object, which ours passes every call on to. */
    private final Object real;
    private volatile boolean hide = true;
    /* The capability test: null for the car's own, else the flags to send. */
    private volatile boolean[] caps;
    /* The car's own flags, as it last sent them (K3663 sends [true, true]). */
    private boolean[] carCaps;
    private long calls;
    /* Every other call to the cockpit, logged when its values change, at most
     * OTHER_EACH per method: what the car sends while the label's frame shows
     * (the frame has no switch of its own in the interface). */
    private static final int OTHER_EACH = 40;
    private final Hashtable otherLast = new Hashtable(), otherCount = new Hashtable();
    private String street = "";

    private StreetLabel(Object real) {
        this.real = real;
    }

    /** From ClusterMapStart.jar, once per start; only the first call counts. */
    public static void start() {
        try {
            synchronized (LOCK) {
                if (worker != null) {
                    return;
                }
                worker = new Thread(new StreetLabel(null), "ClusterMapStreetLabel");
                worker.setDaemon(true);
                worker.setPriority(Thread.MIN_PRIORITY);
                worker.start();
            }
        } catch (Throwable t) {
            log(SpeedBadge.cat("start failed: ", t));
        }
    }

    /* The worker: the setting, the wrap, and the car's own street for the log. */
    public void run() {
        String mode = null, lastStreet = null, failed = null;
        boolean clockDead = false;
        capsMode = null;
        while (true) {
            try {
                String conf = SpeedBadge.conf();
                String m = SpeedBadge.has(conf, "CLUSTERMAP_STREET_LABEL=hide") ? "hide" : "stock";
                String c = SpeedBadge.has(conf, "CLUSTERMAP_STREET_CAPS=10") ? "10"
                        : SpeedBadge.has(conf, "CLUSTERMAP_STREET_CAPS=01") ? "01"
                        : SpeedBadge.has(conf, "CLUSTERMAP_STREET_CAPS=00") ? "00" : "stock";
                if (!c.equals(capsMode)) {
                    log(SpeedBadge.cat("capability flags test (CLUSTERMAP_STREET_CAPS): ", c));
                    capsMode = c;
                }
                if (!m.equals(mode)) {
                    if (t0 == 0) {
                        t0 = System.currentTimeMillis();
                    }
                    log(SpeedBadge.cat("street label (mib-cluster-map): ", m));
                    mode = m;
                }
                /* The car's clock for the route tile is a side job: if it
                 * fails, the label is still placed. Logged once. */
                if (!clockDead) {
                    try {
                        CarClock.poll();
                    } catch (Throwable t) {
                        clockDead = true;
                        log(SpeedBadge.cat("car clock off for this start: ", t));
                    }
                }
                Object cs = clusterService();
                Object km = cs == null ? null : field(cs, "komoManager");
                if (km == null) {
                    if (!"service".equals(failed)) {
                        log("the navigation's ClusterService is not up yet");
                        failed = "service";
                    }
                } else {
                    String f = place(km, "hide".equals(m));
                    if (f != null && !f.equals(failed)) {
                        log(f);
                    }
                    failed = f;
                    Object s = field(cs, "lastCurrentStreet");
                    String now = s == null ? "" : s.toString();
                    if (!now.equals(lastStreet) && calls < CALLS_LOGGED) {
                        log(new StringBuffer(96).append("car's current street (updateCurrentStreet): \"")
                                .append(now).append('"').toString());
                    }
                    lastStreet = now;
                }
            } catch (Throwable t) {
                log(SpeedBadge.cat("round failed: ", t));
            }
            try {
                Thread.sleep(CHECK_MS);
            } catch (Throwable ignored) {
            }
        }
    }

    /* Ours in front for hide, the car's own for stock. Null, or what went wrong. */
    private static String place(Object km, boolean hide) throws Exception {
        Object now = km.getClass().getMethod("getDSIKOMONavInfo", new Class[0]).invoke(km, new Object[0]);
        if (now == null) {
            return "the cockpit's text interface (DSIKOMONavInfo) is not up yet";
        }
        StreetLabel ours = null;
        if (Proxy.isProxyClass(now.getClass()) && Proxy.getInvocationHandler(now) instanceof StreetLabel) {
            ours = (StreetLabel) Proxy.getInvocationHandler(now);
        }
        Method set = km.getClass().getMethod("setDSIKOMONavInfo", new Class[] {Class.forName(IFC)});
        boolean[] want = capsFor(capsMode);
        /* The test runs through our object, so it wraps for it too. */
        boolean wrap = hide || want != null;
        if (wrap && ours == null) {
            StreetLabel h = new StreetLabel(now);
            h.hide = hide;
            h.caps = want;
            Object p = Proxy.newProxyInstance(now.getClass().getClassLoader(), interfaces(now.getClass()), h);
            set.invoke(km, new Object[] {p});
            log(SpeedBadge.cat("wrapped the cockpit's text interface: ", now.getClass().getName()));
        } else if (!wrap && ours != null) {
            if (ours.caps != null) {
                ours.sendCaps(null);
            }
            set.invoke(km, new Object[] {ours.real});
            log(new StringBuffer(96).append("gave the cockpit's text interface back (").append(ours.calls)
                    .append(" street calls)").toString());
        } else if (ours != null) {
            ours.hide = hide;
            if (!same(ours.caps, want)) {
                ours.sendCaps(want);
            }
        }
        return null;
    }

    /* The flags for a CLUSTERMAP_STREET_CAPS value; null for stock. */
    private static boolean[] capsFor(String m) {
        if (m == null || m.length() != 2 || "stock".equals(m)) {
            return null;
        }
        return new boolean[] {m.charAt(0) == '1', m.charAt(1) == '1'};
    }

    private static boolean same(boolean[] a, boolean[] b) {
        if (a == null || b == null) {
            return a == b;
        }
        if (a.length != b.length) {
            return false;
        }
        for (int i = 0; i < a.length; i++) {
            if (a[i] != b[i]) {
                return false;
            }
        }
        return true;
    }

    private static boolean[] copy(boolean[] f) {
        boolean[] c = new boolean[f.length];
        System.arraycopy(f, 0, c, 0, f.length);
        return c;
    }

    private static String flags(boolean[] f) {
        if (f == null) {
            return "null";
        }
        StringBuffer b = new StringBuffer(16).append('[');
        for (int i = 0; i < f.length; i++) {
            b.append(i > 0 ? ", " : "").append(f[i]);
        }
        return b.append(']').toString();
    }

    /* Sends the cockpit these flags now (null: the car's own back). */
    private void sendCaps(boolean[] want) {
        caps = want;
        boolean[] out = want != null ? want : carCaps != null ? carCaps : new boolean[] {true, true};
        try {
            Method m = Class.forName(IFC).getMethod("setCapabilities", new Class[] {Class.forName("[Z")});
            m.invoke(real, new Object[] {copy(out)});
            log(new StringBuffer(80).append("setCapabilities sent to the cockpit: ").append(flags(out))
                    .append(want == null ? " (the car's own)" : " (test)").toString());
        } catch (Throwable t) {
            log(SpeedBadge.cat("setCapabilities could not be sent: ", t));
        }
    }

    /* Every interface of the car's object and its superclasses, so a cast stock makes still works. */
    private static Class[] interfaces(Class c) {
        java.util.Vector v = new java.util.Vector();
        for (Class k = c; k != null; k = k.getSuperclass()) {
            Class[] is = k.getInterfaces();
            for (int i = 0; i < is.length; i++) {
                if (!v.contains(is[i])) {
                    v.addElement(is[i]);
                }
            }
        }
        Class[] out = new Class[v.size()];
        v.copyInto(out);
        return out;
    }

    /* Every call of the car's navigation (and of GfxKeep's CarPlay bridge) to the cockpit. */
    public Object invoke(Object proxy, Method method, Object[] args) throws Throwable {
        String name = method.getName();
        if ("setCurrentStreet".equals(name) && args != null && args.length == 1) {
            String s = args[0] == null ? "" : args[0].toString();
            calls++;
            if (!s.equals(street)) {
                street = s;
                state(s);
            }
            if (calls <= CALLS_LOGGED) {
                log(new StringBuffer(96).append("setCurrentStreet(\"").append(s).append("\") #").append(calls)
                        .append(hide ? ", sent out blank" : ", passed on").toString());
            }
            if (hide) {
                args = new Object[] {BLANK};
            }
        } else if ("setCapabilities".equals(name) && args != null && args.length == 1
                && args[0] instanceof boolean[]) {
            carCaps = copy((boolean[]) args[0]);
            boolean[] want = caps;
            log(new StringBuffer(80).append("setCapabilities from the car: ").append(flags(carCaps))
                    .append(want != null ? ", sent out as " : ", passed on")
                    .append(want != null ? flags(want) : "").toString());
            if (want != null) {
                args = new Object[] {copy(want)};
            }
        } else if ("equals".equals(name) && args != null && args.length == 1) {
            return new Boolean(proxy == args[0]);
        } else if ("hashCode".equals(name) && (args == null || args.length == 0)) {
            return new Integer(System.identityHashCode(proxy));
        } else if ("toString".equals(name) && (args == null || args.length == 0)) {
            return SpeedBadge.cat("StreetLabel:", real);
        } else {
            other(name, args);
        }
        try {
            return method.invoke(real, args);
        } catch (InvocationTargetException e) {
            throw e.getTargetException();
        }
    }

    private void other(String name, Object[] args) {
        try {
            StringBuffer b = new StringBuffer(96).append(name).append('(');
            for (int i = 0; args != null && i < args.length; i++) {
                if (i > 0) b.append(", ");
                Object a = args[i];
                if (a instanceof String) {
                    b.append('"').append(a).append('"');
                } else if (a instanceof boolean[]) {
                    boolean[] z = (boolean[]) a;
                    b.append('[');
                    for (int k = 0; k < z.length; k++) b.append(k > 0 ? "," : "").append(z[k] ? '1' : '0');
                    b.append(']');
                } else {
                    b.append(a);
                }
            }
            String text = b.append(')').toString();
            synchronized (otherLast) {
                if (text.equals(otherLast.get(name))) return;
                otherLast.put(name, text);
                Integer n = (Integer) otherCount.get(name);
                int c = n == null ? 1 : n.intValue() + 1;
                otherCount.put(name, new Integer(c));
                if (c > OTHER_EACH) return;
                log(c == OTHER_EACH ? SpeedBadge.cat(text, " (last one logged)") : text);
            }
        } catch (Throwable t) {
            // the log never stops a call
        }
    }

    private static Object clusterService() {
        try {
            Object nav = Class.forName("de.audi.tghu.navi.app.Navigation")
                    .getMethod("getInstance", new Class[0]).invoke(null, new Object[0]);
            return nav == null ? null
                    : nav.getClass().getMethod("getClusterService", new Class[0]).invoke(nav, new Object[0]);
        } catch (Throwable t) {
            return null;
        }
    }

    private static Object field(Object o, String name) {
        for (Class c = o.getClass(); c != null; c = c.getSuperclass()) {
            try {
                Field f = c.getDeclaredField(name);
                f.setAccessible(true);
                return f.get(o);
            } catch (Throwable ignored) {
            }
        }
        return null;
    }

    /* The car's street, one line, in place. */
    private static void state(String s) {
        FileOutputStream out = null;
        try {
            out = new FileOutputStream(STATE);
            out.write(new StringBuffer(s.length() + 1).append(s).append('\n').toString().getBytes("UTF-8"));
        } catch (Throwable ignored) {
        } finally {
            try {
                if (out != null) out.close();
            } catch (Throwable ignored) {
            }
        }
    }

    static void log(String what) {
        synchronized (FILE) {
            FileOutputStream out = null;
            try {
                if (new File(LOG).length() >= LOG_MAX) {
                    return;
                }
                out = new FileOutputStream(LOG, true);
                out.write(new StringBuffer(what.length() + 14).append(t0 == 0 ? 0 : System.currentTimeMillis() - t0)
                        .append(' ').append(what).append('\n').toString().getBytes("UTF-8"));
            } catch (Throwable ignored) {
            } finally {
                try {
                    if (out != null) out.close();
                } catch (Throwable ignored) {
                }
            }
        }
    }
}
