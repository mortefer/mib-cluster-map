/*
 * nav_route.c -- Android Auto route data for the route tile.
 *
 * Without full frame Google draws its turn card alone; the "Then" row and the
 * time, distance and arrival strip it draws under the card with full frame
 * are left out. The player's route tile (player/route_tile.h,
 * CLUSTERMAP_ROUTE_TILE) draws them itself, from this file.
 *
 * Input: the NavigationStatus messages as the phone sent them, before
 * nav_translate.c turns them into the 1.2 ones (that leaves out everything
 * here but the next turn's distance). The phone sends these from protocol
 * 1.6; the tile has the unit claim 1.7 (docs/research/route_tile.md). The
 * schema is the published 1.7 one, as kkrvch's mib-std2-kombibridge
 * (shim/src/navproto.h) recovered it from Google's DHU and checked it
 * against open-android-auto:
 *
 *   0x8003 status       { state=1 (0 unavailable, 1 active, 2 inactive, 3 rerouting) }
 *   0x8006 state        { repeated step=1 { maneuver=1 { type=1 exit=2 angle=3 }
 *                                           instruction=2 { text=1 } lanes=3
 *                                           road_info=4 { repeated road_names=1 } }
 *                         repeated destination=2 { address=1 } }
 *   0x8007 position     { step=1 { distance=1 time_to_step_seconds=2 }
 *                         destination=2 { distance=1 eta=2 (string)
 *                                         time_to_arrival_seconds=3 }
 *                         current_road=3 { text=1 } }
 *   distance            { meters=1 display=2 (string) units=3 }
 *
 * Only the first destination is used (the nearest). No traffic state is in
 * that schema: every field number seen is collected (nav_route_fields) so
 * the hook's log can show one the schema does not name.
 *
 * Output: key=value lines, the last one end=<seq>, so the player can drop a
 * read that caught a rewrite half done (written in place: /tmp is
 * /dev/shmem on the units, which has no rename). -1 or an empty value: not
 * sent.
 *
 * Plain C, so a host test can run it.
 */
#include <stdio.h>
#include <string.h>
#include "nav_route.h"

/* ---- a bounded protobuf reader (as in nav_translate.c) ------------------ */
typedef struct { const unsigned char *p, *e; } pb;

static unsigned pb_var(pb *s)
{
    unsigned v = 0u;
    int sh = 0;
    while (s->p < s->e) {
        unsigned char b = *s->p++;
        if (sh <= 28) v |= (unsigned)(b & 0x7fu) << sh;
        if (!(b & 0x80u)) break;
        sh += 7;
    }
    return v;   /* a 10-byte negative saturates; callers range-check */
}

static int pb_tag(pb *s, unsigned *f, unsigned *w)
{
    unsigned t;
    if (s->p >= s->e) return 0;
    t = pb_var(s);
    if (t == 0u) return 0;
    *f = t >> 3;
    *w = t & 7u;
    return 1;
}

static int pb_sub(pb *s, pb *o)
{
    unsigned n = pb_var(s);
    if (n > (unsigned)(s->e - s->p)) return 0;
    o->p = s->p;
    o->e = s->p + n;
    s->p += n;
    return 1;
}

static void pb_skip(pb *s, unsigned w)
{
    unsigned left = (unsigned)(s->e - s->p), n;
    if (w == 0u) { (void)pb_var(s); return; }
    if (w == 2u) { n = pb_var(s); left = (unsigned)(s->e - s->p); s->p += n < left ? n : left; return; }
    if (w == 5u) { s->p += left >= 4u ? 4u : left; return; }
    if (w == 1u) { s->p += left >= 8u ? 8u : left; return; }
    s->p = s->e;  /* unknown wire type: stop rather than run off the end */
}

/*
 * A string field as one value of a key=value line, cut to fit between whole
 * UTF-8 characters (as in nav_rgd.c): '=' and control characters become
 * spaces; a byte that doesn't start a whole, valid character is dropped.
 */
static void pb_str(pb *s, char *dst, unsigned cap)
{
    unsigned n = pb_var(s), i = 0u, j = 0u;
    const unsigned char *p = s->p;
    if (n > (unsigned)(s->e - s->p)) n = (unsigned)(s->e - s->p);
    s->p += n;
    while (i < n && j + 1u < cap) {
        unsigned c = p[i], need, k;
        if (c < 0x80u) {
            dst[j++] = (char)((c < 0x20u || c == 0x7fu || c == '=') ? ' ' : c);
            ++i;
            continue;
        }
        need = c > 0xf4u ? 1u : c >= 0xf0u ? 4u : c >= 0xe0u ? 3u : c >= 0xc2u ? 2u : 1u;
        for (k = 1u; k < need && i + k < n; ++k)
            if ((p[i + k] & 0xc0u) != 0x80u) break;
        if (need == 1u || k < need) { ++i; continue; }
        if ((c == 0xe0u && p[i + 1u] < 0xa0u) || (c == 0xedu && p[i + 1u] > 0x9fu) ||
            (c == 0xf0u && p[i + 1u] < 0x90u) || (c == 0xf4u && p[i + 1u] > 0x8fu)) { ++i; continue; }
        if (j + need >= cap) break;
        memcpy(dst + j, p + i, need);
        j += need;
        i += need;
    }
    dst[j] = '\0';
}

