// The menu that slides in from the left: see sidemenu.h
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <SDL.h>
#include <SDL_ttf.h>
#include "launcher.h"
#include <launcher_config.h>
#include "util.h"
#include "image.h"
#include "debug.h"
#include "rows.h"
#include "header.h"
#include "lang.h"
#include "glide.h"
#include "pop.h"
#include "wallpaper.h"
#include "sidemenu.h"
#include "sound.h"
#include "shadow.h"

#define MIN_FONT_SIZE 8

extern Config config;
extern Geometry geo;
extern SDL_Renderer *renderer;

// Sizes are fractions of the screen height, like everywhere else
#define PANEL_WIDTH       0.4800F
#define HEADER_HEIGHT     0.1376F   // the lighter part at the top, with the time and the date
#define TIME_CENTER       0.0510F
#define DATE_CENTER       0.0990F
#define FONT_TIME         0.0400F
#define FONT_DATE         0.0220F
#define FONT_ITEM         0.0300F
#define ITEM_MARGIN       0.0278F   // from the edge of the menu to a card, and from the bottom of the screen
#define ITEM_TOP          0.1640F   // the first card
#define ITEM_HEIGHT       0.0774F
#define ITEM_GAP          0.0073F
#define ITEM_RADIUS       0.0060F
#define ICON_SIZE         0.0285F
#define ICON_INSET        0.0238F   // from the left edge of a card to its icon
#define LABEL_INSET       0.0800F   // ... to its text
#define STROKE            0.0040F
// Backup, Update System, Settings and Return to Desktop are smaller than Home, Apps and Search
#define SMALL_HEIGHT      0.0520F
#define SMALL_FONT        0.0220F
#define SMALL_ICON        0.0200F
#define SMALL_ICON_INSET  0.0238F
#define SMALL_LABEL_INSET 0.0620F
#define SMALL_GAP         0.0060F
#define SUB_PAD           0.0120F
#define CONFIRM_WIDTH     0.5000F   // the "Are you sure?" window
#define CONFIRM_PAD       0.0300F
#define CONFIRM_BUTTON    0.0640F
#define CONFIRM_DIM       150       // how dark the screen behind it gets (0-255)
#define POWER_ICON        0.0250F   // the icons of the power, restart and sleep buttons
#define BOX_ALPHA         200       // the panel behind them is a little see-through (255 would be solid)
// The little menu that opens directly above the Backup button
#define FILL_ALPHA        75
#define MAX_BLUR          10

// In the order they are stacked. Backup and Update System only exist when [SideMenu] points them at a script.
enum { MENU_HOME, MENU_APPS, MENU_SEARCH, MENU_BACKUP, MENU_UPDATE, MENU_SETTINGS, MENU_DESKTOP, NUM_MENU,
       MENU_POWER = NUM_MENU };         // the row of three buttons under Return to Desktop (it is one stop for Up/Down, Left/Right choose the button)
enum { POWER_OFF, POWER_RESTART, POWER_SLEEP, NUM_POWER };
enum { SUB_DOCKER, SUB_SYSTEM, NUM_SUB };      // inside Backup (the same order as config.side_menu_cmd)

#define ICON_DOCKER \
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.7\" stroke-linecap=\"round\" stroke-linejoin=\"round\">" \
    "<rect x=\"3\" y=\"3.5\" width=\"18\" height=\"5\" rx=\"1\"/><path d=\"M5 8.5 V11.5 M19 8.5 V11.5\"/>" \
    "<path d=\"M12 11 V20.5 M8.2 16.8 L12 20.5 L15.8 16.8\"/></g></svg>"
#define ICON_DISK \
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.7\" stroke-linecap=\"round\" stroke-linejoin=\"round\">" \
    "<path d=\"M4 15 H20 V20 H4 Z\"/><circle cx=\"17\" cy=\"17.5\" r=\"0.6\" fill=\"#FFFFFF\"/>" \
    "<path d=\"M12 3.5 V12.5 M8.2 8.8 L12 12.5 L15.8 8.8\"/></g></svg>"

static const char *const SUB_ICONS[NUM_SUB] = { ICON_DOCKER, ICON_DISK };
static const char *const SUB_NAMES[NUM_SUB] = { "Backup Docker", "Backup System" };

static const char *const POWER_ICONS[NUM_POWER] = {
    // Power (a circle with a line)
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.9\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"
    "<path d=\"M12 3 V12\"/><path d=\"M7 6.3 A8 8 0 1 0 17 6.3\"/></g></svg>",
    // Restart (an arrow going round)
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.9\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"
    "<path d=\"M20 12 A8 8 0 1 1 17.6 6.3\"/><path d=\"M20.4 3.6 V7.6 H16.4\"/></g></svg>",
    // Sleep (a closed eye)
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.9\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"
    "<path d=\"M2.8 9.5 Q12 18.5 21.2 9.5\"/><path d=\"M12 14.2 V18.2 M6.6 12.6 L4.8 16 M17.4 12.6 L19.2 16\"/></g></svg>"
};
static const char *const POWER_COMMANDS[NUM_POWER] = { SCMD_SHUTDOWN, SCMD_RESTART, SCMD_SLEEP };

