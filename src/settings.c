// The settings page: see settings.h
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdbool.h>
#include <time.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#include <SDL.h>
#include <SDL_ttf.h>
#include "launcher.h"
#include "shadow.h"
#include <launcher_config.h>
#include "util.h"
#include "image.h"
#include "debug.h"
#include "rows.h"
#include "header.h"
#include "weather.h"
#include "confwrite.h"
#include "lang.h"
#include "settings.h"
#include "glide.h"
#include "pop.h"
#include "panel.h"
#include "audio.h"
#include "music.h"
#include "sound.h"
#include "bt.h"
#include "net.h"
#include "nord.h"
#include "wallpaper.h"

extern Config config;
extern Geometry geo;
extern SDL_Renderer *renderer;

// Layout constants: fractions of the screen height, like everywhere else, so it looks the same at any size
#define FONT_TITLE        0.0480F
#define FONT_LABEL        0.0300F
#define FONT_VALUE        0.0285F
#define FONT_LIST         0.0290F
#define FONT_HINT         0.0235F
#define FONT_SUB          0.0240F   // the value under a setting's name
#define HOME_FONT_LABEL   0.0215F   // the small "Show Icon on Home Page" button has smaller text
#define TITLE_TO_ROWS     0.0420F   // the title -> the first setting
#define ROW_HEIGHT        0.1200F
#define HOME_ROW_HEIGHT   0.0760F   // "Show Icon on Home Page" is a smaller button than the other settings
#define ROW_GAP           0.0120F
#define ROW_LINE_GAP      0.0080F   // between a setting's name and its value
#define ROW_PAD_X         0.0340F   // inside a setting row, left and right
#define ROW_RADIUS        0.0060F
#define PILL_STROKE       0.0040F
#define PILL_FILL_ALPHA   60
#define DOT_SIZE          0.0290F   // the little color circle in front of a color name
#define DOT_GAP           0.0150F
#define LIST_ITEM_HEIGHT  0.0640F
#define LIST_VISIBLE      8
#define POPUP_PAD         0.0280F
#define POPUP_GAP         0.0200F   // under the popup's title
#define POPUP_WIDTH       1.0000F   // as a fraction of the screen height (never wider than the screen)
#define POPUP_RADIUS      0.0080F
#define SWATCH_SIZE       0.0580F
#define SWATCH_GAP        0.0170F
#define SWATCH_RING_PAD   0.0090F
#define HINT_BOTTOM       0.0500F   // distance from the bottom of the screen
#define STATUS_MS         4000
#define MIN_FONT_SIZE     8
#define MAX_ITEMS         600
#define SIDEBAR_FRACTION  0.2700F   // of the panel's width
#define PANEL_PAD         0.0300F
#define SIDE_ITEM_HEIGHT  0.0680F
#define SIDE_ITEM_GAP     0.0050F
#define SIDE_ICON_SIZE    0.0340F
#define SIDE_ICON_GAP     0.0170F   // between a category's icon and its name
#define SLIDER_WIDTH      0.3000F   // the volume bar, as a fraction of the screen height
#define SLIDER_HEIGHT     0.0110F
#define GRAPH_WIDTH_SHARE 0.4000F   // the traffic graph takes this share of a setting's width
#define GRAPH_MARGIN      0.0200F   // above and below a graph, inside its card
#define GRAPH_SECONDS     60        // how much history a graph shows (one sample per second)
#define GRAPH_MIN_SCALE   (128.0 * 1024.0)   // bytes per second: a graph never zooms in closer than this
#define AUDIO_REFRESH_MS  3000
#define NET_REFRESH_MS    10000
#define BT_REFRESH_MS     8000
#define VPN_REFRESH_MS    8000
#define VOLUME_STEP       5

// The settings, grouped by category: each category's settings follow one another
typedef enum {
    ITEM_AUDIO_DEVICE,
    ITEM_AUDIO_VOLUME,
    ITEM_AUDIO_SOUNDS,
    ITEM_AUDIO_APPVOL,
    ITEM_AUDIO_HOME,
    ITEM_BT_POWER,
    ITEM_BT_DEVICES,
    ITEM_BT_SCAN,
    ITEM_BT_HOME,
    ITEM_WP_BLUR,
    ITEM_WP_DIM_TOP,
    ITEM_WP_DIM_BOTTOM,
    ITEM_WP_DIM_START,
    ITEM_WP_DIM_END,
    ITEM_WP_HOME,
    ITEM_NET_ADAPTER,
    ITEM_NET_IP,
    ITEM_NET_DOWN,
    ITEM_NET_UP,
    ITEM_NET_VPN,
    ITEM_NET_HOME,
    ITEM_CLOCK,
    ITEM_DATE,
    ITEM_CLOCK_LAYOUT,
    ITEM_CLOCK_SIDE,
    ITEM_WEATHER_SIDE,
    ITEM_WEATHER_UNIT,
    ITEM_LANGUAGE,
    ITEM_TIMEZONE,
    ITEM_FONT,
    ITEM_TEXT_COLOR,
    ITEM_ACCENT_COLOR,
    NUM_ITEMS
} Item;

static const char *const ITEM_NAMES[NUM_ITEMS] = {
    "Playback Device", "System Volume", "App Sounds", "App Volume", "Show Icon on Home Page",
    "Bluetooth", "Devices", "Add New Device", "Show Icon on Home Page",
    "Blur", "Darkness at the Top", "Darkness at the Bottom", "Darkening Starts At", "Darkening Ends At", "Show Icon on Home Page",
    "Adapter", "IP Address", "Download", "Upload", "VPN Status", "Show Icon on Home Page",
    "Clock Format", "Date Format", "Clock Layout", "Clock Position", "Weather Position", "Temperature Unit",
    "Language", "Time Zone", "Font",
    "Text Color", "Accent Color"
};

typedef struct {
    const char *name;
    const char *button;     // the home screen button of this category (NULL: it has none)
    Item first;
    int count;
} Category;

static const Category CATEGORIES[] = {
    { "Language & Region", NULL,        ITEM_LANGUAGE,     3 },
    { "Clock & Weather",   NULL,        ITEM_CLOCK,        6 },
    { "Appearance",        NULL,        ITEM_TEXT_COLOR,   2 },
    { "Wallpaper",         "wallpaper", ITEM_WP_BLUR,      6 },
    { "Audio",             "volume",    ITEM_AUDIO_DEVICE, 5 },
    { "Bluetooth",         "bluetooth", ITEM_BT_POWER,     4 },
    { "Network",           "network",   ITEM_NET_ADAPTER,  6 }
};
#define NUM_CATEGORIES ((int) (sizeof(CATEGORIES) / sizeof(CATEGORIES[0])))
enum { CAT_LANGUAGE, CAT_CLOCK, CAT_APPEARANCE, CAT_WALLPAPER, CAT_AUDIO, CAT_BLUETOOTH, CAT_NETWORK };   // the order of CATEGORIES

// Is this setting the "Show Icon on Home Page" button at the bottom of a category?
static bool is_home_item(int item)
{
    for (int c = 0; c < NUM_CATEGORIES; c++) {
        if (CATEGORIES[c].button != NULL && item == (int) CATEGORIES[c].first + CATEGORIES[c].count - 1)
            return true;
    }
    return false;
}

// The order the home screen buttons are in when one is switched on again
static const char *const BUTTON_ORDER[] = { "search", "apps", "edit", "volume", "bluetooth", "display", "wallpaper", "network", "settings", "power" };

// The icons in front of the categories (white 24x24 shapes, same as the home screen buttons)
static const char *const CATEGORY_ICONS[] = {
    // Language & Region (a globe)
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.9\" stroke-linecap=\"round\">"
    "<circle cx=\"12\" cy=\"12\" r=\"9\"/><ellipse cx=\"12\" cy=\"12\" rx=\"4\" ry=\"9\"/>"
    "<line x1=\"3\" y1=\"12\" x2=\"21\" y2=\"12\"/></g></svg>",
    // Clock & Weather
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"
    "<circle cx=\"12\" cy=\"12\" r=\"9\"/><path d=\"M12 6.5 V12 L15.8 14.4\"/></g></svg>",
    // Appearance (a half-filled circle)
    "<svg viewBox=\"0 0 24 24\"><circle cx=\"12\" cy=\"12\" r=\"9\" fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\"/>"
    "<path d=\"M12 3 A9 9 0 0 1 12 21 Z\" fill=\"#FFFFFF\"/></svg>",
    // Wallpaper
    "<svg viewBox=\"0 0 24 24\"><rect x=\"3\" y=\"4.5\" width=\"18\" height=\"15\" rx=\"2.2\" fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"1.9\"/>"
    "<circle cx=\"8.6\" cy=\"9.6\" r=\"1.7\" fill=\"#FFFFFF\"/><path d=\"M3.8 17.2 L9.2 12.4 L13 15.6 L16.2 12.8 L20.2 16.6\" fill=\"none\" "
    "stroke=\"#FFFFFF\" stroke-width=\"1.9\" stroke-linejoin=\"round\" stroke-linecap=\"round\"/></svg>",
    // Audio
    "<svg viewBox=\"0 0 24 24\"><path d=\"M2.5 9 H6.5 L11.5 4.5 V19.5 L6.5 15 H2.5 Z\" fill=\"#FFFFFF\" stroke=\"#FFFFFF\" stroke-width=\"1\" stroke-linejoin=\"round\"/>"
    "<path d=\"M15 8.8 Q17.4 12 15 15.2\" fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\"/>"
    "<path d=\"M18.2 5.8 Q22.6 12 18.2 18.2\" fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\"/></svg>",
    // Bluetooth
    "<svg viewBox=\"0 0 24 24\"><path d=\"M6.5 7.5 L17 16.5 L12 21.5 V2.5 L17 7.5 L6.5 16.5\" fill=\"none\" stroke=\"#FFFFFF\" "
    "stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/></svg>",
    // Network
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\">"
    "<path d=\"M2.2 9 A14.2 14.2 0 0 1 21.8 9\"/><path d=\"M5.6 12.4 A9.4 9.4 0 0 1 18.4 12.4\"/>"
    "<path d=\"M8.9 15.7 A4.7 4.7 0 0 1 15.1 15.7\"/></g><circle cx=\"12\" cy=\"19.4\" r=\"1.7\" fill=\"#FFFFFF\"/></svg>"
};

typedef enum { MODE_PAGE, MODE_LIST, MODE_SWATCH } Mode;
typedef enum { LIST_LANGUAGE, LIST_REGION, LIST_CITY, LIST_CLOCK, LIST_DATE, LIST_LAYOUT, LIST_SIDE, LIST_WEATHER_SIDE, LIST_WEATHER_UNIT, LIST_BLUR, LIST_DIM, LIST_AUDIO_DEVICE, LIST_BT_DEVICE, LIST_FONT } ListKind;

typedef struct {
    SDL_Texture *texture;
    SDL_Rect    rect;
} Label;

typedef struct {
    Label label;
    char  *value;           // what is applied when this item is chosen
} ListItem;

typedef struct {
    const char    *name;
    unsigned char r, g, b;
} Swatch;

// The colors on offer. Anything else can still be written into config.ini by hand (it shows as "Custom").
static const Swatch TEXT_SWATCHES[] = {
    { "White", 0xFF, 0xFF, 0xFF }, { "Light Gray", 0xC8, 0xC8, 0xC8 }, { "Gray", 0x8A, 0x8A, 0x8A },
    { "Dark Gray", 0x4A, 0x4A, 0x4A }, { "Black", 0x00, 0x00, 0x00 }, { "Red", 0xE5, 0x39, 0x35 },
    { "Orange", 0xFB, 0x8C, 0x00 }, { "Yellow", 0xFD, 0xD8, 0x35 }, { "Green", 0x43, 0xA0, 0x47 },
    { "Blue", 0x1E, 0x88, 0xE5 }, { "Purple", 0x8E, 0x24, 0xAA }, { "Pink", 0xD8, 0x1B, 0x60 }
};
static const Swatch ACCENT_SWATCHES[] = {
    { "Blue", 0x3D, 0xAE, 0xE9 }, { "Cyan", 0x1A, 0xBC, 0xD6 }, { "Teal", 0x1A, 0xBC, 0x9C },
    { "Green", 0x2E, 0xCC, 0x71 }, { "Yellow", 0xF5, 0xC5, 0x18 }, { "Orange", 0xF2, 0xA6, 0x3B },
    { "Red", 0xE5, 0x48, 0x4D }, { "Pink", 0xEB, 0x5F, 0xA6 }, { "Purple", 0x9B, 0x6B, 0xDF },
    { "White", 0xFF, 0xFF, 0xFF }
};
#define NUM_TEXT_SWATCHES   ((int) (sizeof(TEXT_SWATCHES) / sizeof(TEXT_SWATCHES[0])))
#define NUM_ACCENT_SWATCHES ((int) (sizeof(ACCENT_SWATCHES) / sizeof(ACCENT_SWATCHES[0])))

