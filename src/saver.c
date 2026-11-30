// The clock screensaver
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>
#include <SDL.h>
#include <SDL_ttf.h>
#include "launcher.h"
#include <launcher_config.h>
#include "image.h"
#include "util.h"
#include "header.h"
#include "saver.h"

#define MIN_FONT_SIZE   8

// Sizes as fractions of the screen height
#define SAVER_TIME_FONT 0.1800F
#define SAVER_DATE_FONT 0.0480F
#define SAVER_GAP       0.0100F
#define SAVER_MARGIN    0.0500F
#define SAVER_PERIOD_X  97.0     // seconds for one trip across and back
#define SAVER_PERIOD_Y  71.0
#define SAVER_BRIGHTNESS 0.80F   // the clock is a little dimmer than the normal text

extern Config config;
extern Geometry geo;
extern SDL_Renderer *renderer;

static TextInfo time_info, date_info;
static SDL_Color text_color;
static SDL_Texture *time_texture, *date_texture;
static SDL_Rect time_rect, date_rect;
static char shown_time[64], shown_date[128];
static bool ready = false;

static int px(float fraction)
{
    return (int) (fraction * (float) geo.screen_height + 0.5F);
}

static void init_text_info(TextInfo *info, int font_size)
{
    text_color = config.text_color;
    *info = (TextInfo) {
        .font = NULL,
        .font_size = font_size < MIN_FONT_SIZE ? MIN_FONT_SIZE : font_size,
        .font_path = &config.title_font_path,
        .color = &text_color,
        .shadow = false,
        .shadow_color = NULL,
        .max_width = geo.screen_width,
        .oversize_mode = OVERSIZE_SHRINK
    };
    load_font(info, FILENAME_DEFAULT_FONT);
}

void saver_position(Uint32 ms, int range_x, int range_y, int *x, int *y)
{
    double seconds = (double) ms / 1000.0;
    double fx = 0.5 + 0.5 * sin(2.0 * 3.14159265358979 * seconds / SAVER_PERIOD_X);
    double fy = 0.5 + 0.5 * cos(2.0 * 3.14159265358979 * seconds / SAVER_PERIOD_Y);
    *x = range_x > 0 ? (int) (fx * (double) range_x) : 0;
    *y = range_y > 0 ? (int) (fy * (double) range_y) : 0;
}

// Make the pictures of the time and date again when the text has changed (once a minute)
static void refresh(void)
{
    char time_text[64], date_text[128];
    header_clock_strings(time_text, sizeof(time_text), date_text, sizeof(date_text));
    if (!ready) {
        init_text_info(&time_info, px(SAVER_TIME_FONT));
        init_text_info(&date_info, px(SAVER_DATE_FONT));
    }
    else if (!strcmp(time_text, shown_time) && !strcmp(date_text, shown_date))
        return;
    ready = true;
    snprintf(shown_time, sizeof(shown_time), "%s", time_text);
    snprintf(shown_date, sizeof(shown_date), "%s", date_text);
    if (time_texture != NULL)
        SDL_DestroyTexture(time_texture);
    if (date_texture != NULL)
        SDL_DestroyTexture(date_texture);
    time_texture = time_text[0] != '\0' ? render_text_texture(time_text, &time_info, &time_rect, NULL) : NULL;
    date_texture = (config.header_show_date && date_text[0] != '\0') ? render_text_texture(date_text, &date_info, &date_rect, NULL) : NULL;
}

void saver_clock_draw(Uint8 alpha, Uint32 ms)
{
    refresh();
    if (time_texture == NULL)
        return;
    int gap = date_texture != NULL ? px(SAVER_GAP) : 0;
    int width = time_rect.w > (date_texture != NULL ? date_rect.w : 0) ? time_rect.w : date_rect.w;
    int height = time_rect.h + (date_texture != NULL ? gap + date_rect.h : 0);
    int margin = px(SAVER_MARGIN);
    int x, y;
    saver_position(ms, geo.screen_width - width - 2 * margin, geo.screen_height - height - 2 * margin, &x, &y);
    x += margin;
    y += margin;
    Uint8 shown = (Uint8) ((float) alpha * SAVER_BRIGHTNESS);
    SDL_Rect t = { x + (width - time_rect.w) / 2, y, time_rect.w, time_rect.h };
    SDL_SetTextureAlphaMod(time_texture, shown);
    SDL_RenderCopy(renderer, time_texture, NULL, &t);
    if (date_texture != NULL) {
        SDL_Rect d = { x + (width - date_rect.w) / 2, y + time_rect.h + gap, date_rect.w, date_rect.h };
        SDL_SetTextureAlphaMod(date_texture, (Uint8) ((float) shown * 0.75F));
        SDL_RenderCopy(renderer, date_texture, NULL, &d);
    }
}

void saver_free(void)
{
    if (time_texture != NULL)
        SDL_DestroyTexture(time_texture);
    if (date_texture != NULL)
        SDL_DestroyTexture(date_texture);
    time_texture = date_texture = NULL;
    ready = false;
    shown_time[0] = shown_date[0] = '\0';
}
