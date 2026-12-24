/*
 * Route tile beside Google's turn card (docs/research/route_tile.md).
 *
 * On the Audi A6/A7 C7.5 cockpit Google draws its turn card alone (a bigger
 * safe area gets the rest from Google itself, at the cost of a bigger card).
 * CLUSTERMAP_ROUTE_TILE=1 draws, as a column joined to the card's right edge
 * in the card's own look, what Google draws under it when it has the room:
 *   top, on the card's teal:  "Then" and the turn after the next (only when
 *                             the phone sends a second step);
 *   below, on Google's near-black strip, white, left-aligned:
 *                             time left ("27 min", "1 h 5 min"),
 *                             distance left (the phone's own text, "21 km"),
 *                             arrival time (the phone's own clock, "18:26").
 * Only the outer corners are rounded, so card and column read as one card.
 *
 * Where the data comes from: the hook's src/nav_route.c writes ROUTE_STATE
 * (key=value lines, end=<seq> last) from every Android Auto 1.6+ route
 * message; the unit claims 1.7 for it (the installer and the green menu's
 * switch). No file, one older than ROUTE_STALE_S, active=0 or nothing to show:
 * no tile. With full frame or without; the installer and the green menu let
 * it on only on the A6/A7 C7.5 for now (train_c75, scripts/lib_unit.sh), and
 * on a train with profiles.conf's "routesport" (the A3 8V), there in the
 * Sport view only (CLUSTERMAP_ROUTE_TILE_VIEW=sport).
 *
 * The teal is read from the picture itself, at a point inside the card just
 * left of the tile (glReadPixels of one pixel, every ROUTE_SAMPLE_US), so it
 * follows Google's day and night colours. If that point does not look like
 * the card (no route on screen, something over it), there is no tile. While
 * the green menu places the tile (ROUTE_MOVE says so) it shows sample text on
 * the last teal, or a default one, so it can be placed at a standstill.
 *
 * Text: Roboto Medium (player/route_font.h, tools/make_route_font.py),
 * scaled down with an area average. The turn: the Material Symbols icon
 * Google shows for the manoeuvre (route_icon_for), or for one with none
 * Roboto's up arrow turned to it; a roundabout gets the icon of its exit's
 * side and the exit number.
 *
 * Placing as the speed badge's (player/badge.h): ROUTE_PLACE from the green
 * menu's knob mode (SpeedPlace in ClusterMapSpeed.jar), the settings, else
 * the place built in for the window's size; the player writes ROUTE_WHERE.
 *
 *   CLUSTERMAP_ROUTE_TILE         1 on
 *   CLUSTERMAP_ROUTE_TILE_SIZE    height in window pixels, 0 = the place's
 *   CLUSTERMAP_ROUTE_TILE_LEFT / _RIGHT / _TOP / _BOTTOM   gaps, -1 = the place's
 *   CLUSTERMAP_ROUTE_TILE_VIEW    classic, large or sport: only in that cockpit
 *                                 view (the A3 8V's Sport, #329); unset = any
 *
 * OpenGL paths only, as the badge (Audi's hardware decoder drawing straight
 * to the cockpit leaves nothing to draw on).
 */
#include "route_font.h"

/* g_routeOn (CLUSTERMAP_ROUTE_TILE) is with the decoder's settings in
 * opengl_gpu.cc, which says when the direct decoder leaves no tile. */
static int g_routeSize = 0, g_routeLeft = -1, g_routeRight = -1, g_routeTop = -1, g_routeBottom = -1;
static GLuint g_routeTex = 0;
static bool g_routeFailed = false;

#define ROUTE_STATE "/tmp/clustermap-route.state"
#define ROUTE_PLACE "/tmp/clustermap-routetile.place"
#define ROUTE_WHERE "/tmp/clustermap-routetile.where"
#define ROUTE_MOVE "/tmp/clustermap-routetile.move"
#define ROUTE_STALE_S 10                  /* the phone sends 0x8007 about once a second */
#define ROUTE_READ_US 250000ULL
#define ROUTE_SAMPLE_US 500000ULL
#define ROUTE_MIN 40                      /* SpeedPlace has the same limits */
#define ROUTE_MAX 160
#define ROUTE_WIDTH(h) (((h) * 104 + 33) / 66)  /* 104 x 66 on the A6/A7 C7.5 */
#define ROUTE_TEXT 40

/* Places by window size: the tile's left edge and top, its height, and
 * whether it joins the card's right end (0) or hangs under the card (1).
 * 800x298: the Audi MOST cockpit (A6/A7 C7.5), where Google's card was
 * measured on a photo at about x 262 to 585, y 10 to 85; in the car
 * (2026-12-24, full frame) the card's right end is about 66 high.
 * 1440x455: the Audi A3 8V's Virtual Cockpit in its Sport view, where the
 * map is a strip left of the dial (x 88 to 475, y 72 to 398 from the view's
 * insets, #329) and Google's card has no room for the time and distance
 * left; the card (about y 84 to 182, from a video) gets the tile under its
 * left end, a little further left than the card. Any other window: top
 * right until a place is set. */
struct RoutePlace { int winW, winH, size, left, top, below; };
static const RoutePlace kRoutePlaces[] = {
    { 800, 298, 66, 585, 10, 0 },
    { 1440, 455, 98, 24, 182, 1 },
};

/* CLUSTERMAP_ROUTE_TILE_VIEW: the tile only in this cockpit view (an A3's
 * "sport", where Google's card leaves the time out); empty = any view. The
 * view is the one the hook last sent the phone (src/gal_hook.c writes
 * ROUTE_VIEW_NOW; GAL_SECONDARY_SPORT_INSETS and the like turn views on). */
#define ROUTE_VIEW_NOW "/tmp/clustermap-view"
static char g_routeView[16] = "";
static char g_routeViewNow[16] = "";

/* What the route file says. */
struct RouteData {
    bool active;
    long leftS, destM;
    int thenType, thenExit, thenAngle, steps;
    int destUnits;                      /* the phone's unit for destText (Android Auto's DistanceUnit) */
    char destText[ROUTE_TEXT], eta[ROUTE_TEXT];
};
static RouteData g_route = { false, -1, -1, -1, 0, 0, 0, 0, "", "" };
static bool g_routeHave = false, g_routeSample = false;
static uint64_t g_routeReadUs = 0, g_routeSampledUs = 0;
static unsigned g_routeTeal = 0;          /* RRGGBB read from the card, 0 = none */
static bool g_routeTealOk = false;
#define ROUTE_DEFAULT_TEAL 0x1E8E7Eu
#define ROUTE_COLOUR_LOGS 300
/* Google's day look: the strip white, the numbers dark. Told from the map's
 * brightness under the card (route_map_luma): day above ROUTE_DAY_LUMA,
 * night again below ROUTE_NIGHT_LUMA. Not yet car-checked: the day colours
 * are the ones Google uses elsewhere (#FFFFFF, #202124, #5F6368). */
