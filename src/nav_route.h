#ifndef NAV_ROUTE_H
#define NAV_ROUTE_H

/*
 * Android Auto 1.6+ route data for the route tile (player/route_tile.h) as
 * /tmp/clustermap-route.state. See nav_route.c.
 */

/* Internal to the hook: never exported, so nothing in gal can bind to it. */
#define NAV_ROUTE_HIDDEN __attribute__((visibility("hidden")))

#define NAV_ROUTE_PATH "/tmp/clustermap-route.state"
#define NAV_ROUTE_TEXT_MAX 96u
#define NAV_ROUTE_SHORT_MAX 32u

typedef struct nav_route {
    unsigned seq;          /* +1 on every change of what the file says */
    int status;            /* the last 0x8003 status, -1 none yet this session */
    int active;            /* 1 while a route is on (status 1 or 3, or data without a status) */
    int rerouting;         /* 0x8003 status 3 */
    /* 0x8007 NavigationCurrentPosition */
    int step_present;
    unsigned step_m, step_s;
    char step_text[NAV_ROUTE_SHORT_MAX];   /* the phone's own, e.g. "450 m" */
    int dest_present;      /* a destination distance */
    unsigned dest_m, dest_units;
    char dest_text[NAV_ROUTE_SHORT_MAX];   /* the phone's own, e.g. "21 km" */
    int left_present;      /* seconds to arrival */
    unsigned left_s;
    char eta[NAV_ROUTE_SHORT_MAX];         /* the phone's own clock, e.g. "18:26" */
    char road[NAV_ROUTE_TEXT_MAX];         /* the current road */
    /* 0x8006 NavigationState */
    unsigned steps;        /* how many steps the last 0x8006 had */
    int then_present;      /* steps[1]: the turn after the next */
    unsigned then_type, then_exit, then_angle;
    char then_road[NAV_ROUTE_TEXT_MAX];
    char dest_name[NAV_ROUTE_TEXT_MAX];
} nav_route;

/*
 * Field numbers seen so far, one bit each (1..31; bit 0: a number above 31),
 * to find what the published 1.7 schema leaves out, such as a traffic state.
 */
typedef struct nav_route_fields {
    unsigned state, state_step, state_dest;     /* 0x8006, its steps, its destinations */
    unsigned pos, pos_step, pos_dest, pos_dest_dist; /* 0x8007, its step, destination, distance */
    unsigned status;                            /* 0x8003 */
} nav_route_fields;

NAV_ROUTE_HIDDEN void nav_route_reset(nav_route *s);

/*
 * One message from the NavigationStatus service as the phone sent it, before
 * nav_translate, starting with its two-byte id: 0x8003 status, 0x8006 state,
 * 0x8007 position. f, when not NULL, collects the field numbers seen.
 * Returns 1 if the state changed, 0 if not, -1 if the message is not one of these.
 */
NAV_ROUTE_HIDDEN int nav_route_feed(nav_route *s, nav_route_fields *f,
                                    const unsigned char *m, unsigned n);

/* The file's text, NUL-terminated if it fits; returns its length. */
NAV_ROUTE_HIDDEN unsigned nav_route_format(const nav_route *s, char *buf, unsigned cap);

#endif