static const char *const ICONS[NUM_MENU] = {
    // Home (a house)
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.8\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"
    "<path d=\"M3.2 11.2 L12 3.6 L20.8 11.2\"/><path d=\"M5.6 9.4 V20.4 H18.4 V9.4\"/><path d=\"M10.2 20.4 V14.2 H13.8 V20.4\"/></g></svg>",
    // Apps (four squares)
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.8\" stroke-linejoin=\"round\">"
    "<rect x=\"4\" y=\"4\" width=\"6.4\" height=\"6.4\" rx=\"1.2\"/><rect x=\"13.6\" y=\"4\" width=\"6.4\" height=\"6.4\" rx=\"1.2\"/>"
    "<rect x=\"4\" y=\"13.6\" width=\"6.4\" height=\"6.4\" rx=\"1.2\"/><rect x=\"13.6\" y=\"13.6\" width=\"6.4\" height=\"6.4\" rx=\"1.2\"/></g></svg>",
    // Search (a magnifying glass)
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.9\" stroke-linecap=\"round\">"
    "<circle cx=\"10.3\" cy=\"10.3\" r=\"6.6\"/><path d=\"M15.2 15.2 L21 21\"/></g></svg>",
    ICON_DISK,
    // Update System (two arrows going round)
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.8\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"
    "<path d=\"M19.5 12 A7.5 7.5 0 0 0 6.2 7.2 M4.5 12 A7.5 7.5 0 0 0 17.8 16.8\"/>"
    "<path d=\"M6 3.6 V7.4 H9.8 M18 20.4 V16.6 H14.2\"/></g></svg>",
    // Settings (two sliders)
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.7\" stroke-linecap=\"round\">"
    "<path d=\"M3 7 H21\"/><path d=\"M3 17 H21\"/><circle cx=\"14.5\" cy=\"7\" r=\"2.3\" fill=\"#FFFFFF\"/>"
    "<circle cx=\"8\" cy=\"17\" r=\"2.2\" fill=\"#31363B\"/></g></svg>",
    // Return to Desktop (a monitor)
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.8\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"
    "<rect x=\"3\" y=\"4.5\" width=\"18\" height=\"12\" rx=\"1.6\"/><path d=\"M9 20.2 H15 M12 16.5 V20.2\"/></g></svg>"
};
static const char *const NAMES[NUM_MENU] = { "Home", "Apps", "Search", "Backup", "Update System", "Settings", "Return to Desktop" };
static const char *const COMMANDS[NUM_MENU] = { NULL, SCMD_APPS, SCMD_SEARCH, NULL, NULL, SCMD_SETTINGS, SCMD_QUIT };   // Update System comes from the config, Backup opens its own menu

typedef struct {
    SDL_Texture *texture;
    SDL_Rect    rect;
} Label;

static bool open_flag = false;          // the menu is open, or on its way open
static float progress = 0.0F;           // 0 closed ... 1 open
static Uint32 last_tick = 0;
static int focus = MENU_HOME;
static Glide focus_glide;
static bool built = false;
static int built_h = 0;
static Label time_label, date_label, item_label[NUM_MENU];
static SDL_Texture *icon[NUM_MENU];
static SDL_Texture *card, *fill, *outline;
static SDL_Rect card_size;
static SDL_Texture *small_card, *small_fill, *small_outline;
static SDL_Rect small_size;
static SDL_Texture *sub_card, *sub_fill, *sub_outline;
static SDL_Rect sub_size;
static Label sub_label[NUM_SUB];
static SDL_Texture *sub_icon[NUM_SUB];
static bool sub_open = false;           // the Backup menu is showing
static int sub_focus = 0;               // which of the entries that are shown
static Glide sub_glide;
static SDL_Texture *sub_box;            // the panel behind the Backup buttons (rounded)
static int sub_box_h;
static TextInfo small_info;
static SDL_Texture *power_card, *power_fill, *power_outline;       // one of the three buttons in the row under Settings
static SDL_Rect power_size;
static SDL_Texture *power_icon[NUM_POWER];
static int power_focus = 0;             // which of the three
static bool confirm_open = false;       // the "Are you sure?" window (for power off and restart)
static int confirm_item = POWER_OFF;    // what it is about
static int confirm_focus = 1;           // 0 Yes, 1 No (it starts on No, so that Enter by mistake does nothing)
static Label confirm_title, confirm_yes, confirm_no;
static SDL_Texture *confirm_box, *confirm_card, *confirm_fill, *confirm_outline;
static SDL_Rect confirm_box_size, confirm_button_size;
static char shown_time[64], shown_date[64];
static TextInfo time_info, date_info, item_info;
static SDL_Texture *blur_target;
static int blur_w, blur_h;
static Pop home_pop;

