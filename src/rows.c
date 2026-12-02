// Plasma Bigscreen style rows: vertically stacked rows of tiles
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>
#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>
#include "launcher.h"
#include <launcher_config.h>
#include "image.h"
#include "util.h"
#include "debug.h"
#include "rows.h"
#include "sound.h"
#include "pop.h"
#include "header.h"
#include "weather.h"
#include "shadow.h"
#include "confwrite.h"
#include "lang.h"
#include "wallpaper.h"
#include <time.h>
#ifndef _WIN32
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#endif
#include "layout.h"
#include "applist.h"
#include "recent.h"
#include "herofx.h"

extern Config config;
extern Geometry geo;
extern SDL_Renderer *renderer;

// Layout constants. Everything is a fraction of the screen height (except
// LEFT_MARGIN, which is a fraction of the width), so the look scales to any
// resolution. The values were measured from a Plasma Bigscreen screenshot.
#define TILE_WIDTH          0.2926F
#define TILE_HEIGHT         0.1829F
#define TILE_GAP            0.0227F
#define TILE_RADIUS         0.0076F
#define FOCUS_PADDING       0.0080F   // how much bigger the focused tile is, per side
#define FOCUS_OUTLINE       0.0040F
#define SEARCH_BOX_RADIUS   14          // the search box's corner radius, as a percent of its height
#define TITLE_TO_TILES      0.0680F   // row title top -> tile top
#define TILES_TO_NAME       0.0139F   // tile bottom -> name text
#define ROW_PITCH           0.3455F   // distance between rows
#define FOCUS_ROW_TOP       0.5000F   // where the focused row's title sits
#define CLIP_TOP            0.1900F   // rows scrolled above this line are cut off
#define FONT_ROW_TITLE      0.0378F
#define FONT_TILE_NAME      0.0252F
#define FONT_TILE_SUBTITLE  0.0177F
#define LEFT_MARGIN         LAYOUT_SIDE_MARGIN   // shared with the header
#define SCROLL_TIME_MS      ((float) (config.scroll_ms > 0 ? config.scroll_ms : 1))   // [Tiles] ScrollMs
#define SLIDE_TIME_MS       110.0F    // edit mode: how fast a moved row or tile slides into its new place
#define SLIDE_CAMERA_MS     140.0F    // edit mode: how fast the screen follows a row that was moved
#define CAMERA_HOLD_MS      90        // ...and it waits this long first, so the swap can be seen
#define TITLE_DIM_ALPHA     150
#define SUBTITLE_ALPHA      170
#define MIN_FONT_SIZE       8
#define FONT_EDIT_HINT      0.0260F
#define EDIT_HINT_BOTTOM    0.0400F   // distance from the bottom of the screen to the hint
#define EDIT_HINT_PAD_X     0.0220F
#define EDIT_HINT_PAD_Y     0.0120F
#define EDIT_BAR_BORDER     0.0030F   // the white line around the dark bars of the edit mode
#define EDIT_BANNER_TOP     0.0300F   // distance from the top of the screen to the "Edit Mode Active" label
#define EDIT_PULSE_MS       1000      // the outline of the tile (or row name) being moved fades in and out
#define TITLE_PILL_PAD_X    0.0140F   // the highlight around a row name in edit mode
#define TITLE_PILL_PAD_Y    0.0030F
#define TITLE_PILL_FILL     60        // alpha of the fill inside that highlight
#define EDIT_STAGES         6         // help bars: 0 choose, 1 move tile, 2 move row, 3 row name chosen, 4 Rename chosen, 5 typing
#define RENAME_MAX_BYTES    60
#define RENAME_BUTTON_PAD_X 0.0130F   // the Rename button beside a selected row name
#define RENAME_BUTTON_GAP   0.0150F
#define RENAME_BLINK_MS     500       // the typing cursor

typedef struct {
    Menu        *menu;
    SDL_Texture *title_texture;
    SDL_Rect    title_rect;
    Entry       *selected;
    int         selected_index;
    float       scroll_x;       // current horizontal scroll, in tiles
    float       scroll_target;  // where scroll_x is easing towards
    float       slide;          // edit mode: how far (in rows) the row is still sliding towards its place
    SDL_Texture *title_fill;    // edit mode: the highlight behind the row name
    SDL_Texture *title_outline;
    SDL_Rect    pill_rect;      // size of that highlight (x and y are worked out when drawing)
} Row;

// ---- The Recent row ----
// It is the first row (the second, if the Top Picks row is shown). Its tiles are copies of the tiles of the apps you started, newest first.
// It is not in config.ini, and the pencil button leaves it alone.
#define RECENT_NAME "Recent"
static Entry recent_pool[RECENT_KEEP];
static Menu recent_menu;
static bool recent_shown = false;
static RecentState *recent_state;
static char recent_file[1024];
static bool recent_file_ok = false;

// ---- The Favorites row ----
// Optional: it only exists while at least one app is a favorite (added with the options menu on an app).
// It comes right after the Recent row, is not in config.ini, and the pencil button leaves it alone.
#define FAVORITES_NAME "Favorites"
static Entry fav_pool[RECENT_KEEP];
static Menu fav_menu;
static bool fav_shown = false;
static RecentState *fav_state;
static char fav_file[1024];
static bool fav_file_ok = false;
static bool fav_allowed = true;         // false if your config.ini has its own row called Favorites

// ---- The Top Picks row ----
// Optional: it only exists while the helper (couch-potato-picks) has found something to show: videos from your YouTube
// recommendations and the movies and shows you are in the middle of on Jellyfin. It is always the very first row, above Recent,
// is not in config.ini, and the pencil button leaves it alone. Turned on with Enabled=true in [TopPicks].
#define PICKS_MAX 16
#define PICKS_NAME "Top Picks for You"
// What the big artwork above the row shows for a pick (made the first time the pick is highlighted)
typedef struct {
    char *hero, *kicker, *heading, *desc;
    char *logo, *ltitle;                            // Jellyfin: the picture of the title of the show or movie, and the line that goes under it
    SDL_Texture *art, *kicker_tex, *heading_tex, *desc_tex, *logo_tex;
    SDL_Rect kicker_rect, heading_rect, desc_rect, logo_rect;     // (logo_rect is the size of the picture itself)
    bool built;
    bool logo_mode;                                 // the logo is shown big, then the episode name and the description
    bool youtube;                                   // a YouTube video: the channel picture and name, then the title (no description)
} PickInfo;
static PickInfo picks_info[2][PICKS_MAX];
static int hero_w, hero_h, hero_text_w, hero_text_left, hero_text_bottom;
static int hero_logo_top, hero_logo_bottom, hero_logo_maxw, hero_ltitle_y, hero_ldesc_y;      // the layout with a logo
static int hero_slot_top, hero_slot_bottom;                  // the space between the small line and the description: the title is centered in it
static int hero_kicker_y, hero_heading_y, hero_desc_y;       // where the three texts start: fixed, so they never move up and down with the length of the description
static TextInfo hero_kicker_info, hero_heading_info, hero_desc_info;
static int hero_avatar_d;                      // the size of the round channel picture of a YouTube video
static TextInfo hero_chan_info, hero_heading_mid_info;     // the channel name, and the title when it needs two lines (YouTube)
static TextInfo hero_title_info;               // the episode name (or tagline) under a logo
static TextInfo hero_heading_small_info;      // the title in a smaller size, for a title that is too long for one line
static SDL_Color hero_shadow = { 0, 0, 0, 190 };
static int hero_idx = -1;                  // the pick whose artwork is shown (-1: none, the wallpaper shows as usual)
static int hero_old = -1;                  // the one that is fading out
static float hero_t = 1.0F;                // 0 to 1: how far the change between them has come
static float hero_vis = 0.0F;              // 0 to 1: how much of the screen the artwork has taken (the rows above make room)
#define HERO_FADE_MS 350.0F
static Entry picks_pool[2][PICKS_MAX];     // two sets: the one on screen stays valid while the next one is made
static int picks_n[2];
static int picks_cur = 0;
static Menu picks_menu;
static bool picks_shown = false;
static bool force_tile_bg = false;
static char picks_file[1024];
static long picks_mtime = -1;
static Uint32 picks_next_run = 0;
static Uint32 picks_next_check = 0;
#ifndef _WIN32
static pid_t picks_child = 0;
#endif

static struct {
    int margin_x;
    int tile_w;
    int tile_h;
    int gap;
    int radius;
    int pad;
    int title_to_tiles;
    int title_dy;                  // a smaller row name is moved down by this much, so it stays as close to the tiles as the standard one
    int tiles_to_name;
    int pitch;
    int focus_top;
    int clip_top;
    int visible_tiles;
} layout;

static Row *rows = NULL;
static int num_rows = 0;
static int focus_row = 0;
static float scroll_y = 0.0F;      // current vertical position in rows, eases towards focus_row
static Uint32 camera_hold_until = 0;   // edit mode: the screen does not follow a moved row before this time
static bool active = false;
static bool has_focus = true;      // false while the keyboard focus is in the header
static Uint32 last_ticks = 0;
static SDL_Texture *outline_texture = NULL;
static SDL_Color text_color = { 0xFF, 0xFF, 0xFF, 0xFF };
static TextInfo row_title_info;
static TextInfo name_info;
static TextInfo subtitle_info;

// The Top Picks row has a tile size of its own ([TopPicks] TileWidthPercent and so on). While it is built, drawn or scrolled,
// geom_swap_picks() puts its sizes in the place of the usual ones, and calling it again puts the usual ones back.
static struct {
    bool ready;
    int w, h, radius, visible;
    SDL_Texture *outline;
    TextInfo name, subtitle;
} picks_geom;

static bool geom_swapped = false;                // true while the Top Picks sizes are the ones in use

static void geom_swap_picks(void)
{
    if (!picks_geom.ready)
        return;
    geom_swapped = !geom_swapped;
    int t = layout.tile_w; layout.tile_w = picks_geom.w; picks_geom.w = t;
    t = layout.tile_h; layout.tile_h = picks_geom.h; picks_geom.h = t;
    t = layout.radius; layout.radius = picks_geom.radius; picks_geom.radius = t;
    t = layout.visible_tiles; layout.visible_tiles = picks_geom.visible; picks_geom.visible = t;
    SDL_Texture *o = outline_texture; outline_texture = picks_geom.outline; picks_geom.outline = o;
    TextInfo text = name_info; name_info = picks_geom.name; picks_geom.name = text;
    text = subtitle_info; subtitle_info = picks_geom.subtitle; picks_geom.subtitle = text;
}
static TextInfo hint_info;
static bool editing = false;       // the pencil button was pressed: arrows move rows and tiles
static bool grabbed = false;       // in edit mode: a tile or row has been picked up, so the arrows move it
static bool on_title = false;      // in edit mode: the row name is selected instead of a tile

// ---- The apps list (the dotted-square button): every app in one big grid, with a sort choice at the top ----
#define APPS_TITLE_TO_GRID   0.0400F   // bottom of the "Apps" title -> top of the first row of tiles
#define APPS_ROW_PITCH       0.2750F   // distance between two rows of tiles
#define APPS_RIGHT_MARGIN    0.0200F
#define APPS_SORT_GAP        0.0450F   // title -> "Sort:"
#define APPS_CHIP_GAP        0.0130F
#define SEARCH_MAX_BYTES     40
#define SEARCH_BOX_WIDTH     0.6200F   // the search box, as a fraction of the screen height
#define APPS_MENU_PAD        0.0080F   // space around the list of the other sorts
#define APPS_CHIP_PAD_X      0.0140F
#define APPS_CHIP_PAD_Y      0.0070F

typedef struct {
    Entry *entry;
    long  seq;                  // 1, 2, 3 ... in the order the apps were first seen (for "Date Added")
} AppItem;

static AppItem *app_items;
static int num_apps;
static int *app_order;          // the order shown on screen: app_order[k] is an index into app_items
static int *grid_order;         // the apps the grid shows right now (all of them, or the search results): indexes into app_items
static int grid_count;
static AppsState *apps_state;
static char apps_state_file[1024];
static bool apps_state_file_ok = false;
static bool apps_shown = false; // the list is open
static bool apps_on_sort = false;   // the highlight is on the sort choices instead of a tile
static Pop sort_pop;                // the opening animation of the list of sorts
static bool apps_sort_open = false; // the list of the other sorts is showing under "Sort:"
static int apps_menu_focus = 0; // the highlighted one of those
static SDL_Texture *menu_bg;    // the dark panel behind that list
static SDL_Rect menu_bg_size;
static int apps_sel = 0;        // the highlighted tile, as a position in app_order
static int apps_cols = 1;
static float apps_scroll, apps_scroll_target;   // in rows of tiles
static SDL_Texture *apps_title_tex, *apps_label_tex;
static SDL_Rect apps_title_rect, apps_label_rect;
static SDL_Texture *chip_text[APPS_NUM_SORTS], *chip_fill[APPS_NUM_SORTS], *chip_outline[APPS_NUM_SORTS];
static SDL_Rect chip_text_rect[APPS_NUM_SORTS], chip_size[APPS_NUM_SORTS];
static const char *const chip_names[APPS_NUM_SORTS] = { "Alphabetically", "Date Added (Newest)", "Date Added (Oldest)" };
static bool apps_is_search = false; // the search is showing instead of the full list
static char search_text[SEARCH_MAX_BYTES + 1];
static int *search_order;       // the matching apps, best first
static int search_count;
static TextInfo search_info;
static SDL_Texture *search_title_tex, *search_hint_tex, *search_none_tex, *search_text_tex, *search_caret_tex, *box_fill, *box_outline;
static SDL_Rect search_title_rect, search_hint_rect, search_none_rect, search_text_rect, search_caret_rect, box_size;
static void collect_apps(void);
static bool on_button = false;     // in edit mode: the Rename button beside the selected row name has the highlight
static bool renaming = false;      // typing a new name for the row
static char rename_text[RENAME_MAX_BYTES + 1];
static SDL_Texture *button_text;                                   // the Rename button (just text)
static SDL_Rect button_text_rect, button_size;
static SDL_Rect button_hit;        // where the button was drawn last (for mouse clicks)
static bool button_visible = false;
static SDL_Texture *type_text, *type_caret, *type_fill, *type_outline;   // the name being typed (with and without the cursor)
static SDL_Rect type_text_rect, type_caret_rect, type_pill;
static SDL_Texture *hint_texture[EDIT_STAGES];     // the help bars, see EDIT_STAGES
static SDL_Texture *hint_bg_texture[EDIT_STAGES];
static SDL_Texture *hint_border_texture[EDIT_STAGES];
static SDL_Rect hint_rect[EDIT_STAGES];
static SDL_Rect hint_bg_rect[EDIT_STAGES];
static SDL_Texture *banner_border_texture;
static SDL_Texture *banner_texture, *banner_bg_texture;   // "Edit Mode Active" at the top of the screen
static SDL_Rect banner_rect, banner_bg_rect;

// Convert a fraction of the screen height to pixels
static int px(float fraction)
{
    return (int) (fraction * (float) geo.screen_height + 0.5F);
}

// A text size as set in the config: the standard size (a part of the screen height) times a percent (at least 30)
static int sized(float standard, int pct)
{
    return px(standard) * (pct < 30 ? 30 : pct) / 100;
}

// Make a rounded rectangle texture. stroke == 0 gives a filled rectangle,
// stroke > 0 gives just an outline of that thickness (stroke should be even).
SDL_Texture *rounded_rect(int w, int h, int radius, SDL_Color color, int stroke)
{
    char *svg = NULL;
    if (stroke > 0) {
        sprintf_alloc(&svg,
            "<svg viewBox=\"0 0 %i %i\"><rect x=\"%i\" y=\"%i\" width=\"%i\" height=\"%i\" rx=\"%i\" "
            "fill=\"none\" stroke=\"#%02X%02X%02X\" stroke-width=\"%i\"/></svg>",
            w, h, stroke / 2, stroke / 2, w - stroke, h - stroke, radius,
            color.r, color.g, color.b, stroke
        );
    }
    else {
        sprintf_alloc(&svg,
            "<svg viewBox=\"0 0 %i %i\"><rect width=\"%i\" height=\"%i\" rx=\"%i\" fill=\"#%02X%02X%02X\"/></svg>",
            w, h, w, h, radius, color.r, color.g, color.b
        );
    }
    if (svg == NULL)
        return NULL;
    SDL_Rect rect;
    SDL_Texture *texture = rasterize_svg(svg, w, h, &rect);
    free(svg);
    return texture;
}

// ---- Tile backgrounds: a solid color (the default), a gradient or a picture ----

// The picture behind the tiles is loaded once and kept, since every tile uses the same one
static char *tile_pic_path;
static SDL_Surface *tile_pic;

static SDL_Surface *tile_picture(const char *path)
{
    if (path == NULL)
        return NULL;
    if (tile_pic_path != NULL && strcmp(tile_pic_path, path) == 0)
        return tile_pic;                                     // (also NULL when this file could not be loaded: it is not tried again)
    if (tile_pic != NULL)
        SDL_FreeSurface(tile_pic);
    free(tile_pic_path);
    tile_pic_path = strdup(path);
    tile_pic = NULL;
    SDL_Surface *loaded = IMG_Load(path);
    if (loaded == NULL) {
        log_error("Could not load tile background image %s\n%s", path, IMG_GetError());
        return NULL;
    }
    tile_pic = SDL_ConvertSurfaceFormat(loaded, SDL_PIXELFORMAT_ARGB8888, 0);
    SDL_FreeSurface(loaded);
    return tile_pic;
}