#define ITEM_NAME(i) tr(ITEM_NAMES[i])

static bool shown = false;
static Mode mode = MODE_PAGE;
static int focus = 0;                       // the setting that is chosen (an Item)
static int category = 0;                    // the category that is chosen
static bool in_content = false;             // true: the keys move around the settings, false: around the categories

static SDL_Color text_color = { 0xFF, 0xFF, 0xFF, 0xFF };
static TextInfo title_info, label_info, value_info, sub_info, list_info, hint_info;
static TextInfo home_label_info;      // the text of the "Show Icon on Home Page" buttons
static bool fonts_ready = false;

static Label title_label;                   // "Settings", above the categories
static Label content_title;                 // the name of the chosen category, above its settings
static Label side_label[NUM_CATEGORIES];
static SDL_Texture *row_card, *side_fill, *side_outline;
static SDL_Texture *side_icon[NUM_CATEGORIES];
static SDL_Rect side_pill;
static Glide side_glide;
static Item dim_item;                       // which darkness setting the open list is for
static Label item_label[NUM_ITEMS];
static Label item_value[NUM_ITEMS];
static Label hint_label[3];                 // page, list, swatches
static Label popup_title;
static Label status_label;
static Uint32 status_until = 0;
static SDL_Texture *dot_texture[2];         // the circles for the two color settings
static void draw_page(void);
static void draw_list_popup(void);
static void draw_swatch_popup(void);
static Pop page_pop, popup_pop;                     // the opening animations of the page and of its lists
static Glide page_glide, pill_glide, swatch_glide;   // the highlights glide from item to item
static SDL_Texture *row_fill, *row_outline; // the highlight behind a setting
static SDL_Rect row_size;
static SDL_Texture *home_card, *home_fill, *home_outline;     // the same for the small "Show Icon on Home Page" button
static SDL_Rect home_size;
static SDL_Texture *popup_bg;
static SDL_Rect popup_size;
static SDL_Texture *pill_fill, *pill_outline;   // the highlight behind a list item
static SDL_Rect pill_size;

// The open list
static ListKind list_kind;
static ListItem *list_items = NULL;
static int list_count = 0;
static int list_sel = 0;
static int list_scroll = 0;
static char tz_region[96];

// The open swatches
static Item swatch_item;
static const Swatch *swatches = NULL;
static int swatch_count = 0;
static int swatch_sel = 0;
static bool swatch_custom = false;          // the first swatch is the color from config.ini that is not one of ours
static SDL_Color swatch_custom_color;
static SDL_Texture *swatch_texture[16];
static SDL_Texture *swatch_ring;
static int swatch_px = 0;
static int swatch_ring_pad = 0;

// What the settings that follow the computer show (volume, devices, network...): read now and then while their category is open
static char dyn_text[NUM_ITEMS][192];       // the text each of those settings shows now
static int live_category = -1;              // the category the readings below were started for
static int audio_percent = -1;              // -1: not known
static bool audio_muted = false;
static char audio_device_name[96] = "";
static AudioDevice audio_list[AUDIO_MAX_DEVICES];
static int audio_list_count = 0;
static Uint32 audio_read_at = 0;
static NetInfo net_info;
static bool net_have = false;
static Uint32 net_read_at = 0;
static Uint32 bt_read_at = 0;
static Uint32 vpn_read_at = 0;
static bool bt_was_scanning = false;
static double graph_rx[GRAPH_SECONDS], graph_tx[GRAPH_SECONDS];     // bytes per second, oldest first
static int graph_count = 0;
static char graph_device[32] = "";
static unsigned long long graph_last_rx = 0, graph_last_tx = 0;
static Uint32 graph_last_ms = 0;
static bool graph_baseline = false;

static int px(float fraction)
{
    return (int) (fraction * (float) geo.screen_height + 0.5F);
}

static int margin_x(void)
{
    return (int) (LAYOUT_SIDE_MARGIN * (float) geo.screen_width + 0.5F);
}

// Where everything is: the panel (categories on the left, settings on the right) and the area for the settings
static void geometry(SDL_Rect *panel, int *side_w, SDL_Rect *content)
{
    *panel = (SDL_Rect) { 0, 0, geo.screen_width, geo.screen_height };      // the page is the whole screen
    *side_w = (int) ((float) panel->w * SIDEBAR_FRACTION);
    int pad = px(PANEL_PAD);
    *content = (SDL_Rect) { panel->x + *side_w + pad, panel->y + pad, panel->w - *side_w - 2 * pad, panel->h - 2 * pad };
}

static void destroy_texture(SDL_Texture **texture)
{
    if (*texture != NULL) {
        SDL_DestroyTexture(*texture);
        *texture = NULL;
    }
}

static void label_free(Label *label)
{
    destroy_texture(&label->texture);
    label->rect = (SDL_Rect) { 0, 0, 0, 0 };
}

static void label_set(Label *label, const char *text, TextInfo *info)
{
    label_free(label);
    if (text != NULL && text[0] != '\0')
        label->texture = render_text_texture(text, info, &label->rect, NULL);
}

static void init_text_info(TextInfo *info, int font_size)
{
    *info = (TextInfo) {
        .font = NULL,
        .font_size = font_size < MIN_FONT_SIZE ? MIN_FONT_SIZE : font_size,
        .font_path = &config.title_font_path,
        .color = &text_color,
        .shadow = false,
        .shadow_color = NULL,
        .max_width = geo.screen_width,
        .oversize_mode = OVERSIZE_TRUNCATE
    };
    load_font(info, FILENAME_DEFAULT_FONT);
}

static void draw_label(const Label *label, int x, int y, Uint8 alpha)
{
    if (label->texture == NULL)
        return;
    SDL_Rect to = { x, y, label->rect.w, label->rect.h };
    SDL_SetTextureAlphaMod(label->texture, alpha);
    SDL_RenderCopy(renderer, label->texture, NULL, &to);
}

// ---- time zones ----

static char **zones = NULL;
static int num_zones = 0;

static int compare_names(const void *a, const void *b)
{
    return strcmp(*(char *const *) a, *(char *const *) b);
}

static void add_zone(const char *name)
{
    if (name[0] == '\0' || strchr(name, ' ') != NULL || num_zones >= MAX_ITEMS)
        return;
    char **grown = realloc(zones, (size_t) (num_zones + 1) * sizeof(char *));
    if (grown == NULL)
        return;
    zones = grown;
    zones[num_zones] = strdup(name);
    if (zones[num_zones] != NULL)
        num_zones++;
}

// The names of all time zones, sorted, from the list that comes with the system's time zone data
static void load_zones(void)
{
    if (zones != NULL)
        return;
    static const char *const files[] = { "/usr/share/zoneinfo/zone1970.tab", "/usr/share/zoneinfo/zone.tab" };
    for (size_t f = 0; f < sizeof(files) / sizeof(files[0]) && num_zones == 0; f++) {
        FILE *file = fopen(files[f], "r");
        if (file == NULL)
            continue;
        char line[512];
        while (fgets(line, sizeof(line), file) != NULL) {
            if (line[0] == '#')
                continue;
            char *column = line;
            for (int skip = 0; skip < 2 && column != NULL; skip++) {      // country codes, coordinates, then the name
                column = strchr(column, '\t');
                if (column != NULL)
                    column++;
            }
            if (column == NULL)
                continue;
            size_t length = strcspn(column, "\t\r\n");
            column[length] = '\0';
            add_zone(column);
        }
        fclose(file);
    }
    add_zone("UTC");
    if (num_zones > 1)
        qsort(zones, (size_t) num_zones, sizeof(char *), compare_names);
    int kept = 0;                                                         // drop duplicates
    for (int i = 0; i < num_zones; i++) {
        if (kept > 0 && !strcmp(zones[kept - 1], zones[i]))
            free(zones[i]);
        else
            zones[kept++] = zones[i];
    }
    num_zones = kept;
}

// Use a time zone for the clock. NULL or "" goes back to the computer's own.
static void apply_time_zone(const char *zone)
{
#ifndef _WIN32
    static bool remembered = false;
    static char *original = NULL;
    if (!remembered) {
        const char *current = getenv("TZ");
        original = current != NULL ? strdup(current) : NULL;
        remembered = true;
    }
    if (zone != NULL && zone[0] != '\0') {
        char path[512];
        snprintf(path, sizeof(path), "/usr/share/zoneinfo/%s", zone);
        FILE *file = fopen(path, "rb");
        if (file == NULL) {
            log_error("Unknown time zone '%s' (there is no file %s)", zone, path);
            zone = NULL;
        }
        else
            fclose(file);
    }
    if (zone != NULL && zone[0] != '\0') {
        char value[600];
        snprintf(value, sizeof(value), ":%s", zone);
        setenv("TZ", value, 1);
    }
    else if (original != NULL)
        setenv("TZ", original, 1);
    else
        unsetenv("TZ");
    tzset();
#else
    (void) zone;
#endif
}

// The short name a zone has right now: CST, PST, CEST ... (some zones only have a number, like +04)
static void zone_abbrev(const char *zone, char *out, size_t size)
{
    out[0] = '\0';
    apply_time_zone(zone);
    time_t now = time(NULL);
    struct tm local;
    if (localtime_r(&now, &local) != NULL)
        strftime(out, size, "%Z", &local);
    apply_time_zone(config.time_zone);          // back to the zone that is really in use
}

// The name of the computer's own time zone, like America/Chicago ("" when it can't be found)
static void system_zone_name(char *out, size_t size)
{
    out[0] = '\0';
#ifndef _WIN32
    char target[512];
    ssize_t length = readlink("/etc/localtime", target, sizeof(target) - 1);
    if (length > 0) {
        target[length] = '\0';
        const char *marker = strstr(target, "zoneinfo/");
        if (marker != NULL)
            snprintf(out, size, "%s", marker + strlen("zoneinfo/"));
    }
    if (out[0] == '\0') {
        FILE *file = fopen("/etc/timezone", "r");
        if (file != NULL) {
            if (fgets(out, (int) size, file) != NULL)
                out[strcspn(out, "\r\n")] = '\0';
            else
                out[0] = '\0';
            fclose(file);
        }
    }
#endif
    for (char *p = out; *p != '\0'; p++) {
        if (*p == '_')
            *p = ' ';
    }
}

// "System Default  (America/Chicago, CST)"
static void system_zone_text(char *out, size_t size)
{
    char name[160], abbrev[32];
    system_zone_name(name, sizeof(name));
    zone_abbrev(NULL, abbrev, sizeof(abbrev));
    if (name[0] != '\0' && abbrev[0] != '\0')
        snprintf(out, size, "%s  (%s, %s)", tr("System Default"), name, abbrev);
    else if (name[0] != '\0' || abbrev[0] != '\0')
        snprintf(out, size, "%s  (%s)", tr("System Default"), name[0] != '\0' ? name : abbrev);
    else
        snprintf(out, size, "%s", tr("System Default"));
}

void settings_startup(void)
{
    lang_init(config.language, config.exe_path);
    apply_time_zone(config.time_zone);
}

// ---- reading and saving ----

static bool follows_system_language(void)
{
    return config.language == NULL || config.language[0] == '\0' || !strcasecmp(config.language, "System");
}

// What the Language row shows: "System default  (Español)" or the language's own name
static void language_text(char *out, size_t size)
{
    const char *name = lang_name(lang_current());
    if (name == NULL)
        name = "English";
    if (follows_system_language())
        snprintf(out, size, "%s  (%s)", tr("System Default"), follows_system_language() ? lang_system_name() : name);
    else {
        const char *chosen = lang_name(config.language);
        snprintf(out, size, "%s", chosen != NULL ? chosen : config.language);
    }
}

static const Swatch *palette(Item item, int *count)
{
    if (item == ITEM_TEXT_COLOR) {
        *count = NUM_TEXT_SWATCHES;
        return TEXT_SWATCHES;
    }
    *count = NUM_ACCENT_SWATCHES;
    return ACCENT_SWATCHES;
}

static SDL_Color *item_color(Item item)
{
    return item == ITEM_TEXT_COLOR ? &config.text_color : &config.focus_color;
}

// The name of a color: one of ours, or the #RRGGBB code
static void color_name(Item item, SDL_Color color, char *out, size_t size)
{
    int count;
    const Swatch *list = palette(item, &count);
    for (int i = 0; i < count; i++) {
        if (list[i].r == color.r && list[i].g == color.g && list[i].b == color.b) {
            snprintf(out, size, "%s", tr(list[i].name));
            return;
        }
    }
    snprintf(out, size, "%s (#%02X%02X%02X)", tr("Custom"), color.r, color.g, color.b);
}

