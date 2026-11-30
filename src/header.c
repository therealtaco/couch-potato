// Header: clock, date and a row of icon buttons at the top of the screen
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <time.h>
#include <math.h>
#include <SDL.h>
#include <SDL_ttf.h>
#include "launcher.h"
#include <launcher_config.h>
#include "util.h"
#include "image.h"
#include "clock.h"
#include "debug.h"
#include "platform/platform.h"
#include "rows.h"
#include "header.h"
#include "lang.h"
#include "weather.h"
#include "shadow.h"
#include "bt.h"
#include "glide.h"
#include "sound.h"

extern Config config;
extern Geometry geo;
extern SDL_Renderer *renderer;

// Layout constants. Everything is a fraction of the screen height, so the look
// scales to any resolution. Measured from a Plasma Bigscreen screenshot.
#define ICON_SIZE        0.0340F
#define BUTTON_PITCH     0.0735F   // distance between the centers of two buttons
#define BUTTON_PAD       0.0126F   // the focus ring is this much bigger than the icon, per side
#define RING_RADIUS      0.0100F
#define RING_OUTLINE     0.0040F
#define TIME_FONT        0.0360F
#define DATE_FONT        0.0265F
#define CLOCK_GAP        0.0250F   // space between the time and the date
#define CLOCK_STACK_GAP  0.0030F   // the same, when the date is under the time
#define DATE_ALPHA       215
#define ICON_ALPHA       235
#define SPLIT_CENTER_Y   0.1270F   // split layout: vertical center of the whole header
#define STACK_TOP_BUTTONS_Y  0.0700F   // stacked-top: buttons above, clock below
#define STACK_TOP_CLOCK_Y    0.1480F
#define STACK_BOTTOM_CLOCK_Y   0.0900F // stacked-bottom: clock above, buttons below
#define STACK_BOTTOM_BUTTONS_Y 0.1680F
#define MIN_FONT_SIZE    8
#define MAX_BUTTONS      16
#define DEFAULT_BUTTONS  "search,apps,edit,volume,bluetooth,network,settings,power"

// strftime has no portable "no leading zero" flag
#ifdef _WIN32
#define NO_PAD "#"
#else
#define NO_PAD "-"
#endif
#define FORMAT_TIME_12 "%" NO_PAD "I:%M %p"
#define FORMAT_TIME_24 "%H:%M"
// The date, without the weekday (it is put in front when the config says IncludeWeekday=true)
#define DATE_BIG    "%B %" NO_PAD "d, %Y"
#define DATE_LITTLE "%" NO_PAD "d %B %Y"
#define DATE_MDY    "%" NO_PAD "m/%" NO_PAD "d/%Y"
#define DATE_DMY    "%" NO_PAD "d/%" NO_PAD "m/%Y"
#define DATE_YMD    "%Y-%m-%d"