static int px(float fraction)
{
    return (int) (fraction * (float) geo.screen_height + 0.5F);
}

static void destroy_texture(SDL_Texture **texture)
{
    if (*texture != NULL) {
        SDL_DestroyTexture(*texture);
        *texture = NULL;
    }
}

static void label_set(Label *label, const char *text, TextInfo *info)
{
    destroy_texture(&label->texture);
    label->rect = (SDL_Rect) { 0, 0, 0, 0 };
    if (text != NULL && text[0] != '\0')
        label->texture = render_text_texture(text, info, &label->rect, NULL);
}

static void init_text_info(TextInfo *info, int font_size)
{
    *info = (TextInfo) {
        .font = NULL,
        .font_size = font_size < MIN_FONT_SIZE ? MIN_FONT_SIZE : font_size,
        .font_path = &config.title_font_path,
        .color = &config.text_color,
        .shadow = false,
        .shadow_color = NULL,
        .max_width = geo.screen_width,
        .oversize_mode = OVERSIZE_TRUNCATE
    };
    load_font(info, FILENAME_DEFAULT_FONT);
}

static float eased(float t)
{
    return t * t * (3.0F - 2.0F * t);
}

// Is this entry in the menu? (Backup and Update System only when the config points them at a script)
static bool shown(int item)
{
    if (item == MENU_BACKUP)
        return config.side_menu_cmd[SUB_DOCKER] != NULL || config.side_menu_cmd[SUB_SYSTEM] != NULL;
    if (item == MENU_UPDATE)
        return config.side_menu_cmd[2] != NULL;
    return true;
}

static bool is_small(int item)
{
    return item == MENU_BACKUP || item == MENU_UPDATE || item == MENU_SETTINGS || item == MENU_DESKTOP || item == MENU_POWER;
}

static const char *command_of(int item)
{
    if (item == MENU_UPDATE)
        return config.side_menu_cmd[2];
    return COMMANDS[item];
}

// The entries of the Backup menu that have a script: the k-th one (or -1)
static int sub_entry(int k)
{
    for (int i = 0; i < NUM_SUB; i++) {
        if (config.side_menu_cmd[i] != NULL && k-- == 0)
            return i;
    }
    return -1;
}

static int sub_count(void)
{
    int n = 0;
    for (int i = 0; i < NUM_SUB; i++)
        n += config.side_menu_cmd[i] != NULL;
    return n;
}

static int panel_width(void)
{
    return px(PANEL_WIDTH);
}

static void free_textures(void)
{
    destroy_texture(&time_label.texture);
    destroy_texture(&date_label.texture);
    for (int i = 0; i < NUM_MENU; i++) {
        destroy_texture(&item_label[i].texture);
        destroy_texture(&icon[i]);
    }
    destroy_texture(&card);
    destroy_texture(&fill);
    destroy_texture(&outline);
    destroy_texture(&small_card);
    destroy_texture(&small_fill);
    destroy_texture(&small_outline);
    destroy_texture(&confirm_title.texture);
    destroy_texture(&confirm_yes.texture);
    destroy_texture(&confirm_no.texture);
    destroy_texture(&confirm_box);
    destroy_texture(&confirm_card);
    destroy_texture(&confirm_fill);
    destroy_texture(&confirm_outline);
    destroy_texture(&power_card);
    destroy_texture(&power_fill);
    destroy_texture(&power_outline);
    for (int i = 0; i < NUM_POWER; i++)
        destroy_texture(&power_icon[i]);
    destroy_texture(&sub_card);
    destroy_texture(&sub_box);
    destroy_texture(&sub_fill);
    destroy_texture(&sub_outline);
    for (int i = 0; i < NUM_SUB; i++) {
        destroy_texture(&sub_label[i].texture);
        destroy_texture(&sub_icon[i]);
    }
    shown_time[0] = shown_date[0] = '\0';
    built = false;
}

