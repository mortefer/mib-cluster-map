/*
 * The route tile's placing and showing (player/route_tile.h) on a host, with
 * the GL and splash calls replaced by stand-ins and the picture under it
 * made up: Google's teal card in a rectangle, the map in a grey, the A3's
 * dial right of the map.
 *  - the A6/A7 C7.5's 800x298 window: joined to the card's right end;
 *  - the A3 8V's 1440x455 window (#329): under the Sport view's card, the
 *    card's colour read above the tile, the map's brightness under it only;
 *  - CLUSTERMAP_ROUTE_TILE_VIEW: shown only in that view (the hook's
 *    /tmp/clustermap-view), any view without it, hidden with no view known.
 *
 * It writes the route file, /tmp/clustermap-view and the tile's .where (the
 * paths the tile reads and writes), in a folder of its own.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

typedef unsigned int GLuint;
typedef int GLint;
#define GL_BLEND 0x0BE2
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_TEXTURE0 0x84C0
#define GL_TEXTURE3 0x84C3
#define GL_RGBA 0x1908
#define GL_UNSIGNED_BYTE 0x1401
static void glActiveTexture(int) {}
static void glBlendFunc(int, int) {}
static void glDeleteTextures(int, const GLuint*) {}
static void glDisable(int) {}
static void glEnable(int) {}
static void glDisableVertexAttribArray(GLint) {}
static void glEnableVertexAttribArray(GLint) {}
static void glUniform1i(GLint, int) {}
static void glUseProgram(GLuint) {}

/* The picture: the window's height (GL counts rows from the bottom), the
 * card's rectangle in window pixels, the map's grey left of g_dialX, the
 * dial's grey from there on. */
static int g_winH = 298;
static int g_cardX0, g_cardY0, g_cardX1, g_cardY1;
static int g_mapLuma = 30, g_dialLuma = 20, g_dialX = 100000;
static void glReadPixels(int x, int glY, int, int, int, int, void* out) {
    unsigned char* p = (unsigned char*)out;
    int y = g_winH - 1 - glY;
    p[3] = 255;
    if (x >= g_cardX0 && x < g_cardX1 && y >= g_cardY0 && y < g_cardY1) {
        p[0] = 0x0E; p[1] = 0x6F; p[2] = 0x5E;   /* Google's night teal */
        return;
    }
    p[0] = p[1] = p[2] = (unsigned char)(x < g_dialX ? g_mapLuma : g_dialLuma);
}

#define LOG(...) (printf("      log: " __VA_ARGS__), printf("\n"))
#define LOGE LOG

static GLuint g_splashProg = 1;
static GLint g_splashTexLoc = 0, g_splashPos = 0, g_splashUv = 1;
static bool splash_active() { return false; }
static bool overlay_program() { return true; }
/* Where the tile went this frame; -1 = not drawn. */
static float g_quadX = -1, g_quadY = -1;
static void splash_quad(float x0, float y0, float, float, int, int, GLuint, float, float, float, float) {
    g_quadX = x0;
    g_quadY = y0;
}
static GLuint g_nextTex = 10;
static GLuint splash_texture(int, int, const unsigned char*) { return g_nextTex++; }

static bool g_badgeOn = false;
#include "../player/badge.h"
static bool g_routeOn = true;
#include "../player/route_tile.h"

static int fails;
static void check(const char* what, long got, long want) {
    if (got == want) {
        printf("ok    %s\n", what);
    } else {
        printf("FAIL  %s: got %ld, want %ld\n", what, got, want);
        fails++;
    }
}

static void route_file() {
    FILE* f = fopen(ROUTE_STATE, "w");
    fputs("seq=1\nactive=1\nleft_s=480\ndest_m=3500\ndest_units=2\ndest_text=3.5 km\neta=15:44\nsteps=1\nend=1\n", f);
    fclose(f);
}

static void view(const char* v) {
    if (!v) {
        unlink(ROUTE_VIEW_NOW);
        return;
    }
    FILE* f = fopen(ROUTE_VIEW_NOW, "w");
    fprintf(f, "%s\n", v);
    fclose(f);
}