// Icons, drawn as SVG so no image files are needed. They are all white 24x24 shapes.
static const struct {
    const char *id;
    const char *svg;
} icons[] = {
    { "search",
      "<svg viewBox=\"0 0 24 24\"><circle cx=\"10.5\" cy=\"10.5\" r=\"6.6\" fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\"/>"
      "<line x1=\"15.6\" y1=\"15.6\" x2=\"21.2\" y2=\"21.2\" stroke=\"#FFFFFF\" stroke-width=\"2.2\" stroke-linecap=\"round\"/></svg>" },
    { "apps",
      "<svg viewBox=\"0 0 24 24\"><g fill=\"#FFFFFF\">"
      "<circle cx=\"5\" cy=\"5\" r=\"1.8\"/><circle cx=\"12\" cy=\"5\" r=\"1.8\"/><circle cx=\"19\" cy=\"5\" r=\"1.8\"/>"
      "<circle cx=\"5\" cy=\"12\" r=\"1.8\"/><circle cx=\"12\" cy=\"12\" r=\"1.8\"/><circle cx=\"19\" cy=\"12\" r=\"1.8\"/>"
      "<circle cx=\"5\" cy=\"19\" r=\"1.8\"/><circle cx=\"12\" cy=\"19\" r=\"1.8\"/><circle cx=\"19\" cy=\"19\" r=\"1.8\"/></g></svg>" },
    { "edit",
      "<svg viewBox=\"0 0 24 24\"><path d=\"M3.5 20.5 L4.4 15.8 L16.4 3.8 Q17.4 2.8 18.4 3.8 L20.2 5.6 Q21.2 6.6 20.2 7.6 L8.2 19.6 Z\" "
      "fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.9\" stroke-linejoin=\"round\"/>"
      "<line x1=\"14.2\" y1=\"6\" x2=\"18\" y2=\"9.8\" stroke=\"#FFFFFF\" stroke-width=\"1.9\"/></svg>" },
    { "volume",
      "<svg viewBox=\"0 0 24 24\"><path d=\"M2.5 9 H6.5 L11.5 4.5 V19.5 L6.5 15 H2.5 Z\" fill=\"#FFFFFF\" stroke=\"#FFFFFF\" stroke-width=\"1\" stroke-linejoin=\"round\"/>"
      "<path d=\"M15 8.8 Q17.4 12 15 15.2\" fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\"/>"
      "<path d=\"M18.2 5.8 Q22.6 12 18.2 18.2\" fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\"/></svg>" },
    { "network",
      "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\">"
      "<path d=\"M2.2 9 A14.2 14.2 0 0 1 21.8 9\"/><path d=\"M5.6 12.4 A9.4 9.4 0 0 1 18.4 12.4\"/>"
      "<path d=\"M8.9 15.7 A4.7 4.7 0 0 1 15.1 15.7\"/></g><circle cx=\"12\" cy=\"19.4\" r=\"1.7\" fill=\"#FFFFFF\"/></svg>" },
    { "bluetooth",      // the Bluetooth rune
      "<svg viewBox=\"0 0 24 24\"><path d=\"M6.5 7.5 L17 16.5 L12 21.5 V2.5 L17 7.5 L6.5 16.5\" fill=\"none\" stroke=\"#FFFFFF\" "
      "stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/></svg>" },
    { "wallpaper",      // a picture
      "<svg viewBox=\"0 0 24 24\"><rect x=\"3\" y=\"4.5\" width=\"18\" height=\"15\" rx=\"2.2\" fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.9\"/>"
      "<circle cx=\"8.6\" cy=\"9.6\" r=\"1.7\" fill=\"#FFFFFF\"/><path d=\"M3.8 17.2 L9.2 12.4 L13 15.6 L16.2 12.8 L20.2 16.6\" fill=\"none\" "
      "stroke=\"#FFFFFF\" stroke-width=\"1.9\" stroke-linejoin=\"round\" stroke-linecap=\"round\"/></svg>" },
    { "settings",       // a gear
      "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.9\" stroke-linejoin=\"round\">"
      "<path d=\"M10.2 2.8 H13.8 L14.4 5.3 L16.6 6.5 L19 5.7 L20.8 8.8 L18.9 10.5 V13.5 L20.8 15.2 L19 18.3 L16.6 17.5 L14.4 18.7 L13.8 21.2 H10.2 L9.6 18.7 L7.4 17.5 L5 18.3 L3.2 15.2 L5.1 13.5 V10.5 L3.2 8.8 L5 5.7 L7.4 6.5 L9.6 5.3 Z\"/>"
      "<circle cx=\"12\" cy=\"12\" r=\"3.3\"/></g></svg>" },
    { "power",
      "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\">"
      "<path d=\"M7.3 5.8 A8.6 8.6 0 1 0 16.7 5.8\"/><line x1=\"12\" y1=\"2.6\" x2=\"12\" y2=\"11.6\"/></g></svg>" }
};
#define NUM_ICONS (sizeof(icons) / sizeof(icons[0]))

typedef struct {
    const char  *id;
    const char  *cmd;        // command from the config, NULL if none was given
    SDL_Texture *texture;
    SDL_Rect    rect;
} Button;

static bool active = false;
static Button buttons[MAX_BUTTONS];
static int num_buttons = 0;
static bool focused = false;       // true while the keyboard focus is in the header
static int focus_index = 0;
static Glide ring_x, ring_y;       // where the focus ring is drawn: it glides from button to button

