// The big artwork above the Top Picks row: scaling a picture to fill the banner with soft edges, and wrapping text.
// (Plain C with no SDL in it, so that it can be tested on its own.)
#ifndef HEROFX_H
#define HEROFX_H

#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <stdio.h>

static inline float hero_smooth(float t)
{
    t = t < 0.0F ? 0.0F : (t > 1.0F ? 1.0F : t);
    return t * t * (3.0F - 2.0F * t);
}

// Fill dst (w x h, ARGB, rows dpitch pixels long) with src (sw x sh, rows spitch pixels long), scaled to cover it.
// focus_y says which part of a picture that is too tall is kept: 0 the top, 0.5 the middle.
// The banner fades away to nothing at the bottom and a little on the left, so the wallpaper shows through there.
// fade is how much: 1 starts the bottom fade at 38% of the height and makes the left edge nearly clear,
// 0 keeps the fade to the last fifth of the height and leaves the left edge alone.
static void hero_compose(const uint32_t *src, int sw, int sh, int spitch, uint32_t *dst, int w, int h, int dpitch, float focus_y, float fade)
{
    float sx = (float) w / (float) sw;
    float sy = (float) h / (float) sh;
    float s = sx > sy ? sx : sy;                                    // cover: the picture is as big as it needs to be to fill the banner
    float crop_w = (float) w / s;
    float crop_h = (float) h / s;
    fade = fade < 0.0F ? 0.0F : (fade > 1.0F ? 1.0F : fade);
    float start_y = 0.38F + 0.40F * (1.0F - fade);                  // where the bottom fade begins
    float floor_x = 0.15F + 0.85F * (1.0F - fade);                  // how solid the very left edge is
    float x0 = ((float) sw - crop_w) * 0.5F;
    float y0 = ((float) sh - crop_h) * focus_y;
    for (int y = 0; y < h; y++) {
        float fy = y0 + ((float) y + 0.5F) / s - 0.5F;
        fy = fy < 0.0F ? 0.0F : (fy > (float) (sh - 1) ? (float) (sh - 1) : fy);
        int iy = (int) fy;
        int iy1 = iy + 1 < sh ? iy + 1 : sh - 1;
        float ty = fy - (float) iy;
        float t = ((float) y + 0.5F) / (float) h;
        float fade_y = t < start_y ? 1.0F : 1.0F - hero_smooth((t - start_y) / (1.0F - start_y));
        for (int x = 0; x < w; x++) {
            float fx = x0 + ((float) x + 0.5F) / s - 0.5F;
            fx = fx < 0.0F ? 0.0F : (fx > (float) (sw - 1) ? (float) (sw - 1) : fx);
            int ix = (int) fx;
            int ix1 = ix + 1 < sw ? ix + 1 : sw - 1;
            float tx = fx - (float) ix;
            uint32_t p00 = src[iy * spitch + ix];
            uint32_t p10 = src[iy * spitch + ix1];
            uint32_t p01 = src[iy1 * spitch + ix];
            uint32_t p11 = src[iy1 * spitch + ix1];
            uint32_t out = 0;
            for (int shift = 0; shift <= 16; shift += 8) {
                float a = (float) ((p00 >> shift) & 0xFF) * (1.0F - tx) + (float) ((p10 >> shift) & 0xFF) * tx;
                float b = (float) ((p01 >> shift) & 0xFF) * (1.0F - tx) + (float) ((p11 >> shift) & 0xFF) * tx;
                out |= (uint32_t) (a * (1.0F - ty) + b * ty + 0.5F) << shift;
            }
            float xr = ((float) x + 0.5F) / (float) w;
            float fade_x = xr >= 0.5F ? 1.0F : floor_x + (1.0F - floor_x) * hero_smooth(xr / 0.5F);
            float alpha = fade_x * fade_y;
            dst[y * dpitch + x] = ((uint32_t) (alpha * 255.0F + 0.5F) << 24) | (out & 0x00FFFFFFu);
        }
    }
}

// Word wrapping: break text into at most max_lines lines that are each at most max_w wide, as measure() says.
// If the text does not fit, the last line ends in "...". Returns the number of lines (each at most LINE_MAX bytes).
#define HERO_LINE_MAX 640
typedef int (*hero_measure_fn)(void *context, const char *text);

static void hero_cut_last_char(char *text)
{
    size_t length = strlen(text);
    if (length == 0)
        return;
    length--;
    while (length > 0 && ((unsigned char) text[length] & 0xC0) == 0x80)
        length--;                                                   // back to the start of the character
    text[length] = '\0';
}

static int hero_wrap(hero_measure_fn measure, void *context, const char *text, int max_w, int max_lines,
                     char lines[][HERO_LINE_MAX])
{
    int n = 0;
    bool truncated = false;
    char current[HERO_LINE_MAX] = "";
    const char *at = text;
    while (*at != '\0' && !truncated) {
        while (*at == ' ')
            at++;
        if (*at == '\0')
            break;
        char word[HERO_LINE_MAX];
        size_t length = 0;
        while (at[length] != '\0' && at[length] != ' ' && length < sizeof(word) - 1)
            length++;
        memcpy(word, at, length);
        word[length] = '\0';
        at += length;
        while (word[0] != '\0' && measure(context, word) > max_w)   // one word wider than the line: cut it
            hero_cut_last_char(word);
        if (current[0] == '\0') {
            memcpy(current, word, strlen(word) + 1);
            continue;
        }
        char candidate[HERO_LINE_MAX];
        if (strlen(current) + 1 + strlen(word) < sizeof(candidate)) {
            snprintf(candidate, sizeof(candidate), "%s %s", current, word);
            if (measure(context, candidate) <= max_w) {
                memcpy(current, candidate, strlen(candidate) + 1);
                continue;
            }
        }
        if (n == max_lines - 1) {                                   // this was the last line and there is more text
            truncated = true;
            break;
        }
        memcpy(lines[n++], current, strlen(current) + 1);
        memcpy(current, word, strlen(word) + 1);
    }
    if (current[0] != '\0' && n < max_lines)
        memcpy(lines[n++], current, strlen(current) + 1);
    if (truncated && n > 0) {
        char *last = lines[n - 1];
        char with[HERO_LINE_MAX + 4];
        for (;;) {
            snprintf(with, sizeof(with), "%s...", last);
            if (measure(context, with) <= max_w || last[0] == '\0')
                break;
            hero_cut_last_char(last);
        }
        memcpy(last, with, strlen(with) + 1);
    }
    return n;
}

#endif
