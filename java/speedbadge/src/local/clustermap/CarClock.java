package local.clustermap;

import java.io.File;
import java.io.FileOutputStream;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;

/**
 * mib-cluster-map: the car's own clock, for the route tile's time zone.
 *
 * The phone sends the arrival as the destination's clock reads it ("21:16")
 * and the seconds left, but not its zone; Google adds "GMT+1" on its own
 * screen. The unit's system clock starts at 1 January on every boot and is
 * never set, so the player cannot tell the time. The HMI knows it:
 * DSICarTimeUnitsLanguage attribute 3 (ClockTime: hours, minutes, seconds,
 * timeZone, summerTime) and 7 (the time zone offset), the same ClockTime on
 * all 67 indexed trains.
 *
 * Each update is written to STATE as one line, in place (/tmp cannot rename
 * on the units): "h m s timezone summer at", at = the unit's own clock
 * (System.currentTimeMillis) when the car said it, so the player, on the same
 * clock, knows the car's time at any moment. The listener is a Proxy of the
 * train's own listener interface (it has two shapes across the trains): only
 * the clock's calls are read, every other call is ignored.
 *
 * Started once per start from ClusterMapStart.jar: its worker tries every
 * CHECK_MS until the service is up, then ends. Log: LOG, capped at LOG_MAX.
 */
public final class CarClock implements InvocationHandler, Runnable {
    private static final String STATE = "/tmp/clustermap-clock.state";
    private static final String LOG = "/tmp/clustermap-clock.log";
    private static final long LOG_MAX = 32768L, CHECK_MS = 2000L;
    private static final Object LOCK = new Object(), FILE = new Object();
    private static Thread worker;
    private static long t0;
    private static final String DSI = "org.dsi.ifc.cartimeunitslanguage.DSICarTimeUnitsLanguage";
    private static final String LISTENER = "org.dsi.ifc.cartimeunitslanguage.DSICarTimeUnitsLanguageListener";
    private static final int[] ATTRS = {3, 7};   // ClockTime, ClockTimeZoneOffset
    private static final int LOGGED = 30;

    private static Object dsi, listener;
    private static boolean failedLogged;
    private static int logs;
    private static float zoneOffset = Float.NaN;

    private CarClock() {
    }

    /** From ClusterMapStart.jar, once per start; only the first call counts. */
    public static void start() {
        try {
            synchronized (LOCK) {
                if (worker != null) {
                    return;
                }
                t0 = System.currentTimeMillis();
                worker = new Thread(new CarClock(), "ClusterMapCarClock");
                worker.setDaemon(true);
                worker.setPriority(Thread.MIN_PRIORITY);
                worker.start();
            }
        } catch (Throwable t) {
            log(SpeedBadge.cat("car clock: start failed: ", t));
        }
    }

    /* The worker: subscribes once the service is up, then ends. */
    public void run() {
        while (dsi == null) {
            try {
                poll();
            } catch (Throwable t) {
                log(SpeedBadge.cat("car clock: round failed: ", t));
            }
            if (dsi != null) {
                return;
            }
            try {
                Thread.sleep(CHECK_MS);
            } catch (Throwable ignored) {
            }
        }
    }

    /* Subscribes once the service is up. */
    private static void poll() {
        if (dsi != null) {
            return;
        }
        try {
            Object d = SpeedBadge.service(DSI);
            if (d == null) {
                return;
            }
            Class l = Class.forName(LISTENER);
            listener = Proxy.newProxyInstance(l.getClassLoader(), new Class[] {l}, new CarClock());
            Class base = Class.forName("org.dsi.ifc.base.DSIBase");
            Class[] sig = new Class[] {Integer.TYPE, Class.forName("org.dsi.ifc.base.DSIListener")};
            for (int i = 0; i < ATTRS.length; i++) {
                base.getMethod("setNotification", sig).invoke(d, new Object[] {new Integer(ATTRS[i]), listener});
            }
            dsi = d;
            log(SpeedBadge.cat("car clock: subscribed on ", d.getClass().getName()));
        } catch (Throwable t) {
            if (!failedLogged) {
                log(SpeedBadge.cat("car clock: could not subscribe: ", t));
                failedLogged = true;
            }
        }
    }

    public Object invoke(Object proxy, Method method, Object[] args) throws Throwable {
        String name = method.getName();
        if ("equals".equals(name) && args != null && args.length == 1) {
            return new Boolean(proxy == args[0]);
        }
        if ("hashCode".equals(name) && (args == null || args.length == 0)) {
            return new Integer(System.identityHashCode(proxy));
        }
        if ("toString".equals(name) && (args == null || args.length == 0)) {
            return "CarClock";
        }
        try {
            if ("updateClockTime".equals(name) && args != null && args.length >= 1 && args[0] != null) {
                time(args[0], args.length > 1 ? args[1] : null);
            } else if ("updateClockTimeZoneOffset".equals(name) && args != null && args.length >= 1
                    && args[0] instanceof Float) {
                zoneOffset = ((Float) args[0]).floatValue();
                if (logs++ < LOGGED) {
                    log(new StringBuffer(64).append("car clock: time zone offset ")
                            .append(zoneOffset).append(", valid ").append(args.length > 1 ? args[1] : null)
                            .toString());
                }
            }
        } catch (Throwable t) {
            log(SpeedBadge.cat("car clock: update failed: ", t));
        }
        return null;
    }

    private static void time(Object t, Object valid) throws Exception {
        Class c = t.getClass();
        int h = ((Number) c.getField("hours").get(t)).intValue();
        int m = ((Number) c.getField("minutes").get(t)).intValue();
        int s = ((Number) c.getField("seconds").get(t)).intValue();
        float zone = ((Number) c.getField("timeZone").get(t)).floatValue();
        boolean summer = ((Boolean) c.getField("summerTime").get(t)).booleanValue();
        long at = System.currentTimeMillis();
        String line = new StringBuffer(64).append(h).append(' ').append(m).append(' ').append(s).append(' ')
                .append(zone).append(' ').append(summer ? 1 : 0).append(' ').append(at).toString();
        if (logs++ < LOGGED) {
            log(new StringBuffer(96).append("car clock: ").append(line).append(" (valid ")
                    .append(valid).append(", offset ").append(zoneOffset).append(')').toString());
        }
        FileOutputStream out = null;
        try {
            out = new FileOutputStream(STATE);
            out.write(new StringBuffer(line.length() + 1).append(line).append('\n').toString().getBytes("UTF-8"));
        } finally {
            if (out != null) {
                out.close();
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
                out.write(new StringBuffer(what.length() + 14).append(System.currentTimeMillis() - t0)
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