static void show_status(const char *text)
{
    label_set(&status_label, text, &hint_info);
    status_until = SDL_GetTicks() + STATUS_MS;
}

static bool save_setting(const char *section, const char *key, const char *value)
{
    const char *path = get_config_file_path();
    if (path == NULL || !confwrite_set(path, section, key, value)) {
        log_error("Could not save %s=%s into the config file", key, value);
        show_status(tr("Could not save the change into config.ini"));
        return false;
    }
    log_debug("Saved %s=%s in [%s]", key, value, section);
    return true;
}

static const char *time_format_name(TimeFormat format)
{
    return format == FORMAT_TIME_12HR ? tr("12-hour") : format == FORMAT_TIME_24HR ? tr("24-hour") : tr("Automatic");
}

// ---- the buttons at the top of the home screen ----

static float *dim_value(int item)
{
    return item == ITEM_WP_DIM_TOP ? &config.wallpaper_dim_top : item == ITEM_WP_DIM_BOTTOM ? &config.wallpaper_dim_bottom :
           item == ITEM_WP_DIM_START ? &config.wallpaper_gradient_start : &config.wallpaper_gradient_end;
}

static const char *dim_key(int item)
{
    return item == ITEM_WP_DIM_TOP ? "DimTop" : item == ITEM_WP_DIM_BOTTOM ? "DimBottom" :
           item == ITEM_WP_DIM_START ? "GradientStart" : "GradientEnd";
}

static int button_rank(const char *id)
{
    for (size_t i = 0; i < sizeof(BUTTON_ORDER) / sizeof(BUTTON_ORDER[0]); i++) {
        if (!strcmp(BUTTON_ORDER[i], id))
            return (int) i;
    }
    return 1000;
}

static bool button_shown(const char *id)
{
    char list[256];
    snprintf(list, sizeof(list), "%s", header_buttons_text());
    for (char *token = strtok(list, ", "); token != NULL; token = strtok(NULL, ", ")) {
        if (!strcmp(token, id))
            return true;
    }
    return false;
}

// What each setting shows on the right of its row
static void build_values(void)
{
    char text[160];
    language_text(text, sizeof(text));
    label_set(&item_value[ITEM_LANGUAGE], text, &sub_info);

    if (config.time_zone != NULL) {
        char abbrev[32];
        zone_abbrev(config.time_zone, abbrev, sizeof(abbrev));
        snprintf(text, sizeof(text), abbrev[0] != '\0' ? "%s  (%s)" : "%s", config.time_zone, abbrev);
        for (char *p = text; *p != '\0'; p++) {
            if (*p == '_')
                *p = ' ';
        }
    }
    else
        system_zone_text(text, sizeof(text));
    label_set(&item_value[ITEM_TIMEZONE], text, &sub_info);

    if (config.title_font_path == NULL)
        snprintf(text, sizeof(text), "%s", tr("Default"));
    else {                                                  // the file name, without the folder and the ending
        const char *slash = strrchr(config.title_font_path, '/');
        snprintf(text, sizeof(text), "%s", slash != NULL ? slash + 1 : config.title_font_path);
        char *dot = strrchr(text, '.');
        if (dot != NULL)
            *dot = '\0';
    }
    label_set(&item_value[ITEM_FONT], text, &sub_info);

    label_set(&item_value[ITEM_CLOCK], time_format_name(config.clock_time_format), &sub_info);

    if (config.clock_date_format == FORMAT_DATE_AUTO)
        snprintf(text, sizeof(text), "%s", tr("Automatic"));
    else
        header_date_example(config.clock_date_format, text, sizeof(text));
    label_set(&item_value[ITEM_DATE], text, &sub_info);

    label_set(&item_value[ITEM_CLOCK_LAYOUT], config.header_clock_stacked ? tr("Stacked") : tr("Side by Side"), &sub_info);
    label_set(&item_value[ITEM_CLOCK_SIDE], config.header_side == ALIGNMENT_RIGHT ? tr("Right") : tr("Left"), &sub_info);

    color_name(ITEM_TEXT_COLOR, config.text_color, text, sizeof(text));
    label_set(&item_value[ITEM_TEXT_COLOR], text, &sub_info);
    color_name(ITEM_ACCENT_COLOR, config.focus_color, text, sizeof(text));
    label_set(&item_value[ITEM_ACCENT_COLOR], text, &sub_info);
    label_set(&item_value[ITEM_WEATHER_SIDE], !config.weather_enabled ? tr("Hidden") :
        config.weather_side == ALIGNMENT_RIGHT ? tr("Right") : tr("Left"), &sub_info);
    label_set(&item_value[ITEM_WEATHER_UNIT], config.weather_fahrenheit ? tr("Fahrenheit") : tr("Celsius"), &sub_info);

    for (int c = 0; c < NUM_CATEGORIES; c++) {
        if (CATEGORIES[c].button != NULL)
            label_set(&item_value[CATEGORIES[c].first + CATEGORIES[c].count - 1], button_shown(CATEGORIES[c].button) ? tr("On") : tr("Off"), &home_label_info);
    }
    if (config.wallpaper_blur <= 0)
        snprintf(text, sizeof(text), "%s", tr("Off"));
    else
        snprintf(text, sizeof(text), "%i", config.wallpaper_blur);
    label_set(&item_value[ITEM_WP_BLUR], text, &sub_info);
    for (int i = ITEM_WP_DIM_TOP; i <= ITEM_WP_DIM_END; i++) {
        snprintf(text, sizeof(text), "%i%%", (int) (*dim_value(i) * 100.0F + 0.5F));
        label_set(&item_value[i], text, &sub_info);
    }

    int dot = px(DOT_SIZE);
    destroy_texture(&dot_texture[0]);
    destroy_texture(&dot_texture[1]);
    dot_texture[0] = rounded_rect(dot, dot, dot / 2, config.text_color, 0);
    dot_texture[1] = rounded_rect(dot, dot, dot / 2, config.focus_color, 0);
}

// ---- opening and closing ----

// ---- settings that follow the computer: volume, Bluetooth, network ----

static void read_audio(void)
{
    audio_read_at = SDL_GetTicks();
    audio_percent = -1;
    if (!audio_available())
        return;
    int percent = 0;
    bool muted = false;
    if (audio_get(&percent, &muted)) {
        audio_percent = percent;
        audio_muted = muted;
    }
    audio_list_count = audio_devices(audio_list, AUDIO_MAX_DEVICES);
    audio_device_name[0] = '\0';
    for (int i = 0; i < audio_list_count; i++) {
        if (audio_list[i].is_default)
            snprintf(audio_device_name, sizeof(audio_device_name), "%s", audio_list[i].name);
    }
}

static void read_net(void)
{
    net_read_at = SDL_GetTicks();
    net_have = net_read(&net_info);
    const char *device = net_have && net_info.connected ? net_info.device : "";
    if (strcmp(device, graph_device) != 0) {               // another adapter: start the graphs again
        snprintf(graph_device, sizeof(graph_device), "%s", device);
        graph_count = 0;
        graph_baseline = false;
    }
}

// Once a second: read the traffic counters and add a sample (bytes per second) to the history
static void sample_traffic(void)
{
    if (graph_device[0] == '\0')
        return;
    Uint32 now = SDL_GetTicks();
    if (graph_baseline && now - graph_last_ms < 1000)
        return;
    unsigned long long rx = 0, tx = 0;
    if (!net_counters(graph_device, &rx, &tx))
        return;
    if (graph_baseline) {
        double seconds = (double) (now - graph_last_ms) / 1000.0;
        double down = rx >= graph_last_rx ? (double) (rx - graph_last_rx) / seconds : 0.0;
        double up = tx >= graph_last_tx ? (double) (tx - graph_last_tx) / seconds : 0.0;
        if (graph_count == GRAPH_SECONDS) {
            memmove(graph_rx, graph_rx + 1, (GRAPH_SECONDS - 1) * sizeof(double));
            memmove(graph_tx, graph_tx + 1, (GRAPH_SECONDS - 1) * sizeof(double));
            graph_count--;
        }
        graph_rx[graph_count] = down;
        graph_tx[graph_count] = up;
        graph_count++;
    }
    graph_baseline = true;
    graph_last_rx = rx;
    graph_last_tx = tx;
    graph_last_ms = now;
}

static bool bt_working(void)
{
    const char *busy = bt_busy();
    return busy != NULL && strcmp(busy, "Checking") != 0;
}

static void set_live(Item item, const char *text, bool force)
{
    if (!force && item_value[item].texture != NULL && !strcmp(dyn_text[item], text))
        return;
    snprintf(dyn_text[item], sizeof(dyn_text[item]), "%s", text);
    label_set(&item_value[item], text, &sub_info);
}

static void speed_text(double bytes_per_second, char *out, size_t size)
{
    char amount[32];
    net_format_bytes((unsigned long long) bytes_per_second, amount, sizeof(amount));
    snprintf(out, size, "%s/s", amount);
}

static void live_texts(bool force);

// The launcher's own sounds are on while Select, Back, Error or the menu on the left has its line switched on in config.ini
// (the click for moving around is not one of the standard sounds: it only plays if you give NavigateFile a file of your own)
static bool sounds_on(void)
{
    return config.sound_enabled && (config.select_sound != NULL || config.back_sound != NULL || config.error_sound != NULL ||
                                    config.menu_open_sound != NULL || config.menu_close_sound != NULL);
}

// Switching them on takes the # off the four lines (or adds the line as "default"), switching them off puts it back
static void toggle_system_sounds(void)
{
    static const char *const KEYS[6] = { "NavigateFile", "SelectFile", "BackFile", "ErrorFile", "MenuOpenFile", "MenuCloseFile" };
    bool turn_on = !sounds_on();
    const char *path = get_config_file_path();
    char values[6][512];
    bool ok = path != NULL;
    bool skip_navigate = false;
    for (int i = 0; ok && i < 6; i++) {
        if (turn_on && i == 0) {                    // NavigateFile only comes back if it has a file of your own: there is no standard one
            ok = confwrite_set_commented(path, "Sound", KEYS[0], true, "default", values[0], sizeof(values[0]));
            if (ok && (values[0][0] == '\0' || !strcmp(values[0], "default"))) {
                skip_navigate = true;
                continue;
            }
        }
        ok = confwrite_set_commented(path, "Sound", KEYS[i], !turn_on, "default", values[i], sizeof(values[i]));
    }
    if (ok && turn_on && !config.sound_enabled) {
        ok = save_setting("Sound", "Enabled", "true");
        if (ok)
            config.sound_enabled = true;
    }
    if (!ok) {
        show_status(tr("Could not save the change into config.ini"));
        return;
    }
    for (int i = 0; i < 6; i++) {
        if (turn_on && skip_navigate && i == 0)
            continue;
        sound_config_apply(KEYS[i], turn_on ? (values[i][0] != '\0' ? values[i] : "default") : "off");
    }
    sound_reload();
    if (turn_on)
        sound_select();
    live_texts(true);
}