static SDL_Color text_color = { 0xFF, 0xFF, 0xFF, 0xFF };
static TextInfo time_info;
static TextInfo date_info;
static SDL_Texture *time_texture = NULL;
static SDL_Texture *date_texture = NULL;
static SDL_Rect time_rect;
static SDL_Rect date_rect;
static SDL_Texture *ring_texture = NULL;
static SDL_Rect ring_size;
static time_t last_minute = -1;
static const char *time_format = FORMAT_TIME_12;
static char date_format[64] = "%A, " DATE_BIG;

static int clock_center_y = 0;
static bool clock_align_right = false;
static int bottom_edge = 0;
static int base_bottom_edge = 0;     // the bottom edge without the weather widget
static int buttons_y = 0;
static bool buttons_on_right = false;

// Convert a fraction of the screen height to pixels
static int px(float fraction)
{
    return (int) (fraction * (float) geo.screen_height + 0.5F);
}

static int margin_x(void)
{
    return (int) (LAYOUT_SIDE_MARGIN * (float) geo.screen_width + 0.5F);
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
        .oversize_mode = OVERSIZE_NONE
    };
    load_font(info, FILENAME_DEFAULT_FONT);
}

// Put the time and date on the screen, according to the layout
static void position_clock(void)
{
    if (config.header_clock_stacked) {
        // The time on top, the date under it. Both line up on the screen edge the clock sits at.
        int gap = date_texture != NULL ? px(CLOCK_STACK_GAP) : 0;
        int date_w = date_texture != NULL ? date_rect.w : 0;
        int block_w = time_rect.w > date_w ? time_rect.w : date_w;
        int block_h = time_rect.h + (date_texture != NULL ? gap + date_rect.h : 0);
        int left = clock_align_right ? geo.screen_width - margin_x() - block_w : margin_x();
        int top = clock_center_y - block_h / 2;
        time_rect.x = clock_align_right ? left + block_w - time_rect.w : left;
        time_rect.y = top;
        date_rect.x = clock_align_right ? left + block_w - date_w : left;
        date_rect.y = top + time_rect.h + gap;
        return;
    }

    int block_width = time_rect.w;
    if (date_texture != NULL)
        block_width += px(CLOCK_GAP) + date_rect.w;

    int x = margin_x();
    if (clock_align_right)
        x = geo.screen_width - margin_x() - block_width;

    time_rect.x = x;
    time_rect.y = clock_center_y - time_rect.h / 2;
    date_rect.x = x + time_rect.w + px(CLOCK_GAP);
    date_rect.y = clock_center_y - date_rect.h / 2;
}

// The time and date as text, the way the header shows them (used by the clock screensaver)
void header_clock_strings(char *time_out, size_t time_size, char *date_out, size_t date_size)
{
    time_out[0] = '\0';
    date_out[0] = '\0';
    time_t now = time(NULL);
    struct tm *info = localtime(&now);
    if (info == NULL)
        return;
    strftime(time_out, time_size, time_format, info);
    lang_strftime(date_out, date_size, date_format, info);
}

// Re-render the time and date. Called every frame, but only does work once a minute.
static void refresh_clock(bool force)
{
    time_t now = time(NULL);
    if (!force && now / 60 == last_minute)
        return;
    last_minute = now / 60;
    struct tm *info = localtime(&now);
    if (info == NULL)
        return;

    char time_string[64];
    char date_string[128];
    strftime(time_string, sizeof(time_string), time_format, info);
    lang_strftime(date_string, sizeof(date_string), date_format, info);

    if (time_texture != NULL)
        SDL_DestroyTexture(time_texture);
    time_texture = render_text_texture(time_string, &time_info, &time_rect, NULL);
    if (date_texture != NULL) {
        SDL_DestroyTexture(date_texture);
        date_texture = NULL;
    }
    if (config.header_show_date) {
        date_texture = render_text_texture(date_string, &date_info, &date_rect, NULL);
        if (date_texture != NULL)
            SDL_SetTextureAlphaMod(date_texture, (Uint8) DATE_ALPHA);
    }
    position_clock();
}

