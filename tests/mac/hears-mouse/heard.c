// Stands in for the core and only counts.
#include "heard.h"
#include <math.h>
#include <stdio.h>

static double at[2] = {-1, -1}, notches;
static int places, down[2], up[2];

void nk_mouse(NekoCore *c, double x, double y) {
    (void)c;
    if (x != at[0] || y != at[1]) places++;
    at[0] = x;
    at[1] = y;
}
void nk_mouse_button(NekoCore *c, int button, int isDown) { (void)c; (isDown ? down : up)[button]++; }
void nk_mouse_wheel(NekoCore *c, double n) { (void)c; notches += n; }

const char *heard_so_far(void) {
    static char s[200];
    snprintf(s, sizeof s, "left %d down %d up, right %d down %d up, wheel %s, moved %s, ended at %.2f %.2f", down[0], up[0], down[1], up[1],
             fabs(notches) >= 0.4 ? "turned" : "still", places > 10 ? "yes" : "no", at[0], at[1]);
    return s;
}