static void seen(unsigned *mask, unsigned f)
{
    if (mask != NULL) *mask |= f <= 31u ? (1u << f) : 1u;
}

static unsigned g_dummy;
#define MASK(f, member) ((f) != NULL ? &(f)->member : &g_dummy)

#define MAX_DIST_M 20000000u
#define MAX_TIME_S 1000000u

/* ---- 0x8007 ------------------------------------------------------------- */

/* distance { meters=1 display=2 units=3 }; 1 if a usable distance came. */
static int parse_distance(pb s, unsigned *m, char *text, unsigned cap, unsigned *units, unsigned *mask)
{
    unsigned f, w, v;
    int got = 0;
    memset(text, 0, cap);   /* whole: nav_route_feed compares whole states */
    while (pb_tag(&s, &f, &w)) {
        seen(mask, f);
        if (f == 1u && w == 0u) {
            v = pb_var(&s);
            if (v <= MAX_DIST_M) { *m = v; got = 1; }   /* -1 "unknown" saturates above */
        } else if (f == 2u && w == 2u) {
            pb_str(&s, text, cap);
        } else if (f == 3u && w == 0u) {
            v = pb_var(&s);
            if (units != NULL) *units = v <= 255u ? v : 0u;
        } else {
            pb_skip(&s, w);
        }
    }
    return got;
}

static void feed_position(nav_route *r, nav_route_fields *fl, pb s)
{
    unsigned f, w, df, dw, v;
    int have_dest = 0;
    /* What this message does not carry is no longer known. */
    r->step_present = 0; r->step_m = 0u; r->step_s = 0u; memset(r->step_text, 0, sizeof r->step_text);
    r->dest_present = 0; r->dest_m = 0u; r->dest_units = 0u; memset(r->dest_text, 0, sizeof r->dest_text);
    r->left_present = 0; r->left_s = 0u; memset(r->eta, 0, sizeof r->eta);
    memset(r->road, 0, sizeof r->road);
    while (pb_tag(&s, &f, &w)) {
        pb d;
        seen(MASK(fl, pos), f);
        if (w != 2u) { pb_skip(&s, w); continue; }
        if (!pb_sub(&s, &d)) break;
        if (f == 1u) {
            while (pb_tag(&d, &df, &dw)) {
                pb n;
                seen(MASK(fl, pos_step), df);
                if (df == 1u && dw == 2u) {
                    if (!pb_sub(&d, &n)) break;
                    r->step_present = parse_distance(n, &r->step_m, r->step_text,
                                                     sizeof r->step_text, NULL, NULL);
                } else if (df == 2u && dw == 0u) {
                    v = pb_var(&d);
                    if (v <= MAX_TIME_S) r->step_s = v;
                } else {
                    pb_skip(&d, dw);
                }
            }
        } else if (f == 2u && !have_dest) {
            have_dest = 1;    /* the nearest destination only */
            while (pb_tag(&d, &df, &dw)) {
                pb n;
                seen(MASK(fl, pos_dest), df);
                if (df == 1u && dw == 2u) {
                    if (!pb_sub(&d, &n)) break;
                    r->dest_present = parse_distance(n, &r->dest_m, r->dest_text, sizeof r->dest_text,
                                                     &r->dest_units, MASK(fl, pos_dest_dist));
                } else if (df == 2u && dw == 2u) {
                    pb_str(&d, r->eta, sizeof r->eta);
                } else if (df == 3u && dw == 0u) {
                    v = pb_var(&d);
                    if (v <= MAX_TIME_S) { r->left_s = v; r->left_present = 1; }
                } else {
                    pb_skip(&d, dw);
                }
            }
        } else if (f == 3u) {
            while (pb_tag(&d, &df, &dw)) {
                if (df == 1u && dw == 2u) pb_str(&d, r->road, sizeof r->road);
                else pb_skip(&d, dw);
            }
        }
    }
}

/* ---- 0x8006 ------------------------------------------------------------- */

/* step { maneuver=1 instruction=2 lanes=3 road_info=4 }: the turn after the next. */
static void parse_then(nav_route *r, nav_route_fields *fl, pb s)
{
    char cue[NAV_ROUTE_TEXT_MAX];
    unsigned f, w, df, dw, v;
    memset(cue, 0, sizeof cue);
    r->then_present = 1;
    while (pb_tag(&s, &f, &w)) {
        pb d;
        seen(MASK(fl, state_step), f);
        if (w != 2u) { pb_skip(&s, w); continue; }
        if (!pb_sub(&s, &d)) break;
        if (f == 1u) {
            while (pb_tag(&d, &df, &dw)) {
                if (dw != 0u) { pb_skip(&d, dw); continue; }
                v = pb_var(&d);
                if (df == 1u) r->then_type = v <= 255u ? v : 0u;
                else if (df == 2u) r->then_exit = v <= 99u ? v : 0u;
                else if (df == 3u) r->then_angle = v <= 360u ? v : 0u;
            }
        } else if (f == 2u) {
            while (pb_tag(&d, &df, &dw)) {
                if (df == 1u && dw == 2u) pb_str(&d, cue, sizeof cue);
                else pb_skip(&d, dw);
            }
        } else if (f == 4u) {
            while (pb_tag(&d, &df, &dw)) {
                if (df == 1u && dw == 2u && r->then_road[0] == '\0')
                    pb_str(&d, r->then_road, sizeof r->then_road);
                else pb_skip(&d, dw);
            }
        }
    }
    if (r->then_road[0] == '\0' && cue[0] != '\0')
        memcpy(r->then_road, cue, sizeof r->then_road);
}