static void layout_buttons(int center_y, bool align_right)
{
    int icon = px(ICON_SIZE);
    int pitch = px(BUTTON_PITCH);
    for (int i = 0; i < num_buttons; i++) {
        int center_x;
        if (align_right)
            center_x = geo.screen_width - margin_x() - icon / 2 - (num_buttons - 1 - i) * pitch;
        else
            center_x = margin_x() + icon / 2 + i * pitch;
        buttons[i].rect = (SDL_Rect) { center_x - icon / 2, center_y - icon / 2, icon, icon };
    }
}

// Find the command the config assigned to a button, or NULL
static const char *find_command(const char *id)
{
    for (size_t i = 0; i < config.num_header_cmds; i++) {
        if (MATCH(config.header_cmd_ids[i], id))
            return config.header_cmds[i];
    }
    return NULL;
}

// Buttons that have no command in the config still do their job
static const char *default_command(const char *id)
{
    if (MATCH(id, "apps"))
        return ":apps";
    if (MATCH(id, "search"))
        return ":search";
    if (MATCH(id, "edit"))
        return ":edit";
    if (MATCH(id, "settings"))
        return ":settings";
    if (MATCH(id, "bluetooth"))
        return ":panel bluetooth";
    if (MATCH(id, "wallpaper"))
        return ":settings wallpaper";
    return NULL;
}

// The color of a header icon: its own ButtonColor.<name>, else ButtonColor, else white
static SDL_Color icon_color(const char *id)
{
    for (size_t i = 0; i < config.num_header_colors; i++) {
        if (MATCH(config.header_color_ids[i], id))
            return config.header_colors[i];
    }
    return config.header_icon_color;
}

static void add_button(const char *id)
{
    if (num_buttons >= MAX_BUTTONS) {
        log_error("Too many header buttons, ignoring '%s'", id);
        return;
    }
    for (size_t i = 0; i < NUM_ICONS; i++) {
        if (!MATCH(icons[i].id, id))
            continue;
        if (MATCH(id, "bluetooth") && !bt_available()) {      // no bluetoothctl on this computer: no button
            log_debug("No bluetoothctl found, the Bluetooth button is left out");
            return;
        }

        // The SVG parser edits the text it is given, so it needs its own copy
        char *svg = strdup(icons[i].svg);
        if (svg == NULL)
            return;
        // The icons are drawn in white: swap that for the chosen color (same length, so it fits in place)
        SDL_Color color = icon_color(id);
        char hex[8];
        snprintf(hex, sizeof(hex), "#%02X%02X%02X", color.r, color.g, color.b);
        for (char *at = strstr(svg, "#FFFFFF"); at != NULL; at = strstr(at + 7, "#FFFFFF"))
            memcpy(at, hex, 7);
        SDL_Rect rect;
        SDL_Texture *texture = rasterize_svg(svg, px(ICON_SIZE), px(ICON_SIZE), &rect);
        free(svg);
        if (texture == NULL)
            return;
        SDL_SetTextureAlphaMod(texture, (Uint8) ICON_ALPHA);
        buttons[num_buttons] = (Button) {
            .id = icons[i].id,
            .cmd = find_command(id) != NULL ? find_command(id) : default_command(id),
            .texture = texture
        };
        num_buttons++;
        return;
    }
    log_error("Unknown header button '%s'. Available: search, apps, edit, volume, bluetooth, wallpaper, network, settings, power", id);
}

// The buttons that are shown, as the comma separated list from the config (or the standard one)
const char *header_buttons_text(void)
{
    return config.header_buttons != NULL ? config.header_buttons : DEFAULT_BUTTONS;
}

bool header_enabled(void)
{
    return active;
}