static void build(void)
{
    free_textures();
    init_text_info(&time_info, px(FONT_TIME));
    init_text_info(&date_info, px(FONT_DATE));
    init_text_info(&item_info, px(FONT_ITEM));
    init_text_info(&small_info, px(SMALL_FONT));
    for (int i = 0; i < NUM_MENU; i++) {
        label_set(&item_label[i], tr(NAMES[i]), is_small(i) ? &small_info : &item_info);
        char *svg = strdup(ICONS[i]);
        if (svg != NULL) {
            SDL_Rect r;
            int size = px(is_small(i) ? SMALL_ICON : ICON_SIZE);
            icon[i] = rasterize_svg(svg, size, size, &r);
            free(svg);
        }
    }
    for (int i = 0; i < NUM_SUB; i++) {
        label_set(&sub_label[i], tr(SUB_NAMES[i]), &small_info);
        char *svg = strdup(SUB_ICONS[i]);
        if (svg != NULL) {
            SDL_Rect r;
            sub_icon[i] = rasterize_svg(svg, px(SMALL_ICON), px(SMALL_ICON), &r);
            free(svg);
        }
    }
    card_size = (SDL_Rect) { 0, 0, panel_width() - 2 * px(ITEM_MARGIN), px(ITEM_HEIGHT) };
    SDL_Color card_color = { 0x31, 0x36, 0x3B, 0xFF };
    SDL_Color white = { 0xFF, 0xFF, 0xFF, 0xFF };
    int stroke = (px(STROKE) / 2) * 2;
    if (stroke < 2)
        stroke = 2;
    card = rounded_rect(card_size.w, card_size.h, px(ITEM_RADIUS), card_color, 0);
    fill = rounded_rect(card_size.w, card_size.h, px(ITEM_RADIUS), config.focus_color, 0);
    if (fill != NULL)
        SDL_SetTextureAlphaMod(fill, FILL_ALPHA);
    outline = rounded_rect(card_size.w, card_size.h, px(ITEM_RADIUS), white, stroke);
    if (outline != NULL)
        SDL_SetTextureColorMod(outline, config.focus_color.r, config.focus_color.g, config.focus_color.b);
    small_size = (SDL_Rect) { 0, 0, card_size.w, px(SMALL_HEIGHT) };
    small_card = rounded_rect(small_size.w, small_size.h, px(ITEM_RADIUS), card_color, 0);
    small_fill = rounded_rect(small_size.w, small_size.h, px(ITEM_RADIUS), config.focus_color, 0);
    if (small_fill != NULL)
        SDL_SetTextureAlphaMod(small_fill, FILL_ALPHA);
    small_outline = rounded_rect(small_size.w, small_size.h, px(ITEM_RADIUS), white, stroke);
    if (small_outline != NULL)
        SDL_SetTextureColorMod(small_outline, config.focus_color.r, config.focus_color.g, config.focus_color.b);
    int power_gap = px(ITEM_GAP);
    power_size = (SDL_Rect) { 0, 0, (card_size.w - (NUM_POWER - 1) * power_gap) / NUM_POWER, px(SMALL_HEIGHT) };
    power_card = rounded_rect(power_size.w, power_size.h, px(ITEM_RADIUS), card_color, 0);
    power_fill = rounded_rect(power_size.w, power_size.h, px(ITEM_RADIUS), config.focus_color, 0);
    if (power_fill != NULL)
        SDL_SetTextureAlphaMod(power_fill, FILL_ALPHA);
    power_outline = rounded_rect(power_size.w, power_size.h, px(ITEM_RADIUS), white, stroke);
    if (power_outline != NULL)
        SDL_SetTextureColorMod(power_outline, config.focus_color.r, config.focus_color.g, config.focus_color.b);
    for (int i = 0; i < NUM_POWER; i++) {
        char *svg = strdup(POWER_ICONS[i]);
        if (svg != NULL) {
            SDL_Rect r;
            power_icon[i] = rasterize_svg(svg, px(POWER_ICON), px(POWER_ICON), &r);
            free(svg);
        }
    }
    label_set(&confirm_title, tr("Are you sure?"), &item_info);
    label_set(&confirm_yes, tr("Yes"), &item_info);
    label_set(&confirm_no, tr("No"), &item_info);
    int cpad = px(CONFIRM_PAD);
    confirm_button_size = (SDL_Rect) { 0, 0, (px(CONFIRM_WIDTH) - 3 * cpad) / 2, px(CONFIRM_BUTTON) };
    confirm_box_size = (SDL_Rect) { 0, 0, px(CONFIRM_WIDTH), cpad + confirm_title.rect.h + cpad + confirm_button_size.h + cpad };
    SDL_Color box_color = { 0x24, 0x28, 0x2D, 0xFF };
    confirm_box = rounded_rect(confirm_box_size.w, confirm_box_size.h, px(ITEM_RADIUS) * 2, box_color, 0);
    confirm_card = rounded_rect(confirm_button_size.w, confirm_button_size.h, px(ITEM_RADIUS), card_color, 0);
    confirm_fill = rounded_rect(confirm_button_size.w, confirm_button_size.h, px(ITEM_RADIUS), config.focus_color, 0);
    if (confirm_fill != NULL)
        SDL_SetTextureAlphaMod(confirm_fill, FILL_ALPHA);
    confirm_outline = rounded_rect(confirm_button_size.w, confirm_button_size.h, px(ITEM_RADIUS), white, stroke);
    if (confirm_outline != NULL)
        SDL_SetTextureColorMod(confirm_outline, config.focus_color.r, config.focus_color.g, config.focus_color.b);
    sub_size = (SDL_Rect) { 0, 0, card_size.w - 2 * px(SUB_PAD), px(SMALL_HEIGHT) };
    sub_card = rounded_rect(sub_size.w, sub_size.h, px(ITEM_RADIUS), card_color, 0);
    sub_fill = rounded_rect(sub_size.w, sub_size.h, px(ITEM_RADIUS), config.focus_color, 0);
    if (sub_fill != NULL)
        SDL_SetTextureAlphaMod(sub_fill, FILL_ALPHA);
    sub_outline = rounded_rect(sub_size.w, sub_size.h, px(ITEM_RADIUS), white, stroke);
    if (sub_outline != NULL)
        SDL_SetTextureColorMod(sub_outline, config.focus_color.r, config.focus_color.g, config.focus_color.b);
    built_h = geo.screen_height;
    built = true;
}