static void feed_state(nav_route *r, nav_route_fields *fl, pb s)
{
    unsigned f, w, df, dw;
    int have_name = 0;
    r->steps = 0u;
    r->then_present = 0;
    r->then_type = r->then_exit = r->then_angle = 0u;
    memset(r->then_road, 0, sizeof r->then_road);
    memset(r->dest_name, 0, sizeof r->dest_name);
    while (pb_tag(&s, &f, &w)) {
        pb d;
        seen(MASK(fl, state), f);
        if (w != 2u) { pb_skip(&s, w); continue; }
        if (!pb_sub(&s, &d)) break;
        if (f == 1u) {
            if (++r->steps == 2u) parse_then(r, fl, d);
            else if (fl != NULL) {
                /* the other steps: field numbers only */
                while (pb_tag(&d, &df, &dw)) { seen(&fl->state_step, df); pb_skip(&d, dw); }
            }
        } else if (f == 2u) {
            while (pb_tag(&d, &df, &dw)) {
                seen(MASK(fl, state_dest), df);
                if (df == 1u && dw == 2u && !have_name) {
                    pb_str(&d, r->dest_name, sizeof r->dest_name);
                    have_name = 1;
                } else {
                    pb_skip(&d, dw);
                }
            }
        }
    }
}

/* ---- the interface ------------------------------------------------------ */

void nav_route_reset(nav_route *s)
{
    memset(s, 0, sizeof *s);
    s->status = -1;   /* none yet: the data messages alone say a route is on */
}

int nav_route_feed(nav_route *s, nav_route_fields *fl, const unsigned char *m, unsigned n)
{
    nav_route before;
    unsigned id, f, w, v;
    pb body;
    if (m == NULL || n < 2u) return -1;
    id = ((unsigned)m[0] << 8) | m[1];
    if (id != 0x8003u && id != 0x8006u && id != 0x8007u) return -1;
    body.p = m + 2;
    body.e = m + n;
    before = *s;
    if (id == 0x8003u) {
        while (pb_tag(&body, &f, &w)) {
            seen(MASK(fl, status), f);
            if (f == 1u && w == 0u) {
                v = pb_var(&body);
                s->status = v <= 3u ? (int)v : 0;
            } else {
                pb_skip(&body, w);
            }
        }
        s->active = s->status == 1 || s->status == 3;
        s->rerouting = s->status == 3;
        if (!s->active) {
            int status = s->status;
            nav_route_reset(s);    /* the route is over: nothing of it stays */
            s->status = status;
        }
    } else {
        if (s->status < 0) s->active = 1;
        if (s->active) {
            if (id == 0x8006u) feed_state(s, fl, body);
            else feed_position(s, fl, body);
        }
    }
    s->seq = before.seq;
    if (memcmp(&before, s, sizeof before) == 0) return 0;
    ++s->seq;
    return 1;
}

unsigned nav_route_format(const nav_route *s, char *buf, unsigned cap)
{
    int n;
    unsigned len = 0u;
#define PUT(...) do { \
        n = snprintf(buf + len, len < cap ? cap - len : 0u, __VA_ARGS__); \
        if (n > 0) len += (unsigned)n; \
    } while (0)
    if (cap == 0u) buf = NULL;
    PUT("seq=%u\nwriter=android_auto\nactive=%d\nstatus=%d\nrerouting=%d\n",
        s->seq, s->active, s->status, s->rerouting);
    if (s->active) {
        PUT("left_s=%ld\n", s->left_present ? (long)s->left_s : -1L);
        PUT("dest_m=%ld\ndest_units=%u\ndest_text=%s\n",
            s->dest_present ? (long)s->dest_m : -1L, s->dest_units, s->dest_text);
        PUT("eta=%s\n", s->eta);
        PUT("step_m=%ld\nstep_s=%u\nstep_text=%s\n",
            s->step_present ? (long)s->step_m : -1L, s->step_s, s->step_text);
        PUT("steps=%u\n", s->steps);
        PUT("then_type=%d\nthen_exit=%u\nthen_angle=%u\nthen_road=%s\n",
            s->then_present ? (int)s->then_type : -1, s->then_exit, s->then_angle, s->then_road);
        PUT("road=%s\ndest_name=%s\n", s->road, s->dest_name);
    }
    PUT("end=%u\n", s->seq);   /* last: the reader's check that it read the whole file */
#undef PUT
    if (cap > 0u && len >= cap) buf[cap - 1u] = '\0';
    return len;
}