// What this tile's background is made of (a tile's own settings win over [Tiles])
static int tile_bg_type_of(const Entry *e)
{
    if (e->bg_type != TILE_BG_INHERIT)
        return e->bg_type;
    if (e->bg_image != NULL)
        return TILE_BG_IMAGE;
    if (e->has_color)
        return TILE_BG_COLOR;                               // a tile with its own Color is a plain colored tile, whatever [Tiles] says
    return config.tile_bg_type;
}

// Soft corner: how much of the pixel (x, y) is inside a w x h rounded rectangle (0 to 1)
static float corner_coverage(int x, int y, int w, int h, int radius)
{
    float cx = (float) x + 0.5F;
    float cy = (float) y + 0.5F;
    float rx = cx < (float) radius ? (float) radius : (cx > (float) (w - radius) ? (float) (w - radius) : cx);
    float ry = cy < (float) radius ? (float) radius : (cy > (float) (h - radius) ? (float) (h - radius) : cy);
    float dx = cx - rx;
    float dy = cy - ry;
    if (dx == 0.0F && dy == 0.0F)
        return 1.0F;
    float inside = (float) radius - sqrtf(dx * dx + dy * dy) + 0.5F;
    return inside < 0.0F ? 0.0F : (inside > 1.0F ? 1.0F : inside);
}

// The picture of one tile background, w x h with the corners rounded by radius.
// A gradient or a picture is drawn into pixels here; a plain color uses the rounded rectangle above.
static SDL_Texture *make_tile_fill(const Entry *e, int w, int h, int radius)
{
    int type = tile_bg_type_of(e);
    SDL_Color color = e->has_color ? e->color : config.tile_color;
    SDL_Surface *pic = NULL;
    if (type == TILE_BG_IMAGE) {
        pic = tile_picture(e->bg_image != NULL ? e->bg_image : config.tile_bg_image);
        if (pic == NULL)
            type = TILE_BG_COLOR;                            // no picture (not set or not found): the plain color
    }
    if (type == TILE_BG_COLOR || w <= 0 || h <= 0)
        return rounded_rect(w, h, radius, color, 0);

    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (surface == NULL)
        return rounded_rect(w, h, radius, color, 0);
    if (type == TILE_BG_IMAGE) {
        // Cropped to fit, as the wallpaper picture is
        SDL_Rect src = { 0, 0, pic->w, pic->h };
        if ((long) pic->w * h > (long) pic->h * w)
            src.w = (int) ((long) pic->h * w / h);
        else
            src.h = (int) ((long) pic->w * h / w);
        if (src.w < 1)
            src.w = 1;
        if (src.h < 1)
            src.h = 1;
        src.x = (pic->w - src.w) / 2;
        src.y = (pic->h - src.h) / 2;
        SDL_SetSurfaceBlendMode(pic, SDL_BLENDMODE_NONE);
        SDL_BlitScaled(pic, &src, surface, NULL);
    }
    else {
        SDL_Color a = e->has_grad1 ? e->grad1 : config.tile_grad1;
        SDL_Color b = e->has_grad2 ? e->grad2 : config.tile_grad2;
        bool horizontal = e->grad_dir != 0 ? e->grad_dir == 2 : config.tile_grad_horizontal;
        int center = e->has_grad_center ? e->grad_center : config.tile_grad_center;
        for (int y = 0; y < h; y++) {
            Uint32 *row = (Uint32 *) ((Uint8 *) surface->pixels + y * surface->pitch);
            for (int x = 0; x < w; x++) {
                float p = horizontal ? ((float) x + 0.5F) / (float) w : ((float) y + 0.5F) / (float) h;
                float m = wallpaper_gradient_mix(p, center, horizontal);
                Uint8 r = (Uint8) ((float) a.r + ((float) b.r - (float) a.r) * m + 0.5F);
                Uint8 g = (Uint8) ((float) a.g + ((float) b.g - (float) a.g) * m + 0.5F);
                Uint8 bl = (Uint8) ((float) a.b + ((float) b.b - (float) a.b) * m + 0.5F);
                row[x] = SDL_MapRGBA(surface->format, r, g, bl, 0xFF);
            }
        }
    }

    // Round the corners (soft edge), so it matches the plain tiles
    int max_radius = (w < h ? w : h) / 2;
    if (radius > max_radius)
        radius = max_radius;
    if (radius > 0) {
        for (int y = 0; y < h; y++) {
            Uint32 *row = (Uint32 *) ((Uint8 *) surface->pixels + y * surface->pitch);
            bool edge_row = y < radius || y >= h - radius;
            for (int x = 0; x < w; x++) {
                if (!edge_row || (x >= radius && x < w - radius))
                    continue;
                float cover = corner_coverage(x, y, w, h, radius);
                Uint8 r, g, bl, al;
                SDL_GetRGBA(row[x], surface->format, &r, &g, &bl, &al);
                row[x] = SDL_MapRGBA(surface->format, r, g, bl, (Uint8) ((float) al * cover + 0.5F));
            }
        }
    }
    SDL_Texture *texture = load_texture(surface);           // also frees the surface
    if (texture != NULL) {
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_ScaleModeLinear);
    }
    return texture;
}

static void init_text_info(TextInfo *info, int font_size, int max_width)
{
    text_color = config.text_color;
    *info = (TextInfo) {
        .font = NULL,
        .font_size = font_size < MIN_FONT_SIZE ? MIN_FONT_SIZE : font_size,
        .font_path = &config.title_font_path,
        .color = &text_color,
        .shadow = false,
        .shadow_color = NULL,
        .max_width = max_width,
        .oversize_mode = OVERSIZE_TRUNCATE
    };
    load_font(info, FILENAME_DEFAULT_FONT);
}

// The size an icon is drawn at inside an unselected tile (it is as big as the icon box allows, keeping its shape)
static bool icon_draw_size(const Entry *e, int *w, int *h)
{
    int iw = 0;
    int ih = 0;
    SDL_QueryTexture(e->icon, NULL, NULL, &iw, &ih);
    if (iw <= 0 || ih <= 0)
        return false;
    int icon_pct = e->icon_size_pct > 0 ? e->icon_size_pct : config.tile_icon_pct;
    float box = ((float) icon_pct / 100.0F) * (float) (layout.tile_h < layout.tile_w ? layout.tile_h : layout.tile_w);
    float scale = box / (float) (iw > ih ? iw : ih);
    *w = (int) ((float) iw * scale);
    *h = (int) ((float) ih * scale);
    return *w > 0 && *h > 0;
}

// How many times the icon shadow is halved in size: each halving doubles how far the soft edge spreads
static int shadow_passes(void)
{
    float spread = (float) config.shadow_icons.blur * (float) geo.screen_height / 1080.0F;     // in pixels
    int passes = 0;
    while (spread >= 1.5F && passes < 6) {
        passes++;
        spread /= 2.0F;
    }
    return passes;
}