bool sidemenu_open(void)
{
    if (!rows_enabled())
        return false;
    if (!open_flag) {
        open_flag = true;
        sound_menu_open();
        sub_open = false;
        power_focus = POWER_OFF;
        confirm_open = false;
        focus = MENU_HOME;
        glide_reset(&focus_glide);
    }
    return true;
}

void sidemenu_close(bool instantly)
{
    if (open_flag && !instantly)                // (instantly is only used for the settings page, which has its own opening sound)
        sound_menu_close();
    open_flag = false;
    sub_open = false;
    confirm_open = false;
    if (instantly)
        progress = 0.0F;
}

// The highlight is on the Settings button
bool sidemenu_on_settings(void)
{
    return open_flag && !confirm_open && !sub_open && focus == MENU_SETTINGS;
}

bool sidemenu_active(void)
{
    return open_flag;
}

void sidemenu_move(int dy)
{
    int step = dy < 0 ? -1 : 1;
    if (confirm_open)                           // Up and Down do nothing while the window is open
        return;
    if (sub_open) {
        int target = sub_focus + step;
        if (target >= 0 && target < sub_count())
            sub_focus = target;
        return;
    }
    for (int target = focus + step; target >= 0 && target <= MENU_POWER; target += step) {
        if (shown(target)) {
            focus = target;
            break;
        }
    }
}

static void open_sub(void)
{
    sub_open = true;
    sub_focus = 0;
    glide_reset(&sub_glide);
}

const char *sidemenu_activate(void)
{
    if (confirm_open) {                         // the answer to "Are you sure?"
        confirm_open = false;
        if (confirm_focus != 0)
            return NULL;
        sidemenu_close(false);
        return POWER_COMMANDS[confirm_item];
    }
    if (sub_open) {                             // a choice in the Backup menu: close everything and run it
        int entry = sub_entry(sub_focus);
        sub_open = false;
        sidemenu_close(false);
        return entry >= 0 ? config.side_menu_cmd[entry] : NULL;
    }
    if (focus == MENU_POWER && power_focus != POWER_SLEEP) {    // power off and restart ask first
        confirm_open = true;
        confirm_item = power_focus;
        confirm_focus = 1;
        return NULL;
    }
    if (focus == MENU_POWER) {                  // sleep: the launcher runs it
        sidemenu_close(false);
        return POWER_COMMANDS[power_focus];
    }
    if (focus == MENU_BACKUP) {
        open_sub();
        return NULL;
    }
    if (focus == MENU_HOME) {
        if (rows_apps_active())                 // Home from the list of apps: back to the rows
            rows_apps_close();
        sidemenu_close(false);
        return NULL;
    }
    sidemenu_close(focus == MENU_SETTINGS);     // the settings page has its own animation: do not slide over it
    return command_of(focus);
}

void sidemenu_back(void)
{
    if (confirm_open)
        confirm_open = false;
    else if (sub_open)
        sub_open = false;
    else
        sidemenu_close(false);
}

void sidemenu_left(void)
{
    if (confirm_open) {
        confirm_focus = 0;
        return;
    }
    if (focus == MENU_POWER && !sub_open) {
        if (power_focus > 0)
            power_focus--;
        return;
    }
    sub_open = false;
}

void sidemenu_right(void)
{
    if (confirm_open) {
        confirm_focus = 1;
        return;
    }
    if (focus == MENU_POWER && !sub_open && power_focus < NUM_POWER - 1) {      // Right moves along the row, and from the last button it closes the menu
        power_focus++;
        return;
    }
    if (!sub_open)
        sidemenu_close(false);
}

