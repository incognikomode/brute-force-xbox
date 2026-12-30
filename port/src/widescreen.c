#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include "recomp/gen/recomp_types.h"

/* True 16:9. The game's camera has a lens: half width 0x24 and half height 0x28 as
 * tangents, and sub_0006AD00 / sub_0006AD90 work out what follows from each (angle,
 * side plane, pixels per unit). It knows no widescreen: every camera sets the width from
 * its field of view and the height from the width and the shape, 4:3 or a part of it. So
 * the width is made 4/3 of what it was as it is set, and the height, set from that, is
 * taken back; the view, the culling and everything else read the result. */
int recomp_config_bool(const char *env, const char *key, int fallback);
void sub_0006AD00_original(void);
void sub_0006AD90_original(void);
/* Which call it is tells whether the value is new. The width comes from the game's own
 * angle in four places; everywhere else it is worked back from a lens already wide, and
 * widening that again grew it by a third every frame. The height follows from the width
 * and the shape, except where it is set by itself or worked back from its own angle. */
static int width_is_new(uint32_t from) { return from == 0x0006B7A5u || from == 0x0006E48Bu || from == 0x000726E4u || from == 0x0006ACB9u; }
static int height_is_own(uint32_t from)
{
    return from == 0x0006B7ACu || from == 0x0006ACE4u || from == 0x0007270Fu || from == 0x00172D26u;
}

static int wide(void)
{
    static int on = -1;
    if (on < 0)
        on = recomp_config_bool("RECOMP_WIDESCREEN", "widescreen", 0) && !getenv("BF_NO_WIDE");
    return on;
}
static void trace(const char *what)
{
    static int left = -1;
    static uint32_t last[8][3]; static int n;
    uint32_t l = g_eax, ret = MEM32(g_esp), x = MEM32(l + 0x24); int i;
    if (left < 0) left = getenv("BF_TRACE_LENS") ? 1500 : 0;
    if (!left) return;
    for (i = 0; i < 8; i++) if (last[i][0] == ret && last[i][1] == x && last[i][2] == l) return;
    last[n][0] = ret; last[n][1] = x; last[n][2] = l; n = (n + 1) & 7; left--;
    fprintf(stderr, "[LENS] %s from %08X lens %08X x %.4f y %.4f shape %.4f angle %.4f %.4f\n", what, ret, l, MEMF(l + 0x24), MEMF(l + 0x28), MEMF(l + 0x2C), MEMF(l + 0x14), MEMF(l + 0x18));
}
void sub_0006AD00(void)
{
    uint32_t lens = g_eax, from = MEM32(g_esp);
    trace("width");
    if (wide() && width_is_new(from)) {
        /* The original stores the angle that belongs to the width at +0x14, and sub_0006CB30
         * reads it back and sets it again: with the wide angle there, every such round made
         * the view a third wider (after picking up the sniper rifle). It gets its own back. */
        float own = atanf(MEMF(lens + 0x24)) * 57.2957795f;   /* half the angle, in degrees, as the original keeps it */
        MEMF(lens + 0x24) = MEMF(lens + 0x24) * (4.0f / 3.0f);
        sub_0006AD00_original();
        MEMF(lens + 0x14) = own;
        return;
    }
    sub_0006AD00_original();
}
void sub_0006AD90(void)
{
    trace("height");
    if (wide() && !height_is_own(MEM32(g_esp)))
        MEMF(g_eax + 0x28) = MEMF(g_eax + 0x28) * 0.75f;
    sub_0006AD90_original();
}