// Make the texts of the settings of the open category (only those that changed are drawn again)
static void live_texts(bool force)
{
    char text[192];
    if (category == CAT_AUDIO) {
        set_live(ITEM_AUDIO_DEVICE, audio_available() ? (audio_device_name[0] != '\0' ? audio_device_name : tr("Unknown")) : tr("Not available"), force);
        if (audio_percent < 0)
            snprintf(text, sizeof(text), "%s", audio_available() ? tr("Unknown") : tr("Not available"));
        else if (audio_muted)
            snprintf(text, sizeof(text), "%s", tr("Muted"));
        else
            snprintf(text, sizeof(text), "%i%%", audio_percent);
        set_live(ITEM_AUDIO_VOLUME, text, force);
        snprintf(text, sizeof(text), "%i%%", sounds_on() ? config.sound_volume_pct : 0);      // with the sounds off it shows 0%
        set_live(ITEM_AUDIO_APPVOL, text, force);
        set_live(ITEM_AUDIO_SOUNDS, sounds_on() ? tr("On") : tr("Off"), force);
    }
    else if (category == CAT_BLUETOOTH) {
        const char *busy = bt_busy();
        if (!bt_available())
            snprintf(text, sizeof(text), "%s", tr("Not available"));
        else if (bt_state() == BT_NO_ADAPTER)
            snprintf(text, sizeof(text), "%s", tr("No Bluetooth adapter found"));
        else if (busy != NULL && !strcmp(busy, "Switching"))
            snprintf(text, sizeof(text), "%s...", tr("Switching"));
        else
            snprintf(text, sizeof(text), "%s", bt_state() == BT_ON ? tr("On") : bt_state() == BT_OFF ? tr("Off") : tr("Checking..."));
        set_live(ITEM_BT_POWER, text, force);

        int connected = 0, paired = 0, other = 0;
        for (int i = 0; i < bt_count(); i++) {
            const BtDevice *device = bt_device(i);
            if (device == NULL)
                continue;
            if (device->connected)
                connected++;
            else if (device->paired)
                paired++;
            else
                other++;
        }
        text[0] = '\0';
        if (connected > 0)
            snprintf(text + strlen(text), sizeof(text) - strlen(text), "%i %s", connected, tr("connected"));
        if (paired > 0)
            snprintf(text + strlen(text), sizeof(text) - strlen(text), "%s%i %s", text[0] != '\0' ? ", " : "", paired, tr("paired"));
        if (other > 0)
            snprintf(text + strlen(text), sizeof(text) - strlen(text), "%s%i %s", text[0] != '\0' ? ", " : "", other, tr("new"));
        if (text[0] == '\0')
            snprintf(text, sizeof(text), "%s", tr("No devices"));
        set_live(ITEM_BT_DEVICES, text, force);

        set_live(ITEM_BT_SCAN, busy != NULL && !strcmp(busy, "Scanning") ? tr("Scanning...") : tr("Scan for devices"), force);
    }
    else if (category == CAT_NETWORK) {
        if (!net_have || !net_info.connected)
            snprintf(text, sizeof(text), "%s", tr("Not connected"));
        else {
            snprintf(text, sizeof(text), "%s, %s", net_info.wifi ? tr("Wi-Fi") : net_info.ethernet ? tr("Ethernet") : tr("Network"), net_info.device);
            if (net_info.name[0] != '\0')
                snprintf(text + strlen(text), sizeof(text) - strlen(text), ", %s", net_info.name);
            if (net_info.wifi && net_info.signal >= 0)
                snprintf(text + strlen(text), sizeof(text) - strlen(text), " (%i%%)", net_info.signal);
        }
        set_live(ITEM_NET_ADAPTER, text, force);

        if (!net_have || net_info.ip[0] == '\0')
            snprintf(text, sizeof(text), "%s", tr("None"));
        else if (net_info.gateway[0] != '\0')
            snprintf(text, sizeof(text), "%s, %s %s", net_info.ip, tr("gateway"), net_info.gateway);
        else
            snprintf(text, sizeof(text), "%s", net_info.ip);
        set_live(ITEM_NET_IP, text, force);

        for (int up = 0; up < 2; up++) {
            if (graph_device[0] == '\0') {
                snprintf(text, sizeof(text), "%s", tr("No connection"));
            }
            else {
                char speed[48] = "...", total[48] = "";
                if (graph_count > 0)
                    speed_text(up ? graph_tx[graph_count - 1] : graph_rx[graph_count - 1], speed, sizeof(speed));
                if (net_have && net_info.has_bytes)
                    net_format_bytes(up ? net_info.tx_bytes : net_info.rx_bytes, total, sizeof(total));
                if (total[0] != '\0')
                    snprintf(text, sizeof(text), "%s, %s %s", speed, total, up ? tr("sent in total") : tr("received in total"));
                else
                    snprintf(text, sizeof(text), "%s", speed);
            }
            set_live(up ? ITEM_NET_UP : ITEM_NET_DOWN, text, force);
        }

        if (!nord_installed()) {
            set_live(ITEM_NET_VPN, tr("No VPN found"), force);
        }
        else {
            const char *state = tr("Checking...");
            switch (nord_state()) {
                case NORD_CONNECTED:     state = tr("Connected");     break;
                case NORD_DISCONNECTED:  state = tr("Disconnected");  break;
                case NORD_CONNECTING:    state = tr("Connecting..."); break;
                case NORD_LOGGED_OUT:    state = tr("Not logged in"); break;
                default: break;
            }
            if (nord_error() != NULL)
                state = nord_error();
            snprintf(text, sizeof(text), "%s: %s", nord_name(), state);
            set_live(ITEM_NET_VPN, text, force);
        }
    }
}

static void open_bt_list(void);

// Called every frame: starts the readings when a category is opened, repeats them now and then, and keeps the texts up to date
static void update_live(bool force)
{
    Uint32 now = SDL_GetTicks();
    if (category != live_category) {                        // a different category: take fresh readings
        live_category = category;
        if (category == CAT_AUDIO)
            read_audio();
        else if (category == CAT_BLUETOOTH) {
            bt_refresh();
            bt_read_at = now;
        }
        else if (category == CAT_NETWORK) {
            read_net();
            nord_recheck();
            nord_refresh();
            vpn_read_at = now;
        }
        force = true;
    }
    if (category == CAT_AUDIO && now - audio_read_at > AUDIO_REFRESH_MS)
        read_audio();
    if (category == CAT_BLUETOOTH && bt_busy() == NULL && now - bt_read_at > BT_REFRESH_MS) {
        bt_refresh();
        bt_read_at = now;
    }
    if (category == CAT_NETWORK) {
        if (now - net_read_at > NET_REFRESH_MS)
            read_net();
        if (nord_installed() && nord_busy() == NULL && now - vpn_read_at > VPN_REFRESH_MS) {
            nord_refresh();
            vpn_read_at = now;
        }
    }
    if (category == CAT_NETWORK || graph_baseline)
        sample_traffic();

    // A scan that has just finished: show what was found
    bool scanning = bt_busy() != NULL && !strcmp(bt_busy(), "Scanning");
    if (bt_was_scanning && !scanning && shown && mode == MODE_PAGE && in_content && focus == ITEM_BT_SCAN)
        open_bt_list();
    bt_was_scanning = scanning;

    live_texts(force);
}

static void build_page(void)
{
    if (!fonts_ready) {
        text_color = config.text_color;
        init_text_info(&title_info, px(FONT_TITLE));
        init_text_info(&label_info, px(FONT_LABEL));
        init_text_info(&value_info, px(FONT_VALUE));
        init_text_info(&sub_info, px(FONT_SUB));
        init_text_info(&home_label_info, px(HOME_FONT_LABEL));
        init_text_info(&list_info, px(FONT_LIST));
        init_text_info(&hint_info, px(FONT_HINT));
        fonts_ready = true;
    }
    label_set(&title_label, tr("Settings"), &title_info);
    for (int i = 0; i < NUM_ITEMS; i++)
        label_set(&item_label[i], ITEM_NAME(i), is_home_item(i) ? &home_label_info : &label_info);
    for (int i = 0; i < NUM_CATEGORIES; i++)
        label_set(&side_label[i], tr(CATEGORIES[i].name), &label_info);
    label_set(&content_title, tr(CATEGORIES[category].name), &title_info);
    for (int i = 0; i < NUM_CATEGORIES; i++) {
        destroy_texture(&side_icon[i]);
        char *svg = strdup(CATEGORY_ICONS[i]);
        if (svg != NULL) {
            SDL_Rect r;
            side_icon[i] = rasterize_svg(svg, px(SIDE_ICON_SIZE), px(SIDE_ICON_SIZE), &r);
            free(svg);
        }
    }

    // The panel: the settings area is a little lighter than the list of categories
    SDL_Rect panel, content;
    int side_w;
    geometry(&panel, &side_w, &content);
    SDL_Color card_color = { 0x33, 0x36, 0x3D, 0xFF };
    destroy_texture(&row_card);
    destroy_texture(&home_card);
    destroy_texture(&home_fill);
    destroy_texture(&home_outline);
    destroy_texture(&side_fill);
    destroy_texture(&side_outline);

    // The highlight behind the setting that is chosen
    int stroke = (px(PILL_STROKE) / 2) * 2;
    if (stroke < 2)
        stroke = 2;
    SDL_Color white = { 0xFF, 0xFF, 0xFF, 0xFF };
    row_size = (SDL_Rect) { 0, 0, content.w, px(ROW_HEIGHT) };
    row_card = rounded_rect(row_size.w, row_size.h, px(ROW_RADIUS), card_color, 0);
    home_size = (SDL_Rect) { 0, 0, content.w, px(HOME_ROW_HEIGHT) };
    home_card = rounded_rect(home_size.w, home_size.h, px(ROW_RADIUS), card_color, 0);
    home_fill = rounded_rect(home_size.w, home_size.h, px(ROW_RADIUS), config.focus_color, 0);
    if (home_fill != NULL)
        SDL_SetTextureAlphaMod(home_fill, (Uint8) PILL_FILL_ALPHA);
    home_outline = rounded_rect(home_size.w, home_size.h, px(ROW_RADIUS), white, stroke);
    if (home_outline != NULL)
        SDL_SetTextureColorMod(home_outline, config.focus_color.r, config.focus_color.g, config.focus_color.b);
    side_pill = (SDL_Rect) { 0, 0, side_w - px(PANEL_PAD), px(SIDE_ITEM_HEIGHT) };
    side_fill = rounded_rect(side_pill.w, side_pill.h, px(ROW_RADIUS), config.focus_color, 0);
    if (side_fill != NULL)
        SDL_SetTextureAlphaMod(side_fill, (Uint8) PILL_FILL_ALPHA);
    side_outline = rounded_rect(side_pill.w, side_pill.h, px(ROW_RADIUS), white, stroke);
    if (side_outline != NULL)
        SDL_SetTextureColorMod(side_outline, config.focus_color.r, config.focus_color.g, config.focus_color.b);
    row_fill = rounded_rect(row_size.w, row_size.h, px(ROW_RADIUS), config.focus_color, 0);
    if (row_fill != NULL)
        SDL_SetTextureAlphaMod(row_fill, (Uint8) PILL_FILL_ALPHA);
    row_outline = rounded_rect(row_size.w, row_size.h, px(ROW_RADIUS), white, stroke);
    if (row_outline != NULL)
        SDL_SetTextureColorMod(row_outline, config.focus_color.r, config.focus_color.g, config.focus_color.b);
    build_values();
}

static int category_of(int item)
{
    for (int c = 0; c < NUM_CATEGORIES; c++) {
        if (item >= (int) CATEGORIES[c].first && item < (int) CATEGORIES[c].first + CATEGORIES[c].count)
            return c;
    }
    return 0;
}

bool settings_open(int item)
{
    if (!rows_enabled())
        return false;
    if (shown)
        settings_close();                   // opened again while it was open: start clean
    live_category = -1;
    memset(dyn_text, 0, sizeof(dyn_text));
    graph_count = 0;
    graph_baseline = false;
    graph_device[0] = '\0';
    build_page();
    shown = true;
    pop_reset(&page_pop);
    pop_reset(&popup_pop);
    mode = MODE_PAGE;
    if (item >= 0 && item < NUM_ITEMS) {                    // a setting: the page comes back to it (after a restart, for example)
        focus = item;
        category = category_of(item);
        in_content = true;
    }
    else {
        category = 0;
        focus = CATEGORIES[0].first;
        in_content = false;
    }
    label_set(&content_title, tr(CATEGORIES[category].name), &title_info);
    return true;
}

// Open at a category by its name ("wallpaper") or the name of its home screen button ("volume")
bool settings_open_named(const char *name)
{
    if (!settings_open(-1))
        return false;
    if (name == NULL)
        return true;
    while (*name == ' ')
        name++;
    for (int c = 0; c < NUM_CATEGORIES; c++) {
        if (!strncasecmp(name, CATEGORIES[c].name, strlen(CATEGORIES[c].name)) ||
            (CATEGORIES[c].button != NULL && !strcasecmp(name, CATEGORIES[c].button))) {
            category = c;
            focus = CATEGORIES[c].first;
            label_set(&content_title, tr(CATEGORIES[c].name), &title_info);
            break;
        }
    }
    return true;
}

bool settings_active(void)
{
    return shown;
}

static void free_list(void)
{
    for (int i = 0; i < list_count; i++) {
        label_free(&list_items[i].label);
        free(list_items[i].value);
    }
    free(list_items);
    list_items = NULL;
    list_count = 0;
    destroy_texture(&popup_bg);
    destroy_texture(&pill_fill);
    destroy_texture(&pill_outline);
    label_free(&popup_title);
}

static void free_swatches(void)
{
    for (int i = 0; i < 16; i++)
        destroy_texture(&swatch_texture[i]);
    destroy_texture(&swatch_ring);
    destroy_texture(&popup_bg);
    label_free(&popup_title);
    swatches = NULL;
    swatch_count = 0;
}

// The list or the colors are about to go away (or the whole page): take a last picture of them, to fade out
static SDL_Rect popup_rect(void);

static void snapshot_popup(void)
{
    if (config.submenu_open_ms <= 0 || (mode != MODE_LIST && mode != MODE_SWATCH))
        return;
    SDL_Rect where = popup_rect();
    if (pop_begin(&popup_pop)) {
        if (mode == MODE_LIST)
            draw_list_popup();
        else
            draw_swatch_popup();
        pop_close_start(&popup_pop, where.x + where.w / 2, where.y + where.h / 2, 0.92F, 0);
    }
}

