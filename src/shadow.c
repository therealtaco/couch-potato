#include <math.h>
#include <stdbool.h>
#include <SDL.h>
#include "launcher.h"
#include "shadow.h"

extern Config config;
extern Geometry geo;
extern SDL_Renderer *renderer;

#define MAX_TAPS 17

// The shadow is the texture drawn black and see-through several times, each time a little to one side. Where the
// copies overlap it is darker, so the edge is soft. The more blur, the wider the ring of copies.
void shadow_draw(SDL_Texture *texture, const SDL_Rect *src, const SDL_Rect *dest, const ShadowStyle *style)
{
    if (texture == NULL || dest == NULL || style == NULL || !style->enabled || style->opacity <= 0)
        return;
    float screen = (float) geo.screen_height / 1080.0F;      // the settings are in pixels of a 1080-high screen
    float radius = (float) style->blur * screen;
    float move_x = (float) style->x * screen;
    float move_y = (float) style->y * screen;

    Uint8 old_alpha = 0xFF;
    Uint8 old_r = 0xFF;
    Uint8 old_g = 0xFF;
    Uint8 old_b = 0xFF;
    SDL_GetTextureAlphaMod(texture, &old_alpha);
    SDL_GetTextureColorMod(texture, &old_r, &old_g, &old_b);

    float dx[MAX_TAPS];
    float dy[MAX_TAPS];
    int taps = 0;
    dx[taps] = 0.0F;
    dy[taps++] = 0.0F;
    if (radius >= 0.75F) {
        // an inner ring at half the blur (only when it is wide enough to matter) and an outer ring
        for (int ring = radius >= 3.0F ? 0 : 1; ring < 2; ring++) {
            float r = ring == 0 ? radius * 0.5F : radius;
            for (int k = 0; k < 8; k++) {
                float angle = (float) k * 0.7853982F;       // 45 degrees apart
                dx[taps] = r * cosf(angle);
                dy[taps++] = r * sinf(angle);
            }
        }
    }

    // The darkness is shared out between the copies so that, where they all overlap, it adds up to the Opacity
    float wanted = ((float) style->opacity / 100.0F) * ((float) old_alpha / 255.0F);
    if (wanted > 1.0F)
        wanted = 1.0F;
    float each = 1.0F - powf(1.0F - wanted, 1.0F / (float) taps);
    Uint8 alpha = (Uint8) (each * 255.0F + 0.5F);
    if (alpha == 0)
        alpha = 1;
    SDL_SetTextureColorMod(texture, 0, 0, 0);
    SDL_SetTextureAlphaMod(texture, alpha);
    for (int i = 0; i < taps; i++) {
        SDL_Rect where = { dest->x + (int) lroundf(move_x + dx[i]), dest->y + (int) lroundf(move_y + dy[i]), dest->w, dest->h };
        SDL_RenderCopy(renderer, texture, src, &where);
    }
    SDL_SetTextureColorMod(texture, old_r, old_g, old_b);
    SDL_SetTextureAlphaMod(texture, old_alpha);
}