// The weather widget sits under the icons, or under the clock if it is on the clock's side
void header_place_weather(void)
{
    // Spacing= in [Weather] is in pixels for a 1080-high screen: on other screens it is scaled to match
    int gap = (int) lroundf((float) config.weather_spacing * (float) geo.screen_height / 1080.0F);
    bottom_edge = base_bottom_edge;
    if (!weather_enabled())
        return;
    bool right = weather_on_right();
    int top = 0;
    if (num_buttons > 0 && buttons_on_right == right)
        top = buttons_y + px(ICON_SIZE) / 2 + px(BUTTON_PAD) + gap;
    if (config.header_show_clock && clock_align_right == right && time_texture != NULL) {
        int clock_bottom = date_texture != NULL && date_rect.y + date_rect.h > time_rect.y + time_rect.h ?
            date_rect.y + date_rect.h : time_rect.y + time_rect.h;
        if (clock_bottom + gap > top)
            top = clock_bottom + gap;
    }
    if (top == 0)
        top = buttons_y + px(ICON_SIZE) / 2 + px(BUTTON_PAD) + gap;
    weather_set_top(top);
    // Page titles start 0.02 below the header's bottom edge, so a little of the widget may reach into that gap
    int needed = top + weather_height() - px(0.02F);
    if (needed > bottom_edge)
        bottom_edge = needed;
}

int header_bottom(void)
{
    return bottom_edge;
}

// The same Spacing= of [Weather] that sets the gap above the widget also sets the gap below it, before a page title
int header_weather_gap(void)
{
    if (!weather_enabled() || config.weather_spacing <= 0)
        return 0;
    return (int) lroundf((float) config.weather_spacing * (float) geo.screen_height / 1080.0F);
}

// The strftime text for a date format (without the weekday)
static const char *date_pattern(DateFormat df)
{
    switch (df) {
        case FORMAT_DATE_LITTLE: return DATE_LITTLE;
        case FORMAT_DATE_MDY:    return DATE_MDY;
        case FORMAT_DATE_DMY:    return DATE_DMY;
        case FORMAT_DATE_YMD:    return DATE_YMD;
        case FORMAT_DATE_BIG:
        default:                 return DATE_BIG;
    }
}

// Work out the time and date formats from the config ("Auto" follows the region, like the old clock did),
// and show them. Called at the start and whenever the settings page changes a format.
void header_apply_formats(void)
{
    TimeFormat tf = config.clock_time_format;
    DateFormat df = config.clock_date_format;
    if (tf == FORMAT_TIME_AUTO || df == FORMAT_DATE_AUTO) {
        char region[3];
        memset(region, '\0', sizeof(region));
        get_region(region);
        if (tf == FORMAT_TIME_AUTO)
            tf = get_time_format(region);
        if (df == FORMAT_DATE_AUTO)
            df = get_date_format(region);
    }
    time_format = (tf == FORMAT_TIME_24HR) ? FORMAT_TIME_24 : FORMAT_TIME_12;
    snprintf(date_format, sizeof(date_format), "%s%s", config.clock_include_weekday ? "%A, " : "", date_pattern(df));
    if (active && config.header_show_clock)
        refresh_clock(true);
}

// Today's date written in the given format (for showing examples on the settings page)
void header_date_example(DateFormat df, char *out, size_t size)
{
    time_t now = time(NULL);
    struct tm *info = localtime(&now);
    out[0] = '\0';
    if (info != NULL)
        lang_strftime(out, size, date_pattern(df), info);
}