void settings_close(void)
{
    if (shown)
        sound_menu_close();                 // the settings page closes with the sound of the menu
    if (config.submenu_open_ms > 0 && shown) {
        snapshot_popup();
        if (pop_begin(&page_pop)) {
            draw_page();
            pop_close_start(&page_pop, geo.screen_width / 2, geo.screen_height / 2, 1.0F, px(0.03F));
        }
    }
    free_list();
    free_swatches();
    label_free(&title_label);
    label_free(&content_title);
    for (int i = 0; i < NUM_CATEGORIES; i++)
        label_free(&side_label[i]);
    destroy_texture(&row_card);
    destroy_texture(&home_card);
    destroy_texture(&home_fill);
    destroy_texture(&home_outline);
    destroy_texture(&side_fill);
    destroy_texture(&side_outline);
    for (int i = 0; i < NUM_CATEGORIES; i++)
        destroy_texture(&side_icon[i]);
    label_free(&status_label);
    for (int i = 0; i < NUM_ITEMS; i++) {
        label_free(&item_label[i]);
        label_free(&item_value[i]);
    }
    for (int i = 0; i < 3; i++)
        label_free(&hint_label[i]);
    destroy_texture(&row_fill);
    destroy_texture(&row_outline);
    destroy_texture(&dot_texture[0]);
    destroy_texture(&dot_texture[1]);
    shown = false;
    mode = MODE_PAGE;
}

// ---- the popup (a list or the swatches) ----

static SDL_Rect popup_rect(void)
{
    SDL_Rect area = { 0, 0, geo.screen_width, geo.screen_height };
    SDL_Rect r = { 0, 0, popup_size.w, popup_size.h };
    r.x = (area.x + area.w - r.w) / 2;
    r.y = (area.y + area.h - r.h) / 2;
    return r;
}

static void make_popup_background(int width, int height)
{
    popup_size = (SDL_Rect) { 0, 0, width, height };
    SDL_Color panel = { 0x26, 0x26, 0x2D, 0xF4 };
    destroy_texture(&popup_bg);
    popup_bg = rounded_rect(width, height, px(POPUP_RADIUS), panel, 0);
    if (popup_bg != NULL)
        SDL_SetTextureAlphaMod(popup_bg, (Uint8) (config.submenu_opacity_pct * 255 / 100));
}

static void add_item(const char *text, const char *value)
{
    if (list_count >= MAX_ITEMS)
        return;
    ListItem *grown = realloc(list_items, (size_t) (list_count + 1) * sizeof(ListItem));
    if (grown == NULL)
        return;
    list_items = grown;
    ListItem *item = &list_items[list_count];
    *item = (ListItem) { { NULL, { 0, 0, 0, 0 } }, strdup(value != NULL ? value : "") };
    label_set(&item->label, text, &list_info);
    list_count++;
}

// Show the list that was just filled
static void present_list(const char *title, int selected)
{
    int pad = px(POPUP_PAD);
    int width = px(POPUP_WIDTH);
    if (width > geo.screen_width - 2 * margin_x())
        width = geo.screen_width - 2 * margin_x();
    int visible = list_count < LIST_VISIBLE ? list_count : LIST_VISIBLE;
    label_set(&popup_title, title, &label_info);
    int height = pad * 2 + popup_title.rect.h + px(POPUP_GAP) + visible * px(LIST_ITEM_HEIGHT);
    make_popup_background(width, height);

    int stroke = (px(PILL_STROKE) / 2) * 2;
    if (stroke < 2)
        stroke = 2;
    SDL_Color white = { 0xFF, 0xFF, 0xFF, 0xFF };
    pill_size = (SDL_Rect) { 0, 0, width - 2 * pad, px(LIST_ITEM_HEIGHT) };
    destroy_texture(&pill_fill);
    destroy_texture(&pill_outline);
    pill_fill = rounded_rect(pill_size.w, pill_size.h, px(ROW_RADIUS), config.focus_color, 0);
    if (pill_fill != NULL)
        SDL_SetTextureAlphaMod(pill_fill, (Uint8) PILL_FILL_ALPHA);
    pill_outline = rounded_rect(pill_size.w, pill_size.h, px(ROW_RADIUS), white, stroke);
    if (pill_outline != NULL)
        SDL_SetTextureColorMod(pill_outline, config.focus_color.r, config.focus_color.g, config.focus_color.b);

    list_sel = selected >= 0 && selected < list_count ? selected : 0;
    list_scroll = 0;
    if (list_sel >= LIST_VISIBLE)
        list_scroll = list_sel - LIST_VISIBLE + 1;
    mode = MODE_LIST;
    pop_reset(&popup_pop);
}

static void open_language_list(void)
{
    free_list();
    list_kind = LIST_LANGUAGE;
    int selected = 0;
    {
        char text[160];
        snprintf(text, sizeof(text), "%s  (%s)", tr("System Default"), lang_system_name());
        add_item(text, "System");
    }
    int count;
    const LangInfo *languages = lang_list(&count);
    for (int i = 0; i < count; i++) {
        add_item(languages[i].name, languages[i].code);
        if (!follows_system_language() && !strcmp(config.language, languages[i].code))
            selected = i + 1;
    }
    present_list(ITEM_NAME(ITEM_LANGUAGE), selected);
}

static void open_clock_list(void)
{
    free_list();
    list_kind = LIST_CLOCK;
    add_item(tr("Automatic"), "Auto");
    add_item(tr("12-hour  (1:30 PM)"), "12hr");
    add_item(tr("24-hour  (13:30)"), "24hr");
    int selected = config.clock_time_format == FORMAT_TIME_12HR ? 1 : config.clock_time_format == FORMAT_TIME_24HR ? 2 : 0;
    present_list(ITEM_NAME(ITEM_CLOCK), selected);
}

static void open_date_list(void)
{
    static const struct {
        DateFormat format;
        const char *value;
    } formats[] = {
        { FORMAT_DATE_BIG, "Big" }, { FORMAT_DATE_LITTLE, "Little" }, { FORMAT_DATE_MDY, "MDY" },
        { FORMAT_DATE_DMY, "DMY" }, { FORMAT_DATE_YMD, "YMD" }
    };
    static const char *const names[] = {
        "Month Day, Year", "Day Month Year", "Month/Day/Year", "Day/Month/Year", "Year-Month-Day"
    };
    free_list();
    list_kind = LIST_DATE;
    add_item(tr("Automatic"), "Auto");
    int selected = config.clock_date_format == FORMAT_DATE_AUTO ? 0 : -1;
    for (size_t i = 0; i < sizeof(formats) / sizeof(formats[0]); i++) {
        char example[96], text[200];
        header_date_example(formats[i].format, example, sizeof(example));
        snprintf(text, sizeof(text), "%s  (%s)", tr(names[i]), example);
        add_item(text, formats[i].value);
        if (config.clock_date_format == formats[i].format)
            selected = (int) i + 1;
    }
    present_list(ITEM_NAME(ITEM_DATE), selected);
}

static void display_zone(const char *zone, char *out, size_t size)
{
    snprintf(out, size, "%s", zone);
    for (char *p = out; *p != '\0'; p++) {
        if (*p == '_')
            *p = ' ';
    }
}

// The first list of the time zone setting: the regions (Africa, America, Asia ...)
static void open_layout_list(void)
{
    free_list();
    list_kind = LIST_LAYOUT;
    add_item(tr("Side by Side"), "false");
    add_item(tr("Stacked"), "true");
    present_list(ITEM_NAME(ITEM_CLOCK_LAYOUT), config.header_clock_stacked ? 1 : 0);
}

static void open_side_list(void)
{
    free_list();
    list_kind = LIST_SIDE;
    add_item(tr("Left"), "left");
    add_item(tr("Right"), "right");
    present_list(ITEM_NAME(ITEM_CLOCK_SIDE), config.header_side == ALIGNMENT_RIGHT ? 1 : 0);
}

static void open_weather_side_list(void)
{
    free_list();
    list_kind = LIST_WEATHER_SIDE;
    add_item(tr("Left"), "left");
    add_item(tr("Right"), "right");
    add_item(tr("Hidden"), "off");
    present_list(ITEM_NAME(ITEM_WEATHER_SIDE), !config.weather_enabled ? 2 : config.weather_side == ALIGNMENT_RIGHT ? 1 : 0);
}

static void open_weather_unit_list(void)
{
    free_list();
    list_kind = LIST_WEATHER_UNIT;
    add_item(tr("Fahrenheit"), "F");
    add_item(tr("Celsius"), "C");
    present_list(ITEM_NAME(ITEM_WEATHER_UNIT), config.weather_fahrenheit ? 0 : 1);
}

static void open_region_list(void)
{
    load_zones();
    free_list();
    list_kind = LIST_REGION;
    {
        char text[200];
        system_zone_text(text, sizeof(text));
        add_item(text, "");
    }
    char current_region[96] = "";
    if (config.time_zone != NULL) {
        size_t length = strcspn(config.time_zone, "/");
        snprintf(current_region, sizeof(current_region), "%.*s", (int) length, config.time_zone);
    }
    int selected = config.time_zone == NULL ? 0 : -1;
    char last[96] = "";
    for (int i = 0; i < num_zones; i++) {
        char region[96];
        snprintf(region, sizeof(region), "%.*s", (int) strcspn(zones[i], "/"), zones[i]);
        if (!strcmp(region, last))
            continue;
        snprintf(last, sizeof(last), "%s", region);
        add_item(region, region);
        if (!strcmp(region, current_region))
            selected = list_count - 1;
    }
    present_list(ITEM_NAME(ITEM_TIMEZONE), selected);
}

// The second list: the cities of one region
static void open_city_list(const char *region)
{
    free_list();
    list_kind = LIST_CITY;
    snprintf(tz_region, sizeof(tz_region), "%s", region);
    size_t prefix = strlen(region);
    int selected = 0;
    for (int i = 0; i < num_zones; i++) {
        if (strncmp(zones[i], region, prefix) != 0 || zones[i][prefix] != '/')
            continue;
        char text[160], abbrev[32];
        display_zone(zones[i] + prefix + 1, text, sizeof(text));
        zone_abbrev(zones[i], abbrev, sizeof(abbrev));
        if (abbrev[0] != '\0') {
            size_t used = strlen(text);
            snprintf(text + used, sizeof(text) - used, "  (%s)", abbrev);
        }
        add_item(text, zones[i]);
        if (config.time_zone != NULL && !strcmp(config.time_zone, zones[i]))
            selected = list_count - 1;
    }
    char title[160];
    snprintf(title, sizeof(title), "%s  -  %s", ITEM_NAME(ITEM_TIMEZONE), region);
    present_list(title, selected);
}

// ---- fonts ----

typedef struct {
    char family[96];
    char path[512];
} FontEntry;

static int compare_fonts(const void *a, const void *b)
{
    return strcasecmp(((const FontEntry *) a)->family, ((const FontEntry *) b)->family);
}

// Does the style name say "regular" (the plain version of a font)?
static bool is_regular_style(const char *style)
{
    char lower[64];
    size_t i = 0;
    for (; style[i] != '\0' && i < sizeof(lower) - 1; i++)
        lower[i] = style[i] >= 'A' && style[i] <= 'Z' ? (char) (style[i] - 'A' + 'a') : style[i];
    lower[i] = '\0';
    static const char *const OTHER[] = { "bold", "italic", "oblique", "slanted", "light", "thin", "black", "heavy", "condensed", "semi", "extra" };
    for (size_t k = 0; k < sizeof(OTHER) / sizeof(OTHER[0]); k++) {
        if (strstr(lower, OTHER[k]) != NULL)
            return false;
    }
    return strstr(lower, "regular") != NULL || strstr(lower, "book") != NULL || strstr(lower, "roman") != NULL || strstr(lower, "normal") != NULL;
}

