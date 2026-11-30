// Opening animation for a submenu: it fades in and grows (or slides up) a little.
// The submenu is drawn into a picture of the screen first, and that picture is then drawn with a fade and a size.
// Only while it is opening: once the animation is over the submenu is drawn straight to the screen as always.
//
//   float t = pop_progress(&pop, ms);              // 0 to 1, and 1 means "finished, draw as usual"
//   bool off = t < 1.0F && pop_begin(&pop);        // from here on everything is drawn into the picture
//   ... draw the submenu ...
//   if (off) pop_end(&pop, t, center_x, center_y, 0.94F, 0);   // draws the picture: starts at 94% size
//
// A submenu that was not drawn for a moment starts again from the beginning, so this works for "opened again" too.
#ifndef POP_H
#define POP_H

#include <stdbool.h>
#include <SDL.h>

#define POP_IDLE_MS 150

typedef struct {
    Uint32       start;
    Uint32       last;
    SDL_Texture *target;
    int          w, h;
    bool         failed;                // this computer can't draw into a picture: no animation
    bool         closing;               // a picture of the submenu is being faded out, because it was closed
    Uint32       close_start;
    int          cx, cy, slide;         // the fading picture shrinks around (cx, cy) and ends slide pixels lower
    float        scale_from;
} Pop;

extern SDL_Renderer *renderer;

static inline void pop_reset(Pop *p)
{
    p->last = 0;
    p->closing = false;                 // opened again: the old fading picture goes away
}

static inline float pop_progress(Pop *p, int ms)
{
    Uint32 now = SDL_GetTicks();
    p->closing = false;
    if (ms <= 0 || p->failed) {
        p->last = now != 0 ? now : 1;
        return 1.0F;
    }
    if (p->last == 0 || now - p->last > POP_IDLE_MS)
        p->start = now;
    p->last = now != 0 ? now : 1;
    float t = (float) (now - p->start) / (float) ms;
    if (t >= 1.0F)
        return 1.0F;
    return 1.0F - (1.0F - t) * (1.0F - t) * (1.0F - t);        // slows down at the end
}

// Start drawing into the picture. Returns false if that is not possible (then draw as usual).
static inline bool pop_begin(Pop *p)
{
    int w = 0, h = 0;
    if (SDL_GetRendererOutputSize(renderer, &w, &h) < 0 || w <= 0 || h <= 0) {
        p->failed = true;
        return false;
    }
    if (p->target != NULL && (p->w != w || p->h != h)) {
        SDL_DestroyTexture(p->target);
        p->target = NULL;
    }
    if (p->target == NULL) {
        p->target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, w, h);
        if (p->target == NULL) {
            p->failed = true;
            return false;
        }
        p->w = w;
        p->h = h;
        // The picture holds colors that are already multiplied by their opacity
        SDL_BlendMode mode = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
                                                        SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
        if (SDL_SetTextureBlendMode(p->target, mode) < 0)
            SDL_SetTextureBlendMode(p->target, SDL_BLENDMODE_BLEND);
    }
    Uint8 r, g, b, a;
    SDL_BlendMode old_mode;
    SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a);
    SDL_GetRenderDrawBlendMode(renderer, &old_mode);
    if (SDL_SetRenderTarget(renderer, p->target) < 0) {
        p->failed = true;
        return false;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_RenderClear(renderer);
    SDL_SetRenderDrawBlendMode(renderer, old_mode);
    SDL_SetRenderDrawColor(renderer, r, g, b, a);
    return true;
}

// Draw the picture on the screen: t is how far the animation is (0 to 1), the picture grows from scale_from to its
// full size around (cx, cy), and starts slide pixels lower than where it ends.
static inline void pop_end(Pop *p, float t, int cx, int cy, float scale_from, int slide)
{
    SDL_SetRenderTarget(renderer, NULL);
    float scale = scale_from + (1.0F - scale_from) * t;
    SDL_Rect dest = { cx - (int) ((float) cx * scale), cy - (int) ((float) cy * scale) + (int) ((float) slide * (1.0F - t)),
                      (int) ((float) p->w * scale), (int) ((float) p->h * scale) };
    Uint8 v = (Uint8) (t * 255.0F);
    SDL_SetTextureColorMod(p->target, v, v, v);
    SDL_SetTextureAlphaMod(p->target, v);
    SDL_RenderCopy(renderer, p->target, NULL, &dest);
}

// ---- Closing ----
// When a submenu is closed it is drawn one last time into the picture (before anything of it is thrown away), and the
// picture then fades out and shrinks again, the opening played backwards:
//   if (ms > 0 && pop_begin(&pop)) { ... draw the submenu ...; pop_close_start(&pop, cx, cy, 0.94F, 0); }
// and then, in every frame (also when the submenu is gone):
//   float c = pop_closing(&pop, ms);  if (c < 1.0F) pop_draw_closing(&pop, c);
static inline void pop_close_start(Pop *p, int cx, int cy, float scale_from, int slide)
{
    SDL_SetRenderTarget(renderer, NULL);
    p->closing = true;
    p->close_start = SDL_GetTicks();
    p->cx = cx;
    p->cy = cy;
    p->scale_from = scale_from;
    p->slide = slide;
}

// How far the closing is: 0 at the start, 1 when it is over (or when nothing is closing)
static inline float pop_closing(Pop *p, int ms)
{
    if (!p->closing)
        return 1.0F;
    if (ms <= 0 || p->failed) {
        p->closing = false;
        return 1.0F;
    }
    float c = (float) (SDL_GetTicks() - p->close_start) / (float) ms;
    if (c >= 1.0F) {
        p->closing = false;
        return 1.0F;
    }
    return c < 0.0F ? 0.0F : c;
}

static inline void pop_draw_closing(Pop *p, float c)
{
    pop_end(p, 1.0F - c, p->cx, p->cy, p->scale_from, p->slide);
}

static inline void pop_free(Pop *p)
{
    if (p->target != NULL)
        SDL_DestroyTexture(p->target);
    p->target = NULL;
}

#endif