// A soft shadow of an icon: its shape in black, shrunk a few times (the graphics card smooths it when it is stretched
// back to full size). Returns NULL when it can't be made. The picture is bigger than the icon by *margin on every side.
static SDL_Texture *make_icon_shadow(SDL_Texture *icon, int iw, int ih, int *margin)
{
    if (!SDL_RenderTargetSupported(renderer))
        return NULL;
    int passes = shadow_passes();
    int m = (1 << passes) + 2;
    int w = iw + 2 * m;
    int h = ih + 2 * m;
    SDL_Texture *current = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (current == NULL)
        return NULL;
    SDL_SetTextureBlendMode(current, SDL_BLENDMODE_BLEND);
    SDL_BlendMode old_mode;
    SDL_GetRenderDrawBlendMode(renderer, &old_mode);
    SDL_SetRenderTarget(renderer, current);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_RenderClear(renderer);
    SDL_Rect where = { m, m, iw, ih };
    SDL_SetTextureColorMod(icon, 0, 0, 0);
    SDL_RenderCopy(renderer, icon, NULL, &where);
    SDL_SetTextureColorMod(icon, 0xFF, 0xFF, 0xFF);
    for (int step = 0; step < passes; step++) {
        w = w / 2 > 1 ? w / 2 : 1;
        h = h / 2 > 1 ? h / 2 : 1;
        SDL_Texture *smaller = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
        if (smaller == NULL)
            break;
        SDL_SetTextureBlendMode(smaller, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(current, SDL_ScaleModeLinear);
        SDL_SetTextureBlendMode(current, SDL_BLENDMODE_NONE);   // copy the pixels as they are
        SDL_SetRenderTarget(renderer, smaller);
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, current, NULL, NULL);
        SDL_DestroyTexture(current);
        current = smaller;
    }
    SDL_SetRenderTarget(renderer, NULL);
    SDL_SetTextureBlendMode(current, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(current, SDL_ScaleModeLinear);
    SDL_SetRenderDrawBlendMode(renderer, old_mode);
    set_draw_color();
    *margin = m;
    return current;
}

// Create the textures for one tile: background, name, subtitle, icon
static void build_entry(Entry *e)
{
    e->tile_bg = (config.tile_background || force_tile_bg) ? make_tile_fill(e, layout.tile_w, layout.tile_h, layout.radius) : NULL;
    if (e->icon == NULL)
        e->icon = load_texture_from_file(e->icon_path);
    e->icon_shadow = NULL;
    if (e->icon != NULL && config.shadow_icons.enabled && config.shadow_icons.opacity > 0) {
        int sw = 0;
        int sh = 0;
        if (icon_draw_size(e, &sw, &sh)) {
            e->icon_shadow = make_icon_shadow(e->icon, sw, sh, &e->shadow_margin);
            e->shadow_icon_w = sw;
        }
    }
    e->name_texture = render_text_texture(e->title, &name_info, &e->name_rect, NULL);
    if (e->subtitle != NULL && e->subtitle[0] != '\0') {
        e->subtitle_texture = render_text_texture(e->subtitle, &subtitle_info, &e->subtitle_rect, NULL);
        if (e->subtitle_texture != NULL)
            SDL_SetTextureAlphaMod(e->subtitle_texture, (Uint8) SUBTITLE_ALPHA);
    }
}

bool rows_enabled(void)
{
    return active;
}

// The first row the pencil button may change: the Recent row, if it is shown, stays at the top
static int first_editable(void)
{
    return (recent_shown ? 1 : 0) + (fav_shown ? 1 : 0) + (picks_shown ? 1 : 0);
}

static void update_scroll_target(Row *row);

static void destroy_texture(SDL_Texture **texture);

// Where the Recent row is (or would be) in the list of rows
static int recent_index(void)
{
    return picks_shown ? 1 : 0;                      // the Top Picks row is always the very first one
}

static int fav_index(void)
{
    return (picks_shown ? 1 : 0) + (recent_shown ? 1 : 0);
}

// When set (not -1), the next rebuild_recent keeps the highlight on this tile (or the last one) instead of going back to the first
static int recent_keep_index = -1;

// Make (or update) the Recent row from the history. at_start is true while the program is starting.
static void rebuild_recent(bool at_start)
{
    if (config.recent_count <= 0 || recent_state == NULL || num_apps == 0)
        return;
    int limit = config.recent_count < RECENT_KEEP ? config.recent_count : RECENT_KEEP;
    int n = 0;
    for (int k = 0; k < recent_state->count && n < limit; k++) {
        for (int i = 0; i < num_apps; i++) {
            const Entry *source = app_items[i].entry;
            if (!strcmp(source->title, recent_state->records[k].title) && !strcmp(source->cmd, recent_state->records[k].cmd)) {
                recent_pool[n] = *source;           // a copy; the pictures and texts are shared with the original
                recent_pool[n].focus_t = 0.0F;
                recent_pool[n++].slide = 0.0F;
                break;
            }
        }
    }
    if (n == 0) {
        if (recent_shown) {                          // the last recent app was taken out: the row goes away
            int ri = recent_index();
            destroy_texture(&rows[ri].title_texture);
            memmove(&rows[ri], &rows[ri + 1], (size_t) (num_rows - ri - 1) * sizeof(Row));
            num_rows--;
            recent_shown = false;
            if (focus_row > ri) {
                focus_row--;
                scroll_y -= 1.0F;
            }
            if (focus_row >= num_rows)
                focus_row = num_rows - 1;
            if (focus_row < 0)
                focus_row = 0;
        }
        return;                                      // nothing in the history is in your config any more: no Recent row
    }
    for (int k = 0; k < n; k++) {
        recent_pool[k].previous = k > 0 ? &recent_pool[k - 1] : NULL;
        recent_pool[k].next = k + 1 < n ? &recent_pool[k + 1] : NULL;
    }
    if (recent_menu.name == NULL) {
        recent_menu.name = strdup(RECENT_NAME);
        // The standard name is translated; a name you chose yourself is shown as you wrote it
        recent_menu.display_title = strdup(config.recent_title != NULL && strcmp(config.recent_title, RECENT_NAME) != 0 ?
                                           config.recent_title : tr(RECENT_NAME));
    }
    recent_menu.num_entries = (unsigned int) n;
    recent_menu.first_entry = &recent_pool[0];

    if (!recent_shown) {
        Row *grown = realloc(rows, (size_t) (num_rows + 1) * sizeof(Row));
        if (grown == NULL)
            return;
        rows = grown;
        int ri = recent_index();
        memmove(&rows[ri + 1], &rows[ri], (size_t) (num_rows - ri) * sizeof(Row));
        rows[ri] = (Row) { 0 };
        rows[ri].menu = &recent_menu;
        rows[ri].title_texture = render_text_texture(recent_menu.display_title, &row_title_info, &rows[ri].title_rect, NULL);
        num_rows++;
        recent_shown = true;
        if (!at_start && focus_row >= ri) {
            focus_row++;                             // stay on the same row as before
            scroll_y += 1.0F;                        // and keep the rows where they are on the screen
        }
    }
    Row *row = &rows[recent_index()];
    if (recent_keep_index >= 0) {                    // a tile was taken out: stay at the same place in the row
        int index = recent_keep_index < n ? recent_keep_index : n - 1;
        row->selected = &recent_pool[index];
        row->selected_index = index;
        update_scroll_target(row);
        return;
    }
    row->selected = &recent_pool[0];
    row->selected_index = 0;
    row->scroll_x = 0.0F;
    row->scroll_target = 0.0F;
}

// Make, update or remove the Favorites row from the saved list. at_start is true while the program is starting.
static void rebuild_favorites(bool at_start)
{
    if (!fav_allowed || fav_state == NULL || num_apps == 0)
        return;
    int n = 0;
    for (int k = 0; k < fav_state->count && n < RECENT_KEEP; k++) {
        for (int i = 0; i < num_apps; i++) {
            const Entry *source = app_items[i].entry;
            if (!strcmp(source->title, fav_state->records[k].title) && !strcmp(source->cmd, fav_state->records[k].cmd)) {
                fav_pool[n] = *source;
                fav_pool[n].focus_t = 0.0F;
                fav_pool[n++].slide = 0.0F;
                break;
            }
        }
    }
    int at = fav_index();
    if (n == 0) {
        if (fav_shown) {                             // the last favorite is gone: the row goes away
            destroy_texture(&rows[at].title_texture);
            memmove(&rows[at], &rows[at + 1], (size_t) (num_rows - at - 1) * sizeof(Row));
            num_rows--;
            fav_shown = false;
            if (focus_row > at) {
                focus_row--;
                scroll_y -= 1.0F;
            } else if (focus_row == at && focus_row >= num_rows) {
                focus_row = num_rows - 1;
            }
            if (focus_row < 0)
                focus_row = 0;
        }
        return;
    }
    for (int k = 0; k < n; k++) {
        fav_pool[k].previous = k > 0 ? &fav_pool[k - 1] : NULL;
        fav_pool[k].next = k + 1 < n ? &fav_pool[k + 1] : NULL;
    }
    if (fav_menu.name == NULL) {
        fav_menu.name = strdup(FAVORITES_NAME);
        fav_menu.display_title = strdup(config.favorites_title != NULL && strcmp(config.favorites_title, FAVORITES_NAME) != 0 ?
                                        config.favorites_title : tr(FAVORITES_NAME));
    }
    fav_menu.num_entries = (unsigned int) n;
    fav_menu.first_entry = &fav_pool[0];

    if (!fav_shown) {
        Row *grown = realloc(rows, (size_t) (num_rows + 1) * sizeof(Row));
        if (grown == NULL)
            return;
        rows = grown;
        memmove(&rows[at + 1], &rows[at], (size_t) (num_rows - at) * sizeof(Row));
        rows[at] = (Row) { 0 };
        rows[at].menu = &fav_menu;
        rows[at].title_texture = render_text_texture(fav_menu.display_title, &row_title_info, &rows[at].title_rect, NULL);
        num_rows++;
        fav_shown = true;
        if (!at_start && focus_row >= at) {
            focus_row++;                             // stay on the same row as before
            scroll_y += 1.0F;
        }
        rows[at].selected = &fav_pool[0];
        rows[at].selected_index = 0;
        rows[at].scroll_x = 0.0F;
        rows[at].scroll_target = 0.0F;
        return;
    }
    // The row stays; keep the highlighted tile in range
    Row *row = &rows[at];
    int index = row->selected_index < n ? row->selected_index : n - 1;
    row->selected = &fav_pool[index];
    row->selected_index = index;
    update_scroll_target(row);
}

// ---- Top Picks: reading what the helper found, and running the helper now and then ----

static void picks_free_set(int set)
{
    for (int k = 0; k < picks_n[set]; k++) {
        Entry *e = &picks_pool[set][k];
        destroy_texture(&e->tile_bg);
        destroy_texture(&e->tile_bg_focus);
        destroy_texture(&e->icon_shadow);
        destroy_texture(&e->name_texture);
        destroy_texture(&e->subtitle_texture);
        free(e->title);
        free(e->subtitle);
        free(e->cmd);
        free(e->bg_image);
        memset(e, 0, sizeof(*e));
        PickInfo *p = &picks_info[set][k];
        destroy_texture(&p->art);
        destroy_texture(&p->kicker_tex);
        destroy_texture(&p->heading_tex);
        destroy_texture(&p->desc_tex);
        destroy_texture(&p->logo_tex);
        free(p->hero);
        free(p->kicker);
        free(p->heading);
        free(p->desc);
        free(p->logo);
        free(p->ltitle);
        memset(p, 0, sizeof(*p));
    }
    picks_n[set] = 0;
}

static int picks_row_index(void)
{
    for (int i = 0; i < num_rows; i++)
        if (rows[i].menu == &picks_menu)
            return i;
    return -1;
}

// The cache folder the helper writes to: ~/.cache/couch-potato/picks
static bool picks_path(char *out, size_t size)
{
    const char *cache = getenv("XDG_CACHE_HOME");
    const char *home = getenv("HOME");
    if (cache != NULL && cache[0] == '/')
        return snprintf(out, size, "%s/couch-potato/picks/picks.tsv", cache) < (int) size;
    if (home == NULL)
        return false;
    return snprintf(out, size, "%s/.cache/couch-potato/picks/picks.tsv", home) < (int) size;
}

// Read picks.tsv (title, subtitle, command, picture, source - separated by tabs) into a set of tiles
static int picks_read(int set)
{
    FILE *file = fopen(picks_file, "r");
    if (file == NULL)
        return 0;
    char line[8192];
    int n = 0;
    while (n < PICKS_MAX && fgets(line, sizeof(line), file) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        char *cell[11] = { NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
        char *at = line;
        int count = 0;
        while (count < 11) {
            cell[count++] = at;
            char *tab = strchr(at, '\t');
            if (tab == NULL)
                break;
            *tab = '\0';
            at = tab + 1;
        }
        if (count < 3 || cell[0][0] == '\0' || cell[2][0] == '\0')
            continue;
        Entry *e = &picks_pool[set][n];
        memset(e, 0, sizeof(*e));
        e->title = strdup(cell[0]);
        e->subtitle = strdup(cell[1]);
        e->cmd = strdup(cell[2]);
        e->bg_type = TILE_BG_COLOR;
        if (count >= 4 && cell[3][0] == '/' && access(cell[3], R_OK) == 0) {
            e->bg_image = strdup(cell[3]);
            e->bg_type = TILE_BG_IMAGE;
        }
        PickInfo *p = &picks_info[set][n];
        memset(p, 0, sizeof(*p));
        p->youtube = count >= 5 && strcmp(cell[4], "youtube") == 0;
        if (count >= 6 && cell[5][0] == '/' && access(cell[5], R_OK) == 0)
            p->hero = strdup(cell[5]);
        if (count >= 7 && cell[6][0] != '\0')
            p->kicker = strdup(cell[6]);
        if (count >= 8 && cell[7][0] != '\0')
            p->heading = strdup(cell[7]);
        if (count >= 9 && cell[8][0] != '\0')
            p->desc = strdup(cell[8]);
        if (count >= 10 && cell[9][0] == '/' && access(cell[9], R_OK) == 0)
            p->logo = strdup(cell[9]);
        if (count >= 11 && cell[10][0] != '\0')
            p->ltitle = strdup(cell[10]);
        if (e->title == NULL || e->subtitle == NULL || e->cmd == NULL) {
            free(e->title);
            free(e->subtitle);
            free(e->cmd);
            free(e->bg_image);
            memset(e, 0, sizeof(*e));
            break;
        }
        n++;
    }
    fclose(file);
    return n;
}

// Show the tiles of a set in the Top Picks row (making the row, or taking it away when there are none)
static void picks_apply(int set, int n, bool at_start)
{
    int at = picks_row_index();
    if (n == 0) {
        if (at >= 0) {
            destroy_texture(&rows[at].title_texture);
            memmove(&rows[at], &rows[at + 1], (size_t) (num_rows - at - 1) * sizeof(Row));
            num_rows--;
            picks_shown = false;
            if (focus_row > at) {
                focus_row--;
                scroll_y -= 1.0F;
            } else if (focus_row == at && focus_row >= num_rows) {
                focus_row = num_rows - 1;
            }
            if (focus_row < 0)
                focus_row = 0;
        }
        return;
    }
    Entry *pool = picks_pool[set];
    for (int k = 0; k < n; k++) {
        pool[k].previous = k > 0 ? &pool[k - 1] : NULL;
        pool[k].next = k + 1 < n ? &pool[k + 1] : NULL;
    }
    if (picks_menu.name == NULL) {
        picks_menu.name = strdup(PICKS_NAME);
        picks_menu.display_title = strdup(config.picks_title != NULL && config.picks_title[0] != '\0' ? config.picks_title : tr(PICKS_NAME));
    }
    picks_menu.num_entries = (unsigned int) n;
    picks_menu.first_entry = &pool[0];

    if (at < 0) {
        int idx = 0;                                 // the very first row, above Recent and Favorites
        Row *grown = realloc(rows, (size_t) (num_rows + 1) * sizeof(Row));
        if (grown == NULL)
            return;
        rows = grown;
        memmove(&rows[idx + 1], &rows[idx], (size_t) (num_rows - idx) * sizeof(Row));
        rows[idx] = (Row) { 0 };
        rows[idx].menu = &picks_menu;
        rows[idx].title_texture = render_text_texture(picks_menu.display_title, &row_title_info, &rows[idx].title_rect, NULL);
        num_rows++;
        picks_shown = true;
        if (!at_start && focus_row >= idx) {
            focus_row++;
            scroll_y += 1.0F;
        }
        rows[idx].selected = &pool[0];
        rows[idx].selected_index = 0;
        rows[idx].scroll_x = 0.0F;
        rows[idx].scroll_target = 0.0F;
        return;
    }
    Row *row = &rows[at];                            // the row stays: keep the highlight at the same place
    int index = row->selected_index < n ? row->selected_index : n - 1;
    row->selected = &pool[index];
    row->selected_index = index;
    update_scroll_target(row);
}

// ---- Top Picks: the big artwork above the row, for the highlighted pick ----

static float ease_over(float current, float target, float dt, float time_ms);

static int hero_measure(void *context, const char *text)
{
    int w = 0;
    int h = 0;
    TTF_SizeUTF8(((const TextInfo *) context)->font, text, &w, &h);
    return w;
}

// Text of up to max_lines lines (broken between words, "..." if it is too long) with a soft shadow, as one picture
static SDL_Texture *hero_wrapped_texture(const char *text, TextInfo *info, int max_lines, int width, SDL_Rect *rect)
{
    if (text == NULL || text[0] == '\0' || info->font == NULL || max_lines < 1 || max_lines > 4)
        return NULL;
    char lines[4][HERO_LINE_MAX];
    int n = hero_wrap(hero_measure, info, text, width, max_lines, lines);
    if (n <= 0)
        return NULL;
    int line_h = TTF_FontLineSkip(info->font);
    int offset = line_h / 28 < 2 ? 2 : line_h / 28;
    SDL_Surface *out = SDL_CreateRGBSurfaceWithFormat(0, width + offset, n * line_h + offset, 32, SDL_PIXELFORMAT_ARGB8888);
    if (out == NULL)
        return NULL;
    SDL_FillRect(out, NULL, SDL_MapRGBA(out->format, 0, 0, 0, 0));
    for (int k = 0; k < n; k++) {
        SDL_Surface *shadow = TTF_RenderUTF8_Blended(info->font, lines[k], hero_shadow);
        SDL_Surface *line = TTF_RenderUTF8_Blended(info->font, lines[k], *info->color);
        if (shadow != NULL) {
            SDL_Rect to = { offset, k * line_h + offset, shadow->w, shadow->h };
            SDL_SetSurfaceBlendMode(shadow, SDL_BLENDMODE_BLEND);
            SDL_BlitSurface(shadow, NULL, out, &to);
            SDL_FreeSurface(shadow);
        }
        if (line != NULL) {
            SDL_Rect to = { 0, k * line_h, line->w, line->h };
            SDL_SetSurfaceBlendMode(line, SDL_BLENDMODE_BLEND);
            SDL_BlitSurface(line, NULL, out, &to);
            SDL_FreeSurface(line);
        }
    }
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, out);
    if (texture != NULL) {
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        *rect = (SDL_Rect) { 0, 0, out->w, out->h };
    }
    SDL_FreeSurface(out);
    return texture;
}

// Make the artwork and the texts of one pick
static void hero_build(PickInfo *p)
{
    p->built = true;
    if (p->hero != NULL) {
        SDL_Surface *loaded = IMG_Load(p->hero);
        SDL_Surface *source = loaded != NULL ? SDL_ConvertSurfaceFormat(loaded, SDL_PIXELFORMAT_ARGB8888, 0) : NULL;
        SDL_Surface *banner = SDL_CreateRGBSurfaceWithFormat(0, hero_w, hero_h, 32, SDL_PIXELFORMAT_ARGB8888);
        if (source != NULL && banner != NULL && source->w > 0 && source->h > 0) {
            hero_compose((const Uint32 *) source->pixels, source->w, source->h, source->pitch / 4,
                         (Uint32 *) banner->pixels, hero_w, hero_h, banner->pitch / 4, 0.28F,
                         (float) config.picks_hero_fade / 100.0F);
            p->art = SDL_CreateTextureFromSurface(renderer, banner);
            if (p->art != NULL)
                SDL_SetTextureBlendMode(p->art, SDL_BLENDMODE_BLEND);
        }
        else if (loaded == NULL)
            log_error("Could not load Top Picks artwork %s\n%s", p->hero, IMG_GetError());
        if (source != NULL)
            SDL_FreeSurface(source);
        if (banner != NULL)
            SDL_FreeSurface(banner);
        if (loaded != NULL)
            SDL_FreeSurface(loaded);
    }
    // With a logo (Jellyfin): the logo is the big thing, then the episode name (or tagline), then the description
    if (p->logo != NULL && !p->youtube) {
        SDL_Surface *picture = IMG_Load(p->logo);
        if (picture != NULL && picture->w > 0 && picture->h > 0) {
            p->logo_tex = SDL_CreateTextureFromSurface(renderer, picture);
            if (p->logo_tex != NULL) {
                SDL_SetTextureBlendMode(p->logo_tex, SDL_BLENDMODE_BLEND);
                SDL_SetTextureScaleMode(p->logo_tex, SDL_ScaleModeLinear);
                p->logo_rect = (SDL_Rect) { 0, 0, picture->w, picture->h };
                p->logo_mode = true;
            }
        }
        if (picture != NULL)
            SDL_FreeSurface(picture);
    }
    if (p->logo_mode) {
        if (hero_title_info.font != NULL)
            p->heading_tex = hero_wrapped_texture(p->ltitle, &hero_title_info, 1, geo.screen_width - 2 * hero_text_left, &p->heading_rect);
        p->desc_tex = hero_wrapped_texture(p->desc, &hero_desc_info, 2, hero_text_w, &p->desc_rect);
        return;
    }
    if (p->youtube) {
        // A YouTube video: the round picture of the channel with its name next to it, then the title. No description.
        SDL_Surface *picture = p->logo != NULL && hero_avatar_d > 0 ? IMG_Load(p->logo) : NULL;
        SDL_Surface *source = picture != NULL ? SDL_ConvertSurfaceFormat(picture, SDL_PIXELFORMAT_ARGB8888, 0) : NULL;
        SDL_Surface *dot = source != NULL ? SDL_CreateRGBSurfaceWithFormat(0, hero_avatar_d, hero_avatar_d, 32, SDL_PIXELFORMAT_ARGB8888) : NULL;
        if (source != NULL && dot != NULL && source->w > 0 && source->h > 0) {
            int side = source->w < source->h ? source->w : source->h;
            SDL_Rect from = { (source->w - side) / 2, (source->h - side) / 2, side, side };
            SDL_FillRect(dot, NULL, SDL_MapRGBA(dot->format, 0, 0, 0, 0));
            SDL_SetSurfaceBlendMode(source, SDL_BLENDMODE_NONE);
            SDL_BlitScaled(source, &from, dot, NULL);
            for (int y = 0; y < hero_avatar_d; y++) {
                Uint32 *row = (Uint32 *) ((Uint8 *) dot->pixels + y * dot->pitch);
                for (int x = 0; x < hero_avatar_d; x++) {
                    float cover = corner_coverage(x, y, hero_avatar_d, hero_avatar_d, hero_avatar_d / 2);
                    Uint8 r, g, bl, al;
                    SDL_GetRGBA(row[x], dot->format, &r, &g, &bl, &al);
                    row[x] = SDL_MapRGBA(dot->format, r, g, bl, (Uint8) ((float) al * cover + 0.5F));
                }
            }
            p->logo_tex = SDL_CreateTextureFromSurface(renderer, dot);
            if (p->logo_tex != NULL) {
                SDL_SetTextureBlendMode(p->logo_tex, SDL_BLENDMODE_BLEND);
                SDL_SetTextureScaleMode(p->logo_tex, SDL_ScaleModeLinear);
                p->logo_rect = (SDL_Rect) { 0, 0, hero_avatar_d, hero_avatar_d };
            }
        }
        if (dot != NULL)
            SDL_FreeSurface(dot);
        if (source != NULL)
            SDL_FreeSurface(source);
        if (picture != NULL)
            SDL_FreeSurface(picture);
        const char *who = p->ltitle != NULL ? p->ltitle : p->kicker;
        if (who != NULL && hero_chan_info.font != NULL)
            p->kicker_tex = hero_wrapped_texture(who, &hero_chan_info, 1, hero_text_w, &p->kicker_rect);
    }
    else if (p->kicker != NULL)
        p->kicker_tex = render_text_texture(p->kicker, &hero_kicker_info, &p->kicker_rect, NULL);
    // The whole title is always shown. It is one line of the big size when it fits. If it is a little too long, the size is
    // made smaller, just enough for it to fit on one line (down to 60% of the big size). If it is much too long, it is two lines
    // of half the size, which are as tall as the one big line. Either way the texts never reach up into the clock and weather.
    int heading_w = geo.screen_width - 2 * hero_text_left;     // all the way across to the right margin (nothing else is at that height)
    if (p->heading != NULL && p->heading[0] != '\0' && hero_heading_info.font != NULL) {
        int big = hero_heading_info.font_size;
        int wide = hero_measure(&hero_heading_info, p->heading);
        if (wide <= heading_w) {
            p->heading_tex = hero_wrapped_texture(p->heading, &hero_heading_info, 1, heading_w, &p->heading_rect);
        }
        else {
            int smallest = big * 60 / 100;
            int size = (int) ((long) big * heading_w / (wide > 0 ? wide : 1));      // the width grows with the size
            if (size > big - 1)
                size = big - 1;
            for (; size >= smallest && p->heading_tex == NULL; size--) {
                TTF_Font *font = *hero_heading_info.font_path != NULL ? TTF_OpenFont(*hero_heading_info.font_path, size) : NULL;
                if (font == NULL)
                    break;
                TextInfo fit = hero_heading_info;
                fit.font = font;
                fit.font_size = size;
                if (hero_measure(&fit, p->heading) <= heading_w)
                    p->heading_tex = hero_wrapped_texture(p->heading, &fit, 1, heading_w, &p->heading_rect);
                TTF_CloseFont(font);
            }
            TextInfo *two = p->youtube ? &hero_heading_mid_info : &hero_heading_small_info;      // (YouTube has no description, so more room)
            if (p->heading_tex == NULL && two->font != NULL)
                p->heading_tex = hero_wrapped_texture(p->heading, two, 2, heading_w, &p->heading_rect);
            if (p->heading_tex == NULL)
                p->heading_tex = hero_wrapped_texture(p->heading, &hero_heading_info, 1, heading_w, &p->heading_rect);
        }
    }
    if (!p->youtube)
        p->desc_tex = hero_wrapped_texture(p->desc, &hero_desc_info, 3, hero_text_w, &p->desc_rect);
}

static void hero_draw_one(int index, float alpha)
{
    if (index < 0 || index >= picks_n[picks_cur] || alpha <= 0.0F)
        return;
    PickInfo *p = &picks_info[picks_cur][index];
    if (!p->built)
        hero_build(p);
    Uint8 a = (Uint8) (alpha * 255.0F + 0.5F);
    if (p->art != NULL) {
        SDL_SetTextureAlphaMod(p->art, (Uint8) ((int) a * config.picks_hero_opacity / 100));
        SDL_Rect to = { 0, 0, hero_w, hero_h };
        SDL_RenderCopy(renderer, p->art, NULL, &to);
    }
    if (p->youtube) {
        // The round channel picture with the channel name next to it, then the title: the two together are centered
        // vertically in the space where the texts go
        int gap_x = px(0.0140F);
        int gap_y = px(0.0180F);
        int row_h = p->logo_tex != NULL ? p->logo_rect.h : 0;
        if (p->kicker_tex != NULL && p->kicker_rect.h > row_h)
            row_h = p->kicker_rect.h;
        int title_h = p->heading_tex != NULL ? p->heading_rect.h : 0;
        int block = row_h + (row_h > 0 && title_h > 0 ? gap_y : 0) + title_h;
        int top = hero_logo_top + (hero_text_bottom - hero_logo_top - block) / 2;
        int name_x = hero_text_left;
        if (p->logo_tex != NULL) {
            SDL_Rect to = { hero_text_left, top + (row_h - p->logo_rect.h) / 2, p->logo_rect.w, p->logo_rect.h };
            SDL_SetTextureAlphaMod(p->logo_tex, a);
            SDL_RenderCopy(renderer, p->logo_tex, NULL, &to);
            name_x += p->logo_rect.w + gap_x;
        }
        if (p->kicker_tex != NULL) {
            SDL_Rect to = { name_x, top + (row_h - p->kicker_rect.h) / 2, p->kicker_rect.w, p->kicker_rect.h };
            SDL_SetTextureAlphaMod(p->kicker_tex, (Uint8) (a * 0.90F));
            SDL_RenderCopy(renderer, p->kicker_tex, NULL, &to);
        }
        if (p->heading_tex != NULL) {
            SDL_Rect to = { hero_text_left, top + row_h + (row_h > 0 ? gap_y : 0), p->heading_rect.w, p->heading_rect.h };
            SDL_SetTextureAlphaMod(p->heading_tex, a);
            SDL_RenderCopy(renderer, p->heading_tex, NULL, &to);
        }
        return;
    }
    if (p->logo_mode) {
        // The logo is as big as the space allows (and centered in it), then the episode name or tagline, then the description:
        // those two sit at fixed places.
        if (p->logo_tex != NULL) {
            int bottom = p->heading_tex != NULL ? hero_logo_bottom : hero_ldesc_y - px(0.012F);
            int box_h = bottom - hero_logo_top;
            if (box_h < px(0.05F))
                box_h = px(0.05F);
            // [TopPicks] LogoSize: 100 is the standard size (80% of the space there is); about 125 fills all of it
            float size = (float) config.picks_logo_size_pct / 100.0F;
            float max_w = (float) hero_logo_maxw * 0.80F * size;
            float max_h = (float) box_h * 0.80F * size;
            if (max_h > (float) box_h)
                max_h = (float) box_h;
            if (max_w > (float) geo.screen_width * 0.60F)
                max_w = (float) geo.screen_width * 0.60F;
            float scale = max_w / (float) p->logo_rect.w;
            if (max_h / (float) p->logo_rect.h < scale)
                scale = max_h / (float) p->logo_rect.h;
            SDL_Rect to = { hero_text_left, 0, (int) ((float) p->logo_rect.w * scale + 0.5F), (int) ((float) p->logo_rect.h * scale + 0.5F) };
            to.y = hero_logo_top + (box_h - to.h) / 2;
            int offset = px(0.0030F) < 2 ? 2 : px(0.0030F);
            SDL_Rect shadow = { to.x + offset, to.y + offset, to.w, to.h };       // a soft dark copy behind it, so it reads on any artwork
            SDL_SetTextureColorMod(p->logo_tex, 0, 0, 0);
            SDL_SetTextureAlphaMod(p->logo_tex, (Uint8) (a * 0.45F));
            SDL_RenderCopy(renderer, p->logo_tex, NULL, &shadow);
            SDL_SetTextureColorMod(p->logo_tex, 255, 255, 255);
            SDL_SetTextureAlphaMod(p->logo_tex, a);
            SDL_RenderCopy(renderer, p->logo_tex, NULL, &to);
        }
        if (p->heading_tex != NULL) {
            SDL_Rect to = { hero_text_left, hero_ltitle_y, p->heading_rect.w, p->heading_rect.h };
            SDL_SetTextureAlphaMod(p->heading_tex, a);
            SDL_RenderCopy(renderer, p->heading_tex, NULL, &to);
        }
        if (p->desc_tex != NULL) {
            SDL_Rect to = { hero_text_left, hero_ldesc_y, p->desc_rect.w, p->desc_rect.h };
            SDL_SetTextureAlphaMod(p->desc_tex, (Uint8) (a * 0.85F));
            SDL_RenderCopy(renderer, p->desc_tex, NULL, &to);
        }
        return;
    }
    // The three texts sit at fixed places, worked out for a description of the full three lines. A shorter description
    // leaves its empty space at the bottom, so the small line on top is always the same distance from the weather.
    if (p->kicker_tex != NULL) {
        SDL_Rect to = { hero_text_left, hero_kicker_y, p->kicker_rect.w, p->kicker_rect.h };
        SDL_SetTextureAlphaMod(p->kicker_tex, (Uint8) (a * 0.75F));
        SDL_RenderCopy(renderer, p->kicker_tex, NULL, &to);
    }
    if (p->heading_tex != NULL) {
        // centered between the small line above and the description below, whatever size or number of lines the title has
        int top = hero_slot_top + (hero_slot_bottom - hero_slot_top - p->heading_rect.h) / 2;
        SDL_Rect to = { hero_text_left, top, p->heading_rect.w, p->heading_rect.h };
        SDL_SetTextureAlphaMod(p->heading_tex, a);
        SDL_RenderCopy(renderer, p->heading_tex, NULL, &to);
    }
    if (p->desc_tex != NULL) {
        SDL_Rect to = { hero_text_left, hero_desc_y, p->desc_rect.w, p->desc_rect.h };
        SDL_SetTextureAlphaMod(p->desc_tex, (Uint8) (a * 0.85F));
        SDL_RenderCopy(renderer, p->desc_tex, NULL, &to);
    }
}

// Show the artwork of the highlighted Top Picks tile (and let it fade out again when the highlight goes elsewhere)
static void hero_update_and_draw(float dt)
{
    if (!config.picks_enabled || !config.picks_hero || hero_w <= 0)
        return;
    int want = -1;
    int at = picks_row_index();
    if (at >= 0 && at == focus_row && has_focus && !editing && rows[at].selected_index < picks_n[picks_cur])
        want = rows[at].selected_index;
    if (want != hero_idx) {
        hero_old = hero_idx;
        hero_idx = want;
        hero_t = 0.0F;
    }
    hero_t += dt / HERO_FADE_MS;
    if (hero_t >= 1.0F) {
        hero_t = 1.0F;
        hero_old = -1;
    }
    hero_vis = ease_over(hero_vis, want >= 0 ? 1.0F : 0.0F, dt, 260.0F);
    hero_draw_one(hero_old, 1.0F - hero_t);
    hero_draw_one(hero_idx, hero_t);
}

// Read picks.tsv again, if the helper has written it since last time
static void picks_reload(void)
{
    struct stat info;
    long stamp = -1;
    if (picks_file[0] != '\0' && stat(picks_file, &info) == 0)
        stamp = (long) info.st_mtime;
    if (stamp == picks_mtime)
        return;
    picks_mtime = stamp;
    int next = picks_cur ^ 1;
    picks_free_set(next);                            // (the set before the one on screen: nothing uses it any more)
    int n = picks_read(next);
    force_tile_bg = true;                            // the thumbnails show even if [Tiles] has Background=false
    geom_swap_picks();
    for (int k = 0; k < n; k++)
        build_entry(&picks_pool[next][k]);
    geom_swap_picks();
    force_tile_bg = false;
    picks_n[next] = n;
    picks_apply(next, n, false);
    picks_cur = next;
    hero_idx = -1;                                   // the artwork starts again from the new set
    hero_old = -1;
    hero_t = 1.0F;
}

#ifndef _WIN32
// Start the helper in the background; it fetches new picks and writes picks.tsv
static void picks_run_helper(void)
{
    const char *helper = config.picks_helper != NULL && config.picks_helper[0] != '\0' ? config.picks_helper : "couch-potato-picks";
    pid_t pid = fork();
    if (pid < 0) {
        log_error("Could not start the Top Picks helper");
        return;
    }
    if (pid == 0) {
        setpgid(0, 0);
        int null = open("/dev/null", O_RDWR);
        if (null >= 0) {
            dup2(null, 0);
            dup2(null, 1);
            dup2(null, 2);
        }
        execlp("sh", "sh", "-c", helper, (char *) NULL);
        _exit(127);
    }
    picks_child = pid;
}
#endif

// Called every frame: runs the helper at the start and every RefreshMinutes, and shows what it found
static void picks_poll(Uint32 now)
{
    if (!config.picks_enabled)
        return;
#ifndef _WIN32
    if (picks_child > 0) {
        int status;
        if (waitpid(picks_child, &status, WNOHANG) == picks_child) {
            picks_child = 0;
            picks_next_check = now;                  // it is done: look at what it wrote
        }
    }
    else if ((int) (now - picks_next_run) >= 0) {
        picks_run_helper();
        int minutes = config.picks_refresh_minutes < 5 ? 5 : config.picks_refresh_minutes;
        picks_next_run = now + (Uint32) minutes * 60000U;
    }
#endif
    if ((int) (now - picks_next_check) >= 0) {
        picks_next_check = now + 3000U;
        picks_reload();
    }
}

static void picks_init(void)
{
    if (!config.picks_enabled)
        return;
    if (!picks_path(picks_file, sizeof(picks_file)))
        picks_file[0] = '\0';
    hero_w = geo.screen_width;
    hero_h = geo.screen_height * config.picks_hero_height_pct / 100;      // down to where the artwork has faded away completely
    hero_text_w = geo.screen_width * 46 / 100;
    hero_text_left = layout.margin_x;
    hero_text_bottom = layout.focus_top - px(0.026F);
    if (config.picks_hero) {
        init_text_info(&hero_kicker_info, px(0.0210F), hero_text_w);
        init_text_info(&hero_heading_info, px(0.0640F), hero_text_w);
        init_text_info(&hero_heading_small_info, px(0.0320F), hero_text_w);
        init_text_info(&hero_title_info, px(0.0300F), hero_text_w);
        init_text_info(&hero_chan_info, px(0.0360F), hero_text_w);
        init_text_info(&hero_heading_mid_info, px(0.0440F), hero_text_w);
        hero_avatar_d = px(0.0720F);
        hero_title_info.shadow = false;
        init_text_info(&hero_desc_info, px(0.0230F), hero_text_w);
        hero_kicker_info.shadow = true;
        hero_kicker_info.shadow_color = &hero_shadow;
        // Where the texts go: the description is the lowest, three lines tall, and the others are above it
        int desc_line = hero_desc_info.font != NULL ? TTF_FontLineSkip(hero_desc_info.font) : px(0.03F);
        int head_line = hero_heading_info.font != NULL ? TTF_FontLineSkip(hero_heading_info.font) : px(0.08F);
        int desc_block = 3 * desc_line + (desc_line / 28 < 2 ? 2 : desc_line / 28);
        int head_block = head_line + (head_line / 28 < 2 ? 2 : head_line / 28);
        SDL_Rect sample = { 0, 0, 0, 0 };
        SDL_Texture *probe = render_text_texture("X", &hero_kicker_info, &sample, NULL);
        int kicker_block = sample.h > 0 ? sample.h : px(0.03F);
        destroy_texture(&probe);
        hero_desc_y = hero_text_bottom - desc_block;
        hero_heading_y = hero_desc_y - px(0.016F) - head_block;
        hero_kicker_y = hero_heading_y - px(0.010F) - kicker_block;
        hero_slot_top = hero_kicker_y + kicker_block;
        hero_slot_bottom = hero_desc_y;
        // With a logo: the logo (as big as the space allows), the episode name, a description of two lines
        int title_line = hero_title_info.font != NULL ? TTF_FontLineSkip(hero_title_info.font) : px(0.04F);
        int title_block = title_line + (title_line / 28 < 2 ? 2 : title_line / 28);
        int desc2_block = 2 * desc_line + (desc_line / 28 < 2 ? 2 : desc_line / 28);
        hero_ldesc_y = hero_text_bottom - desc2_block;
        hero_ltitle_y = hero_ldesc_y - px(0.010F) - title_block;
        hero_logo_top = hero_kicker_y - px(0.020F);
        hero_logo_bottom = hero_ltitle_y - px(0.008F);
        hero_logo_maxw = geo.screen_width * 45 / 100;
    }
    picks_next_run = SDL_GetTicks();                 // fetch right away; what was found last time is shown meanwhile
    picks_next_check = picks_next_run;
    picks_mtime = -2;
    if (picks_file[0] != '\0') {
        int n = picks_read(0);
        force_tile_bg = true;
        geom_swap_picks();
        for (int k = 0; k < n; k++)
            build_entry(&picks_pool[0][k]);
        geom_swap_picks();
        force_tile_bg = false;
        picks_n[0] = n;
        picks_apply(0, n, true);
        struct stat info;
        picks_mtime = stat(picks_file, &info) == 0 ? (long) info.st_mtime : -1;
    }
}

// What the options menu (B key) needs to know about the app that is highlighted.
// Returns false if there is no app to show options for right now.
bool rows_options_target(char *title, size_t size, bool *is_favorite, bool *can_favorite, bool *in_recent)
{
    bool favorites_ok = fav_allowed && fav_state != NULL;
    bool recent_ok = recent_state != NULL && recent_shown && !apps_shown && focus_row == recent_index() && num_rows > focus_row && rows[focus_row].menu == &recent_menu;
    if (!active || editing || !has_focus || (!favorites_ok && !recent_ok))
        return false;
    const Entry *e = rows_current_entry();
    if (e == NULL || e->cmd == NULL || e->title == NULL)
        return false;
    if (apps_shown && rows_search_on_box())
        return false;
    // Only real apps can be favorites, not the little system buttons
    bool known = false;
    for (int i = 0; i < num_apps && !known; i++)
        known = !strcmp(app_items[i].entry->title, e->title) && !strcmp(app_items[i].entry->cmd, e->cmd);
    if (!known)
        return false;
    if (title != NULL && size > 0)
        snprintf(title, size, "%s", e->title);
    if (is_favorite != NULL)
        *is_favorite = favorites_ok && recent_contains(fav_state, e->title, e->cmd);
    if (can_favorite != NULL)
        *can_favorite = favorites_ok;
    if (in_recent != NULL)
        *in_recent = recent_ok;
    return true;
}

static bool favorites_changed(void)
{
    if (!recent_save(fav_file_ok ? fav_file : NULL, fav_state))
        log_error("Could not save the list of favorites");
    rebuild_favorites(false);
    return true;
}

bool rows_favorite_add(void)
{
    const Entry *e = rows_current_entry();
    if (!active || !fav_allowed || fav_state == NULL || e == NULL)
        return false;
    if (!recent_append(fav_state, e->title, e->cmd))
        return false;
    return favorites_changed();
}

bool rows_favorite_remove(void)
{
    const Entry *e = rows_current_entry();
    if (!active || !fav_allowed || fav_state == NULL || e == NULL)
        return false;
    if (!recent_remove(fav_state, e->title, e->cmd))
        return false;
    return favorites_changed();
}

// Take the highlighted app out of the Recent row (the B key menu on a Recent tile)
bool rows_recent_remove(void)
{
    const Entry *e = rows_current_entry();
    if (!active || recent_state == NULL || !recent_shown || apps_shown || focus_row != recent_index() || num_rows <= focus_row || rows[focus_row].menu != &recent_menu || e == NULL)
        return false;
    int index = rows[focus_row].selected_index;
    if (!recent_remove(recent_state, e->title, e->cmd))
        return false;
    if (!recent_save(recent_file_ok ? recent_file : NULL, recent_state))
        log_error("Could not save the list of recent apps");
    recent_keep_index = index;
    rebuild_recent(false);
    recent_keep_index = -1;
    return true;
}

// An app was started with this command: remember it, and show it first in the Recent row
void rows_note_launch(const char *command)
{
    if (!active || recent_state == NULL || command == NULL || config.recent_count <= 0)
        return;
    for (int i = 0; i < num_apps; i++) {
        const Entry *e = app_items[i].entry;
        if (strcmp(e->cmd, command) != 0)
            continue;
        if (recent_note(recent_state, e->title, e->cmd) && !recent_save(recent_file_ok ? recent_file : NULL, recent_state))
            log_error("Could not save the list of recent apps");
        rebuild_recent(false);
        return;
    }
}

// ---- The remembered order (set with the pencil button) ----

// Put the rows, and the tiles inside each row, in the order saved in the layout file.
// Rows and tiles that are not in the file (new ones in config.ini) go last, in their config order.
static void apply_saved_layout(void)
{
    char path[1024];
    if (!layout_path(path, sizeof(path)))
        return;
    SavedLayout *saved = layout_load(path);
    if (saved == NULL)
        return;

    // The rows
    const char **names = calloc((size_t) num_rows, sizeof(char *));
    const char **saved_names = calloc((size_t) saved->num_rows, sizeof(char *));
    int *order = calloc((size_t) num_rows, sizeof(int));
    Row *sorted = calloc((size_t) num_rows, sizeof(Row));
    if (names != NULL && saved_names != NULL && order != NULL && sorted != NULL) {
        for (int i = 0; i < num_rows; i++)
            names[i] = rows[i].menu->name;
        for (int i = 0; i < saved->num_rows; i++)
            saved_names[i] = saved->rows[i].name;
        layout_order(names, num_rows, saved_names, saved->num_rows, order);
        for (int i = 0; i < num_rows; i++)
            sorted[i] = rows[order[i]];
        memcpy(rows, sorted, (size_t) num_rows * sizeof(Row));
    }
    free(names);
    free(saved_names);
    free(order);
    free(sorted);

    // The tiles of each row
    for (int r = 0; r < num_rows; r++) {
        Menu *menu = rows[r].menu;
        const SavedRow *saved_row = layout_find_row(saved, menu->name);
        int count = (int) menu->num_entries;
        if (saved_row == NULL || count < 2)
            continue;
        Entry **entries = calloc((size_t) count, sizeof(Entry *));
        const char **titles = calloc((size_t) count, sizeof(char *));
        int *tile_order = calloc((size_t) count, sizeof(int));
        if (entries != NULL && titles != NULL && tile_order != NULL) {
            int n = 0;
            for (Entry *e = menu->first_entry; e != NULL && n < count; e = e->next, n++) {
                entries[n] = e;
                titles[n] = e->title;
            }
            layout_order(titles, n, (const char *const *) saved_row->tiles, saved_row->num_tiles, tile_order);
            for (int k = 0; k < n; k++) {
                Entry *e = entries[tile_order[k]];
                e->previous = k > 0 ? entries[tile_order[k - 1]] : NULL;
                e->next = k + 1 < n ? entries[tile_order[k + 1]] : NULL;
            }
            if (n > 0)
                menu->first_entry = entries[tile_order[0]];
            rows[r].selected = menu->first_entry;
            rows[r].selected_index = 0;
        }
        free(entries);
        free(titles);
        free(tile_order);
    }
    layout_free(saved);
}

// Write the current order of the rows and tiles into your config file. Returns true if it worked.
static void retire_old_layout(void);

static bool save_layout(void)
{
    const char *path = get_config_file_path();
    if (path == NULL)
        return false;
    int base = first_editable();                // the Recent row is not part of config.ini
    int n = num_rows - base;
    const char **names = calloc((size_t) n, sizeof(char *));
    const char ***tiles = calloc((size_t) n, sizeof(char **));
    int *counts = calloc((size_t) n, sizeof(int));
    const char **titles = calloc((size_t) n, sizeof(char *));
    bool ok = names != NULL && tiles != NULL && counts != NULL && titles != NULL;
    for (int r = 0; r < n && ok; r++) {
        const Row *row = &rows[r + base];
        names[r] = row->menu->name;
        titles[r] = row->menu->display_title;
        tiles[r] = calloc(row->menu->num_entries + 1, sizeof(char *));
        if (tiles[r] == NULL) {
            ok = false;
            break;
        }
        for (Entry *e = row->menu->first_entry; e != NULL && counts[r] < (int) row->menu->num_entries; e = e->next)
            tiles[r][counts[r]++] = e->title;
    }
    ok = ok && confwrite_save(path, n, names, (const char *const *const *) tiles, counts, titles);
    if (!ok)
        log_error("Could not save the order of your rows and tiles into %s", path);
    else
        retire_old_layout();
    if (tiles != NULL) {
        for (int r = 0; r < n; r++)
            free(tiles[r]);
    }
    free(names);
    free(tiles);
    free(counts);
    free(titles);
    return ok;
}

// Older versions kept the order in a separate file (layout.ini), which could fight with config.ini.
// Once the order is safely in the config file, the old file is set aside (renamed to layout.ini.migrated).
static void retire_old_layout(void)
{
    char path[1024];
    if (!layout_path(path, sizeof(path)))
        return;
    FILE *file = fopen(path, "r");
    if (file == NULL)
        return;
    fclose(file);
    char moved[1100];
    snprintf(moved, sizeof(moved), "%s.migrated", path);
    if (rename(path, moved) != 0)
        log_error("Could not rename %s", path);
    else
        log_debug("Moved the order from %s into your config file", path);
}

// If an old layout.ini exists, use its order once and move it into the config file
static void migrate_old_layout(void)
{
    char path[1024];
    if (!layout_path(path, sizeof(path)))
        return;
    FILE *file = fopen(path, "r");
    if (file == NULL)
        return;
    fclose(file);
    apply_saved_layout();
    save_layout();                              // if this fails, layout.ini is kept so nothing is lost
}

void rows_init(void)
{
    if (config.num_row_names == 0)
        return;

    // Work out the geometry
    layout.margin_x = (int) (LEFT_MARGIN * (float) geo.screen_width + 0.5F);
    layout.tile_w = px(TILE_WIDTH) * config.tile_width_pct / 100;
    layout.tile_h = px(TILE_HEIGHT) * config.tile_height_pct / 100;
    if (layout.tile_w < 8)
        layout.tile_w = 8;
    if (layout.tile_h < 8)
        layout.tile_h = 8;
    layout.gap = px(TILE_GAP);
    layout.radius = layout.tile_h * config.tile_radius_pct / 100;
    if (config.tile_circle || layout.radius > (layout.tile_w < layout.tile_h ? layout.tile_w : layout.tile_h) / 2)
        layout.radius = (layout.tile_w < layout.tile_h ? layout.tile_w : layout.tile_h) / 2;      // a circle: as round as it gets
    layout.pad = px(FOCUS_PADDING);
    if (layout.pad < 2)
        layout.pad = 2;
    layout.title_to_tiles = px(TITLE_TO_TILES);
    layout.tiles_to_name = px(TILES_TO_NAME);
    int tallest = layout.tile_h;
    if (config.picks_enabled) {                      // the Top Picks tiles have a size of their own
        picks_geom.w = px(TILE_WIDTH) * config.picks_tile_width_pct / 100;
        picks_geom.h = config.picks_tile_height_pct > 0 ? px(TILE_HEIGHT) * config.picks_tile_height_pct / 100 : picks_geom.w * 9 / 16;
        if (picks_geom.w < 8)
            picks_geom.w = 8;
        if (picks_geom.h < 8)
            picks_geom.h = 8;
        int radius_pct = config.picks_tile_radius_pct >= 0 ? config.picks_tile_radius_pct : config.tile_radius_pct;
        picks_geom.radius = picks_geom.h * radius_pct / 100;
        if (picks_geom.radius > (picks_geom.w < picks_geom.h ? picks_geom.w : picks_geom.h) / 2)
            picks_geom.radius = (picks_geom.w < picks_geom.h ? picks_geom.w : picks_geom.h) / 2;
        picks_geom.visible = (geo.screen_width - layout.margin_x) / (picks_geom.w + layout.gap);
        if (picks_geom.visible < 1)
            picks_geom.visible = 1;
        if (picks_geom.h > tallest)
            tallest = picks_geom.h;
    }
    layout.pitch = px(ROW_PITCH) + (tallest - px(TILE_HEIGHT));     // taller tiles push the next row down
    {
        // Bigger texts (RowTitleSize, NameSize, SubtitleSize) need more room: the tiles move down from the row name,
        // and the next row moves down from the names (smaller texts leave the spacing as it is)
        int name_pct = config.tile_name_size_pct;
        int sub_pct = config.tile_subtitle_size_pct;
        if (config.picks_enabled) {
            if (config.picks_name_size_pct > name_pct)
                name_pct = config.picks_name_size_pct;
            if (config.picks_subtitle_size_pct > sub_pct)
                sub_pct = config.picks_subtitle_size_pct;
        }
        int more_name = name_pct > 100 ? px(FONT_TILE_NAME) * (name_pct - 100) / 100 * 6 / 5 : 0;
        int more_sub = sub_pct > 100 ? px(FONT_TILE_SUBTITLE) * (sub_pct - 100) / 100 * 6 / 5 : 0;
        layout.pitch += more_name + more_sub;
    }
    layout.focus_top = px(FOCUS_ROW_TOP);
    layout.clip_top = px(CLIP_TOP);
    if (header_enabled() && header_bottom() + px(0.0200F) > layout.clip_top)
        layout.clip_top = header_bottom() + px(0.0200F);
    layout.visible_tiles = (geo.screen_width - layout.margin_x) / (layout.tile_w + layout.gap);
    if (layout.visible_tiles < 1)
        layout.visible_tiles = 1;

    // Fonts
    init_text_info(&row_title_info, sized(FONT_ROW_TITLE, config.row_title_size_pct), geo.screen_width - 2 * layout.margin_x);
    {
        // The row name keeps the same distance to the tiles under it at any size: a bigger name pushes the tiles (and the rows
        // after them) down by how much taller it is, a smaller one moves down by how much shorter it is
        layout.title_dy = 0;
        int standard = px(FONT_ROW_TITLE) < MIN_FONT_SIZE ? MIN_FONT_SIZE : px(FONT_ROW_TITLE);
        TTF_Font *reference = row_title_info.font != NULL && *row_title_info.font_path != NULL ? TTF_OpenFont(*row_title_info.font_path, standard) : NULL;
        if (reference != NULL) {
            int standard_h = TTF_FontHeight(reference);
            int actual_h = TTF_FontHeight(row_title_info.font);
            TTF_CloseFont(reference);
            if (actual_h > standard_h) {
                layout.title_to_tiles += actual_h - standard_h;
                layout.pitch += actual_h - standard_h;
            }
            else
                layout.title_dy = standard_h - actual_h;
        }
    }
    init_text_info(&name_info, sized(FONT_TILE_NAME, config.tile_name_size_pct), layout.tile_w);
    init_text_info(&subtitle_info, sized(FONT_TILE_SUBTITLE, config.tile_subtitle_size_pct), layout.tile_w);
    init_text_info(&hint_info, px(FONT_EDIT_HINT), geo.screen_width - 2 * layout.margin_x);

    // Focus outline (shared by all tiles)
    int outline = px(FOCUS_OUTLINE);
    outline = (outline / 2) * 2;
    if (outline < 2)
        outline = 2;
    outline_texture = rounded_rect(layout.tile_w + 2 * layout.pad,
                          layout.tile_h + 2 * layout.pad,
                          layout.radius + layout.pad - outline / 2 > 0 ? layout.radius + layout.pad - outline / 2 : 0,
                          config.focus_color,
                          outline
                      );

    if (config.picks_enabled) {
        init_text_info(&picks_geom.name, sized(FONT_TILE_NAME, config.picks_name_size_pct >= 0 ? config.picks_name_size_pct : config.tile_name_size_pct), picks_geom.w);
        init_text_info(&picks_geom.subtitle, sized(FONT_TILE_SUBTITLE, config.picks_subtitle_size_pct >= 0 ? config.picks_subtitle_size_pct : config.tile_subtitle_size_pct), picks_geom.w);
        picks_geom.outline = rounded_rect(picks_geom.w + 2 * layout.pad,
                                          picks_geom.h + 2 * layout.pad,
                                          picks_geom.radius + layout.pad - outline / 2 > 0 ? picks_geom.radius + layout.pad - outline / 2 : 0,
                                          config.focus_color,
                                          outline);
        picks_geom.ready = true;
    }

    // Build the rows from the names in the [Rows] section
    rows = calloc(config.num_row_names, sizeof(Row));
    if (rows == NULL)
        return;
    for (size_t i = 0; i < config.num_row_names; i++) {
        Menu *menu = get_menu(config.row_names[i]);
        if (menu == NULL)
            continue;
        if (menu->num_entries == 0) {
            log_error("Row '%s' has no entries", config.row_names[i]);
            continue;
        }
        Row *row = &rows[num_rows];
        row->menu = menu;
        row->selected = menu->first_entry;
        row->selected_index = 0;
        const char *title = (menu->display_title != NULL) ? menu->display_title : menu->name;
        row->title_texture = render_text_texture(title, &row_title_info, &row->title_rect, NULL);
        for (Entry *e = menu->first_entry; e != NULL; e = e->next)
            build_entry(e);
        num_rows++;
    }

    if (num_rows == 0) {
        log_error("No usable rows found in the [Rows] section, using the single row layout");
        free(rows);
        rows = NULL;
        return;
    }
    migrate_old_layout();
    active = true;
    collect_apps();
    recent_file_ok = recent_state_path(recent_file, sizeof(recent_file));
    recent_state = recent_load(recent_file_ok ? recent_file : NULL);
    rebuild_recent(true);
    fav_allowed = get_menu(FAVORITES_NAME) == NULL;     // a row called Favorites in your config.ini is used as it is
    fav_file_ok = recent_state_path_named(fav_file, sizeof(fav_file), "favorites.ini");
    fav_state = fav_allowed ? recent_load(fav_file_ok ? fav_file : NULL) : NULL;
    if (fav_state != NULL) {
        fav_state->comment = "# Your favorite apps, in the order you added them.\n# Written by the program. Safe to delete.\n";
        rebuild_favorites(true);
    }
    picks_init();
    last_ticks = SDL_GetTicks();
    log_debug("Rows: %i row(s), tile size %ix%i, %i tiles fit on screen", 
        num_rows, layout.tile_w, layout.tile_h, layout.visible_tiles);
}

bool rows_at_top(void)
{
    return focus_row == 0;
}

bool rows_at_left(void)
{
    return active && num_rows > 0 && rows[focus_row].selected != NULL && rows[focus_row].selected->previous == NULL;
}

bool rows_apps_at_left(void)
{
    if (!rows_apps_active() || apps_sort_open)
        return false;
    return apps_on_sort || apps_sel % apps_cols == 0;
}

// Give the keyboard focus to the rows, or take it away (while it is in the header)
void rows_set_focus(bool focus)
{
    has_focus = focus;
}

Entry *rows_current_entry(void)
{
    if (active && apps_shown && grid_count > 0)
        return app_items[grid_order[apps_sel]].entry;
    return active ? rows[focus_row].selected : NULL;
}

bool rows_editing(void)
{
    return active && editing;
}

// The white outline that goes around a dark bar of the edit mode (same size as the bar)
static SDL_Texture *bar_border(int w, int h)
{
    int stroke = (px(EDIT_BAR_BORDER) / 2) * 2;
    if (stroke < 2)
        stroke = 2;
    SDL_Color white = { 0xFF, 0xFF, 0xFF, 0xFF };
    return rounded_rect(w, h, h / 2, white, stroke);
}

// Make the help bar of one stage of the edit mode: a dark pill with the words in it
static void build_hint(int stage, const char *text)
{
    hint_texture[stage] = render_text_texture(tr_hint(text), &hint_info, &hint_rect[stage], NULL);
    if (hint_texture[stage] == NULL)
        return;
    SDL_Color black = { 0x00, 0x00, 0x00, 0xFF };
    hint_bg_rect[stage] = (SDL_Rect) { 0, 0, hint_rect[stage].w + 2 * px(EDIT_HINT_PAD_X), hint_rect[stage].h + 2 * px(EDIT_HINT_PAD_Y) };
    hint_bg_rect[stage].x = (geo.screen_width - hint_bg_rect[stage].w) / 2;
    hint_bg_rect[stage].y = geo.screen_height - px(EDIT_HINT_BOTTOM) - hint_bg_rect[stage].h;
    hint_rect[stage].x = hint_bg_rect[stage].x + px(EDIT_HINT_PAD_X);
    hint_rect[stage].y = hint_bg_rect[stage].y + px(EDIT_HINT_PAD_Y);
    hint_bg_texture[stage] = rounded_rect(hint_bg_rect[stage].w, hint_bg_rect[stage].h, hint_bg_rect[stage].h / 2, black, 0);
    if (hint_bg_texture[stage] != NULL)
        SDL_SetTextureAlphaMod(hint_bg_texture[stage], 215);
    hint_border_texture[stage] = bar_border(hint_bg_rect[stage].w, hint_bg_rect[stage].h);
}

// The label at the top centre of the screen while in edit mode: a dark pill with the words in it
static void build_banner(void)
{
    if (banner_texture != NULL)
        return;
    banner_texture = render_text_texture(tr("Edit Mode Active"), &hint_info, &banner_rect, NULL);
    if (banner_texture == NULL)
        return;
    SDL_Color black = { 0x00, 0x00, 0x00, 0xFF };
    banner_bg_rect = (SDL_Rect) { 0, px(EDIT_BANNER_TOP), banner_rect.w + 2 * px(EDIT_HINT_PAD_X), banner_rect.h + 2 * px(EDIT_HINT_PAD_Y) };
    banner_bg_rect.x = (geo.screen_width - banner_bg_rect.w) / 2;
    banner_rect.x = banner_bg_rect.x + px(EDIT_HINT_PAD_X);
    banner_rect.y = banner_bg_rect.y + px(EDIT_HINT_PAD_Y);
    banner_bg_texture = rounded_rect(banner_bg_rect.w, banner_bg_rect.h, banner_bg_rect.h / 2, black, 0);
    if (banner_bg_texture != NULL)
        SDL_SetTextureAlphaMod(banner_bg_texture, 215);
    banner_border_texture = bar_border(banner_bg_rect.w, banner_bg_rect.h);
}

// The highlight that goes around a row name when it is selected in edit mode
static void build_title_highlights(void)
{
    int outline = (px(FOCUS_OUTLINE) / 2) * 2;
    if (outline < 2)
        outline = 2;
    SDL_Color white = { 0xFF, 0xFF, 0xFF, 0xFF };
    for (int i = 0; i < num_rows; i++) {
        Row *row = &rows[i];
        if (row->title_texture == NULL || row->title_fill != NULL)
            continue;
        row->pill_rect = (SDL_Rect) { 0, 0, row->title_rect.w + 2 * px(TITLE_PILL_PAD_X), row->title_rect.h + 2 * px(TITLE_PILL_PAD_Y) };
        int radius = row->pill_rect.h * SEARCH_BOX_RADIUS / 100;     // as square as the search box
        row->title_fill = rounded_rect(row->pill_rect.w, row->pill_rect.h, radius, config.focus_color, 0);
        if (row->title_fill != NULL)
            SDL_SetTextureAlphaMod(row->title_fill, (Uint8) TITLE_PILL_FILL);
        row->title_outline = rounded_rect(row->pill_rect.w, row->pill_rect.h, radius, white, outline);
        if (row->title_outline != NULL)
            SDL_SetTextureColorMod(row->title_outline, config.focus_color.r, config.focus_color.g, config.focus_color.b);
    }
}

// ---- Renaming a row (the Rename button next to a selected row name) ----

static void destroy_texture(SDL_Texture **texture)
{
    if (*texture != NULL)
        SDL_DestroyTexture(*texture);
    *texture = NULL;
}

// The small "Rename" button that appears to the right of a selected row name
static void build_rename_button(void)
{
    if (button_text != NULL || num_rows == 0)
        return;
    button_text = render_text_texture(tr("Rename"), &name_info, &button_text_rect, NULL);
    if (button_text == NULL)
        return;
    button_size = (SDL_Rect) { 0, 0, button_text_rect.w + 2 * px(RENAME_BUTTON_PAD_X), rows[0].pill_rect.h };
}

// Draw the Rename button after the highlighted row name
static void draw_rename_button(const Row *row, int top)
{
    if (button_text == NULL)
        return;
    SDL_Rect box = {
        layout.margin_x - px(TITLE_PILL_PAD_X) + row->pill_rect.w + px(RENAME_BUTTON_GAP),
        top - px(TITLE_PILL_PAD_Y), button_size.w, row->pill_rect.h
    };
    SDL_Rect text = { box.x + (box.w - button_text_rect.w) / 2, box.y + (box.h - button_text_rect.h) / 2,
                      button_text_rect.w, button_text_rect.h };
    if (on_button)
        SDL_SetTextureColorMod(button_text, config.focus_color.r, config.focus_color.g, config.focus_color.b);
    else
        SDL_SetTextureColorMod(button_text, 0xFF, 0xFF, 0xFF);
    SDL_SetTextureAlphaMod(button_text, on_button ? (Uint8) 0xFF : (Uint8) 200);
    SDL_RenderCopy(renderer, button_text, NULL, &text);
    button_hit = box;
    button_visible = true;
}

// Make the pictures of the name being typed again (after every key)
static void refresh_typing(void)
{
    destroy_texture(&type_text);
    destroy_texture(&type_caret);
    destroy_texture(&type_fill);
    destroy_texture(&type_outline);
    if (rename_text[0] != '\0')
        type_text = render_text_texture(rename_text, &row_title_info, &type_text_rect, NULL);
    char with_cursor[RENAME_MAX_BYTES + 2];
    snprintf(with_cursor, sizeof(with_cursor), "%s|", rename_text);
    type_caret = render_text_texture(with_cursor, &row_title_info, &type_caret_rect, NULL);
    if (type_caret == NULL)
        return;
    int outline = (px(FOCUS_OUTLINE) / 2) * 2;
    if (outline < 2)
        outline = 2;
    SDL_Color white = { 0xFF, 0xFF, 0xFF, 0xFF };
    type_pill = (SDL_Rect) { 0, 0, type_caret_rect.w + 2 * px(TITLE_PILL_PAD_X), type_caret_rect.h + 2 * px(TITLE_PILL_PAD_Y) };
    int radius = type_pill.h * SEARCH_BOX_RADIUS / 100;          // as square as the search box
    type_fill = rounded_rect(type_pill.w, type_pill.h, radius, config.focus_color, 0);
    if (type_fill != NULL)
        SDL_SetTextureAlphaMod(type_fill, (Uint8) TITLE_PILL_FILL);
    type_outline = rounded_rect(type_pill.w, type_pill.h, radius, white, outline);
    if (type_outline != NULL)
        SDL_SetTextureColorMod(type_outline, config.focus_color.r, config.focus_color.g, config.focus_color.b);
}

static const char *row_display_name(const Row *row)
{
    return row->menu->display_title != NULL ? row->menu->display_title : row->menu->name;
}

static void begin_rename(void)
{
    if (!editing || num_rows == 0)
        return;
    snprintf(rename_text, sizeof(rename_text), "%s", row_display_name(&rows[focus_row]));
    renaming = true;
    grabbed = false;
    SDL_StartTextInput();
    refresh_typing();
}

// Give a row its new name: show it, and write it into the config file
static void apply_rename(Row *row, const char *name)
{
    char *copy = strdup(name);
    if (copy == NULL)
        return;
    free(row->menu->display_title);
    row->menu->display_title = copy;
    destroy_texture(&row->title_texture);
    destroy_texture(&row->title_fill);
    destroy_texture(&row->title_outline);
    row->title_texture = render_text_texture(copy, &row_title_info, &row->title_rect, NULL);
    build_title_highlights();
    save_layout();
}

static void finish_rename(bool keep)
{
    if (!renaming)
        return;
    renaming = false;
    on_button = false;
    SDL_StopTextInput();
    size_t length = strlen(rename_text);
    while (length > 0 && rename_text[length - 1] == ' ')
        rename_text[--length] = '\0';
    if (keep && rename_text[0] != '\0' && strcmp(rename_text, row_display_name(&rows[focus_row])) != 0)
        apply_rename(&rows[focus_row], rename_text);
    destroy_texture(&type_text);
    destroy_texture(&type_caret);
    destroy_texture(&type_fill);
    destroy_texture(&type_outline);
}

bool rows_renaming(void)
{
    return active && editing && renaming;
}

// Letters typed while renaming (a piece of UTF-8 text). Control characters and ';' are left out:
// a ';' after a space would start a comment in the config file.
void rows_rename_text(const char *text)
{
    if (!rows_renaming() || text == NULL)
        return;
    size_t length = strlen(rename_text);
    for (size_t i = 0; text[i] != '\0';) {
        unsigned char lead = (unsigned char) text[i];
        size_t size = lead < 0x80 ? 1 : (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 : (lead & 0xF8) == 0xF0 ? 4 : 1;
        if (i + size > strlen(text) || length + size > RENAME_MAX_BYTES)
            break;
        bool skip = (lead < 0x20 || lead == 0x7F || lead == ';' || (lead == ' ' && length == 0));
        if (!skip) {
            memcpy(rename_text + length, text + i, size);
            length += size;
            rename_text[length] = '\0';
        }
        i += size;
    }
    refresh_typing();
}

// Keys while renaming: Enter keeps the new name, Esc throws it away, Backspace takes the last letter back
void rows_rename_key(SDL_Keycode key)
{
    if (!rows_renaming())
        return;
    if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
        finish_rename(true);
    else if (key == SDLK_ESCAPE)
        finish_rename(false);
    else if (key == SDLK_BACKSPACE) {
        size_t length = strlen(rename_text);
        if (length > 0) {
            do
                length--;
            while (length > 0 && ((unsigned char) rename_text[length] & 0xC0) == 0x80);
            rename_text[length] = '\0';
            refresh_typing();
        }
    }
}

// A mouse click in edit mode: true if it hit the Rename button (or happened while typing)
bool rows_edit_click(int x, int y)
{
    if (!rows_editing())
        return false;
    if (renaming)
        return true;
    if (grabbed || !on_title || !button_visible)
        return false;
    if (x < button_hit.x || x >= button_hit.x + button_hit.w || y < button_hit.y || y >= button_hit.y + button_hit.h)
        return false;
    on_button = true;
    begin_rename();
    return true;
}

// Start the edit mode. First the arrow keys choose a tile or a row name; Enter picks it up,
// then the arrow keys move it; Enter puts it down again.
bool rows_edit_begin(void)
{
    if (!active || apps_shown)
        return false;
    editing = true;
    grabbed = false;
    on_title = false;
    if (focus_row < first_editable())
        focus_row = first_editable();               // the Recent row can't be edited: start on the next one
    if (hint_texture[0] == NULL)
        build_hint(0, "Enter: Reorder          Back: Finish");
    if (hint_texture[1] == NULL)
        build_hint(1, "Left/Right: Move          Enter: Done");
    if (hint_texture[2] == NULL)
        build_hint(2, "Up/Down: Move the Row          Enter: Done");
    if (hint_texture[3] == NULL)
        build_hint(3, "Enter: Reorder          Back: Finish");
    if (hint_texture[4] == NULL)
        build_hint(4, "Enter: Rename          Back: Finish");
    if (hint_texture[5] == NULL)
        build_hint(5, "Type the New Name          Enter: Save          Esc: Cancel");
    build_banner();
    build_title_highlights();
    build_rename_button();
    on_button = false;
    return true;
}

// Enter while editing: pick the highlighted tile (or row) up, or put it down
void rows_edit_enter(void)
{
    if (!active || !editing)
        return;
    if (renaming) {
        finish_rename(true);                        // Enter (or A on a gamepad) keeps the typed name
        return;
    }
    if (on_title && on_button && !grabbed) {
        begin_rename();
        return;
    }
    grabbed = !grabbed;
}

// Back while editing: put the tile or row down, or (if none is picked up) leave the edit mode
void rows_edit_back(void)
{
    if (renaming)
        finish_rename(false);
    else if (grabbed)
        grabbed = false;
    else if (on_button)
        on_button = false;
    else {
        editing = false;
        on_title = false;
    }
}

void rows_edit_end(void)
{
    finish_rename(false);
    editing = false;
    grabbed = false;
    on_title = false;
    on_button = false;
}


// Swap a tile with the one after it
static void swap_with_next(Menu *menu, Entry *a)
{
    Entry *b = a->next;
    if (b == NULL)
        return;
    Entry *before = a->previous;
    Entry *after = b->next;
    if (before != NULL)
        before->next = b;
    else
        menu->first_entry = b;
    b->previous = before;
    b->next = a;
    a->previous = b;
    a->next = after;
    if (after != NULL)
        after->previous = a;
}

// Choosing: the screen reads top to bottom as  row name, tiles, row name, tiles ...
// Up and Down walk through that list, Left and Right move along the tiles.
static void edit_choose(int dx, int dy)
{
    if (on_title) {
        if (on_button) {
            if (dx < 0)
                on_button = false;                  // back to the name
            if (dy == 0)
                return;
            on_button = false;                      // Up/Down leave the button: carry on as from the name
        }
        else if (dx > 0) {
            on_button = true;                       // right from the name: the Rename button
            return;
        }
        if (dy > 0)
            on_title = false;                       // down from a name: the tiles of the same row
        else if (dy < 0 && focus_row > first_editable()) {
            focus_row--;                            // up from a name: the tiles of the row above
            on_title = false;
        }
        return;
    }
    if (dy < 0)
        on_title = true;                            // up from the tiles: the name of the same row
    else if (dy > 0 && focus_row < num_rows - 1) {
        focus_row++;                                // down from the tiles: the name of the next row
        on_title = true;
    }
    else if (dx != 0)
        rows_move(dx, 0);
}

// Picked up a tile: Left/Right move it along its row. Picked up a row: Up/Down move the row.
// The new order is saved straight away.
void rows_edit_move(int dx, int dy)
{
    if (!active || !editing || renaming)
        return;
    if (!grabbed) {                     // nothing picked up yet: the arrows just choose
        edit_choose(dx, dy);
        return;
    }
    bool changed = false;
    if (on_title)
        dx = 0;                         // a row is picked up: only Up/Down do something
    else
        dy = 0;                         // a tile is picked up: only Left/Right do something
    if (dy != 0) {
        int target = focus_row + dy;
        if (target >= first_editable() && target < num_rows) {
            Row swap = rows[focus_row];
            rows[focus_row] = rows[target];
            rows[target] = swap;
            // Both rows are drawn where they were and slide to their new places, so you can see them trade
            // places. The screen follows the moved row a moment later.
            rows[target].slide -= (float) dy;
            rows[focus_row].slide += (float) dy;
            camera_hold_until = SDL_GetTicks() + CAMERA_HOLD_MS;
            focus_row = target;
            changed = true;
        }
    }
    Row *row = &rows[focus_row];
    if (dx > 0 && row->selected->next != NULL) {
        row->selected->slide -= 1.0F;               // drawn where it was, then it slides over
        row->selected->next->slide += 1.0F;
        swap_with_next(row->menu, row->selected);
        row->selected_index++;
        changed = true;
    }
    else if (dx < 0 && row->selected->previous != NULL) {
        row->selected->slide += 1.0F;
        row->selected->previous->slide -= 1.0F;
        swap_with_next(row->menu, row->selected->previous);
        row->selected_index--;
        changed = true;
    }
    update_scroll_target(row);
    if (changed)
        save_layout();
}

// Make sure the selected tile of a row stays on screen
static void update_scroll_target(Row *row)
{
    int visible = layout.visible_tiles;              // (while the Top Picks sizes are in use, that is already theirs)
    if (row->menu == &picks_menu && picks_geom.ready && !geom_swapped)
        visible = picks_geom.visible;
    float last_visible = (float) (visible - 1);
    float index = (float) row->selected_index;
    if (index < row->scroll_target)
        row->scroll_target = index;
    else if (index > row->scroll_target + last_visible)
        row->scroll_target = index - last_visible;
    if (row->scroll_target < 0.0F)
        row->scroll_target = 0.0F;
}

static void rows_move_inner(int dx, int dy)
{
    if (!active)
        return;

    if (dy != 0) {
        int target = focus_row + dy;
        if (target >= 0 && target < num_rows)
            focus_row = target;
    }

    Row *row = &rows[focus_row];
    if (dx > 0 && row->selected->next != NULL) {
        row->selected = row->selected->next;
        row->selected_index++;
    }
    else if (dx < 0 && row->selected->previous != NULL) {
        row->selected = row->selected->previous;
        row->selected_index--;
    }
    update_scroll_target(row);
}

// 110 .. 255 and back, once per EDIT_PULSE_MS
static Uint8 pulse_alpha(void)
{
    float phase = (float) (SDL_GetTicks() % EDIT_PULSE_MS) / (float) EDIT_PULSE_MS;
    float wave = phase < 0.5F ? phase * 2.0F : 2.0F - phase * 2.0F;
    return (Uint8) (110.0F + 145.0F * wave);
}

// Where a text of this width starts, to sit at the left, center or right of a tile that starts at x
static int aligned_x(int x, int text_width, TextAlign align)
{
    int spare = layout.tile_w - text_width;
    if (spare < 0)
        spare = 0;
    return align == TEXT_ALIGN_CENTER ? x + spare / 2 : align == TEXT_ALIGN_RIGHT ? x + spare : x;
}

// grow is how far the highlight has grown onto the tile: 0 is a plain tile, 1 is the fully highlighted one
static void draw_tile_grown(Entry *e, int x, int y, float grow)
{
    bool focused = grow > 0.0F;
    int pad = (int) ((float) layout.pad * grow + 0.5F);
    SDL_Rect tile = { x - pad, y - pad, layout.tile_w + 2 * pad, layout.tile_h + 2 * pad };
    if (e->tile_bg != NULL) {
        SDL_Texture *bg = e->tile_bg;
        if (focused && pad > 0) {
            // The selected tile is bigger by the padding, and its corners are rounder by the same amount,
            // so that it lines up exactly with the outline (stretching the small picture made the corners differ).
            // While the highlight grows or shrinks, the picture is made again for each step of the padding, so the corners
            // change smoothly from the plain tile's to the selected one's (a single big picture made them jump at the ends).
            if (e->tile_bg_focus == NULL || e->tile_bg_focus_pad != pad) {
                destroy_texture(&e->tile_bg_focus);
                e->tile_bg_focus = make_tile_fill(e, layout.tile_w + 2 * pad, layout.tile_h + 2 * pad, layout.radius + pad);
                e->tile_bg_focus_pad = pad;
            }
            if (e->tile_bg_focus != NULL)
                bg = e->tile_bg_focus;
        }
        SDL_SetTextureAlphaMod(bg, (Uint8) (config.tile_opacity_pct * 255 / 100));
        SDL_RenderCopy(renderer, bg, NULL, &tile);
    }

    // Icon, centered and scaled to fit
    if (e->icon != NULL) {
        int iw = 0;
        int ih = 0;
        SDL_QueryTexture(e->icon, NULL, NULL, &iw, &ih);
        if (iw > 0 && ih > 0) {
            int icon_pct = e->icon_size_pct > 0 ? e->icon_size_pct : config.tile_icon_pct;     // an app can have its own size
            float box = ((float) icon_pct / 100.0F) * (float) (tile.h < tile.w ? tile.h : tile.w);
            float scale = box / (float) (iw > ih ? iw : ih);
            SDL_Rect icon = { 0, 0, (int) ((float) iw * scale), (int) ((float) ih * scale) };
            icon.x = tile.x + (tile.w - icon.w) / 2;
            icon.y = tile.y + (tile.h - icon.h) / 2;
            if (e->icon_shadow != NULL && e->shadow_icon_w > 0) {
                // The shadow picture is bigger than the icon, and grows with it when the tile is selected
                float r = (float) icon.w / (float) e->shadow_icon_w;
                float screen = (float) geo.screen_height / 1080.0F;
                int margin = (int) ((float) e->shadow_margin * r + 0.5F);
                SDL_Rect shadow = {
                    icon.x - margin + (int) ((float) config.shadow_icons.x * screen * r + 0.5F),
                    icon.y - margin + (int) ((float) config.shadow_icons.y * screen * r + 0.5F),
                    icon.w + 2 * margin,
                    icon.h + 2 * margin
                };
                SDL_SetTextureAlphaMod(e->icon_shadow, (Uint8) (config.shadow_icons.opacity * 255 / 100));
                SDL_RenderCopy(renderer, e->icon_shadow, NULL, &shadow);
            }
            SDL_RenderCopy(renderer, e->icon, NULL, &icon);
        }
    }
    if (focused && outline_texture != NULL) {
        Uint8 alpha = 0xFF;
        if (editing && grabbed)     // the tile that is picked up has an outline that fades in and out
            alpha = pulse_alpha();
        SDL_SetTextureAlphaMod(outline_texture, (Uint8) ((float) alpha * grow));
        SDL_RenderCopy(renderer, outline_texture, NULL, &tile);
    }

    // Name and subtitle, lined up (left, center or right) with the unscaled tile
    int text_y = tile.y + tile.h + layout.tiles_to_name;
    if (e->name_texture != NULL) {
        SDL_Rect r = { aligned_x(x, e->name_rect.w, config.tile_title_align), text_y, e->name_rect.w, e->name_rect.h };
        shadow_draw(e->name_texture, NULL, &r, &config.shadow_app_titles);
        SDL_RenderCopy(renderer, e->name_texture, NULL, &r);
        text_y += e->name_rect.h;
    }
    if (e->subtitle_texture != NULL) {
        SDL_Rect r = { aligned_x(x, e->subtitle_rect.w, config.tile_subtitle_align), text_y, e->subtitle_rect.w, e->subtitle_rect.h };
        shadow_draw(e->subtitle_texture, NULL, &r, &config.shadow_subtitles);
        SDL_RenderCopy(renderer, e->subtitle_texture, NULL, &r);
    }
}

static void draw_tile(Entry *e, int x, int y, bool focused)
{
    draw_tile_grown(e, x, y, focused ? 1.0F : 0.0F);
}

// The name being typed, with a blinking cursor
static void draw_typing(int top)
{
    if (type_caret == NULL)
        return;
    SDL_Rect pill = { layout.margin_x - px(TITLE_PILL_PAD_X), top - px(TITLE_PILL_PAD_Y), type_pill.w, type_pill.h };
    if (type_fill != NULL)
        SDL_RenderCopy(renderer, type_fill, NULL, &pill);
    if (type_outline != NULL) {
        SDL_SetTextureAlphaMod(type_outline, 0xFF);
        SDL_RenderCopy(renderer, type_outline, NULL, &pill);
    }
    bool cursor_on = (SDL_GetTicks() / RENAME_BLINK_MS) % 2 == 0;
    if (cursor_on) {
        SDL_Rect r = { layout.margin_x, top, type_caret_rect.w, type_caret_rect.h };
        SDL_SetTextureAlphaMod(type_caret, 0xFF);
        SDL_RenderCopy(renderer, type_caret, NULL, &r);
    }
    else if (type_text != NULL) {
        SDL_Rect r = { layout.margin_x, top, type_text_rect.w, type_text_rect.h };
        SDL_SetTextureAlphaMod(type_text, 0xFF);
        SDL_RenderCopy(renderer, type_text, NULL, &r);
    }
}

static void draw_row_tiles(Row *row, int top, bool focused);

static void draw_row(Row *row, int top, bool focused)
{
    bool picks = row->menu == &picks_menu && picks_geom.ready;
    if (picks)
        geom_swap_picks();                           // this row has tiles of its own size
    draw_row_tiles(row, top, focused);
    if (picks)
        geom_swap_picks();
}

static void draw_row_tiles(Row *row, int top, bool focused)
{
    bool title_selected = focused && editing && on_title;      // edit mode: the row name is what is selected
    int tiles_top = top + layout.title_to_tiles;
    top += layout.title_dy;                                    // (a smaller row name sits lower, as close to the tiles as the standard one)
    if (title_selected && renaming)
        draw_typing(top);
    else if (row->title_texture != NULL) {
        SDL_SetTextureAlphaMod(row->title_texture, (Uint8) (focused ? 255 : TITLE_DIM_ALPHA));
        SDL_Rect r = { layout.margin_x, top, row->title_rect.w, row->title_rect.h };
        if (title_selected && !on_button && row->title_fill != NULL) {      // no highlight behind the name while Rename is chosen
            SDL_Rect pill = { r.x - px(TITLE_PILL_PAD_X), r.y - px(TITLE_PILL_PAD_Y), row->pill_rect.w, row->pill_rect.h };
            SDL_RenderCopy(renderer, row->title_fill, NULL, &pill);
            if (row->title_outline != NULL) {
                SDL_SetTextureAlphaMod(row->title_outline, grabbed ? pulse_alpha() : (Uint8) 0xFF);
                SDL_RenderCopy(renderer, row->title_outline, NULL, &pill);
            }
        }
        shadow_draw(row->title_texture, NULL, &r, &config.shadow_row_titles);
        SDL_RenderCopy(renderer, row->title_texture, NULL, &r);
        if (title_selected && !grabbed && row->title_fill != NULL)
            draw_rename_button(row, top);
    }

    float advance = (float) (layout.tile_w + layout.gap);
    Entry *focused_entry = NULL;
    int focused_x = 0;
    int index = 0;
    for (Entry *e = row->menu->first_entry; e != NULL; e = e->next, index++) {
        int x = layout.margin_x + (int) (((float) index + e->slide - row->scroll_x) * advance);
        if (x + layout.tile_w + layout.pad < 0 || x > geo.screen_width)
            continue;

        // The focused tile is drawn last so it overlaps its neighbors, and tiles that are still letting go of the highlight just before it
        if (focused && !title_selected && index == row->selected_index) {
            focused_entry = e;
            focused_x = x;
        }
        else if (e->focus_t <= 0.0F)
            draw_tile(e, x, tiles_top, false);
    }
    index = 0;
    for (Entry *e = row->menu->first_entry; e != NULL; e = e->next, index++) {
        if (e->focus_t <= 0.0F || e == focused_entry)
            continue;
        int x = layout.margin_x + (int) (((float) index + e->slide - row->scroll_x) * advance);
        if (x + layout.tile_w + layout.pad >= 0 && x <= geo.screen_width)
            draw_tile_grown(e, x, tiles_top, e->focus_t);
    }
    if (focused_entry != NULL)
        draw_tile_grown(focused_entry, focused_x, tiles_top, focused_entry->focus_t > 0.0F ? focused_entry->focus_t : 0.0F);
}

// Ease a value towards a target. dt is in milliseconds, time_ms is how quickly it gets there.
static float ease_over(float current, float target, float dt, float time_ms)
{
    float k = dt / time_ms;
    if (k > 1.0F)
        k = 1.0F;
    float next = current + (target - current) * k;
    float diff = target - next;
    if (diff < 0.002F && diff > -0.002F)
        next = target;
    return next;
}

static float ease(float current, float target, float dt)
{
    return ease_over(current, target, dt, SCROLL_TIME_MS);
}

// ---- The apps list ----

static bool app_is_listed(const Entry *e)
{
    // Entries that run a program count as apps. Entries that run one of the launcher's own commands
    // (:panel, :submenu ...) do not, except ":fork" which starts a program too.
    if (e->title == NULL || e->cmd == NULL || e->cmd[0] == '\0')
        return false;
    return e->cmd[0] != ':' || !strncmp(e->cmd, SCMD_FORK, strlen(SCMD_FORK));
}

static void sort_apps(void)
{
    if (num_apps == 0 || apps_state == NULL)
        return;
    const char **titles = calloc((size_t) num_apps, sizeof(char *));
    long *seqs = calloc((size_t) num_apps, sizeof(long));
    if (titles != NULL && seqs != NULL) {
        for (int i = 0; i < num_apps; i++) {
            titles[i] = app_items[i].entry->title;
            seqs[i] = app_items[i].seq;
        }
        applist_sort(titles, seqs, num_apps, apps_state->sort, app_order);
    }
    free(titles);
    free(seqs);
}

// Find every app of every menu of the config (each one once), and note when new ones were first seen
static void collect_apps(void)
{
    apps_state_file_ok = applist_state_path(apps_state_file, sizeof(apps_state_file));
    apps_state = applist_load(apps_state_file_ok ? apps_state_file : NULL);
    if (apps_state == NULL)
        return;
    int capacity = 0;
    for (Menu *menu = config.first_menu; menu != NULL; menu = menu->next) {
        for (Entry *e = menu->first_entry; e != NULL; e = e->next) {
            if (!app_is_listed(e))
                continue;
            bool known = false;
            for (int i = 0; i < num_apps && !known; i++)
                known = !strcmp(app_items[i].entry->title, e->title) && !strcmp(app_items[i].entry->cmd, e->cmd);
            if (known)
                continue;
            if (num_apps == capacity) {
                capacity = capacity > 0 ? capacity * 2 : 32;
                AppItem *grown = realloc(app_items, (size_t) capacity * sizeof(AppItem));
                if (grown == NULL)
                    return;
                app_items = grown;
            }
            app_items[num_apps++] = (AppItem) { e, applist_seq(apps_state, e->title, e->cmd, (long) time(NULL)) };
        }
    }
    app_order = calloc((size_t) (num_apps > 0 ? num_apps : 1), sizeof(int));
    search_order = calloc((size_t) (num_apps > 0 ? num_apps : 1), sizeof(int));
    if (app_order == NULL || search_order == NULL) {
        num_apps = 0;
        return;
    }
    sort_apps();
    if (apps_state_file_ok && !applist_save(apps_state_file, apps_state))
        log_error("Could not save the list of apps to %s", apps_state_file);
    log_debug("Apps list: %i app(s)", num_apps);
}

// Where the "Apps" title starts: a little lower when the weather widget sits above it ([Weather] Spacing)
static int apps_top(void)
{
    int top = layout.clip_top;
    if (header_enabled() && header_bottom() + px(0.0200F) + header_weather_gap() > top)
        top = header_bottom() + px(0.0200F) + header_weather_gap();
    return top;
}

static int apps_grid_top(void)
{
    return apps_top() + apps_title_rect.h + px(APPS_TITLE_TO_GRID);
}

// The distance between two rows of tiles in the apps list (taller tiles need more room)
static int apps_pitch(void)
{
    return px(APPS_ROW_PITCH) + (layout.tile_h - px(TILE_HEIGHT));
}

static int apps_visible_rows(void)
{
    int rows_fit = (geo.screen_height - apps_grid_top()) / apps_pitch();
    return rows_fit < 1 ? 1 : rows_fit;
}

// Keep the highlighted tile on screen
static void apps_update_scroll(void)
{
    int row = apps_sel / apps_cols;
    int visible = apps_visible_rows();
    if ((float) row < apps_scroll_target)
        apps_scroll_target = (float) row;
    else if ((float) row > apps_scroll_target + (float) (visible - 1))
        apps_scroll_target = (float) (row - visible + 1);
}

// The title, the "Sort:" label and the sort choices: made once
static void build_apps_widgets(void)
{
    if (apps_title_tex != NULL)
        return;
    apps_title_tex = render_text_texture(tr("Apps"), &row_title_info, &apps_title_rect, NULL);
    apps_label_tex = render_text_texture(tr("Sort:"), &name_info, &apps_label_rect, NULL);
    if (apps_label_tex != NULL)
        SDL_SetTextureAlphaMod(apps_label_tex, (Uint8) TITLE_DIM_ALPHA);
    int outline = (px(FOCUS_OUTLINE) / 2) * 2;
    if (outline < 2)
        outline = 2;
    SDL_Color white = { 0xFF, 0xFF, 0xFF, 0xFF };
    for (int i = 0; i < APPS_NUM_SORTS; i++) {
        chip_text[i] = render_text_texture(tr(chip_names[i]), &name_info, &chip_text_rect[i], NULL);
        if (chip_text[i] == NULL)
            continue;
        chip_size[i] = (SDL_Rect) { 0, 0, chip_text_rect[i].w + 2 * px(APPS_CHIP_PAD_X), chip_text_rect[i].h + 2 * px(APPS_CHIP_PAD_Y) };
        int radius = chip_size[i].h / 3;
        chip_fill[i] = rounded_rect(chip_size[i].w, chip_size[i].h, radius, config.focus_color, 0);
        if (chip_fill[i] != NULL)
            SDL_SetTextureAlphaMod(chip_fill[i], (Uint8) TITLE_PILL_FILL);
        chip_outline[i] = rounded_rect(chip_size[i].w, chip_size[i].h, radius, white, outline);
        if (chip_outline[i] != NULL)
            SDL_SetTextureColorMod(chip_outline[i], config.focus_color.r, config.focus_color.g, config.focus_color.b);
    }
    // The panel behind the list of the other sorts: wide enough for the widest one, tall enough for all but one
    int widest = 0;
    for (int i = 0; i < APPS_NUM_SORTS; i++) {
        if (chip_size[i].w > widest)
            widest = chip_size[i].w;
    }
    int pad = px(APPS_MENU_PAD);
    menu_bg_size = (SDL_Rect) { 0, 0, widest + 2 * pad, (APPS_NUM_SORTS - 1) * chip_size[0].h + (APPS_NUM_SORTS - 2) * pad + 2 * pad };
    SDL_Color gray = { 0x26, 0x26, 0x2D, 0xFF };        // the same gray as the Settings lists
    menu_bg = rounded_rect(menu_bg_size.w, menu_bg_size.h, chip_size[0].h / 3 + pad, gray, 0);
    if (menu_bg != NULL)
        SDL_SetTextureAlphaMod(menu_bg, (Uint8) (config.submenu_opacity_pct * 255 / 100));
}

// The sorts other than the current one, in their usual order. Returns how many (always one less than all of them).
static int other_sorts(int *list)
{
    int n = 0;
    for (int i = 0; i < APPS_NUM_SORTS; i++) {
        if (i != (int) apps_state->sort)
            list[n++] = i;
    }
    return n;
}

// Things both the apps list and the search need: pictures of the apps, the title line, the number of columns
static void prepare_apps_view(void)
{
    if (editing)
        rows_edit_end();
    for (int i = 0; i < num_apps; i++) {
        if (app_items[i].entry->tile_bg == NULL)
            build_entry(app_items[i].entry);            // an app of a menu that is not one of the rows
    }
    build_apps_widgets();
    int right = px(APPS_RIGHT_MARGIN);
    apps_cols = (geo.screen_width - layout.margin_x - right + layout.gap) / (layout.tile_w + layout.gap);
    if (apps_cols < 1)
        apps_cols = 1;
}

// The highlight is on the top line of the apps page (the sort choice or the search box), so Up leads on to the header
bool rows_apps_on_top(void)
{
    return rows_apps_active() && apps_on_sort && !apps_sort_open;
}

bool rows_apps_active(void)
{
    return active && apps_shown;
}

bool rows_apps_open(void)
{
    if (!active || num_apps == 0 || apps_state == NULL) {
        log_error("There are no apps to list");
        return false;
    }
    prepare_apps_view();
    grid_order = app_order;
    grid_count = num_apps;
    apps_is_search = false;
    apps_shown = true;
    apps_on_sort = false;
    apps_sort_open = false;
    apps_sel = 0;
    apps_scroll = 0.0F;
    apps_scroll_target = 0.0F;
    has_focus = true;
    return true;
}

void rows_apps_close(void)
{
    if (apps_shown && apps_is_search)
        SDL_StopTextInput();
    apps_is_search = false;
    apps_shown = false;
    apps_on_sort = false;
    apps_sort_open = false;
}

// Back: close the list of sorts if it is open, otherwise leave the apps list
void rows_apps_back(void)
{
    if (apps_sort_open && !apps_is_search)
        apps_sort_open = false;
    else
        rows_apps_close();
}

// Moving around the rows: plays the sound when the highlight really moved
void rows_move(int dx, int dy)
{
    int before_row = focus_row;
    const Entry *before_entry = active && num_rows > 0 ? rows[focus_row].selected : NULL;
    rows_move_inner(dx, dy);
    if (active && num_rows > 0 && (focus_row != before_row || rows[focus_row].selected != before_entry))
        sound_navigate();
}

static void rows_apps_move_inner(int dx, int dy);

void rows_apps_move(int dx, int dy)
{
    int a = apps_sel, c = apps_menu_focus;
    bool b = apps_on_sort, d = apps_sort_open;
    rows_apps_move_inner(dx, dy);
    if (a != apps_sel || c != apps_menu_focus || b != apps_on_sort || d != apps_sort_open)
        sound_navigate();
}

static void rows_apps_move_inner(int dx, int dy)
{
    if (!rows_apps_active())
        return;
    if (apps_on_sort) {
        if (apps_is_search) {                           // the search box: down goes to the results
            if (dy > 0 && grid_count > 0)
                apps_on_sort = false;
            return;
        }
        if (apps_sort_open) {                           // the list of the other sorts: Up/Down choose
            apps_menu_focus += dy;
            if (apps_menu_focus < 0)
                apps_menu_focus = 0;
            if (apps_menu_focus > APPS_NUM_SORTS - 2)
                apps_menu_focus = APPS_NUM_SORTS - 2;
        }
        else if (dy > 0)
            apps_on_sort = false;                       // down from "Sort: ...": the tiles
        return;
    }
    int row = apps_sel / apps_cols;
    int col = apps_sel % apps_cols;
    if (dx > 0) {
        if (col < apps_cols - 1 && apps_sel + 1 < grid_count)
            apps_sel++;
    }
    else if (dx < 0) {
        if (col > 0)
            apps_sel--;
    }
    else if (dy > 0) {
        if (apps_sel + apps_cols < grid_count)
            apps_sel += apps_cols;
        else if ((grid_count - 1) / apps_cols > row)
            apps_sel = grid_count - 1;                    // the last row is shorter: go to its last tile
    }
    else if (dy < 0) {
        if (row > 0)
            apps_sel -= apps_cols;
        else {
            apps_on_sort = true;                        // up from the first row: "Sort: ..."
            apps_sort_open = false;
        }
    }
    apps_update_scroll();
}

// Enter: on "Sort: ..." the other sorts are shown, on one of them it is applied (nothing is launched, NULL);
// on a tile the command of that app is returned
const char *rows_apps_activate(void)
{
    if (!rows_apps_active())
        return NULL;
    if (!apps_on_sort)
        return app_items[grid_order[apps_sel]].entry->cmd;
    if (apps_is_search)                                 // Enter in the search box starts the best match
        return grid_count > 0 ? app_items[grid_order[0]].entry->cmd : NULL;
    if (!apps_sort_open) {
        apps_sort_open = true;
        apps_menu_focus = 0;
        return NULL;
    }
    int others[APPS_NUM_SORTS];
    other_sorts(others);
    int chosen = others[apps_menu_focus];
    apps_sort_open = false;
    {
        int selected = app_order[apps_sel];             // keep the same app highlighted
        apps_state->sort = (AppsSort) chosen;
        apps_state->dirty = true;
        sort_apps();
        for (int k = 0; k < num_apps; k++) {
            if (app_order[k] == selected)
                apps_sel = k;
        }
        apps_scroll_target = 0.0F;
        apps_update_scroll();
        if (apps_state_file_ok && !applist_save(apps_state_file, apps_state))
            log_error("Could not save the list of apps to %s", apps_state_file);
    }
    return NULL;
}

// ---- The search (the magnifying glass button) ----

static void destroy_search_text(void)
{
    destroy_texture(&search_text_tex);
    destroy_texture(&search_caret_tex);
}

// The pictures of what has been typed (after every key)
static void refresh_search_text(void)
{
    destroy_search_text();
    if (search_text[0] != '\0')
        search_text_tex = render_text_texture(search_text, &search_info, &search_text_rect, NULL);
    char with_cursor[SEARCH_MAX_BYTES + 2];
    snprintf(with_cursor, sizeof(with_cursor), "%s|", search_text);
    search_caret_tex = render_text_texture(with_cursor, &search_info, &search_caret_rect, NULL);
}

// Made once: the title, the grey hint, the box
static void build_search_widgets(void)
{
    if (search_title_tex != NULL)
        return;
    box_size = (SDL_Rect) { 0, 0, px(SEARCH_BOX_WIDTH), chip_size[0].h };
    init_text_info(&search_info, px(FONT_TILE_NAME), box_size.w - 2 * px(APPS_CHIP_PAD_X));
    search_title_tex = render_text_texture(tr("Search"), &row_title_info, &search_title_rect, NULL);
    search_hint_tex = render_text_texture(tr("Type to search your apps"), &search_info, &search_hint_rect, NULL);
    search_none_tex = render_text_texture(tr("No apps found"), &name_info, &search_none_rect, NULL);
    int outline = (px(FOCUS_OUTLINE) / 2) * 2;
    if (outline < 2)
        outline = 2;
    SDL_Color white = { 0xFF, 0xFF, 0xFF, 0xFF };
    int radius = box_size.h * SEARCH_BOX_RADIUS / 100;     // squarer than the sort choices
    box_fill = rounded_rect(box_size.w, box_size.h, radius, white, 0);
    if (box_fill != NULL)
        SDL_SetTextureAlphaMod(box_fill, 35);
    box_outline = rounded_rect(box_size.w, box_size.h, radius, white, outline);
    if (box_outline != NULL)
        SDL_SetTextureColorMod(box_outline, config.focus_color.r, config.focus_color.g, config.focus_color.b);
}

// Find the apps that match what has been typed and show them
static void rebuild_search(void)
{
    search_count = 0;
    const char **titles = calloc((size_t) (num_apps > 0 ? num_apps : 1), sizeof(char *));
    const char **subtitles = calloc((size_t) (num_apps > 0 ? num_apps : 1), sizeof(char *));
    if (titles != NULL && subtitles != NULL) {
        for (int i = 0; i < num_apps; i++) {
            titles[i] = app_items[i].entry->title;
            subtitles[i] = app_items[i].entry->subtitle;
        }
        search_count = applist_search(titles, subtitles, num_apps, search_text, search_order);
    }
    free(titles);
    free(subtitles);
    grid_order = search_order;
    grid_count = search_count;
    apps_sel = 0;
    apps_scroll = 0.0F;
    apps_scroll_target = 0.0F;
    if (grid_count == 0)
        apps_on_sort = true;                            // nothing to move to: the highlight stays in the box
}

bool rows_search_open(void)
{
    if (!active || num_apps == 0 || apps_state == NULL || search_order == NULL) {
        log_error("There are no apps to search");
        return false;
    }
    prepare_apps_view();
    build_search_widgets();
    search_text[0] = '\0';
    apps_is_search = true;
    apps_shown = true;
    apps_sort_open = false;
    has_focus = true;
    refresh_search_text();
    rebuild_search();
    apps_on_sort = true;
    SDL_StartTextInput();
    return true;
}

bool rows_search_active(void)
{
    return active && apps_shown && apps_is_search;
}

// The search is open and the highlight is in the typing box (not down in the results)
bool rows_search_on_box(void)
{
    return rows_search_active() && apps_on_sort && has_focus;
}

// Something has been typed in the search box
bool rows_search_has_text(void)
{
    return search_text[0] != '\0';
}

// Letters typed (a piece of UTF-8 text). Upper and lower case do not matter when searching.
void rows_search_text(const char *text)
{
    if (!rows_search_active() || text == NULL)
        return;
    size_t length = strlen(search_text);
    size_t total = strlen(text);
    for (size_t i = 0; i < total;) {
        unsigned char lead = (unsigned char) text[i];
        size_t size = lead < 0x80 ? 1 : (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 : (lead & 0xF8) == 0xF0 ? 4 : 1;
        if (i + size > total || length + size > SEARCH_MAX_BYTES)
            break;
        bool skip = (lead < 0x20 || lead == 0x7F || (lead == ' ' && (length == 0 || search_text[length - 1] == ' ')));
        if (!skip) {
            memcpy(search_text + length, text + i, size);
            length += size;
            search_text[length] = '\0';
        }
        i += size;
    }
    refresh_search_text();
    rebuild_search();
}

// Backspace takes the last letter back. With nothing typed it closes the search.
void rows_search_backspace(void)
{
    if (!rows_search_active())
        return;
    size_t length = strlen(search_text);
    if (length == 0) {
        rows_apps_close();
        return;
    }
    do
        length--;
    while (length > 0 && ((unsigned char) search_text[length] & 0xC0) == 0x80);
    search_text[length] = '\0';
    refresh_search_text();
    rebuild_search();
}

static void draw_sort_header(int top, SDL_Rect *sort_box_out)
{
    // The title, then "Sort:" and the sort choices on the same line
    if (apps_title_tex != NULL) {
        SDL_Rect r = { layout.margin_x, top, apps_title_rect.w, apps_title_rect.h };
        SDL_SetTextureAlphaMod(apps_title_tex, 0xFF);
        shadow_draw(apps_title_tex, NULL, &r, &config.shadow_row_titles);
        SDL_RenderCopy(renderer, apps_title_tex, NULL, &r);
    }
    int center_y = top + apps_title_rect.h / 2;
    int x = layout.margin_x + apps_title_rect.w + px(APPS_SORT_GAP);
    if (apps_label_tex != NULL) {
        SDL_Rect r = { x, center_y - apps_label_rect.h / 2, apps_label_rect.w, apps_label_rect.h };
        SDL_RenderCopy(renderer, apps_label_tex, NULL, &r);
        x += apps_label_rect.w + px(APPS_CHIP_GAP);
    }
    int current = (int) apps_state->sort;
    SDL_Rect sort_box = { x, center_y - chip_size[current].h / 2, chip_size[current].w, chip_size[current].h };
    if (chip_text[current] != NULL) {
        if (chip_fill[current] != NULL)
            SDL_RenderCopy(renderer, chip_fill[current], NULL, &sort_box);
        if (apps_on_sort && has_focus && chip_outline[current] != NULL) {
            SDL_SetTextureAlphaMod(chip_outline[current], 0xFF);
            SDL_RenderCopy(renderer, chip_outline[current], NULL, &sort_box);
        }
        SDL_Rect text = { sort_box.x + (sort_box.w - chip_text_rect[current].w) / 2, sort_box.y + (sort_box.h - chip_text_rect[current].h) / 2,
                          chip_text_rect[current].w, chip_text_rect[current].h };
        SDL_SetTextureAlphaMod(chip_text[current], 0xFF);
        SDL_RenderCopy(renderer, chip_text[current], NULL, &text);
    }
    *sort_box_out = sort_box;
}

// The search line: the title and the text box with what has been typed so far
static void draw_search_header(int top)
{
    if (search_title_tex != NULL) {
        SDL_Rect r = { layout.margin_x, top, search_title_rect.w, search_title_rect.h };
        SDL_SetTextureAlphaMod(search_title_tex, 0xFF);
        SDL_RenderCopy(renderer, search_title_tex, NULL, &r);
    }
    int center_y = top + search_title_rect.h / 2;
    SDL_Rect box = { layout.margin_x + search_title_rect.w + px(APPS_SORT_GAP), center_y - box_size.h / 2, box_size.w, box_size.h };
    bool focused = apps_on_sort && has_focus;           // the box has the highlight (otherwise the results do)
    if (box_fill != NULL)
        SDL_RenderCopy(renderer, box_fill, NULL, &box);
    if (focused && box_outline != NULL) {
        SDL_SetTextureAlphaMod(box_outline, 0xFF);
        SDL_RenderCopy(renderer, box_outline, NULL, &box);
    }
    int pad = px(APPS_CHIP_PAD_X);
    bool cursor_on = focused && (SDL_GetTicks() / RENAME_BLINK_MS) % 2 == 0;
    if (search_text[0] == '\0' && search_hint_tex != NULL) {
        SDL_Rect r = { box.x + pad, center_y - search_hint_rect.h / 2, search_hint_rect.w, search_hint_rect.h };
        SDL_SetTextureAlphaMod(search_hint_tex, (Uint8) TITLE_DIM_ALPHA);
        SDL_RenderCopy(renderer, search_hint_tex, NULL, &r);
    }
    SDL_Texture *shown = cursor_on ? search_caret_tex : search_text_tex;
    SDL_Rect size = cursor_on ? search_caret_rect : search_text_rect;
    if (shown != NULL && (search_text[0] != '\0' || cursor_on)) {
        SDL_Rect r = { box.x + pad, center_y - size.h / 2, size.w, size.h };
        SDL_SetTextureAlphaMod(shown, 0xFF);
        SDL_RenderCopy(renderer, shown, NULL, &r);
    }
    if (search_text[0] != '\0' && grid_count == 0 && search_none_tex != NULL) {
        SDL_Rect r = { layout.margin_x, apps_grid_top() + layout.pad, search_none_rect.w, search_none_rect.h };
        SDL_SetTextureAlphaMod(search_none_tex, (Uint8) TITLE_DIM_ALPHA);
        SDL_RenderCopy(renderer, search_none_tex, NULL, &r);
    }
}

// The list of the other sorts (the background and one name under the other)
static void draw_sort_menu(const SDL_Rect *panel_rect)
{
    SDL_Rect panel = *panel_rect;
    int pad = px(APPS_MENU_PAD);
    if (menu_bg != NULL)
        SDL_RenderCopy(renderer, menu_bg, NULL, &panel);
    int others[APPS_NUM_SORTS];
    int n = other_sorts(others);
    int item_y = panel.y + pad;
    for (int k = 0; k < n; k++) {
        int i = others[k];
        if (chip_text[i] != NULL) {
            SDL_Rect box = { panel.x + pad, item_y, chip_size[i].w, chip_size[i].h };
            if (k == apps_menu_focus && chip_outline[i] != NULL) {
                SDL_SetTextureAlphaMod(chip_outline[i], 0xFF);
                SDL_RenderCopy(renderer, chip_outline[i], NULL, &box);
            }
            SDL_Rect text = { box.x + (box.w - chip_text_rect[i].w) / 2, box.y + (box.h - chip_text_rect[i].h) / 2,
                              chip_text_rect[i].w, chip_text_rect[i].h };
            SDL_SetTextureAlphaMod(chip_text[i], k == apps_menu_focus ? (Uint8) 0xFF : (Uint8) 200);
            SDL_RenderCopy(renderer, chip_text[i], NULL, &text);
        }
        item_y += chip_size[0].h + pad;
    }
}

static bool sort_was_open = false;      // the list of sorts was showing in the last frame

static void draw_apps(void)
{
    int top = apps_top();
    SDL_Rect sort_box = { 0, 0, 0, 0 };
    if (apps_is_search)
        draw_search_header(top);
    else
        draw_sort_header(top, &sort_box);

    // A thin line between the title and the tiles
    {
        SDL_Rect line = { layout.margin_x, top + apps_title_rect.h + px(APPS_TITLE_TO_GRID) / 2,
            geo.screen_width - 2 * layout.margin_x, px(0.0025F) > 1 ? px(0.0025F) : 1 };
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, config.text_color.r, config.text_color.g, config.text_color.b, 0x60);
        SDL_RenderFillRect(renderer, &line);
        set_draw_color();
    }

    // The tiles, in rows; rows that scroll past the title are cut off
    int grid_top = apps_grid_top();
    SDL_Rect clip = { 0, grid_top, geo.screen_width, geo.screen_height - grid_top };
    SDL_RenderSetClipRect(renderer, &clip);
    int pitch = apps_pitch();
    float advance = (float) (layout.tile_w + layout.gap);
    int focused_k = -1;
    int focused_x = 0;
    int focused_y = 0;
    for (int k = 0; k < grid_count; k++) {
        int row = k / apps_cols;
        int col = k % apps_cols;
        int y = grid_top + layout.pad + (int) (((float) row - apps_scroll) * (float) pitch);
        if (y + pitch < grid_top || y > geo.screen_height)
            continue;
        int tile_x = layout.margin_x + (int) ((float) col * advance);
        if (!apps_on_sort && has_focus && k == apps_sel) {
            focused_k = k;                              // drawn last so it overlaps its neighbors
            focused_x = tile_x;
            focused_y = y;
        }
        else
            draw_tile(app_items[grid_order[k]].entry, tile_x, y, false);
    }
    if (focused_k >= 0)
        draw_tile(app_items[grid_order[focused_k]].entry, focused_x, focused_y, true);
    SDL_RenderSetClipRect(renderer, NULL);

    // The other sorts, one under the other, on top of the tiles. When the list was just closed it fades out.
    int menu_pad = px(APPS_MENU_PAD);
    SDL_Rect menu_panel = { sort_box.x - menu_pad, sort_box.y + sort_box.h + px(APPS_CHIP_GAP) / 2, menu_bg_size.w, menu_bg_size.h };
    if (apps_on_sort && apps_sort_open) {
        float open_t = pop_progress(&sort_pop, config.submenu_open_ms);
        bool off = open_t < 1.0F && pop_begin(&sort_pop);
        draw_sort_menu(&menu_panel);
        if (off)
            pop_end(&sort_pop, open_t, menu_panel.x + menu_panel.w / 2, menu_panel.y, 0.92F, 0);
        sort_was_open = true;
    }
    else {
        if (sort_was_open && !apps_is_search && config.submenu_open_ms > 0 && pop_begin(&sort_pop)) {
            draw_sort_menu(&menu_panel);
            pop_close_start(&sort_pop, menu_panel.x + menu_panel.w / 2, menu_panel.y, 0.92F, 0);
        }
        sort_was_open = false;
        float c = pop_closing(&sort_pop, config.submenu_open_ms);
        if (c < 1.0F)
            pop_draw_closing(&sort_pop, c);
    }
}

void rows_draw(void)
{
    if (!active)
        return;

    button_visible = false;

    // Animate scrolling
    Uint32 now = SDL_GetTicks();
    picks_poll(now);
    float dt = (float) (now - last_ticks);
    last_ticks = now;
    if (dt > 100.0F)
        dt = 100.0F;
    // While a row is being moved the screen follows it a little more slowly, so the swap can be seen
    // (unless the row has moved a long way from the middle of the screen: then the screen does not wait)
    float behind = (float) focus_row - scroll_y;
    bool hold = now < camera_hold_until && behind < 1.2F && behind > -1.2F;
    if (!hold)
        scroll_y = ease_over(scroll_y, (float) focus_row, dt, editing && grabbed && on_title ? SLIDE_CAMERA_MS : SCROLL_TIME_MS);
    if (apps_shown) {
        apps_scroll = ease(apps_scroll, apps_scroll_target, dt);
        draw_apps();
        return;
    }
    for (int i = 0; i < num_rows; i++) {
        rows[i].scroll_x = ease(rows[i].scroll_x, rows[i].scroll_target, dt);
        rows[i].slide = ease_over(rows[i].slide, 0.0F, dt, SLIDE_TIME_MS);
        bool row_focused = i == focus_row && has_focus && !apps_shown && !(editing && on_title);
        for (Entry *e = rows[i].menu->first_entry; e != NULL; e = e->next) {
            if (e->slide != 0.0F)
                e->slide = ease_over(e->slide, 0.0F, dt, SLIDE_TIME_MS);
            float goal = row_focused && e == rows[i].selected ? 1.0F : 0.0F;
            if (config.focus_anim_ms <= 0)
                e->focus_t = goal;
            else if (e->focus_t != goal)
                e->focus_t = ease_over(e->focus_t, goal, dt, (float) config.focus_anim_ms);
        }
    }

    // The big artwork of a highlighted Top Picks tile goes behind the rows, and takes the place of the rows above it
    hero_update_and_draw(dt);

    // Rows that have scrolled above the header area are cut off
    int clip_y = layout.clip_top;
    if (hero_vis > 0.0F)
        clip_y += (int) ((float) (layout.focus_top - px(0.012F) - layout.clip_top) * hero_vis);
    SDL_Rect clip = { 0, clip_y, geo.screen_width, geo.screen_height - clip_y };
    SDL_RenderSetClipRect(renderer, &clip);
    for (int i = 0; i < num_rows; i++) {
        int top = layout.focus_top + (int) (((float) i + rows[i].slide - scroll_y) * (float) layout.pitch);
        if (top > geo.screen_height || top + layout.pitch < clip_y)
            continue;
        draw_row(&rows[i], top, i == focus_row && has_focus);
    }
    SDL_RenderSetClipRect(renderer, NULL);

    if (editing && banner_texture != NULL) {
        if (banner_bg_texture != NULL)
            SDL_RenderCopy(renderer, banner_bg_texture, NULL, &banner_bg_rect);
        if (banner_border_texture != NULL)
            SDL_RenderCopy(renderer, banner_border_texture, NULL, &banner_bg_rect);
        SDL_RenderCopy(renderer, banner_texture, NULL, &banner_rect);
    }

    int stage = renaming ? 5 : grabbed ? (on_title ? 2 : 1) : on_title ? (on_button ? 4 : 3) : 0;
    if (editing && hint_texture[stage] != NULL) {
        if (hint_bg_texture[stage] != NULL)
            SDL_RenderCopy(renderer, hint_bg_texture[stage], NULL, &hint_bg_rect[stage]);
        if (hint_border_texture[stage] != NULL)
            SDL_RenderCopy(renderer, hint_border_texture[stage], NULL, &hint_bg_rect[stage]);
        SDL_RenderCopy(renderer, hint_texture[stage], NULL, &hint_rect[stage]);
    }
}