// The fonts installed on this computer (fc-list, from fontconfig, knows them), one entry for each family
static void open_font_list(void)
{
#ifdef __unix__
    FILE *pipe = popen("fc-list --format '%{file}|%{family[0]}|%{style[0]}\\n' 2>/dev/null", "r");
    if (pipe == NULL) {
        show_status(tr("Could not look for fonts"));
        return;
    }
    FontEntry *fonts = malloc((MAX_ITEMS - 1) * sizeof(FontEntry));
    int count = 0;
    char line[1024];
    while (fonts != NULL && count < MAX_ITEMS - 1 && fgets(line, sizeof(line), pipe) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        char *family = strchr(line, '|');
        if (family == NULL)
            continue;
        *family++ = '\0';
        char *style = strchr(family, '|');
        if (style == NULL)
            continue;
        *style++ = '\0';
        size_t length = strlen(line);
        if (length < 5 || (strcasecmp(line + length - 4, ".ttf") != 0 && strcasecmp(line + length - 4, ".otf") != 0))
            continue;
        if (family[0] == '\0' || family[0] == '.' || !is_regular_style(style) || strlen(line) >= sizeof(fonts[0].path) || strlen(family) >= sizeof(fonts[0].family))
            continue;
        if (strpbrk(line, ";#") != NULL || line[0] != '/')    // it has to be written into config.ini
            continue;
        bool known = false;
        for (int i = 0; i < count && !known; i++)
            known = !strcasecmp(fonts[i].family, family);
        if (known)
            continue;
        snprintf(fonts[count].family, sizeof(fonts[count].family), "%s", family);
        snprintf(fonts[count].path, sizeof(fonts[count].path), "%s", line);
        count++;
    }
    pclose(pipe);
    if (fonts == NULL || count == 0) {
        free(fonts);
        show_status(tr("No fonts found"));
        return;
    }
    qsort(fonts, (size_t) count, sizeof(FontEntry), compare_fonts);
    free_list();
    list_kind = LIST_FONT;
    add_item(tr("Default"), "");
    int selected = 0;
    for (int i = 0; i < count; i++) {
        add_item(fonts[i].family, fonts[i].path);
        if (config.title_font_path != NULL && !strcmp(fonts[i].path, config.title_font_path))
            selected = i + 1;
    }
    free(fonts);
    present_list(ITEM_NAME(ITEM_FONT), selected);
#else
    show_status(tr("No fonts found"));
#endif
}

static void open_blur_list(void)
{
    free_list();
    list_kind = LIST_BLUR;
    add_item(tr("Off"), "0");
    for (int i = 1; i <= MAX_WALLPAPER_BLUR; i++) {
        char text[16];
        snprintf(text, sizeof(text), "%i", i);
        add_item(text, text);
    }
    present_list(ITEM_NAME(ITEM_WP_BLUR), config.wallpaper_blur);
}

static void open_dim_list(Item item)
{
    free_list();
    list_kind = LIST_DIM;
    dim_item = item;
    int current = (int) (*dim_value(item) * 100.0F + 0.5F);
    int selected = 0;
    for (int percent = 0; percent <= 100; percent += 5) {
        char text[16], value[16];
        snprintf(text, sizeof(text), "%i%%", percent);
        snprintf(value, sizeof(value), "%i", percent);
        add_item(text, value);
        if (percent <= current)
            selected = percent / 5;
    }
    present_list(ITEM_NAME(item), selected);
}

// Switch a button of the home screen on or off. The buttons are made when the program starts, so it starts again.
static void toggle_button(const char *id, Item item)
{
    char list[256];
    snprintf(list, sizeof(list), "%s", header_buttons_text());
    char *tokens[32];
    int count = 0;
    for (char *token = strtok(list, ", "); token != NULL && count < 30; token = strtok(NULL, ", "))
        tokens[count++] = token;
    char out[256] = "";
    bool shown_now = button_shown(id);
    bool placed = shown_now;
    for (int i = 0; i <= count; i++) {
        if (!shown_now && !placed && (i == count || button_rank(tokens[i]) > button_rank(id))) {
            snprintf(out + strlen(out), sizeof(out) - strlen(out), "%s%s", out[0] != '\0' ? "," : "", id);
            placed = true;
        }
        if (i == count || (shown_now && !strcmp(tokens[i], id)))
            continue;
        snprintf(out + strlen(out), sizeof(out) - strlen(out), "%s%s", out[0] != '\0' ? "," : "", tokens[i]);
    }
    if (!save_setting("Header", "Buttons", out))
        return;
    free(config.header_buttons);
    config.header_buttons = strdup(out);
    char reopen[32];
    snprintf(reopen, sizeof(reopen), "settings:%d", (int) item);
    launcher_relaunch(reopen);                              // does not come back if it worked
    build_values();
    show_status(tr("Restart the launcher to change the buttons"));
}

static void open_audio_device_list(void)
{
    read_audio();
    if (audio_list_count == 0) {
        show_status(tr("No playback devices found"));
        return;
    }
    free_list();
    list_kind = LIST_AUDIO_DEVICE;
    int selected = 0;
    for (int i = 0; i < audio_list_count; i++) {
        add_item(audio_list[i].name, audio_list[i].id);
        if (audio_list[i].is_default)
            selected = i;
    }
    present_list(ITEM_NAME(ITEM_AUDIO_DEVICE), selected);
}

static void open_bt_list(void)
{
    if (!bt_available() || bt_state() == BT_NO_ADAPTER) {
        show_status(tr("No Bluetooth adapter found"));
        return;
    }
    if (bt_count() == 0) {
        show_status(tr("No devices yet. Choose Add New Device to look for some."));
        return;
    }
    free_list();
    list_kind = LIST_BT_DEVICE;
    for (int i = 0; i < bt_count(); i++) {
        const BtDevice *device = bt_device(i);
        if (device == NULL)
            continue;
        char text[160];
        snprintf(text, sizeof(text), "%s    (%s)", device->name[0] != '\0' ? device->name : device->mac,
            device->connected ? tr("Connected") : device->paired ? tr("Paired") : tr("New"));
        add_item(text, device->mac);
    }
    present_list(ITEM_NAME(ITEM_BT_DEVICES), 0);
}

static void open_swatches(Item item)
{
    free_list();
    free_swatches();
    swatch_item = item;
    int base;
    swatches = palette(item, &base);
    SDL_Color current = *item_color(item);
    swatch_custom = true;
    swatch_sel = 0;
    for (int i = 0; i < base; i++) {
        if (swatches[i].r == current.r && swatches[i].g == current.g && swatches[i].b == current.b) {
            swatch_custom = false;
            swatch_sel = i;
        }
    }
    swatch_custom_color = current;
    swatch_count = base + (swatch_custom ? 1 : 0);
    if (swatch_custom)
        swatch_sel = 0;                         // the custom color comes first and is the one in use

    swatch_px = px(SWATCH_SIZE);
    swatch_ring_pad = px(SWATCH_RING_PAD);
    int radius = swatch_px / 4;
    int stroke = (px(PILL_STROKE) / 2) * 2;
    if (stroke < 2)
        stroke = 2;
    SDL_Color white = { 0xFF, 0xFF, 0xFF, 0xFF };
    for (int i = 0; i < swatch_count && i < 16; i++) {
        SDL_Color color;
        if (swatch_custom && i == 0)
            color = swatch_custom_color;
        else {
            const Swatch *s = &swatches[i - (swatch_custom ? 1 : 0)];
            color = (SDL_Color) { s->r, s->g, s->b, 0xFF };
        }
        swatch_texture[i] = rounded_rect(swatch_px, swatch_px, radius, color, 0);
    }
    swatch_ring = rounded_rect(swatch_px + 2 * swatch_ring_pad, swatch_px + 2 * swatch_ring_pad, radius + swatch_ring_pad, white, stroke);

    int pad = px(POPUP_PAD);
    int width = swatch_count * swatch_px + (swatch_count - 1) * px(SWATCH_GAP) + 2 * pad + 2 * swatch_ring_pad;
    if (width < px(0.60F))
        width = px(0.60F);
    label_set(&popup_title, ITEM_NAME(item), &label_info);
    int height = pad * 2 + popup_title.rect.h + px(POPUP_GAP) * 2 + swatch_px + 2 * swatch_ring_pad + label_info.font_size * 2;
    make_popup_background(width, height);
    if (popup_bg != NULL)                       // the color picker windows are see-through (ColorPickerOpacity in [Appearance])
        SDL_SetTextureAlphaMod(popup_bg, (Uint8) (config.color_picker_opacity_pct * 255 / 100));
    mode = MODE_SWATCH;
    pop_reset(&popup_pop);
}

// ---- applying a choice ----

static bool value_is(const char *a, const char *b)
{
    return a != NULL && b != NULL && !strcmp(a, b);
}

static void apply_list_choice(void)
{
    if (list_count == 0)
        return;
    const char *value = list_items[list_sel].value;
    switch (list_kind) {
        case LIST_LANGUAGE:
            if (!value_is(value, follows_system_language() ? "System" : config.language)) {
                if (save_setting("Regional", "Language", value)) {
                    free(config.language);
                    config.language = strdup(value);
                    char reopen[32];
                    snprintf(reopen, sizeof(reopen), "settings:%d", (int) ITEM_LANGUAGE);
                    launcher_relaunch(reopen);          // does not come back if it worked
                    show_status(tr("Restart the launcher to use the new language"));
                }
            }
            break;

        case LIST_CLOCK: {
            TimeFormat format = value_is(value, "12hr") ? FORMAT_TIME_12HR : value_is(value, "24hr") ? FORMAT_TIME_24HR : FORMAT_TIME_AUTO;
            if (save_setting("Clock", "TimeFormat", value)) {
                config.clock_time_format = format;
                header_apply_formats();
            }
            break;
        }

        case LIST_DATE: {
            DateFormat format = value_is(value, "Big") ? FORMAT_DATE_BIG : value_is(value, "Little") ? FORMAT_DATE_LITTLE :
                                value_is(value, "MDY") ? FORMAT_DATE_MDY : value_is(value, "DMY") ? FORMAT_DATE_DMY :
                                value_is(value, "YMD") ? FORMAT_DATE_YMD : FORMAT_DATE_AUTO;
            if (save_setting("Clock", "DateFormat", value)) {
                config.clock_date_format = format;
                header_apply_formats();
            }
            break;
        }

        case LIST_LAYOUT:
        case LIST_SIDE: {
            // The header is built once when the program starts, so these start it again (like the colors)
            bool layout = (list_kind == LIST_LAYOUT);
            bool stacked = value_is(value, "true");
            bool right = value_is(value, "right");
            if (layout ? stacked == config.header_clock_stacked : right == (config.header_side == ALIGNMENT_RIGHT))
                break;
            if (save_setting("Header", layout ? "ClockStacked" : "ClockSide", value)) {
                if (layout)
                    config.header_clock_stacked = stacked;
                else
                    config.header_side = right ? ALIGNMENT_RIGHT : ALIGNMENT_LEFT;
                char reopen[32];
                snprintf(reopen, sizeof(reopen), "settings:%d", layout ? (int) ITEM_CLOCK_LAYOUT : (int) ITEM_CLOCK_SIDE);
                launcher_relaunch(reopen);          // does not come back if it worked
                show_status(tr("Restart the launcher to use the new layout"));
            }
            break;
        }

        case LIST_WEATHER_SIDE:
            if (save_setting("Weather", "Side", value)) {
                if (value_is(value, "off"))
                    config.weather_enabled = false;
                else {
                    config.weather_enabled = true;
                    config.weather_side = value_is(value, "right") ? ALIGNMENT_RIGHT : ALIGNMENT_LEFT;
                }
                header_place_weather();
            }
            break;

        case LIST_WEATHER_UNIT:
            if (save_setting("Weather", "Unit", value)) {
                config.weather_fahrenheit = value_is(value, "F");
                weather_apply_settings();
            }
            break;

        case LIST_BLUR: {
            int blur = atoi(value);
            if (blur != config.wallpaper_blur && save_setting("Wallpaper", "Blur", value)) {
                config.wallpaper_blur = blur;
                char reopen[32];
                snprintf(reopen, sizeof(reopen), "settings:%d", (int) ITEM_WP_BLUR);
                launcher_relaunch(reopen);          // the blur is part of the wallpaper picture: start again
                show_status(tr("Restart the launcher to use the new blur"));
            }
            break;
        }

        case LIST_DIM: {
            int percent = atoi(value);
            if (save_setting("Wallpaper", dim_key(dim_item), value)) {
                *dim_value(dim_item) = (float) percent / 100.0F;
                wallpaper_refresh_dim();
            }
            break;
        }

        case LIST_FONT: {
            const char *current = config.title_font_path != NULL ? config.title_font_path : "";
            if (!value_is(value, current) && save_setting("Appearance", "Font", value)) {
                char reopen[32];
                snprintf(reopen, sizeof(reopen), "settings:%d", (int) ITEM_FONT);
                launcher_relaunch(reopen);          // the font is loaded when the program starts: start again
                show_status(tr("Restart the launcher to use the new font"));
            }
            break;
        }

        case LIST_AUDIO_DEVICE:
            if (!audio_set_default(value))
                show_status(tr("Could not change the playback device"));
            read_audio();
            break;

        case LIST_BT_DEVICE:
            if (bt_working()) {
                show_status(tr("Bluetooth is busy, try again in a moment"));
                break;
            }
            for (int i = 0; i < bt_count(); i++) {
                const BtDevice *device = bt_device(i);
                if (device != NULL && !strcmp(device->mac, value)) {
                    if (device->connected)
                        bt_disconnect(device->mac);
                    else
                        bt_connect(device->mac, device->paired);
                    break;
                }
            }
            break;

        case LIST_REGION:
            if (value[0] == '\0' || !strchr(value, '/')) {
                // "System default", or a region that is a time zone by itself (UTC)
                bool has_cities = false;
                for (int i = 0; i < num_zones && value[0] != '\0'; i++) {
                    if (!strncmp(zones[i], value, strlen(value)) && zones[i][strlen(value)] == '/')
                        has_cities = true;
                }
                if (has_cities) {
                    char region[96];
                    snprintf(region, sizeof(region), "%s", value);
                    open_city_list(region);
                    return;
                }
                if (save_setting("Regional", "TimeZone", value[0] != '\0' ? value : "System")) {
                    free(config.time_zone);
                    config.time_zone = value[0] != '\0' ? strdup(value) : NULL;
                    apply_time_zone(config.time_zone);
                    header_apply_formats();
                }
            }
            break;

        case LIST_CITY:
            if (save_setting("Regional", "TimeZone", value)) {
                free(config.time_zone);
                config.time_zone = strdup(value);
                apply_time_zone(config.time_zone);
                header_apply_formats();
            }
            break;
    }
    snapshot_popup();
    free_list();
    build_values();
    mode = MODE_PAGE;
}