void header_init(void)
{
    header_apply_formats();

    // Decide where everything goes
    int buttons_center_y;
    bool buttons_align_right;
    bool side_right = (config.header_side == ALIGNMENT_RIGHT);
    switch (config.header_layout) {
        case HEADER_STACKED_TOP:
            buttons_center_y = px(STACK_TOP_BUTTONS_Y);
            clock_center_y = px(STACK_TOP_CLOCK_Y);
            clock_align_right = side_right;
            buttons_align_right = side_right;
            break;
        case HEADER_STACKED_BOTTOM:
            clock_center_y = px(STACK_BOTTOM_CLOCK_Y);
            buttons_center_y = px(STACK_BOTTOM_BUTTONS_Y);
            clock_align_right = side_right;
            buttons_align_right = side_right;
            break;
        case HEADER_SPLIT:
        default:
            clock_center_y = px(SPLIT_CENTER_Y);
            buttons_center_y = clock_center_y;
            clock_align_right = side_right;
            buttons_align_right = !side_right;
            break;
    }

    // Buttons: a comma separated list of icon names
    char *list = strdup(config.header_buttons != NULL ? config.header_buttons : DEFAULT_BUTTONS);
    if (list != NULL) {
        for (char *token = strtok(list, ", "); token != NULL; token = strtok(NULL, ", "))
            add_button(token);
        free(list);
    }
    layout_buttons(buttons_center_y, buttons_align_right);
    buttons_y = buttons_center_y;
    buttons_on_right = buttons_align_right;

    // Focus ring
    int pad = px(BUTTON_PAD);
    int outline = (px(RING_OUTLINE) / 2) * 2;
    if (outline < 2)
        outline = 2;
    ring_size = (SDL_Rect) { 0, 0, px(ICON_SIZE) + 2 * pad, px(ICON_SIZE) + 2 * pad };
    ring_texture = rounded_rect(ring_size.w, ring_size.h, px(RING_RADIUS), config.focus_color, outline);

    // Clock
    bottom_edge = 0;
    if (config.header_show_clock) {
        init_text_info(&time_info, px(TIME_FONT));
        init_text_info(&date_info, px(DATE_FONT));
        refresh_clock(true);
        if (time_texture != NULL && time_rect.y + time_rect.h > bottom_edge)
            bottom_edge = time_rect.y + time_rect.h;
        if (date_texture != NULL && date_rect.y + date_rect.h > bottom_edge)
            bottom_edge = date_rect.y + date_rect.h;
    }
    for (int i = 0; i < num_buttons; i++) {
        int bottom = buttons[i].rect.y + buttons[i].rect.h + pad;
        if (bottom > bottom_edge)
            bottom_edge = bottom;
    }

    base_bottom_edge = bottom_edge;
    weather_init();
    header_place_weather();

    active = true;
    log_debug("Header: %i button(s), layout %i, clock on the %s, bottom edge at y=%i",
        num_buttons, (int) config.header_layout, side_right ? "right" : "left", bottom_edge);
}

bool header_has_focus(void)
{
    return active && focused;
}

// Move the keyboard focus into (or out of) the header. Returns false if there are no buttons to focus.
bool header_set_focus(bool focus)
{
    if (!active)
        return false;
    if (focus && num_buttons == 0)
        return false;
    if (focused != focus)
        sound_navigate();
    focused = focus;
    return true;
}

void header_move(int dx)
{
    if (!header_has_focus())
        return;
    int target = focus_index + dx;
    if (target >= 0 && target < num_buttons) {
        focus_index = target;
        if (dx != 0)
            sound_navigate();
    }
}

bool header_at_left(void)
{
    return header_has_focus() && focus_index == 0;
}

// The command of the focused button, or NULL if it has none
const char *header_current_cmd(void)
{
    if (!header_has_focus())
        return NULL;
    if (buttons[focus_index].cmd == NULL)
        log_debug("Header button '%s' has no command in the config (add Button.%s=... to [Header])",
            buttons[focus_index].id, buttons[focus_index].id);
    return buttons[focus_index].cmd;
}

void header_draw(void)
{
    if (!active)
        return;

    if (config.header_show_clock) {
        refresh_clock(false);
        if (time_texture != NULL) {
            shadow_draw(time_texture, NULL, &time_rect, &config.shadow_clock);
            SDL_RenderCopy(renderer, time_texture, NULL, &time_rect);
        }
        if (date_texture != NULL) {
            shadow_draw(date_texture, NULL, &date_rect, &config.shadow_clock);
            SDL_RenderCopy(renderer, date_texture, NULL, &date_rect);
        }
    }

    weather_draw();

    for (int i = 0; i < num_buttons; i++) {
        shadow_draw(buttons[i].texture, NULL, &buttons[i].rect, &config.shadow_header_icons);
        SDL_RenderCopy(renderer, buttons[i].texture, NULL, &buttons[i].rect);
        if (focused && i == focus_index && ring_texture != NULL) {
            int pad = (ring_size.w - buttons[i].rect.w) / 2;
            SDL_Rect ring = { glide_to(&ring_x, buttons[i].rect.x - pad, config.header_focus_anim_ms),
                              glide_to(&ring_y, buttons[i].rect.y - pad, config.header_focus_anim_ms), ring_size.w, ring_size.h };
            SDL_RenderCopy(renderer, ring_texture, NULL, &ring);
        }
    }
}