void sidemenu_update(void)
{
    Uint32 now = SDL_GetTicks();
    Uint32 passed = last_tick == 0 ? 0 : now - last_tick;
    last_tick = now != 0 ? now : 1;
    if (passed > 100)                           // a pause (the program was busy): do not jump
        passed = 100;
    if (config.side_menu_ms <= 0)
        progress = open_flag ? 1.0F : 0.0F;
    else {
        float step = (float) passed / (float) config.side_menu_ms;
        progress += open_flag ? step : -step;
        progress = progress < 0.0F ? 0.0F : progress > 1.0F ? 1.0F : progress;
    }
}

float sidemenu_home_alpha(void)
{
    return 1.0F - eased(progress);
}

// The wallpaper again, but made small and then stretched over the screen: that is the blur
static void draw_blurred_wallpaper(float alpha)
{
    int level = config.side_menu_blur > MAX_BLUR ? MAX_BLUR : config.side_menu_blur;
    if (level <= 0 || !wallpaper_enabled())
        return;
    float factor = 1.0F + (float) level * 1.5F;
    int w = (int) ((float) geo.screen_width / factor);
    int h = (int) ((float) geo.screen_height / factor);
    if (w < 16 || h < 16)
        return;
    if (blur_target != NULL && (blur_w != w || blur_h != h))
        destroy_texture(&blur_target);
    if (blur_target == NULL) {
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
        blur_target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, w, h);
        if (blur_target == NULL)
            return;
#if SDL_VERSION_ATLEAST(2, 0, 12)
        SDL_SetTextureScaleMode(blur_target, SDL_ScaleModeLinear);
#endif
        SDL_SetTextureBlendMode(blur_target, SDL_BLENDMODE_BLEND);
        blur_w = w;
        blur_h = h;
    }
    if (SDL_SetRenderTarget(renderer, blur_target) < 0)
        return;
    wallpaper_draw();
    SDL_SetRenderTarget(renderer, NULL);
    SDL_SetTextureAlphaMod(blur_target, (Uint8) (alpha * 255.0F));
    SDL_RenderCopy(renderer, blur_target, NULL, NULL);
}

void sidemenu_draw_backdrop(void)
{
    if (progress <= 0.0F)
        return;
    float e = eased(progress);
    draw_blurred_wallpaper(e);
    int dim = config.side_menu_dim_pct < 0 ? 0 : config.side_menu_dim_pct > 100 ? 100 : config.side_menu_dim_pct;
    if (dim > 0) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 0x0C, 0x0E, 0x12, (Uint8) (e * (float) dim * 255.0F / 100.0F));
        SDL_RenderFillRect(renderer, NULL);
    }
}

bool sidemenu_home_begin(void)
{
    return pop_begin(&home_pop);
}

void sidemenu_home_end(float alpha)
{
    if (SDL_GetRenderTarget(renderer) != home_pop.target)       // something drew to the screen meanwhile: leave this frame as it is
        return;
    pop_end(&home_pop, alpha, 0, 0, 1.0F, 0);
}

static void draw_label(const Label *label, int x, int y)
{
    if (label->texture == NULL)
        return;
    SDL_Rect to = { x, y, label->rect.w, label->rect.h };
    SDL_SetTextureAlphaMod(label->texture, 0xFF);
    SDL_RenderCopy(renderer, label->texture, NULL, &to);
}

