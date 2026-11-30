// Drop shadows for the things drawn on the screen (icons, clock, weather, titles...).
// Include this header after launcher.h.
#ifndef SHADOW_H
#define SHADOW_H

#include <SDL.h>

// Draws a soft shadow of a texture (the picture's shape in black, moved and blurred) right behind where the
// texture itself is about to be drawn. src is the part of the texture that is drawn (NULL: all of it), dest where.
// Call it just before the SDL_RenderCopy of the texture. Does nothing when the style is switched off.
void shadow_draw(SDL_Texture *texture, const SDL_Rect *src, const SDL_Rect *dest, const ShadowStyle *style);

#endif