static uint64_t g_now = 1000000000ULL;
/* One frame, after both the read's and the colour sample's wait. */
static bool frame(int w, int h) {
    g_winH = h;
    g_now += ROUTE_SAMPLE_US + ROUTE_READ_US;
    g_quadX = g_quadY = -1;
    route_draw(w, h, g_now);
    return g_quadX >= 0;
}

int main() {
    unlink(ROUTE_PLACE);
    unlink(ROUTE_MOVE);
    unlink(ROUTE_WHERE);
    route_file();

    /* The A6/A7 C7.5: joined to the card's right end, any view. */
    g_cardX0 = 262; g_cardY0 = 10; g_cardX1 = 585; g_cardY1 = 85;
    view(NULL);
    check("C7.5: drawn beside the card", frame(800, 298), 1);
    check("C7.5: at the card's right end", (long)g_quadX, 585 - ROUTE_SHADOW);
    check("C7.5: at the card's top", (long)g_quadY, 10 - ROUTE_SHADOW);
    g_cardX1 = 500;
    check("C7.5: no card left of it, no tile", frame(800, 298), 0);

    /* The A3 8V's Sport view: the card a strip left of the dial. */
    g_cardX0 = 88; g_cardY0 = 84; g_cardX1 = 476; g_cardY1 = 182;
    g_dialX = 476;
    check("A3: drawn with no view setting", frame(1440, 455), 1);
    check("A3: further left than the card", (long)g_quadX, 24 - ROUTE_SHADOW);
    check("A3: touching the card's bottom", (long)g_quadY, 182 - ROUTE_SHADOW);
    g_cardX0 = 400;
    check("A3: no card above it, no tile", frame(1440, 455), 0);
    g_cardX0 = 88;

    /* The map's brightness under the tile, not the dial's. */
    g_mapLuma = 200; g_dialLuma = 20;
    frame(1440, 455);
    check("A3: a light map under the tile gives the day look (the dial is dark)", g_routeDay, 1);
    g_mapLuma = 30; g_dialLuma = 230;
    frame(1440, 455);
    check("A3: a dark map gives the night look (the dial is light)", g_routeDay, 0);

    /* CLUSTERMAP_ROUTE_TILE_VIEW. */
    check("VIEW=sport is the tile's key", route_conf_key("CLUSTERMAP_ROUTE_TILE_VIEW", "sport"), 1);
    check("VIEW=sport read", strcmp(g_routeView, "sport"), 0);
    view("large");
    check("sport only: hidden in the Large view", frame(1440, 455), 0);
    view("classic");
    check("sport only: hidden in the Classic view", frame(1440, 455), 0);
    view("sport");
    check("sport only: shown in the Sport view", frame(1440, 455), 1);
    view("large");
    check("sport only: hidden again on the switch back", frame(1440, 455), 0);
    view(NULL);
    check("sport only: hidden with no view known", frame(1440, 455), 0);
    route_conf_key("CLUSTERMAP_ROUTE_TILE_VIEW", "any");
    check("VIEW=any: no view", (long)g_routeView[0], 0);
    view("large");
    check("VIEW=any: shown in the Large view", frame(1440, 455), 1);
    route_conf_key("CLUSTERMAP_ROUTE_TILE_VIEW", "sport");
    route_conf_key("CLUSTERMAP_ROUTE_TILE_VIEW", "bogus");
    check("VIEW not a view: every view", (long)g_routeView[0], 0);

    /* No route: no tile, in its view too. */
    route_conf_key("CLUSTERMAP_ROUTE_TILE_VIEW", "sport");
    view("sport");
    unlink(ROUTE_STATE);
    check("no route file: no tile", frame(1440, 455), 0);

    unlink(ROUTE_VIEW_NOW);
    unlink(ROUTE_WHERE);
    printf("%s (%d failed)\n", fails ? "FAILED" : "all passed", fails);
    return fails ? 1 : 0;
}