static void apply_swatch(void)
{
    SDL_Color chosen;
    if (swatch_custom && swatch_sel == 0)
        chosen = swatch_custom_color;
    else {
        const Swatch *s = &swatches[swatch_sel - (swatch_custom ? 1 : 0)];
        chosen = (SDL_Color) { s->r, s->g, s->b, 0xFF };
    }
    Item item = swatch_item;
    SDL_Color *color = item_color(item);
    snapshot_popup();
    free_swatches();
    mode = MODE_PAGE;
    if (chosen.r == color->r && chosen.g == color->g && chosen.b == color->b)
        return;                                         // the same color: nothing to do

    char hex[16];
    snprintf(hex, sizeof(hex), "#%02X%02X%02X", chosen.r, chosen.g, chosen.b);
    if (!save_setting("Appearance", item == ITEM_TEXT_COLOR ? "TextColor" : "AccentColor", hex))
        return;
    *color = chosen;
    build_values();

    // Colors are baked into every picture on the screen, so the program starts itself again with the new
    // color (it comes straight back to this page).
    char reopen[32];
    snprintf(reopen, sizeof(reopen), "settings:%d", (int) item);
    launcher_relaunch(reopen);
    show_status(tr("Restart the launcher to use the new color"));
}

// ---- input ----

void settings_activate(void)
{
    if (!shown)
        return;
    if (mode == MODE_LIST) {
        apply_list_choice();
        return;
    }
    if (mode == MODE_SWATCH) {
        apply_swatch();
        return;
    }
    if (!in_content) {                                      // Enter on a category goes into it
        in_content = true;
        focus = CATEGORIES[category].first;
        return;
    }
    switch ((Item) focus) {
        case ITEM_AUDIO_HOME:
        case ITEM_BT_HOME:
        case ITEM_WP_HOME:
        case ITEM_NET_HOME:     toggle_button(CATEGORIES[category].button, (Item) focus); break;
        case ITEM_AUDIO_DEVICE: open_audio_device_list();       break;
        case ITEM_AUDIO_VOLUME:
            if (audio_toggle_mute())
                read_audio();
            break;
        case ITEM_AUDIO_SOUNDS: toggle_system_sounds();         break;
        case ITEM_BT_POWER:
            if (bt_available() && bt_state() != BT_NO_ADAPTER && !bt_working())
                bt_power(bt_state() != BT_ON);
            break;
        case ITEM_BT_DEVICES:   open_bt_list();                 break;
        case ITEM_BT_SCAN:
            if (!bt_available() || bt_state() == BT_NO_ADAPTER)
                show_status(tr("No Bluetooth adapter found"));
            else if (!bt_working())
                bt_scan();
            break;
        case ITEM_WP_BLUR:      open_blur_list();               break;
        case ITEM_WP_DIM_TOP:
        case ITEM_WP_DIM_BOTTOM:
        case ITEM_WP_DIM_START:
        case ITEM_WP_DIM_END:   open_dim_list((Item) focus);    break;
        case ITEM_LANGUAGE:     open_language_list();           break;
        case ITEM_TIMEZONE:     open_region_list();             break;
        case ITEM_FONT:         open_font_list();               break;
        case ITEM_CLOCK:        open_clock_list();              break;
        case ITEM_DATE:         open_date_list();               break;
        case ITEM_CLOCK_LAYOUT: open_layout_list();             break;
        case ITEM_CLOCK_SIDE:   open_side_list();               break;
        case ITEM_TEXT_COLOR:   open_swatches(ITEM_TEXT_COLOR); break;
        case ITEM_ACCENT_COLOR: open_swatches(ITEM_ACCENT_COLOR); break;
        case ITEM_WEATHER_SIDE: open_weather_side_list();       break;
        case ITEM_WEATHER_UNIT: open_weather_unit_list();       break;
        default: break;
    }
}

void settings_back(void)
{
    if (!shown)
        return;
    if (mode == MODE_LIST && list_kind == LIST_CITY) {
        open_region_list();                                 // back from the cities to the regions
        for (int i = 0; i < list_count; i++) {
            if (!strcmp(list_items[i].value, tz_region)) {
                list_sel = i;
                list_scroll = i >= LIST_VISIBLE ? i - LIST_VISIBLE + 1 : 0;
            }
        }
    }
    else if (mode == MODE_LIST) {
        snapshot_popup();
        free_list();
        mode = MODE_PAGE;
    }
    else if (mode == MODE_SWATCH) {
        snapshot_popup();
        free_swatches();
        mode = MODE_PAGE;
    }
    else if (in_content)
        in_content = false;                                 // back from the settings to the categories
    else
        settings_close();
}

static void settings_move_inner(int dx, int dy);

void settings_move(int dx, int dy)
{
    int a = focus, b = list_sel, c = swatch_sel, d = list_scroll, e = category;
    bool f = in_content;
    settings_move_inner(dx, dy);
    if (a != focus || b != list_sel || c != swatch_sel || d != list_scroll || e != category || f != in_content)
        sound_navigate();
}

static void settings_move_inner(int dx, int dy)
{
    if (!shown)
        return;
    if (mode == MODE_PAGE && !in_content) {                 // the categories
        if (dy != 0) {
            category += dy;
            if (category < 0)
                category = 0;
            if (category > NUM_CATEGORIES - 1)
                category = NUM_CATEGORIES - 1;
            focus = CATEGORIES[category].first;
            label_set(&content_title, tr(CATEGORIES[category].name), &title_info);
        }
        else if (dx > 0) {
            in_content = true;
            focus = CATEGORIES[category].first;
        }
    }
    else if (mode == MODE_PAGE && focus == ITEM_AUDIO_APPVOL && dx != 0 && dy == 0) {      // Left/Right change the volume of the launcher's own sounds
        int volume = config.sound_volume_pct + dx * VOLUME_STEP;
        volume = volume < 0 ? 0 : volume > 100 ? 100 : volume;
        if (sounds_on() && volume != config.sound_volume_pct) {         // (greyed out, and does nothing, while App Sounds is off)
            char text[16];
            snprintf(text, sizeof(text), "%i", volume);
            if (save_setting("Sound", "Volume", text)) {
                config.sound_volume_pct = volume;
                sound_reload();
                sound_navigate();               // so that you hear how loud it is now
                live_texts(true);
            }
        }
    }
    else if (mode == MODE_PAGE && focus == ITEM_AUDIO_VOLUME && audio_percent >= 0 && dx != 0 && dy == 0) {   // Left/Right change the volume
        {
            int volume = audio_percent + dx * VOLUME_STEP;
            volume = volume < 0 ? 0 : volume > 100 ? 100 : volume;
            if (audio_set_volume(volume)) {
                audio_percent = volume;
                audio_read_at = SDL_GetTicks();
                if (audio_muted && dx > 0 && audio_toggle_mute())
                    audio_muted = false;
            }
        }
    }
    else if (mode == MODE_PAGE) {                           // the settings of the category
        if (dx < 0 && dy == 0)
            in_content = false;
        focus += dy;
        if (focus < (int) CATEGORIES[category].first)
            focus = (int) CATEGORIES[category].first;
        if (focus > (int) CATEGORIES[category].first + CATEGORIES[category].count - 1)
            focus = (int) CATEGORIES[category].first + CATEGORIES[category].count - 1;
        if (focus == ITEM_AUDIO_APPVOL && !sounds_on() && dy != 0)         // greyed out: cannot be selected, so move on past it
            focus += dy;
    }
    else if (mode == MODE_LIST) {
        list_sel += dy;
        if (dx != 0)
            list_sel += dx * LIST_VISIBLE;                  // Left/Right jump a page, which helps with the long lists
        if (list_sel < 0)
            list_sel = 0;
        if (list_sel > list_count - 1)
            list_sel = list_count - 1;
        if (list_sel < list_scroll)
            list_scroll = list_sel;
        if (list_sel >= list_scroll + LIST_VISIBLE)
            list_scroll = list_sel - LIST_VISIBLE + 1;
    }
    else if (mode == MODE_SWATCH) {
        swatch_sel += dx;
        if (swatch_sel < 0)
            swatch_sel = 0;
        if (swatch_sel > swatch_count - 1)
            swatch_sel = swatch_count - 1;
    }
}

// ---- drawing ----

// The volume bar on the volume setting
static void draw_slider(int x, int center_y, int width, int height, int percent, bool muted)
{
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_Rect track = { x, center_y - height / 2, width, height };
    SDL_SetRenderDrawColor(renderer, 0xFF, 0xFF, 0xFF, 50);
    SDL_RenderFillRect(renderer, &track);
    SDL_Rect fill = track;
    fill.w = width * percent / 100;
    if (muted)
        SDL_SetRenderDrawColor(renderer, 0x8A, 0x8A, 0x8A, 0xFF);
    else
        SDL_SetRenderDrawColor(renderer, config.focus_color.r, config.focus_color.g, config.focus_color.b, 0xFF);
    SDL_RenderFillRect(renderer, &fill);
}

// The highest speed in a history, but never less than GRAPH_MIN_SCALE
static double graph_peak(const double *values)
{
    double peak = GRAPH_MIN_SCALE;
    for (int k = 0; k < graph_count; k++) {
        if (values[k] > peak)
            peak = values[k];
    }
    return peak;
}

// A traffic graph: just the line over a faint background
static void draw_graph(const SDL_Rect *area, bool upload)
{
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 0xFF, 0xFF, 0xFF, 18);
    SDL_RenderFillRect(renderer, area);
    if (graph_count < 2)
        return;
    const double *values = upload ? graph_tx : graph_rx;
    double peak = graph_peak(values);
    SDL_Color color = upload ? (SDL_Color) { 0xF2, 0xA6, 0x3B, 0xFF } : (SDL_Color) { 0x3D, 0xAE, 0xE9, 0xFF };
    int base = area->y + area->h - 1;
    int height = area->h - 3;
    double step = (double) (area->w - 1) / (double) (GRAPH_SECONDS - 1);
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, 0xFF);
    for (int k = 0; k + 1 < graph_count; k++) {
        int x0 = area->x + (int) ((double) (GRAPH_SECONDS - graph_count + k) * step + 0.5);
        int x1 = area->x + (int) ((double) (GRAPH_SECONDS - graph_count + k + 1) * step + 0.5);
        int y0 = base - (int) (values[k] / peak * (double) height);
        int y1 = base - (int) (values[k + 1] / peak * (double) height);
        y0 = y0 < area->y ? area->y : y0 > base ? base : y0;
        y1 = y1 < area->y ? area->y : y1 > base ? base : y1;
        SDL_RenderDrawLine(renderer, x0, y0, x1, y1);
        SDL_RenderDrawLine(renderer, x0, y0 < base ? y0 + 1 : y0, x1, y1 < base ? y1 + 1 : y1);
    }
}

// Where setting k of a category is. The "Show Icon on Home Page" setting (the last one) sits at the bottom of the page, on its own.
static bool is_home_row(const Category *cat, int k)
{
    return cat->button != NULL && k == cat->count - 1;
}

static int row_y(const Category *cat, int k, int rows_top, int pitch, const SDL_Rect *content)
{
    if (is_home_row(cat, k))
        return content->y + content->h - home_size.h;
    return rows_top + k * pitch;
}