void sidemenu_draw(void)
{
    if (progress <= 0.0F)
        return;
    if (!built || built_h != geo.screen_height)
        build();
    float e = eased(progress);
    int panel_w = panel_width();
    int x0 = -(int) ((1.0F - e) * (float) panel_w);
    int height = geo.screen_height;

    // The panel: a dark body with a lighter part on top for the time and date
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 0x29, 0x2D, 0x32, 0xFF);
    SDL_Rect body = { x0, 0, panel_w, height };
    SDL_RenderFillRect(renderer, &body);
    SDL_SetRenderDrawColor(renderer, 0x31, 0x36, 0x3B, 0xFF);
    SDL_Rect band = { x0, 0, panel_w, px(HEADER_HEIGHT) };
    SDL_RenderFillRect(renderer, &band);

    char time_text[64], date_text[64];
    header_clock_strings(time_text, sizeof(time_text), date_text, sizeof(date_text));
    if (strcmp(time_text, shown_time) != 0) {
        snprintf(shown_time, sizeof(shown_time), "%s", time_text);
        label_set(&time_label, time_text, &time_info);
    }
    if (strcmp(date_text, shown_date) != 0) {
        snprintf(shown_date, sizeof(shown_date), "%s", date_text);
        label_set(&date_label, date_text, &date_info);
    }
    int center = x0 + panel_w / 2;
    draw_label(&time_label, center - time_label.rect.w / 2, px(TIME_CENTER) - time_label.rect.h / 2);
    draw_label(&date_label, center - date_label.rect.w / 2, px(DATE_CENTER) - date_label.rect.h / 2);

    // The cards: Home and Search under the clock, Settings at the very bottom
    int card_x = x0 + px(ITEM_MARGIN);
    int ys[NUM_MENU + 1], hs[NUM_MENU + 1];
    for (int i = 0; i <= NUM_MENU; i++)
        hs[i] = is_small(i) ? small_size.h : card_size.h;
    ys[MENU_HOME] = px(ITEM_TOP);
    ys[MENU_APPS] = ys[MENU_HOME] + card_size.h + px(ITEM_GAP);
    ys[MENU_SEARCH] = ys[MENU_APPS] + card_size.h + px(ITEM_GAP);
    ys[MENU_POWER] = height - px(ITEM_MARGIN) - hs[MENU_POWER];             // the row of power buttons is at the very bottom
    ys[MENU_DESKTOP] = ys[MENU_POWER] - px(SMALL_GAP) - hs[MENU_DESKTOP];      // Return to Desktop sits right above it
    ys[MENU_SETTINGS] = ys[MENU_DESKTOP] - px(SMALL_GAP) - hs[MENU_SETTINGS];  // and Settings above that
    int above = ys[MENU_SETTINGS];              // the optional buttons stack upwards from Settings
    for (int i = MENU_UPDATE; i >= MENU_BACKUP; i--) {
        if (shown(i)) {
            above -= hs[i] + px(SMALL_GAP);
            ys[i] = above;
        }
    }
    int power_gap = px(ITEM_GAP);
    for (int pass = 0; pass < 2; pass++) {                      // pass 0: all the shadows, pass 1: the buttons on top of them
        for (int i = 0; i < NUM_MENU; i++) {
            if (!shown(i))
                continue;
            SDL_Rect r = { card_x, ys[i], card_size.w, hs[i] };
            SDL_Texture *t = is_small(i) ? small_card : card;
            if (t == NULL)
                continue;
            if (pass == 0)
                shadow_draw(t, NULL, &r, &config.shadow_menu_buttons);
            else
                SDL_RenderCopy(renderer, t, NULL, &r);
        }
        for (int k = 0; k < NUM_POWER && power_card != NULL; k++) {     // the three power buttons side by side
            SDL_Rect r = { card_x + k * (power_size.w + power_gap), ys[MENU_POWER], power_size.w, power_size.h };
            if (pass == 0)
                shadow_draw(power_card, NULL, &r, &config.shadow_menu_buttons);
            else
                SDL_RenderCopy(renderer, power_card, NULL, &r);
        }
    }
    bool small_focus = is_small(focus);
    SDL_Rect f = { card_x, glide_to(&focus_glide, ys[focus], config.submenu_focus_anim_ms), card_size.w, hs[focus] };
    SDL_Texture *focus_fill = small_focus ? small_fill : fill;
    SDL_Texture *focus_outline = small_focus ? small_outline : outline;
    if (focus == MENU_POWER) {                                  // the highlight is on one of the three
        f.x = card_x + power_focus * (power_size.w + power_gap);
        f.w = power_size.w;
        focus_fill = power_fill;
        focus_outline = power_outline;
    }
    if (focus_fill != NULL)
        SDL_RenderCopy(renderer, focus_fill, NULL, &f);
    if (focus_outline != NULL)
        SDL_RenderCopy(renderer, focus_outline, NULL, &f);
    for (int i = 0; i < NUM_MENU; i++) {
        if (!shown(i))
            continue;
        int inset = is_small(i) ? px(SMALL_ICON_INSET) : px(ICON_INSET);
        int label_inset = is_small(i) ? px(SMALL_LABEL_INSET) : px(LABEL_INSET);
        int icon_size = is_small(i) ? px(SMALL_ICON) : px(ICON_SIZE);
        if (icon[i] != NULL) {
            SDL_Rect r = { card_x + inset, ys[i] + (hs[i] - icon_size) / 2, icon_size, icon_size };
            SDL_RenderCopy(renderer, icon[i], NULL, &r);
        }
        draw_label(&item_label[i], card_x + label_inset, ys[i] + (hs[i] - item_label[i].rect.h) / 2);
    }

    int power_icon_size = px(POWER_ICON);
    for (int k = 0; k < NUM_POWER; k++) {
        if (power_icon[k] != NULL) {
            SDL_Rect r = { card_x + k * (power_size.w + power_gap) + (power_size.w - power_icon_size) / 2,
                           ys[MENU_POWER] + (power_size.h - power_icon_size) / 2, power_icon_size, power_icon_size };
            SDL_RenderCopy(renderer, power_icon[k], NULL, &r);
        }
    }

    // The Backup menu: a small panel with its buttons, directly above the Backup button
    int count = sub_count();
    if (sub_open && count > 0 && shown(MENU_BACKUP)) {
        int pad = px(SUB_PAD);
        int gap = px(SMALL_GAP);
        int box_w = card_size.w;
        int box_h = count * sub_size.h + (count - 1) * gap + 2 * pad;
        int box_x = card_x;
        int box_y = ys[MENU_BACKUP] - gap - box_h;
        if (box_y < 0)
            box_y = 0;
        if (sub_box != NULL && sub_box_h != box_h)
            destroy_texture(&sub_box);
        if (sub_box == NULL) {
            SDL_Color box_color = { 0x1E, 0x22, 0x26, 0xFF };
            sub_box = rounded_rect(box_w, box_h, px(ITEM_RADIUS) * 2, box_color, 0);
            if (sub_box != NULL)
                SDL_SetTextureAlphaMod(sub_box, BOX_ALPHA);
            sub_box_h = box_h;
        }
        SDL_Rect box = { box_x, box_y, box_w, box_h };
        if (sub_box != NULL)
            SDL_RenderCopy(renderer, sub_box, NULL, &box);
        int first_y = box_y + pad;
        int step = sub_size.h + gap;
        for (int k = 0; k < count && sub_card != NULL; k++) {
            SDL_Rect r = { box_x + pad, first_y + k * step, sub_size.w, sub_size.h };
            shadow_draw(sub_card, NULL, &r, &config.shadow_menu_buttons);
        }
        for (int k = 0; k < count; k++) {
            SDL_Rect r = { box_x + pad, first_y + k * step, sub_size.w, sub_size.h };
            if (sub_card != NULL)
                SDL_RenderCopy(renderer, sub_card, NULL, &r);
        }
        SDL_Rect sf = { box_x + pad, glide_to(&sub_glide, first_y + sub_focus * step, config.submenu_focus_anim_ms), sub_size.w, sub_size.h };
        if (sub_fill != NULL)
            SDL_RenderCopy(renderer, sub_fill, NULL, &sf);
        if (sub_outline != NULL)
            SDL_RenderCopy(renderer, sub_outline, NULL, &sf);
        int small_icon = px(SMALL_ICON);
        for (int k = 0; k < count; k++) {
            int entry = sub_entry(k);
            int y = first_y + k * step;
            if (sub_icon[entry] != NULL) {
                SDL_Rect r = { box_x + pad + px(SMALL_ICON_INSET), y + (sub_size.h - small_icon) / 2, small_icon, small_icon };
                SDL_RenderCopy(renderer, sub_icon[entry], NULL, &r);
            }
            draw_label(&sub_label[entry], box_x + pad + px(SMALL_LABEL_INSET), y + (sub_size.h - sub_label[entry].rect.h) / 2);
        }
    }

    // "Are you sure?" for power off and restart: a window in the middle of the screen, with the rest dimmed
    if (confirm_open) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 0x00, 0x00, 0x00, (Uint8) (e * CONFIRM_DIM));
        SDL_RenderFillRect(renderer, NULL);
        int cpad = px(CONFIRM_PAD);
        SDL_Rect box = { (geo.screen_width - confirm_box_size.w) / 2, (geo.screen_height - confirm_box_size.h) / 2,
                         confirm_box_size.w, confirm_box_size.h };
        if (confirm_box != NULL)
            SDL_RenderCopy(renderer, confirm_box, NULL, &box);
        draw_label(&confirm_title, box.x + (box.w - confirm_title.rect.w) / 2, box.y + cpad);
        int button_y = box.y + cpad + confirm_title.rect.h + cpad;
        const Label *answers[2] = { &confirm_yes, &confirm_no };
        for (int k = 0; k < 2 && confirm_card != NULL; k++) {
            SDL_Rect r = { box.x + cpad + k * (confirm_button_size.w + cpad), button_y, confirm_button_size.w, confirm_button_size.h };
            shadow_draw(confirm_card, NULL, &r, &config.shadow_confirm_buttons);
        }
        for (int k = 0; k < 2; k++) {
            SDL_Rect r = { box.x + cpad + k * (confirm_button_size.w + cpad), button_y, confirm_button_size.w, confirm_button_size.h };
            if (confirm_card != NULL)
                SDL_RenderCopy(renderer, confirm_card, NULL, &r);
            if (k == confirm_focus) {
                if (confirm_fill != NULL)
                    SDL_RenderCopy(renderer, confirm_fill, NULL, &r);
                if (confirm_outline != NULL)
                    SDL_RenderCopy(renderer, confirm_outline, NULL, &r);
            }
            draw_label(answers[k], r.x + (r.w - answers[k]->rect.w) / 2, r.y + (r.h - answers[k]->rect.h) / 2);
        }
    }
}

void sidemenu_free(void)
{
    free_textures();
    destroy_texture(&blur_target);
    pop_free(&home_pop);
}