#define ROUTE_DAY_LUMA 150
#define ROUTE_NIGHT_LUMA 110
static bool g_routeDay = false;

/* What the texture was made for. */
static char g_routeShownKey[256] = "";
static int g_routeWhere[5] = { -1, -1, -1, -1, -1 };
static bool g_routeLive = false;
static int g_routeLiveGap[4] = { -1, -1, -1, -1 };
static int g_routeLiveSize = 0;

/* ---- text --------------------------------------------------------------- */

/* The next character of UTF-8 text, '?' for a broken one. */
static unsigned route_utf8(const char** s) {
    const unsigned char* p = (const unsigned char*)*s;
    unsigned c = p[0];
    if (c < 0x80) { *s += 1; return c; }
    if (c >= 0xC2 && c < 0xE0 && (p[1] & 0xC0) == 0x80) { *s += 2; return ((c & 0x1F) << 6) | (p[1] & 0x3F); }
    if (c >= 0xE0 && c < 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        *s += 3;
        return ((c & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    }
    *s += 1;
    return '?';
}

static const RouteGlyph* route_glyph(unsigned cp) {
    int lo = 0, hi = (int)(sizeof(kRouteGlyphs) / sizeof(kRouteGlyphs[0])) - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (kRouteGlyphs[mid].cp == cp) return &kRouteGlyphs[mid];
        if (kRouteGlyphs[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
    }
    return cp == '?' ? NULL : route_glyph('?');
}

/* Roboto Condensed Bold (numbers, units, "THEN"); Roboto Medium for a
 * character it lacks. */
static const RouteGlyph* route_bold_glyph(unsigned cp) {
    int lo = 0, hi = (int)(sizeof(kRouteBold) / sizeof(kRouteBold[0])) - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (kRouteBold[mid].cp == cp) return &kRouteBold[mid];
        if (kRouteBold[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
    }
    return route_glyph(cp);
}

/* Width in pixels of text at px pixels per em. */
static float route_text_width(const char* text, float px, bool bold = false) {
    float w = 0.0f;
    const char* s = text;
    while (*s) {
        unsigned cp = route_utf8(&s);
        const RouteGlyph* g = bold ? route_bold_glyph(cp) : route_glyph(cp);
        if (g) w += g->adv64 / 64.0f;
    }
    return w * px / ROUTE_FONT_SIZE;
}

/* Coverage of glyph g at its own (unscaled) pixel (gx, gy), bilinear, 0..1. */
static float route_glyph_at(const RouteGlyph* g, float gx, float gy) {
    gx -= 0.5f; gy -= 0.5f;
    int x0 = (int)floorf(gx), y0 = (int)floorf(gy);
    float fx = gx - x0, fy = gy - y0, v = 0.0f;
    for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 2; ++i) {
            int x = x0 + i, y = y0 + j;
            if (x < 0 || y < 0 || x >= g->w || y >= g->h) continue;
            float wgt = (i ? fx : 1.0f - fx) * (j ? fy : 1.0f - fy);
            v += wgt * kRouteGlyphData[g->off + (unsigned)y * g->w + x] / 255.0f;
        }
    }
    return v;
}

/* Puts ink (0..1) into cov (w x h) for text with its baseline at (x, base),
 * px pixels per em: each target pixel the average of 3x3 samples, which is
 * enough to scale the 32-pixel glyphs down to the tile's 10 to 30. */
static void route_text(float* cov, int w, int h, const char* text, float x, float base, float px,
                       bool bold = false) {
    const float k = (float)ROUTE_FONT_SIZE / px;
    const char* s = text;
    while (*s) {
        unsigned cp = route_utf8(&s);
        const RouteGlyph* g = bold ? route_bold_glyph(cp) : route_glyph(cp);
        if (!g) continue;
        if (g->w && g->h) {
            float left = x + g->x0 / k, top = base + g->y0 / k;
            int ix0 = (int)floorf(left), iy0 = (int)floorf(top);
            int ix1 = (int)ceilf(left + g->w / k), iy1 = (int)ceilf(top + g->h / k);
            for (int y = iy0 < 0 ? 0 : iy0; y < iy1 && y < h; ++y) {
                for (int xx = ix0 < 0 ? 0 : ix0; xx < ix1 && xx < w; ++xx) {
                    float sum = 0.0f;
                    for (int sj = 0; sj < 3; ++sj)
                        for (int si = 0; si < 3; ++si)
                            sum += route_glyph_at(g, (xx + (si + 0.5f) / 3.0f - left) * k,
                                                  (y + (sj + 0.5f) / 3.0f - top) * k);
                    float& c = cov[(size_t)y * w + xx];
                    c += sum / 9.0f;
                    if (c > 1.0f) c = 1.0f;
                }
            }
        }
        x += g->adv64 / 64.0f / k;
    }
}

/* A turn icon (kRouteIcons, Material Symbols), its em es pixels, its box
 * centred on (cx, cy); false if the font has no such icon. */
static bool route_icon(float* cov, int w, int h, float cx, float cy, float es, unsigned cp) {
    const RouteGlyph* g = NULL;
    for (size_t i = 0; i < sizeof(kRouteIcons) / sizeof(kRouteIcons[0]); ++i)
        if (kRouteIcons[i].cp == cp) { g = &kRouteIcons[i]; break; }
    if (!g || !g->w || !g->h) return false;
    const float k = ROUTE_ICON_SIZE / es;         /* glyph pixels per target pixel */
    const float bw = g->w / k, bh = g->h / k, x0 = cx - bw / 2.0f, y0 = cy - bh / 2.0f;
    for (int y = (int)y0; y <= (int)(y0 + bh) + 1; ++y) {
        if (y < 0 || y >= h) continue;
        for (int x = (int)x0; x <= (int)(x0 + bw) + 1; ++x) {
            if (x < 0 || x >= w) continue;
            float sum = 0.0f;
            for (int sj = 0; sj < 3; ++sj)
                for (int si = 0; si < 3; ++si)
                    sum += route_glyph_at(g, (x + (si + 0.5f) / 3.0f - x0) * k, (y + (sj + 0.5f) / 3.0f - y0) * k);
            float& c = cov[(size_t)y * w + x];
            c += sum / 9.0f;
            if (c > 1.0f) c = 1.0f;
        }
    }
    return true;
}

/* The up arrow, its box centred on (cx, cy) and h high, turned deg degrees
 * clockwise (90 = right). */
static void route_arrow(float* cov, int w, int h, float cx, float cy, float ah, float deg) {
    const RouteGlyph* g = route_glyph(0x2191);
    if (!g || !g->w || !g->h) return;
    const float k = g->h / ah;                    /* glyph pixels per target pixel */
    const float rad = deg * 3.14159265f / 180.0f, cs = cosf(rad), sn = sinf(rad);
    const float r = ah * 0.75f;
    for (int y = (int)(cy - r); y <= (int)(cy + r); ++y) {
        if (y < 0 || y >= h) continue;
        for (int x = (int)(cx - r); x <= (int)(cx + r); ++x) {
            if (x < 0 || x >= w) continue;
            float sum = 0.0f;
            for (int sj = 0; sj < 3; ++sj) {
                for (int si = 0; si < 3; ++si) {
                    float dx = x + (si + 0.5f) / 3.0f - cx, dy = y + (sj + 0.5f) / 3.0f - cy;
                    /* back into the upright glyph */
                    float ux = dx * cs + dy * sn, uy = -dx * sn + dy * cs;
                    sum += route_glyph_at(g, ux * k + g->w / 2.0f, uy * k + g->h / 2.0f);
                }
            }
            float& c = cov[(size_t)y * w + x];
            c += sum / 9.0f;
            if (c > 1.0f) c = 1.0f;
        }
    }
}

/* 1.7 NavigationType (nav_translate.c's table) as the arrow's turn, degrees
 * clockwise from straight on; roundabouts from their exit angle. */
static float route_turn(int type, int angle) {
    switch (type) {
    case 3: case 25: case 27: return -30.0f;     /* keep, fork, merge left */
    case 4: case 26: case 28: return 30.0f;
    case 5: case 13: case 21: return -45.0f;     /* slight left, ramps */
    case 6: case 14: case 22: return 45.0f;
    case 7: case 15: case 23: case 40: case 47: case 49: return -90.0f;
    case 8: case 16: case 24: case 41: case 48: case 50: return 90.0f;
    case 9: case 17: return -135.0f;
    case 10: case 18: return 135.0f;
    case 11: case 12: case 19: case 20: return 180.0f;
    case 32: case 33: case 43: case 44:          /* clockwise roundabouts (left-hand traffic) */
        return angle > 0 ? (float)(angle - 180) : 0.0f;
    case 34: case 35: case 45: case 46:          /* counter-clockwise */
        return angle > 0 ? (float)(180 - angle) : 0.0f;
    default: return 0.0f;
    }
}

static bool route_roundabout(int type) { return (type >= 32 && type <= 35) || (type >= 43 && type <= 46); }

/* 1.7 NavigationType as the Material icon Google itself shows for it; 0 for
 * none (the turned arrow then). Roundabouts by the exit's side. */
static unsigned route_icon_for(int type, int angle) {
    switch (type) {
    case 1: case 2: case 36: return ROUTE_ICON_STRAIGHT;   /* depart, name change, straight */
    case 3: case 25: return ROUTE_ICON_FORK_LEFT;          /* keep left, fork left */
    case 4: case 26: return ROUTE_ICON_FORK_RIGHT;
    case 5: return ROUTE_ICON_TURN_SLIGHT_LEFT;
    case 6: return ROUTE_ICON_TURN_SLIGHT_RIGHT;
    case 7: return ROUTE_ICON_TURN_LEFT;
    case 8: return ROUTE_ICON_TURN_RIGHT;
    case 9: return ROUTE_ICON_TURN_SHARP_LEFT;
    case 10: return ROUTE_ICON_TURN_SHARP_RIGHT;
    case 11: case 19: return ROUTE_ICON_U_TURN_LEFT;       /* u-turn, on-ramp u-turn */
    case 12: case 20: return ROUTE_ICON_U_TURN_RIGHT;
    case 13: case 15: case 17: case 21: case 23: return ROUTE_ICON_RAMP_LEFT;
    case 14: case 16: case 18: case 22: case 24: return ROUTE_ICON_RAMP_RIGHT;
    case 27: case 28: case 29: return ROUTE_ICON_MERGE;
    case 37: case 47: case 48: return ROUTE_ICON_DIRECTIONS_BOAT;
    case 38: case 49: case 50: return ROUTE_ICON_TRAIN;
    case 39: case 40: case 41: case 42: return ROUTE_ICON_LOCATION_ON;
    default:
        if (route_roundabout(type))
            return route_turn(type, angle) < 0.0f ? ROUTE_ICON_ROUNDABOUT_LEFT : ROUTE_ICON_ROUNDABOUT_RIGHT;
        return 0;
    }
}

/* ---- the picture -------------------------------------------------------- */

/* ---- the destination's time zone --------------------------------------- */

/* The phone's arrival is the destination's clock ("21:16") without its zone.
 * The car's clock (CarClock in ClusterMapSpeed.jar, ROUTE_CLOCK: "h m s zone
 * summer at", at = the unit's own clock in ms when the car said it) plus
 * the seconds left is the arrival on our clock; a difference of whole
 * quarter hours is the destination's zone: "21:16 GMT+1". */
#define ROUTE_CLOCK "/tmp/clustermap-clock.state"

/* Minutes of the day in "21:16", "9:16 PM", "9:16 AM"; -1 if not a bare clock
 * (letters other than AM/PM: the phone gave its own zone). */
static int route_eta_minutes(const char* e) {
    int h = 0, m = 0, n = 0;
    if (sscanf(e, "%d:%d%n", &h, &m, &n) < 2 || h < 0 || h > 23 || m < 0 || m > 59) return -1;
    const char* r = e + n;
    while (*r == ' ') ++r;
    if (*r) {
        bool pm = (r[0] == 'P' || r[0] == 'p'), am = (r[0] == 'A' || r[0] == 'a');
        if (!(pm || am) || !(r[1] == 'M' || r[1] == 'm') || r[2]) return -1;
        if (h < 1 || h > 12) return -1;
        h = h % 12 + (pm ? 12 : 0);
    }
    return h * 60 + m;
}

/* The car's clock: its minutes of the day now and its offset from GMT in
 * minutes. False without a recent reading. */
static bool route_car_clock(int* nowMin, int* offsetMin) {
    static uint64_t s_readUs = 0;
    static bool s_ok = false;
    static long s_daySec = 0, s_offset = 0;
    static long long s_atMs = 0;
    struct timeval tv;
    gettimeofday(&tv, NULL);
    long long wallMs = (long long)tv.tv_sec * 1000 + tv.tv_usec / 1000;
    uint64_t now = (uint64_t)wallMs * 1000ULL;
    if (s_readUs == 0 || now - s_readUs > 5000000ULL || now < s_readUs) {
        s_readUs = now;
        int h, m, sec, summer;
        float zone;
        long long at;
        FILE* f = fopen(ROUTE_CLOCK, "r");
        bool ok = f && fscanf(f, "%d %d %d %f %d %lld", &h, &m, &sec, &zone, &summer, &at) == 6 &&
                  h >= 0 && h < 24 && m >= 0 && m < 60 && zone > -14.5f && zone < 14.5f;
        if (f) fclose(f);
        if (ok) {
            s_daySec = h * 3600L + m * 60L + sec;
            s_offset = lroundf(zone * 60.0f) + (summer ? 60 : 0);
            s_atMs = at;
        }
        if (ok != s_ok)
            LOG("route tile: car clock %s", ok ? "read (for the destination's time zone)" : "not there (no zone shown)");
        s_ok = ok;
    }
    if (!s_ok) return false;
    long long day = (s_daySec * 1000LL + (wallMs - s_atMs)) / 1000LL;
    day %= 86400LL;
    if (day < 0) day += 86400LL;
    *nowMin = (int)(day / 60);
    *offsetMin = (int)s_offset;
    return true;
}

/* Adds " GMT+1" to the arrival when the destination's clock is not ours. */
static void route_zone(const RouteData& d, char* eta, size_t cap) {
    static int s_logged = 0x7fffffff;
    int etaMin = route_eta_minutes(d.eta), nowMin = 0, offset = 0;
    if (etaMin < 0 || d.leftS < 0 || !route_car_clock(&nowMin, &offset)) return;
    int ours = (int)((nowMin + (d.leftS + 30) / 60) % 1440);
    int diff = etaMin - ours;
    while (diff > 720) diff -= 1440;
    while (diff <= -720) diff += 1440;
    int q = (diff >= 0 ? diff + 7 : diff - 7) / 15 * 15;   /* the nearest quarter hour */
    if (abs(diff - q) > 3 || q == 0) {                       /* our zone, or not a zone's step */
        if (s_logged != 0) LOG("route tile: arrival %s, ours %02d:%02d: our time zone", d.eta, ours / 60, ours % 60);
        s_logged = 0;
        return;
    }
    int z = offset + q, a = z < 0 ? -z : z;
    char tag[16];
    if (a % 60) snprintf(tag, sizeof tag, " GMT%c%d:%02d", z < 0 ? '-' : '+', a / 60, a % 60);
    else if (a) snprintf(tag, sizeof tag, " GMT%c%d", z < 0 ? '-' : '+', a / 60);
    else snprintf(tag, sizeof tag, " GMT");
    if (s_logged != z)
        LOG("route tile: arrival %s, ours %02d:%02d, %+d min: the destination is on%s (ours GMT%+d min)",
            d.eta, ours / 60, ours % 60, q, tag, offset);
    s_logged = z;
    size_t n = strlen(eta);
    if (n + strlen(tag) < cap) snprintf(eta + n, cap - n, "%s", tag);
}

/* Time left, short: "27min", "1h05m", "2h", "<1min" (the units drawn
 * small; "min" alone, as "m" reads as metres; after the hours "m" is clear). */
static void route_minutes(long s, char* out, size_t cap) {
    if (s < 0) { out[0] = '\0'; return; }
    long m = (s + 30) / 60;
    if (m < 1) snprintf(out, cap, "<1min");
    else if (m < 60) snprintf(out, cap, "%ldmin", m);
    else if (m % 60 == 0) snprintf(out, cap, "%ldh", m / 60);
    else snprintf(out, cap, "%ldh%02ldm", m / 60, m % 60);
}

/* One line as numbers and units: runs of digits (and : . , < + -) big and
 * white, letters (units, "EET", "PM") ROUTE_UNIT of that and grey, a space
 * between a number and its unit dropped ("21 km" -> 21km), a middle dot a
 * grey separator with room around it. Draws into ink and dim when they are
 * given; returns the width at px. */
#define ROUTE_UNIT 0.62f
static float route_rich(float* ink, float* dim, int w, int h, const char* text, float x, float base,
                        float px) {
    const float x0 = x;
    const char* s = text;
    int prev = 0;                                 /* 0 none, 1 number, 2 unit, 3 dot */
    while (*s) {
        const char* p = s;
        unsigned cp = route_utf8(&p);
        int kind = cp == ' ' ? 4 : cp == 0xB7 ? 3
                 : ((cp >= '0' && cp <= '9') || cp == ':' || cp == '.' || cp == ',' || cp == '<' || cp == '+' || cp == '-') ? 1 : 2;
        if (kind == 4) {                          /* a space: dropped before a unit */
            const char* q = p;
            while (*q == ' ') ++q;
            const char* r = q;
            unsigned nx = *q ? route_utf8(&r) : 0;
            bool unitNext = nx && nx != 0xB7 && !((nx >= '0' && nx <= '9') || nx == ':');
            if (!(prev == 1 && unitNext) && prev != 3 && !(nx == 0xB7)) x += px * 0.22f;
            s = q;
            continue;
        }
        char run[64];
        size_t n = 0;
        const char* e = s;
        while (*e) {                              /* the run of one kind */
            const char* q = e;
            unsigned c = route_utf8(&q);
            int k = c == ' ' ? 4 : c == 0xB7 ? 3
                  : ((c >= '0' && c <= '9') || c == ':' || c == '.' || c == ',' || c == '<' || c == '+' || c == '-') ? 1 : 2;
            if (k != kind || (size_t)(q - e) + n >= sizeof run) break;
            memcpy(run + n, e, (size_t)(q - e));
            n += (size_t)(q - e);
            e = q;
            if (kind == 3) break;
        }
        run[n] = '\0';
        s = e;
        float rp = kind == 1 ? px : px * ROUTE_UNIT;
        if (kind == 3) x += px * 0.18f;
        if (kind == 2 && prev == 1) x += px * 0.03f;
        if (kind == 1 && prev == 2) x += px * 0.06f;
        float* into = kind == 1 ? ink : dim;
        if (into) route_text(into, w, h, run, x, base, rp, true);
        x += route_text_width(run, rp, true);
        if (kind == 3) x += px * 0.18f;
        prev = kind;
    }
    return x - x0;
}

/* The distance left: the phone's own text, else from the metres. */
/* The unit's short name for Android Auto's DistanceUnit (1 metres,
 * 2 kilometres, 3 kilometres to a tenth, 4 and 5 miles, 6 feet, 7 yards). */
static const char* route_unit_name(int u) {
    switch (u) {
    case 1: return "m";
    case 2: case 3: return "km";
    case 4: case 5: return "mi";
    case 6: return "ft";
    case 7: return "yd";
    default: return "";
    }
}

/* The distance left: the phone's own text, with its unit when the phone
 * sends the number alone ("18" and unit 2: "18 km"), else from metres. */
static void route_distance(const RouteData& d, char* out, size_t cap) {
    bool letters = false;
    for (const char* c = d.destText; *c; ++c)
        if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (unsigned char)*c >= 0x80) letters = true;
    const char* unit = route_unit_name(d.destUnits);
    if (d.destText[0] && !letters && unit[0]) snprintf(out, cap, "%s %s", d.destText, unit);
    else if (d.destText[0]) snprintf(out, cap, "%s", d.destText);
    else if (d.destM < 0) out[0] = '\0';
    else if (d.destM < 1000) snprintf(out, cap, "%ld m", d.destM);
    else if (d.destM < 10000) snprintf(out, cap, "%ld.%ld km", d.destM / 1000, d.destM % 1000 / 100);
    else snprintf(out, cap, "%ld km", (d.destM + 500) / 1000);
}

/* How far (fx, fy) is outside a w x h box with corners rounded by radius r
 * (negative inside). */
static float route_box_distance(float fx, float fy, int w, int h, float r) {
    float dx = fabsf(fx - w * 0.5f) - (w * 0.5f - r), dy = fabsf(fy - h * 0.5f) - (h * 0.5f - r);
    float ox = dx > 0.0f ? dx : 0.0f, oy = dy > 0.0f ? dy : 0.0f;
    float in = dx > dy ? dx : dy;
    return sqrtf(ox * ox + oy * oy) + (in < 0.0f ? in : 0.0f) - r;
}

/* The shadow round the tile, so it sits above Google's card: its width in
 * px, how much lower than the box it falls, and its darkness at the edge. */
#define ROUTE_SHADOW 4
#define ROUTE_SHADOW_DROP 1.0f
#define ROUTE_SHADOW_ALPHA 0.45f

/* Inside a w x h box with all four corners rounded by radius r: coverage
 * 0..1 at pixel centre (fx, fy). */
static float route_shape(float fx, float fy, int w, int h, float r) {
    float cx = -1.0f, cy = -1.0f;
    if (fx < r) cx = r;
    else if (fx > w - r) cx = w - r;
    if (fy < r) cy = r;
    else if (fy > h - r) cy = h - r;
    if (cx < 0.0f || cy < 0.0f) return 1.0f;
    if (cx < 0.0f) return 1.0f;
    float d = sqrtf((fx - cx) * (fx - cx) + (fy - cy) * (fy - cy)) - r;
    return badge_clamp01(0.5f - d);
}

/* Makes the texture: w x h. With a next step, a header on teal ROUTE_HEAD of
 * the height: "THEN" on the left, the turn icon on the right (a roundabout's
 * exit number before it). Below, on Google's near-black strip, two centred
 * lines: the time left big ("27m", "1h05m"), then the distance and the
 * arrival ("21km \u00b7 18:26"), numbers white in Roboto Condensed Bold,
 * units smaller and grey. A line too wide for the tile shrinks to fit.
 * Without a next step, no header: the same two lines centred in the tile. */
#define ROUTE_HEAD (1.0f / 3.0f)
static bool route_render(int w, int h, const RouteData& d, unsigned teal, bool withThen,
                         const char* l1, const char* l2, const char* l3) {
    unsigned char* px = (unsigned char*)malloc((size_t)w * h * 4);
    float* ink = (float*)calloc((size_t)w * h, sizeof(float));
    float* dim = (float*)calloc((size_t)w * h, sizeof(float));
    if (!px || !ink || !dim) { free(px); free(ink); free(dim); return false; }
    const float r = h * 0.12f;                    /* the card's corner radius, about */
    const float head = h * ROUTE_HEAD;            /* the header's height, with or without it */
    const int split = withThen ? (int)(head + 0.5f) : 0;
    const float pad = h * 0.12f;
    if (withThen) {
        float tpx = head * 0.66f;                 /* "THEN" */
        route_text(ink, w, h, "THEN", pad, head * 0.5f + tpx * 0.355f, tpx, true);
        float es = head * 0.86f, cx = w - pad * 0.8f - es / 2.0f;
        unsigned icon = route_icon_for(d.thenType, d.thenAngle);
        if (!icon || !route_icon(ink, w, h, cx, head * 0.5f, es, icon))
            route_arrow(ink, w, h, cx, head * 0.5f, es * 0.85f, route_turn(d.thenType, d.thenAngle));
        if (route_roundabout(d.thenType) && d.thenExit > 0) {
            char exitNo[12];
            snprintf(exitNo, sizeof exitNo, "%d", d.thenExit);
            float npx = head * 0.56f;
            route_text(ink, w, h, exitNo, cx - es / 2.0f - route_text_width(exitNo, npx, true) - pad * 0.2f,
                       head * 0.5f + npx * 0.355f, npx, true);
        }
    }
    /* The two lines, placed as in a body below a header, moved to the middle
     * of the tile when there is none. */
    char line2[2 * ROUTE_TEXT + 8];
    snprintf(line2, sizeof line2, "%s%s%s", l2, l2[0] && l3[0] ? " \xc2\xb7 " : "", l3);
    const float body = h - head, top = withThen ? (float)split : (h - body) / 2.0f;
    const float maxW = w - 2.0f * pad * 0.6f;
    struct { const char* t; float px, base; } lines[2] = {
        { l1, body * 0.50f, top + body * 0.53f },
        { line2, body * 0.34f, top + body * 0.90f },
    };
    if (!withThen) {
        /* No header: the lines a little bigger, over the whole height. */
        lines[0].px = h * 0.40f; lines[0].base = h * 0.50f;
        lines[1].px = h * 0.27f; lines[1].base = h * 0.84f;
    }
    if (!l1[0]) { lines[1].px = withThen ? body * 0.42f : h * 0.34f; lines[1].base = withThen ? top + body * 0.70f : h * 0.62f; }
    if (!line2[0]) { lines[0].base = withThen ? top + body * 0.70f : h * 0.64f; }
    for (int i = 0; i < 2; ++i) {
        if (!lines[i].t[0]) continue;
        float lp = lines[i].px, lw = route_rich(NULL, NULL, w, h, lines[i].t, 0.0f, 0.0f, lp);
        if (lw > maxW) { lp *= maxW / lw; lw = maxW; }
        route_rich(ink, dim, w, h, lines[i].t, (w - lw) / 2.0f, lines[i].base, lp);
    }
    /* Night: Google's near-black strip, white numbers, grey units. Day: white
     * strip, near-black numbers, darker grey units. The header is white on
     * teal in both. */
    const bool day = g_routeDay;
    float tr, tg, tb;
    const float sr = day ? 1.0f : 0x20 / 255.0f, sg = day ? 1.0f : 0x21 / 255.0f, sb = day ? 1.0f : 0x24 / 255.0f;
    const float nr = day ? 0x20 / 255.0f : 1.0f, ng = day ? 0x21 / 255.0f : 1.0f, nb = day ? 0x24 / 255.0f : 1.0f;
    const float gr = (day ? 0x5F : 0x9A) / 255.0f, gg = (day ? 0x63 : 0xA0) / 255.0f, gb = (day ? 0x68 : 0xA6) / 255.0f;
    badge_rgb(teal, &tr, &tg, &tb);
    for (int yy = 0; yy < h; ++yy) {
        for (int x = 0; x < w; ++x) {
            float a = route_shape(x + 0.5f, yy + 0.5f, w, h, r);
            float br = yy < split ? tr : sr, bg = yy < split ? tg : sg, bb = yy < split ? tb : sb;
            float q = dim[(size_t)yy * w + x], k = ink[(size_t)yy * w + x];
            br += (gr - br) * q; bg += (gg - bg) * q; bb += (gb - bb) * q;
            /* the ink: white in the header, the strip's number colour below */
            float ir = yy < split ? 1.0f : nr, ig = yy < split ? 1.0f : ng, ib = yy < split ? 1.0f : nb;
            unsigned char* p = px + ((size_t)yy * w + x) * 4;
            p[0] = (unsigned char)(badge_clamp01(br + (ir - br) * k) * 255.0f + 0.5f);
            p[1] = (unsigned char)(badge_clamp01(bg + (ig - bg) * k) * 255.0f + 0.5f);
            p[2] = (unsigned char)(badge_clamp01(bb + (ib - bb) * k) * 255.0f + 0.5f);
            p[3] = (unsigned char)(a * 255.0f + 0.5f);
        }
    }
    /* The shadow: the picture with ROUTE_SHADOW px all round, a soft dark
     * shadow under the box (a little lower than it), the box over it. */
    const int m = ROUTE_SHADOW, W = w + 2 * m, H = h + 2 * m;
    unsigned char* sh = (unsigned char*)calloc((size_t)W * H * 4, 1);
    if (!sh) { free(px); free(ink); free(dim); return false; }
    for (int yy = 0; yy < H; ++yy) {
        for (int xx = 0; xx < W; ++xx) {
            float dist = route_box_distance(xx - m + 0.5f, yy - m + 0.5f - ROUTE_SHADOW_DROP, w, h, r);
            float t = 1.0f - badge_clamp01(dist / (float)m);
            float sa = ROUTE_SHADOW_ALPHA * t * t;
            unsigned char* q = sh + ((size_t)yy * W + xx) * 4;
            int ix = xx - m, iy = yy - m;
            const unsigned char* p = (ix >= 0 && iy >= 0 && ix < w && iy < h) ? px + ((size_t)iy * w + ix) * 4 : NULL;
            float a = p ? p[3] / 255.0f : 0.0f;
            /* the box over its shadow (black), as non-premultiplied colour */
            float oa = a + sa * (1.0f - a);
            for (int c = 0; c < 3; ++c)
                q[c] = oa > 0.0f ? (unsigned char)((p ? p[c] : 0) * a / oa + 0.5f) : 0;
            q[3] = (unsigned char)(oa * 255.0f + 0.5f);
        }
    }
    if (g_routeTex) glDeleteTextures(1, &g_routeTex);
    g_routeTex = splash_texture(W, H, sh);
    free(sh);
    free(px);
    free(ink);
    free(dim);
    return g_routeTex != 0;
}

/* ---- inputs ------------------------------------------------------------- */

static void route_read_place() {
    FILE* f = fopen(ROUTE_PLACE, "r");
    if (!f) {
        if (g_routeLive) LOG("route tile: placed by the settings again (%s gone)", ROUTE_PLACE);
        g_routeLive = false;
        return;
    }
    int g[4], size = 0;
    int got = fscanf(f, "%d %d %d %d %d", &g[0], &g[1], &g[2], &g[3], &size);
    fclose(f);
    if (got != 5) return;
    if (size != 0 && (size < ROUTE_MIN || size > ROUTE_MAX)) return;
    for (int i = 0; i < 4; ++i)
        if (g[i] < -1 || g[i] > 1920) return;
    if (!g_routeLive) LOG("route tile: placed from the green menu (%s)", ROUTE_PLACE);
    g_routeLive = true;
    memcpy(g_routeLiveGap, g, sizeof(g));
    g_routeLiveSize = size;
}

/* One read of the route file; false when it is torn (end= does not match seq=). */
static bool route_parse(RouteData* d) {
    FILE* f = fopen(ROUTE_STATE, "r");
    if (!f) return false;
    char line[256];
    long seq = -1, end = -2;
    RouteData r = { false, -1, -1, -1, 0, 0, 0, 0, "", "" };
    while (fgets(line, sizeof line, f)) {
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char* v = eq + 1;
        size_t n = strlen(v);
        while (n > 0 && (v[n - 1] == '\n' || v[n - 1] == '\r')) v[--n] = '\0';
        if (strcmp(line, "seq") == 0) seq = atol(v);
        else if (strcmp(line, "end") == 0) end = atol(v);
        else if (strcmp(line, "active") == 0) r.active = atoi(v) == 1;
        else if (strcmp(line, "left_s") == 0) r.leftS = atol(v);
        else if (strcmp(line, "dest_m") == 0) r.destM = atol(v);
        else if (strcmp(line, "dest_units") == 0) r.destUnits = atoi(v);
        else if (strcmp(line, "dest_text") == 0) snprintf(r.destText, sizeof r.destText, "%s", v);
        else if (strcmp(line, "eta") == 0) snprintf(r.eta, sizeof r.eta, "%s", v);
        else if (strcmp(line, "steps") == 0) r.steps = atoi(v);
        else if (strcmp(line, "then_type") == 0) r.thenType = atoi(v);
        else if (strcmp(line, "then_exit") == 0) r.thenExit = atoi(v);
        else if (strcmp(line, "then_angle") == 0) r.thenAngle = atoi(v);
    }
    fclose(f);
    if (seq < 0 || seq != end) return false;
    *d = r;
    return true;
}

static void route_read(uint64_t nowUs) {
    if (g_routeReadUs != 0 && nowUs - g_routeReadUs < ROUTE_READ_US) return;
    g_routeReadUs = nowUs;
    route_read_place();
    {
        char v[16] = "";
        FILE* vf = g_routeView[0] ? fopen(ROUTE_VIEW_NOW, "r") : NULL;
        if (vf) {
            if (fscanf(vf, "%15s", v) != 1) v[0] = '\0';
            fclose(vf);
        }
        if (strcmp(v, g_routeViewNow) != 0 && g_routeView[0])
            LOG("route tile: cockpit view %s (the tile shows in %s only)", v[0] ? v : "unknown", g_routeView);
        snprintf(g_routeViewNow, sizeof g_routeViewNow, "%s", v);
    }
    bool hadSample = g_routeSample;
    g_routeSample = access(ROUTE_MOVE, F_OK) == 0;   /* the green menu is placing it */
    if (g_routeSample != hadSample)
        LOG("route tile: %s", g_routeSample ? "placing from the green menu: sample text when no route"
                                            : "placing ended");
    bool had = g_routeHave;
    g_routeHave = false;
    struct stat st;
    if (stat(ROUTE_STATE, &st) != 0) {
        if (had) LOG("route tile: hidden, %s gone (no route, or a new session)", ROUTE_STATE);
        return;
    }
    long age = (long)(time(NULL) - st.st_mtime);
    if (age > ROUTE_STALE_S) {
        if (had) LOG("route tile: hidden, no route data for %ld s", age);
        return;
    }
    RouteData d;
    if (!route_parse(&d) && !route_parse(&d)) {   /* caught half written: once more */
        g_routeHave = had;                         /* keep what was shown */
        return;
    }
    if (!d.active) {
        if (had) LOG("route tile: hidden, the route ended");
        g_route = d;
        return;
    }
    if (!had || d.thenType != g_route.thenType || strcmp(d.eta, g_route.eta) != 0)
        LOG("route tile: route data: %ld s left, %s unit %d (%ld m), arrival \"%s\", %d steps, then type %d exit %d angle %d",
            d.leftS, d.destText, d.destUnits, d.destM, d.eta, d.steps, d.thenType, d.thenExit, d.thenAngle);
    g_route = d;
    g_routeHave = true;
}

/* The card's colour at (x, y) in window pixels; false if it does not look
 * like Google's teal card (day or night). */
static bool route_sample(int winW, int winH, int x, int y, unsigned* rgb) {
    if (x < 0 || y < 0 || x >= winW || y >= winH) return false;
    unsigned char p[4] = { 0, 0, 0, 0 };
    glReadPixels(x, winH - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
    *rgb = ((unsigned)p[0] << 16) | ((unsigned)p[1] << 8) | p[2];
    int r = p[0], g = p[1], b = p[2];
    /* teal: green and blue well over red, not too dark */
    return g - r >= 40 && b - r >= 25 && g + b >= 120;
}

/* The map's brightness (0-255) just under Google's card: the middle of five
 * points across x0 to x1 (the window, or under the tile where the map is
 * only a strip) ROUTE_MAP_BELOW lines under the tile, so a label or a road
 * under one of them does not decide it. -1 off the window. */
#define ROUTE_MAP_BELOW 24
static int route_map_luma(int winW, int winH, int y, int x0, int x1) {
    if (y < 0 || y >= winH) return -1;
    if (x0 < 0) x0 = 0;
    if (x1 > winW) x1 = winW;
    int v[5];
    for (int i = 0; i < 5; ++i) {
        unsigned char p[4] = { 0, 0, 0, 0 };
        glReadPixels(x0 + (x1 - x0) * (i + 1) / 6, winH - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        v[i] = (p[0] * 299 + p[1] * 587 + p[2] * 114) / 1000;
    }
    for (int i = 1; i < 5; ++i)
        for (int j = i; j > 0 && v[j - 1] > v[j]; --j) { int t = v[j]; v[j] = v[j - 1]; v[j - 1] = t; }
    return v[2];
}

/* ---- settings ----------------------------------------------------------- */

/* One CLUSTERMAP_ROUTE_TILE* line; false for any other. */
static bool route_conf_key(const char* key, const char* val) {
    int v = atoi(val);
    if (strncmp(key, "CLUSTERMAP_ROUTE_TILE", 21) != 0) return false;
    if (strcmp(key, "CLUSTERMAP_ROUTE_TILE") == 0) g_routeOn = v == 1;
    else if (strcmp(key, "CLUSTERMAP_ROUTE_TILE_SIZE") == 0) { if (v == 0 || (v >= ROUTE_MIN && v <= ROUTE_MAX)) g_routeSize = v; }
    else if (strcmp(key, "CLUSTERMAP_ROUTE_TILE_LEFT") == 0) { if (v >= -1 && v <= 1920) g_routeLeft = v; }
    else if (strcmp(key, "CLUSTERMAP_ROUTE_TILE_RIGHT") == 0) { if (v >= -1 && v <= 1920) g_routeRight = v; }
    else if (strcmp(key, "CLUSTERMAP_ROUTE_TILE_TOP") == 0) { if (v >= -1 && v <= 1080) g_routeTop = v; }
    else if (strcmp(key, "CLUSTERMAP_ROUTE_TILE_BOTTOM") == 0) { if (v >= -1 && v <= 1080) g_routeBottom = v; }
    else if (strcmp(key, "CLUSTERMAP_ROUTE_TILE_VIEW") == 0) {
        if (strcmp(val, "classic") == 0 || strcmp(val, "large") == 0 || strcmp(val, "sport") == 0)
            snprintf(g_routeView, sizeof g_routeView, "%s", val);
        else
            g_routeView[0] = '\0';
    }
    else return false;
    return true;
}

/* As badge_conf_reload: the green menu's switches while a phone is connected. */
static uint64_t g_routeConfAtUs = 0, g_routeConfSig = 0;
static void route_conf_reload(uint64_t nowUs) {
    if (g_routeConfAtUs && nowUs - g_routeConfAtUs < BADGE_CONF_US) return;
    g_routeConfAtUs = nowUs;
    uint64_t sig = badge_conf_sig();
    if (g_routeConfSig == 0 || sig == g_routeConfSig) {
        g_routeConfSig = sig;
        return;
    }
    g_routeConfSig = sig;
    bool was = g_routeOn;
    g_routeOn = false; g_routeSize = 0;
    g_routeLeft = g_routeRight = g_routeTop = g_routeBottom = -1;
    g_routeView[0] = '\0';
    for (int i = 0; kBadgeConfFiles[i]; ++i) {
        FILE* f = fopen(kBadgeConfFiles[i], "r");
        if (!f) continue;
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            char* p = line;
            while (*p == ' ' || *p == '\t') p++;
            if (*p == '#') continue;
            char* eq = strchr(p, '=');
            if (!eq) continue;
            *eq = '\0';
            char* val = eq + 1;
            while (*val == ' ' || *val == '\t') val++;
            char* end = val + strlen(val) - 1;
            while (end >= val && (*end == '\r' || *end == '\n' || *end == ' ' || *end == '\t')) *end-- = '\0';
            route_conf_key(p, val);
        }
        fclose(f);
    }
    g_routeShownKey[0] = '\0';
    g_routeWhere[0] = -1;
    if (was != g_routeOn || g_routeOn)
        LOG("route tile: settings read again: %s", g_routeOn ? "on" : "off");
}

/* ---- the render loop ---------------------------------------------------- */

/* After the video and the splash, before the swap. */
static void route_draw(int winW, int winH, uint64_t nowUs) {
    static int s_why = -1;                       /* why there is no tile, for the log */
    if (!g_routeOn || g_routeFailed || splash_active()) return;
    route_read(nowUs);

    /* Where: the knob's place, the settings, the window's built-in place. */
    int size = winH / 4, left = -1, right = -1, top = -1, below = 0;
    for (size_t i = 0; i < sizeof(kRoutePlaces) / sizeof(kRoutePlaces[0]); ++i) {
        if (kRoutePlaces[i].winW == winW && kRoutePlaces[i].winH == winH) {
            size = kRoutePlaces[i].size;
            left = kRoutePlaces[i].left;
            top = kRoutePlaces[i].top;
            below = kRoutePlaces[i].below;
        }
    }
    int setSize = g_routeLive ? g_routeLiveSize : g_routeSize;
    if (setSize > 0) size = setSize;
    if (size > ROUTE_MAX) size = ROUTE_MAX;
    if (size > winH / 3) size = winH / 3;
    if (size < ROUTE_MIN) size = ROUTE_MIN;
    int width = ROUTE_WIDTH(size);
    if (width > winW || size > winH) return;
    int gL = g_routeLeft, gR = g_routeRight, gT = g_routeTop, gB = g_routeBottom;
    if (g_routeLive) { gL = g_routeLiveGap[0]; gR = g_routeLiveGap[1]; gT = g_routeLiveGap[2]; gB = g_routeLiveGap[3]; }
    if (gL >= 0) left = gL;
    else if (gR >= 0) { left = -1; right = gR; }
    if (left < 0 && right < 0) right = 8;
    int x = left >= 0 ? left : winW - right - width;
    int y = gT >= 0 ? gT : gB >= 0 ? winH - gB - size : top >= 0 ? top : 8;
    if (x > winW - width) x = winW - width;
    if (x < 0) x = 0;
    if (y > winH - size) y = winH - size;
    if (y < 0) y = 0;
    /* Written even while hidden, so the green menu can place the tile at a standstill. */
    if (g_routeWhere[0] != winW || g_routeWhere[1] != winH || g_routeWhere[2] != x ||
        g_routeWhere[3] != y || g_routeWhere[4] != size) {
        g_routeWhere[0] = winW; g_routeWhere[1] = winH; g_routeWhere[2] = x;
        g_routeWhere[3] = y; g_routeWhere[4] = size;
        LOG("route tile: %dx%d px, %d from the left, %d from the right, %d from the top and %d from the "
            "bottom of a %dx%d window", width, size, x, winW - x - width, y, winH - y - size, winW, winH);
        FILE* f = fopen(ROUTE_WHERE, "w");   /* written in place: /tmp cannot rename on the units */
        if (f) {
            fprintf(f, "%d %d %d %d %d %d 0\n", winW, winH, x, y, width, size);
            fclose(f);
        }
    }
    if (g_routeView[0] && strcmp(g_routeViewNow, g_routeView) != 0) {
        if (s_why != 5) LOG("route tile: hidden, the cockpit shows the %s view, the tile is for %s (CLUSTERMAP_ROUTE_TILE_VIEW)",
                            g_routeViewNow[0] ? g_routeViewNow : "unknown", g_routeView);
        s_why = 5;
        return;
    }
    bool sample = !g_routeHave && g_routeSample;
    if (!g_routeHave && !sample) {
        if (s_why != 2) LOG("route tile: hidden, no route data (%s missing, old or no route; the hook writes it with GAL_NAV_ROUTE_STATE=1)", ROUTE_STATE);
        s_why = 2;
        return;
    }

    /* The card's teal: just left of the tile a quarter down, or for a tile
     * under the card just above it near its right end. The map's brightness
     * under the tile: across the window, or for a tile under the card (a
     * narrow map beside the dials) across the tile only. */
    int sx = below ? x + width - 8 : x - 6, sy = below ? y - size / 4 : y + size / 4;
    int lx0 = below ? x : 0, lx1 = below ? x + width : winW;
    if (g_routeSampledUs == 0 || nowUs - g_routeSampledUs >= ROUTE_SAMPLE_US) {
        g_routeSampledUs = nowUs;
        unsigned rgb = 0;
        bool ok = route_sample(winW, winH, sx, sy, &rgb);
        if (ok != g_routeTealOk)
            LOG("route tile: %s at %d,%d (#%06X)", ok ? "Google's card found" : "no card under the sample point",
                sx, sy, rgb);
        /* The colour under the point as it changes, for Google's day and
         * night looks (the day card's colour is not known yet): at most
         * every 10 s, ROUTE_COLOUR_LOGS lines in all. */
        static unsigned s_logRgb = 0xFFFFFFFFu;
        static uint64_t s_logUs = 0;
        static int s_logs = 0;
        if (s_logs < ROUTE_COLOUR_LOGS && rgb != s_logRgb && (s_logUs == 0 || nowUs - s_logUs >= 10000000ULL)) {
            LOG("route tile: colour at %d,%d #%06X (%s), map brightness %d", sx, sy, rgb,
                ok ? "card" : "not the card", route_map_luma(winW, winH, y + size + ROUTE_MAP_BELOW, lx0, lx1));
            s_logRgb = rgb;
            s_logUs = nowUs;
            ++s_logs;
        }
        int luma = route_map_luma(winW, winH, y + size + ROUTE_MAP_BELOW, lx0, lx1);
        bool day = luma < 0 ? g_routeDay : g_routeDay ? luma > ROUTE_NIGHT_LUMA : luma > ROUTE_DAY_LUMA;
        if (day != g_routeDay)
            LOG("route tile: %s look (map brightness %d under the card)", day ? "day" : "night", luma);
        g_routeDay = day;
        g_routeTealOk = ok;
        if (ok) {
            /* steady: a small change (video noise) does not redraw it */
            int dr = (int)((rgb >> 16) & 255) - (int)((g_routeTeal >> 16) & 255);
            int dg = (int)((rgb >> 8) & 255) - (int)((g_routeTeal >> 8) & 255);
            int db = (int)(rgb & 255) - (int)(g_routeTeal & 255);
            if (g_routeTeal == 0 || dr * dr + dg * dg + db * db > 48)
                g_routeTeal = rgb;
        }
    }
    if (!sample && !g_routeTealOk) {
        if (s_why != 3) LOG("route tile: hidden, Google's card is not where the tile joins it");
        s_why = 3;
        return;
    }
    unsigned teal = g_routeTealOk && g_routeTeal ? g_routeTeal : ROUTE_DEFAULT_TEAL;

    RouteData d = g_route;
    if (sample) {
        d.leftS = 27 * 60; d.destM = 21000; d.thenType = 5; d.thenExit = 0; d.thenAngle = 0;
        snprintf(d.destText, sizeof d.destText, "21 km");
        snprintf(d.eta, sizeof d.eta, "18:26");
    }
    char l1[32], l2[ROUTE_TEXT], l3[ROUTE_TEXT];
    route_minutes(d.leftS, l1, sizeof l1);
    route_distance(d, l2, sizeof l2);
    snprintf(l3, sizeof l3, "%s", d.eta);
    if (!sample) route_zone(d, l3, sizeof l3);
    bool withThen = d.thenType > 0;
    if (!withThen && !l1[0] && !l2[0] && !l3[0]) { s_why = 4; return; }
    if (s_why != 0) LOG("route tile: shown%s", sample ? " (sample text, placing)" : "");
    s_why = 0;

    char key[256];
    snprintf(key, sizeof key, "%dx%d|%06X|%d%d|%d/%d/%d|%s|%s|%s", width, size, teal, withThen, g_routeDay,
             d.thenType, d.thenExit, d.thenAngle, l1, l2, l3);
    if (!g_routeTex || strcmp(key, g_routeShownKey) != 0) {
        if (!overlay_program() || !route_render(width, size, d, teal, withThen, l1, l2, l3)) {
            LOGE("route tile: could not be drawn; off");
            g_routeFailed = true;
            return;
        }
        snprintf(g_routeShownKey, sizeof g_routeShownKey, "%s", key);
    }
    float x0 = (float)x, y0 = (float)y;
    glUseProgram(g_splashProg);
    glActiveTexture(GL_TEXTURE3);
    glUniform1i(g_splashTexLoc, 3);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnableVertexAttribArray(g_splashPos);
    glEnableVertexAttribArray(g_splashUv);
    splash_quad(x0 - ROUTE_SHADOW, y0 - ROUTE_SHADOW, x0 + width + ROUTE_SHADOW, y0 + size + ROUTE_SHADOW,
                winW, winH, g_routeTex, 1, 1, 1, 1);
    glDisableVertexAttribArray(g_splashPos);
    glDisableVertexAttribArray(g_splashUv);
    glDisable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0);
}