static void draw_page(void)
{
    SDL_Rect panel, content;
    int side_w;
    geometry(&panel, &side_w, &content);
    // The settings area is solid; the list of categories lets the wallpaper show through
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 0x24, 0x27, 0x2D, 0xFF);
    SDL_Rect right = { panel.x + side_w, panel.y, panel.w - side_w, panel.h };
    SDL_RenderFillRect(renderer, &right);
    SDL_SetRenderDrawColor(renderer, 0x1A, 0x1C, 0x28, (Uint8) ((100 - config.settings_sidebar_transparency_pct) * 255 / 100));
    SDL_Rect left = { panel.x, panel.y, side_w, panel.h };
    SDL_RenderFillRect(renderer, &left);

    // The categories
    int pad = px(PANEL_PAD);
    int side_x = panel.x + pad / 2;
    draw_label(&title_label, panel.x + pad, panel.y + pad, 0xFF);
    int side_top = panel.y + pad + title_label.rect.h + px(TITLE_TO_ROWS);
    int side_pitch = px(SIDE_ITEM_HEIGHT) + px(SIDE_ITEM_GAP);
    if (side_fill != NULL) {                                // the highlight glides to the chosen category
        SDL_Rect r = { side_x, glide_to(&side_glide, side_top + category * side_pitch, config.submenu_focus_anim_ms), side_pill.w, side_pill.h };
        SDL_SetTextureAlphaMod(side_fill, (Uint8) (!in_content && mode == MODE_PAGE ? PILL_FILL_ALPHA : PILL_FILL_ALPHA / 2));
        SDL_RenderCopy(renderer, side_fill, NULL, &r);
        if (side_outline != NULL && !in_content && mode == MODE_PAGE)
            SDL_RenderCopy(renderer, side_outline, NULL, &r);
    }
    int icon_size = px(SIDE_ICON_SIZE);
    for (int c = 0; c < NUM_CATEGORIES; c++) {
        const Label *label = &side_label[c];
        int item_y = side_top + c * side_pitch;
        Uint8 alpha = c == category ? 0xFF : 205;
        int text_x = side_x + px(ROW_PAD_X);
        if (side_icon[c] != NULL) {
            SDL_Rect r = { text_x, item_y + (side_pill.h - icon_size) / 2, icon_size, icon_size };
            SDL_SetTextureAlphaMod(side_icon[c], alpha);
            SDL_RenderCopy(renderer, side_icon[c], NULL, &r);
            text_x += icon_size + px(SIDE_ICON_GAP);
        }
        draw_label(label, text_x, item_y + (side_pill.h - label->rect.h) / 2, alpha);
    }

    // The settings of the chosen category
    int x = content.x;
    draw_label(&content_title, x, content.y, 0xFF);
    int rows_top = content.y + content_title.rect.h + px(TITLE_TO_ROWS);
    int pitch = row_size.h + px(ROW_GAP);
    int row_pad = px(ROW_PAD_X);
    int dot = px(DOT_SIZE);
    const Category *cat = &CATEGORIES[category];

    for (int k = 0; k < cat->count; k++) {                  // the shadows first, so no card is covered by the shadow of the next one
        bool small = is_home_row(cat, k);
        SDL_Texture *card = small ? home_card : row_card;
        if (card != NULL) {
            SDL_Rect r = { x, row_y(cat, k, rows_top, pitch, &content), small ? home_size.w : row_size.w, small ? home_size.h : row_size.h };
            shadow_draw(card, NULL, &r, &config.shadow_setting_rows);
        }
    }
    for (int k = 0; k < cat->count; k++) {                  // the cards behind the settings
        bool small = is_home_row(cat, k);
        SDL_Texture *card = small ? home_card : row_card;
        if (card != NULL) {
            SDL_Rect r = { x, row_y(cat, k, rows_top, pitch, &content), small ? home_size.w : row_size.w, small ? home_size.h : row_size.h };
            SDL_RenderCopy(renderer, card, NULL, &r);
        }
    }
    int focus_k = focus - (int) cat->first;
    if (in_content && row_fill != NULL && focus_k >= 0 && focus_k < cat->count) {   // the highlight glides to the chosen setting
        bool small = is_home_row(cat, focus_k);
        SDL_Texture *fill_texture = small ? home_fill : row_fill;
        SDL_Texture *outline_texture = small ? home_outline : row_outline;
        SDL_Rect r = { x, glide_to(&page_glide, row_y(cat, focus_k, rows_top, pitch, &content), config.submenu_focus_anim_ms),
                       small ? home_size.w : row_size.w, small ? home_size.h : row_size.h };
        if (fill_texture != NULL) {
            SDL_SetTextureAlphaMod(fill_texture, (Uint8) (mode == MODE_PAGE ? PILL_FILL_ALPHA : PILL_FILL_ALPHA / 2));
            SDL_RenderCopy(renderer, fill_texture, NULL, &r);
        }
        if (outline_texture != NULL && mode == MODE_PAGE)
            SDL_RenderCopy(renderer, outline_texture, NULL, &r);
    }
    for (int k = 0; k < cat->count; k++) {
        int i = (int) cat->first + k;
        int y = row_y(cat, k, rows_top, pitch, &content);
        bool chosen = in_content && i == focus;
        const Label *label = &item_label[i];
        const Label *value = &item_value[i];
        bool home_row = is_home_row(cat, k);
        int line_gap = value->rect.h > 0 && !home_row ? px(ROW_LINE_GAP) : 0;
        int block_h = label->rect.h + line_gap + value->rect.h;          // the name with its value under it, in the middle of the card
        bool greyed = i == ITEM_AUDIO_APPVOL && !sounds_on();           // App Volume has nothing to do while App Sounds is off
        if (home_row) {                                                 // the small button: the name on the left, On / Off on the right
            int text_y = y + (home_size.h - label->rect.h) / 2;
            draw_label(label, x + row_pad, text_y, chosen ? 0xFF : 235);
            draw_label(value, x + home_size.w - row_pad - value->rect.w, y + (home_size.h - value->rect.h) / 2, chosen ? 0xFF : 170);
        }
        else {
            int text_y = y + (row_size.h - block_h) / 2;
            draw_label(label, x + row_pad, text_y, greyed ? 95 : chosen ? 0xFF : 235);
            draw_label(value, x + row_pad, text_y + label->rect.h + line_gap, greyed ? 70 : chosen ? 0xFF : 170);
        }
        if (i == ITEM_AUDIO_VOLUME && audio_percent >= 0)
            draw_slider(x + row_size.w - row_pad - px(SLIDER_WIDTH), y + row_size.h / 2, px(SLIDER_WIDTH), px(SLIDER_HEIGHT), audio_percent, audio_muted);
        if (i == ITEM_AUDIO_APPVOL)
            draw_slider(x + row_size.w - row_pad - px(SLIDER_WIDTH), y + row_size.h / 2, px(SLIDER_WIDTH), px(SLIDER_HEIGHT), sounds_on() ? config.sound_volume_pct : 0, !sounds_on());
        if (i == ITEM_NET_DOWN || i == ITEM_NET_UP) {
            int margin = px(GRAPH_MARGIN);
            int width = (int) ((float) row_size.w * GRAPH_WIDTH_SHARE);
            SDL_Rect area = { x + row_size.w - row_pad - width, y + margin, width, row_size.h - 2 * margin };
            draw_graph(&area, i == ITEM_NET_UP);
        }
        if ((i == ITEM_TEXT_COLOR || i == ITEM_ACCENT_COLOR) && dot_texture[i - ITEM_TEXT_COLOR] != NULL) {      // the color itself, at the right edge
            SDL_Rect d = { x + row_size.w - row_pad - dot, y + (row_size.h - dot) / 2, dot, dot };
            SDL_RenderCopy(renderer, dot_texture[i - ITEM_TEXT_COLOR], NULL, &d);
        }
    }
}

static void draw_list_popup(void)
{
    SDL_Rect panel = popup_rect();
    int pad = px(POPUP_PAD);
    if (popup_bg != NULL)
        SDL_RenderCopy(renderer, popup_bg, NULL, &panel);
    draw_label(&popup_title, panel.x + pad, panel.y + pad, 0xFF);
    int y = panel.y + pad + popup_title.rect.h + px(POPUP_GAP);
    int item_h = px(LIST_ITEM_HEIGHT);
    if (list_sel >= list_scroll && list_sel < list_count && list_sel < list_scroll + LIST_VISIBLE) {   // the highlight glides to the chosen item
        SDL_Rect pill = { panel.x + pad, glide_to(&pill_glide, y + (list_sel - list_scroll) * item_h, config.submenu_focus_anim_ms),
                          pill_size.w, pill_size.h };
        if (pill_fill != NULL)
            SDL_RenderCopy(renderer, pill_fill, NULL, &pill);
        if (pill_outline != NULL)
            SDL_RenderCopy(renderer, pill_outline, NULL, &pill);
    }
    for (int i = list_scroll; i < list_count && i < list_scroll + LIST_VISIBLE; i++) {
        bool chosen = (i == list_sel);
        const Label *label = &list_items[i].label;
        draw_label(label, panel.x + pad + px(ROW_PAD_X), y + (item_h - label->rect.h) / 2, chosen ? 0xFF : 215);
        y += item_h;
    }
}

static void draw_swatch_popup(void)
{
    SDL_Rect panel = popup_rect();
    int pad = px(POPUP_PAD);
    if (popup_bg != NULL)
        SDL_RenderCopy(renderer, popup_bg, NULL, &panel);
    draw_label(&popup_title, panel.x + pad, panel.y + pad, 0xFF);

    int gap = px(SWATCH_GAP);
    int total = swatch_count * swatch_px + (swatch_count - 1) * gap;
    int x = panel.x + (panel.w - total) / 2;
    int y = panel.y + pad + popup_title.rect.h + px(POPUP_GAP) + swatch_ring_pad;
    for (int i = 0; i < swatch_count && i < 16; i++) {
        SDL_Rect r = { x + i * (swatch_px + gap), y, swatch_px, swatch_px };
        if (swatch_texture[i] != NULL)
            SDL_RenderCopy(renderer, swatch_texture[i], NULL, &r);
        if (i == swatch_sel && swatch_ring != NULL) {
            SDL_Rect ring = { glide_to(&swatch_glide, r.x, config.submenu_focus_anim_ms) - swatch_ring_pad, r.y - swatch_ring_pad, swatch_px + 2 * swatch_ring_pad, swatch_px + 2 * swatch_ring_pad };
            SDL_SetTextureColorMod(swatch_ring, 0xFF, 0xFF, 0xFF);
            SDL_RenderCopy(renderer, swatch_ring, NULL, &ring);
        }
    }

    // The name of the color under the swatches
    char name[96];
    if (swatch_custom && swatch_sel == 0)
        color_name(swatch_item, swatch_custom_color, name, sizeof(name));
    else
        snprintf(name, sizeof(name), "%s", tr(swatches[swatch_sel - (swatch_custom ? 1 : 0)].name));
    static Label name_label;
    static char shown_name[96] = "";
    if (strcmp(shown_name, name) != 0) {
        label_set(&name_label, name, &value_info);
        snprintf(shown_name, sizeof(shown_name), "%s", name);
    }
    draw_label(&name_label, panel.x + (panel.w - name_label.rect.w) / 2, y + swatch_px + swatch_ring_pad + px(POPUP_GAP) / 2, 0xFF);
}

void settings_draw(void)
{
    if (!shown) {
        float c = pop_closing(&page_pop, config.submenu_open_ms);       // the page fading out after it was closed
        if (c < 1.0F)
            pop_draw_closing(&page_pop, c);
        c = pop_closing(&popup_pop, config.submenu_open_ms);
        if (c < 1.0F)
            pop_draw_closing(&popup_pop, c);
        return;
    }
    // The page fades in and slides up a little when it opens, a list or the colors grow in when they open
    update_live(false);
    float page_t = pop_progress(&page_pop, config.submenu_open_ms);
    bool page_off = page_t < 1.0F && pop_begin(&page_pop);
    draw_page();
    if (page_off)
        pop_end(&page_pop, page_t, geo.screen_width / 2, geo.screen_height / 2, 1.0F, px(0.03F));
    if (mode == MODE_LIST || mode == MODE_SWATCH) {
        SDL_Rect where = popup_rect();
        float popup_t = pop_progress(&popup_pop, config.submenu_open_ms);
        bool popup_off = popup_t < 1.0F && pop_begin(&popup_pop);
        if (mode == MODE_LIST)
            draw_list_popup();
        else
            draw_swatch_popup();
        if (popup_off)
            pop_end(&popup_pop, popup_t, where.x + where.w / 2, where.y + where.h / 2, 0.92F, 0);
    }
    else {
        float c = pop_closing(&popup_pop, config.submenu_open_ms);      // a list that was just closed fades out
        if (c < 1.0F)
            pop_draw_closing(&popup_pop, c);
    }

    // A message at the bottom when something went wrong (there is no controls line any more)
    const Label *hint = NULL;
    if (status_label.texture != NULL && SDL_GetTicks() < status_until)
        hint = &status_label;
    if (hint != NULL && hint->texture != NULL)
        draw_label(hint, (geo.screen_width - hint->rect.w) / 2, geo.screen_height - px(HINT_BOTTOM) - hint->rect.h, 200);
}
