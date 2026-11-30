// A highlight that glides to its new place instead of jumping. Each moving highlight keeps one Glide per number it moves.
// Call glide_to every frame the highlight is drawn: if it was not drawn for a moment (a menu was closed, the focus was
// somewhere else) it starts at the target, so it only glides when you move it.
#ifndef GLIDE_H
#define GLIDE_H

#include <math.h>
#include <SDL.h>

#define GLIDE_IDLE_MS 150

typedef struct {
    float  v;
    Uint32 last;
} Glide;

static inline int glide_to(Glide *g, int target, int ms)
{
    Uint32 now = SDL_GetTicks();
    if (ms <= 0 || g->last == 0 || now - g->last > GLIDE_IDLE_MS) {
        g->v = (float) target;
    } else {
        float k = (float) (now - g->last) / (float) ms;
        if (k > 1.0F)
            k = 1.0F;
        g->v += ((float) target - g->v) * k;
        if (fabsf((float) target - g->v) < 0.5F)
            g->v = (float) target;
    }
    g->last = now != 0 ? now : 1;
    return (int) (g->v + (g->v >= 0.0F ? 0.5F : -0.5F));
}

static inline void glide_reset(Glide *g)
{
    g->last = 0;
}

#endif
