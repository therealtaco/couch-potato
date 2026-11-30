// Panels: small pop-up lists in the middle of the screen: "power", "volume" and "network".
// The screen behind the panel is dimmed, the panel is a rounded box with a title and a list of items.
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
#include "audio.h"
#include "net.h"
#include "nord.h"
#include "bt.h"
#include "lang.h"
#include "panel.h"
#include "glide.h"
#include "sound.h"
#include "pop.h"

static void panel_draw_content(void);

extern Config config;
extern Geometry geo;
extern SDL_Renderer *renderer;

// Layout constants, as fractions of the screen height (so it looks the same at any resolution)
#define PANEL_WIDTH      0.5000F
#define NETWORK_WIDTH    0.7600F   // the network panel is wider, its rows have a name and a value
#define PANEL_PAD        0.0320F
#define PANEL_RADIUS     0.0220F
#define TITLE_FONT       0.0340F
#define TITLE_GAP        0.0220F
#define ITEM_HEIGHT      0.0860F
#define INFO_HEIGHT      0.0560F   // rows that only show information are slimmer
#define COMPACT_HEIGHT   0.0660F   // the buttons of the network panel are a little slimmer too, to make everything fit
#define VPN_REFRESH_MS   5000      // how often the NordVPN status is checked while the panel is open
#define ITEM_RADIUS      0.0170F
#define ITEM_GAP         0.0100F
#define ITEM_FONT        0.0300F
#define ITEM_ICON        0.0340F
#define ITEM_ICON_INSET  0.0300F   // space between the left edge of an item and its icon
#define ITEM_TEXT_GAP    0.0260F   // space between the icon and the label
#define BAR_HEIGHT       0.0120F   // the volume bar
#define BAR_EXTRA        0.0420F   // the volume item is this much taller: the bar sits in a second line
#define BAR_OFFSET       0.0160F   // distance from the bottom of the first line to the middle of the bar
#define VOLUME_STEP      5         // percent per Left/Right press
#define DIM_ALPHA        150
#define UNFOCUSED_ALPHA  190
#define TRACK_ALPHA      90
#define MUTED_BAR_ALPHA  110
#define MIN_FONT_SIZE    8
#define MAX_ITEMS        12
#define GRAPH_HEIGHT     0.0340F   // the graph on the right of a Download / Upload row (the row is as slim as an information row)
#define GRAPH_SHARE      0.6000F   // the graph takes this share of the row's width, at most
#define GRAPH_GAP        0.0200F   // least space between the name and the graph
#define SECTION_GAP      0.0160F   // extra space above and below the NordVPN section
#define DIVIDER_THICKNESS 0.0020F  // the lines above and below the NordVPN status
#define GRAPH_SECONDS    30        // how much history the graph shows (one sample per second)
#define SAMPLE_MS        1000
#define GRAPH_MIN_SCALE  (128.0 * 1024.0)   // bytes per second: the graph never zooms in closer than this

typedef enum {
    ACT_COMMAND,    // run a command, then close the panel
    ACT_CLOSE,      // just close the panel
    ACT_VOLUME,     // the volume slider (Left/Right change it)
    ACT_MUTE,       // mute / unmute (the panel stays open)
    ACT_INFO,       // a line of information: a name on the left, a value on the right. Can't be selected.
    ACT_GRAPH,      // the live download graph. Can't be selected.
    ACT_GRAPH_UP,   // the live upload graph. Can't be selected.
    ACT_VPN_STATUS, // "NordVPN: Connected". Can't be selected.
    ACT_VPN_TOGGLE, // connect / disconnect NordVPN
    ACT_REFRESH,    // read the information again
    ACT_BT_POWER,   // switch Bluetooth on or off
    ACT_BT_DEVICE,  // a Bluetooth device: connect, disconnect or pair it
    ACT_BT_SCAN     // look for new Bluetooth devices
} ItemAction;

typedef struct {
    const char *label;
    ItemAction action;
    const char *cmd;      // for ACT_COMMAND
    const char *svg;      // white 24x24 icon (NULL for items whose icon changes, see item_svg)
    const char *value;    // for ACT_INFO
} ItemDef;

typedef struct {
    const char *name;
    const char *title;
    const ItemDef *items;
    int num_items;
    float width;          // as a fraction of the screen height
    bool compact;         // slimmer buttons
} PanelDef;

#define SVG_POWER \
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\">" \
    "<path d=\"M7.3 5.8 A8.6 8.6 0 1 0 16.7 5.8\"/><line x1=\"12\" y1=\"2.6\" x2=\"12\" y2=\"11.6\"/></g></svg>"
#define SVG_RESTART \
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\">" \
    "<path d=\"M20 12 A8 8 0 1 1 17.2 5.9\"/><path d=\"M20.6 3.2 V8.6 H15.2\"/></g></svg>"
#define SVG_SLEEP \
    "<svg viewBox=\"0 0 24 24\"><path d=\"M20.5 14.6 A8.6 8.6 0 1 1 9.4 3.5 A7 7 0 0 0 20.5 14.6 Z\" fill=\"#FFFFFF\"/></svg>"
#define SVG_CANCEL \
    "<svg viewBox=\"0 0 24 24\"><g stroke=\"#FFFFFF\" stroke-width=\"2.2\" stroke-linecap=\"round\">" \
    "<line x1=\"5.5\" y1=\"5.5\" x2=\"18.5\" y2=\"18.5\"/><line x1=\"18.5\" y1=\"5.5\" x2=\"5.5\" y2=\"18.5\"/></g></svg>"
#define SVG_STAR \
    "<svg viewBox=\"0 0 24 24\"><path d=\"M12 2.8 L14.8 8.9 L21.4 9.6 L16.5 14.1 L17.9 20.6 L12 17.3 L6.1 20.6 L7.5 14.1 " \
    "L2.6 9.6 L9.2 8.9 Z\" fill=\"#FFFFFF\"/></svg>"
#define SVG_CLOCK_OFF \
    "<svg viewBox=\"0 0 24 24\"><g fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\">" \
    "<circle cx=\"12\" cy=\"12\" r=\"8.5\"/><path d=\"M12 7.5 V12 L15 14\"/><line x1=\"4\" y1=\"4\" x2=\"20\" y2=\"20\"/></g></svg>"
#define SVG_STAR_OFF \
    "<svg viewBox=\"0 0 24 24\"><path d=\"M12 2.8 L14.8 8.9 L21.4 9.6 L16.5 14.1 L17.9 20.6 L12 17.3 L6.1 20.6 L7.5 14.1 " \
    "L2.6 9.6 L9.2 8.9 Z\" fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linejoin=\"round\"/></svg>"
#define SVG_BLUETOOTH \
    "<svg viewBox=\"0 0 24 24\"><path d=\"M6.5 7.5 L17 16.5 L12 21.5 V2.5 L17 7.5 L6.5 16.5\" fill=\"none\" stroke=\"#FFFFFF\" " \
    "stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/></svg>"
#define SVG_BLUETOOTH_OFF \
    "<svg viewBox=\"0 0 24 24\"><path d=\"M6.5 7.5 L17 16.5 L12 21.5 V2.5 L17 7.5 L6.5 16.5\" fill=\"none\" stroke=\"#FFFFFF\" " \
    "stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/>" \
    "<line x1=\"3.5\" y1=\"3.5\" x2=\"20.5\" y2=\"20.5\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\"/></svg>"
#define SVG_SHIELD \
    "<svg viewBox=\"0 0 24 24\"><path d=\"M12 2.5 L20 5.5 V11.5 C20 16.5 16.5 20.5 12 22 C7.5 20.5 4 16.5 4 11.5 V5.5 Z\" " \
    "fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linejoin=\"round\"/></svg>"
#define SVG_SHIELD_OFF \
    "<svg viewBox=\"0 0 24 24\"><path d=\"M12 2.5 L20 5.5 V11.5 C20 16.5 16.5 20.5 12 22 C7.5 20.5 4 16.5 4 11.5 V5.5 Z\" " \
    "fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linejoin=\"round\"/>" \
    "<g stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\"><line x1=\"8.8\" y1=\"9\" x2=\"15.2\" y2=\"15.4\"/><line x1=\"15.2\" y1=\"9\" x2=\"8.8\" y2=\"15.4\"/></g></svg>"
#define SVG_SPEAKER \
    "<svg viewBox=\"0 0 24 24\"><path d=\"M2.5 9 H6.5 L11.5 4.5 V19.5 L6.5 15 H2.5 Z\" fill=\"#FFFFFF\" stroke=\"#FFFFFF\" stroke-width=\"1\" stroke-linejoin=\"round\"/>" \
    "<path d=\"M15 8.8 Q17.4 12 15 15.2\" fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\"/>" \
    "<path d=\"M18.2 5.8 Q22.6 12 18.2 18.2\" fill=\"none\" stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\"/></svg>"
#define SVG_SPEAKER_MUTED \
    "<svg viewBox=\"0 0 24 24\"><path d=\"M2.5 9 H6.5 L11.5 4.5 V19.5 L6.5 15 H2.5 Z\" fill=\"#FFFFFF\" stroke=\"#FFFFFF\" stroke-width=\"1\" stroke-linejoin=\"round\"/>" \
    "<g stroke=\"#FFFFFF\" stroke-width=\"2\" stroke-linecap=\"round\"><line x1=\"15.5\" y1=\"9.5\" x2=\"21.5\" y2=\"15.5\"/><line x1=\"21.5\" y1=\"9.5\" x2=\"15.5\" y2=\"15.5\"/></g></svg>"

static const ItemDef power_items[] = {
    { "Shut down", ACT_COMMAND, SCMD_SHUTDOWN, SVG_POWER, NULL },
    { "Restart",   ACT_COMMAND, SCMD_RESTART,  SVG_RESTART, NULL },
    { "Sleep",     ACT_COMMAND, SCMD_SLEEP,    SVG_SLEEP, NULL },
    { "Cancel",    ACT_CLOSE,   NULL,          SVG_CANCEL, NULL }
};

static const ItemDef volume_items[] = {
    { "Volume", ACT_VOLUME, NULL, NULL, NULL },
    { "Mute",   ACT_MUTE,   NULL, NULL, NULL },
    { "Close",  ACT_CLOSE,  NULL, SVG_CANCEL, NULL }
};

// The network panel's rows depend on what the connection looks like, so they are filled in when it opens
static ItemDef network_items[MAX_ITEMS];
static char network_values[MAX_ITEMS][100];

// The Bluetooth panel is filled in from what bluetoothctl says, and again whenever that changes
#define BT_MAX_DEVICES 6
static ItemDef bt_items[MAX_ITEMS];
static char bt_labels[MAX_ITEMS][72];
static char bt_macs[MAX_ITEMS][18];
static bool bt_active = false;                  // the open panel is the Bluetooth panel
static Uint32 bt_last_refresh = 0;
#define BT_REFRESH_MS 6000
static bool silent_reload = false;              // rebuilding the open panel in place: no closing/opening animation

// The options panel (B key on an app) is filled in when it opens: its title is the name of the app
static ItemDef options_items[3];
static char options_title[120];

#define ARRAY_SIZE(a) ((int) (sizeof(a) / sizeof((a)[0])))
static PanelDef panels[] = {
    { "power",   "Power",   power_items,   ARRAY_SIZE(power_items),  PANEL_WIDTH,   false },
    { "volume",  "Volume",  volume_items,  ARRAY_SIZE(volume_items), PANEL_WIDTH,   false },
    { "network", "Network", network_items, 0,                        NETWORK_WIDTH, true },
    { "bluetooth", "Bluetooth", bt_items,  0,                        NETWORK_WIDTH, true },
    { "options", options_title, options_items, 0,                    PANEL_WIDTH,   false }
};
#define NUM_PANELS ((size_t) ARRAY_SIZE(panels))

typedef struct {
    SDL_Texture *icon;
    SDL_Rect     icon_rect;
    SDL_Texture *label;
    SDL_Rect     label_rect;
    SDL_Texture *value;         // the "45%" text of a slider
    SDL_Rect     value_rect;
} ItemView;

static const PanelDef *current = NULL;      // NULL while no panel is open
static Pop open_pop;                              // the opening animation
static int selected = 0;
static Glide highlight_y, highlight_h;           // the highlight glides from item to item
static ItemView views[MAX_ITEMS];
static SDL_Texture *box_texture = NULL;
typedef struct {
    int h;
    SDL_Texture *texture;
} PanelHighlight;
static PanelHighlight highlights[4];             // the highlight behind the selected item, one for each item height that is used
static SDL_Texture *title_texture = NULL;
static SDL_Texture *track_texture = NULL;   // the empty volume bar
static SDL_Texture *fill_texture = NULL;    // the filled part of it
static SDL_Rect box_rect;
static SDL_Rect title_rect;
static SDL_Rect item_rect;                  // x, width and the height of a normal item
static int item_ys[MAX_ITEMS];              // top edge of each item
static int item_hs[MAX_ITEMS];              // height of each item
static SDL_Rect track_rect;                 // x, w, h; y is filled in when drawing
static SDL_Rect fill_rect;
static int first_item_y = 0;
static int item_gap = 0;
static TextInfo item_info;

// Volume state, read when the volume panel opens
static bool have_audio = false;
static int volume_percent = 0;
static bool muted = false;

// One of the two traffic graphs (download or upload) of the network panel
typedef struct {
    int item;                           // which item of the panel it is, -1 when it isn't in the open panel
    bool upload;
    SDL_Rect area;                      // where the line is drawn, on the right of the row
    SDL_Texture *name_text;             // "Download" or "Upload"
    SDL_Rect name_rect;
} GraphView;

// The live traffic history of the network panel
typedef struct {
    bool active;                        // the open panel has graphs
    char device[32];
    bool have_baseline;
    unsigned long long last_rx;
    unsigned long long last_tx;
    Uint32 last_ms;
    int count;                          // number of samples so far, up to GRAPH_SECONDS
    double rx[GRAPH_SECONDS];           // bytes per second, oldest first
    double tx[GRAPH_SECONDS];
    GraphView views[2];                 // [0] download, [1] upload
} Graph;

static Graph graph;
static bool keep_graph = false;         // set while refreshing, so the history is not thrown away
static bool vpn_active = false;         // the open panel has the NordVPN rows
static Uint32 vpn_last_refresh = 0;
static char network_device[32];         // the device the network panel shows

static SDL_Color text_color = { 0xFF, 0xFF, 0xFF, 0xFF };
static SDL_Color download_color = { 0x3D, 0xAE, 0xE9, 0xFF };
static SDL_Color upload_color = { 0xF2, 0xA6, 0x3B, 0xFF };

// Convert a fraction of the screen height to pixels
static int px(float fraction)
{
    return (int) (fraction * (float) geo.screen_height + 0.5F);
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

// NordVPN: what the status row says, and what the button says
static const char *vpn_busy_action(void)
{
    const char *busy = nord_busy();
    return (busy != NULL && strcmp(busy, "Checking") != 0) ? busy : NULL;
}

static const char *vpn_value_text(SDL_Color *color)
{
    static char text[64];
    SDL_Color white = { 0xFF, 0xFF, 0xFF, 0xFF };
    *color = white;
    const char *action = vpn_busy_action();
    if (action != NULL) {
        snprintf(text, sizeof(text), "%s...", tr(action));
        return text;
    }
    if (nord_error() != NULL) {
        *color = (SDL_Color) { 0xF0, 0x7A, 0x6F, 0xFF };
        return nord_error();
    }
    switch (nord_state()) {
        case NORD_CONNECTED:
            *color = (SDL_Color) { 0x6B, 0xD6, 0x8A, 0xFF };
            return tr("Connected");
        case NORD_DISCONNECTED:
            return tr("Disconnected");
        case NORD_CONNECTING:
            return tr("Connecting...");
        case NORD_LOGGED_OUT:
            *color = (SDL_Color) { 0xF2, 0xA6, 0x3B, 0xFF };
            return tr("Not logged in");
        case NORD_UNKNOWN:
        default:
            return nord_busy() != NULL ? tr("Checking...") : tr("Unavailable");
    }
}

// "Connect to %s" with the name of the VPN put in (the translation may put it anywhere)
static void put_name(char *out, size_t size, const char *format)
{
    const char *at = strstr(format, "%s");
    if (at == NULL)
        snprintf(out, size, "%s", format);
    else
        snprintf(out, size, "%.*s%s%s", (int) (at - format), format, nord_name(), at + 2);
}

static const char *vpn_toggle_label(void)
{
    static char text[64];
    const char *action = vpn_busy_action();
    if (action != NULL) {
        snprintf(text, sizeof(text), "%s...", tr(action));
        return text;
    }
    switch (nord_state()) {
        case NORD_CONNECTED:
        case NORD_CONNECTING:
            put_name(text, sizeof(text), tr("Disconnect %s"));
            return text;
        case NORD_LOGGED_OUT:
            put_name(text, sizeof(text), tr("Log in with the %s app"));
            return text;
        default:
            put_name(text, sizeof(text), tr("Connect to %s"));
            return text;
    }
}

// What an item says and which icon it shows. Some depend on the volume state.
static const char *item_label(const ItemDef *item)
{
    if (item->action == ACT_VPN_TOGGLE)
        return vpn_toggle_label();
    if (item->action == ACT_VPN_STATUS)
        return nord_name();
    if (item->action == ACT_BT_POWER)
        return bt_state() == BT_ON ? tr("Turn Bluetooth off") : tr("Turn Bluetooth on");
    if (item->action == ACT_BT_SCAN)
        return bt_busy() != NULL && !strcmp(bt_busy(), "Scanning") ? tr("Scanning...") : tr("Scan for devices");
    if (item->action == ACT_BT_DEVICE)
        return item->label;                 // the device's own name
    if (item->action == ACT_MUTE)
        return muted ? tr("Unmute") : tr("Mute");
    if (item->action == ACT_VOLUME && !have_audio)
        return tr("No audio tool found");
    return tr(item->label);
}

static const char *item_svg(const ItemDef *item)
{
    if (item->action == ACT_VPN_TOGGLE)
        return (nord_state() == NORD_CONNECTED || nord_state() == NORD_CONNECTING) && vpn_busy_action() == NULL ? SVG_SHIELD_OFF : SVG_SHIELD;
    if (item->action == ACT_BT_POWER)
        return bt_state() == BT_ON ? SVG_BLUETOOTH_OFF : SVG_BLUETOOTH;
    if (item->action == ACT_BT_SCAN)
        return SVG_RESTART;
    if (item->action == ACT_VOLUME)
        return muted ? SVG_SPEAKER_MUTED : SVG_SPEAKER;
    if (item->action == ACT_MUTE)
        return muted ? SVG_SPEAKER : SVG_SPEAKER_MUTED;
    return item->svg;
}

static void destroy(SDL_Texture **texture)
{
    if (*texture != NULL) {
        SDL_DestroyTexture(*texture);
        *texture = NULL;
    }
}

static void free_item(int i)
{
    destroy(&views[i].icon);
    destroy(&views[i].label);
    destroy(&views[i].value);
}

static void free_graph_text(void)
{
    for (int v = 0; v < 2; v++)
        destroy(&graph.views[v].name_text);
}

static void reset_graph_views(void)
{
    free_graph_text();
    for (int v = 0; v < 2; v++) {
        graph.views[v] = (GraphView) { .item = -1, .upload = (v == 1) };
    }
}

static bool is_graph(const ItemDef *item)
{
    return item->action == ACT_GRAPH || item->action == ACT_GRAPH_UP;
}

static void free_textures(void)
{
    free_graph_text();
    for (int i = 0; i < MAX_ITEMS; i++)
        free_item(i);
    destroy(&box_texture);
    for (int i = 0; i < 4; i++) {
        destroy(&highlights[i].texture);
        highlights[i].h = 0;
    }
    destroy(&title_texture);
    destroy(&track_texture);
    destroy(&fill_texture);
}

// (Re)build the pictures of the volume bar for the current volume
static void build_bar(void)
{
    destroy(&fill_texture);
    if (!have_audio || track_texture == NULL)
        return;
    int w = track_rect.w * volume_percent / 100;
    if (volume_percent > 0 && w < track_rect.h)
        w = track_rect.h;               // a rounded end needs at least its own height
    if (volume_percent > 0) {
        SDL_Color white = { 0xFF, 0xFF, 0xFF, 0xFF };     // tinted when drawn (see panel_draw)
        fill_texture = rounded_rect(w, track_rect.h, track_rect.h / 2, white, 0);
        fill_rect = (SDL_Rect) { track_rect.x, 0, w, track_rect.h };
    }
}

// The highest speed in a history, but never less than GRAPH_MIN_SCALE
static double graph_peak(const double *values)
{
    double peak = GRAPH_MIN_SCALE;
    for (int k = 0; k < graph.count; k++) {
        if (values[k] > peak)
            peak = values[k];
    }
    return peak;
}

// The name on the left of a graph row, like the name of an information row, and the place of the graph on the right
static void build_graph_view(int v)
{
    GraphView *gv = &graph.views[v];
    destroy(&gv->name_text);
    if (gv->item < 0)
        return;
    int left = item_rect.x + px(ITEM_ICON_INSET);
    int right = item_rect.x + item_rect.w - px(ITEM_ICON_INSET);
    gv->name_text = render_text_texture(v == 1 ? tr("Upload") : tr("Download"), &item_info, &gv->name_rect, NULL);
    int name_w = 0;
    if (gv->name_text != NULL) {
        gv->name_rect.x = left;
        gv->name_rect.y = item_ys[gv->item] + (item_hs[gv->item] - gv->name_rect.h) / 2;
        name_w = gv->name_rect.w;
    }
    int width = (int) ((float) (right - left) * GRAPH_SHARE);
    int room = right - left - name_w - px(GRAPH_GAP);          // on a narrow screen the graph gets smaller instead of running into the name
    if (width > room)
        width = room;
    if (width < 2)
        width = 2;
    int height = px(GRAPH_HEIGHT);
    gv->area = (SDL_Rect) { right - width, item_ys[gv->item] + (item_hs[gv->item] - height) / 2, width, height };
}

// Once a second: read the traffic counters and add a sample (bytes per second) to the history
static void update_graph(void)
{
    if (!graph.active)
        return;
    Uint32 now = SDL_GetTicks();
    if (graph.have_baseline && now - graph.last_ms < SAMPLE_MS)
        return;
    unsigned long long rx;
    unsigned long long tx;
    if (!net_counters(graph.device, &rx, &tx))
        return;

    if (graph.have_baseline) {
        double seconds = (double) (now - graph.last_ms) / 1000.0;
        // A counter that went down (the device was reset) counts as no traffic
        double down = rx >= graph.last_rx ? (double) (rx - graph.last_rx) / seconds : 0.0;
        double up = tx >= graph.last_tx ? (double) (tx - graph.last_tx) / seconds : 0.0;
        if (graph.count == GRAPH_SECONDS) {
            memmove(graph.rx, graph.rx + 1, (GRAPH_SECONDS - 1) * sizeof(double));
            memmove(graph.tx, graph.tx + 1, (GRAPH_SECONDS - 1) * sizeof(double));
            graph.count--;
        }
        graph.rx[graph.count] = down;
        graph.tx[graph.count] = up;
        graph.count++;
    }
    graph.have_baseline = true;
    graph.last_rx = rx;
    graph.last_tx = tx;
    graph.last_ms = now;
}

// y position of a speed inside a graph area
static int graph_y(const SDL_Rect *area, double value, double peak)
{
    int base = area->y + area->h - 1;
    int height = area->h - 3;
    int y = base - (int) (value / peak * (double) height);
    return y < area->y ? area->y : y > base ? base : y;
}

// One line of a graph: just the line, no background and no fill
static void draw_series(const SDL_Rect *area, const double *values, SDL_Color color, double peak)
{
    if (graph.count < 2)
        return;
    int base = area->y + area->h - 1;
    double step = (double) (area->w - 1) / (double) (GRAPH_SECONDS - 1);
    for (int k = 0; k + 1 < graph.count; k++) {
        int x0 = area->x + (int) ((double) (GRAPH_SECONDS - graph.count + k) * step + 0.5);
        int x1 = area->x + (int) ((double) (GRAPH_SECONDS - graph.count + k + 1) * step + 0.5);
        int y0 = graph_y(area, values[k], peak);
        int y1 = graph_y(area, values[k + 1], peak);

        SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, 0xFF);
        SDL_RenderDrawLine(renderer, x0, y0, x1, y1);
        SDL_RenderDrawLine(renderer, x0, y0 < base ? y0 + 1 : y0, x1, y1 < base ? y1 + 1 : y1);
    }
}

// A thin line across the panel, in the middle of the gap above or below an item
static void draw_divider(int y)
{
    Uint8 r, g, b, a;
    SDL_BlendMode old_mode;
    SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a);
    SDL_GetRenderDrawBlendMode(renderer, &old_mode);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 0xFF, 0xFF, 0xFF, 45);
    int thickness = px(DIVIDER_THICKNESS);
    if (thickness < 1)
        thickness = 1;
    SDL_Rect line = { item_rect.x + px(ITEM_ICON_INSET), y - thickness / 2, item_rect.w - 2 * px(ITEM_ICON_INSET), thickness };
    SDL_RenderFillRect(renderer, &line);
    SDL_SetRenderDrawBlendMode(renderer, old_mode);
    SDL_SetRenderDrawColor(renderer, r, g, b, a);
}

static void draw_graph(int v)
{
    GraphView *gv = &graph.views[v];
    SDL_Color color = v == 1 ? upload_color : download_color;
    const double *values = v == 1 ? graph.tx : graph.rx;
    Uint8 r, g, b, a;
    SDL_BlendMode old_mode;
    SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a);
    SDL_GetRenderDrawBlendMode(renderer, &old_mode);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    draw_series(&gv->area, values, color, graph_peak(values));
    SDL_SetRenderDrawBlendMode(renderer, old_mode);
    SDL_SetRenderDrawColor(renderer, r, g, b, a);

    if (gv->name_text != NULL) {
        SDL_SetTextureAlphaMod(gv->name_text, (Uint8) UNFOCUSED_ALPHA);     // dim, like the name of an information row
        SDL_RenderCopy(renderer, gv->name_text, NULL, &gv->name_rect);
    }
}

// ---- Bluetooth ----
// A command is running (a status check is not counted: it happens by itself)
static bool bt_working(void)
{
    const char *busy = bt_busy();
    return busy != NULL && strcmp(busy, "Checking") != 0;
}

// What the right side of a device row says
static const char *bt_device_value(const char *mac, SDL_Color *color)
{
    static char text[64];
    *color = (SDL_Color) { 0xFF, 0xFF, 0xFF, 0xFF };
    const char *busy = bt_busy();
    const char *busy_mac = bt_busy_mac();
    if (busy != NULL && busy_mac != NULL && !strcmp(busy_mac, mac)) {
        snprintf(text, sizeof(text), "%s...", tr(busy));
        return text;
    }
    for (int i = 0; i < bt_count(); i++) {
        const BtDevice *device = bt_device(i);
        if (device == NULL || strcmp(device->mac, mac) != 0)
            continue;
        if (device->connected) {
            *color = (SDL_Color) { 0x6B, 0xD6, 0x8A, 0xFF };
            return tr("Connected");
        }
        return device->paired ? tr("Paired") : tr("Not paired");
    }
    return "";
}

// (Re)build the icon, label and (for a slider) value text of item i
static void build_item(int i)
{
    const ItemDef *item = &current->items[i];
    int item_y = item_ys[i];
    int icon_size = px(ITEM_ICON);
    int line_h = (item->action == ACT_VOLUME) ? item_rect.h : item_hs[i];   // the height of the first line of text
    free_item(i);

    // The traffic graph: work out where the graph goes, then render its words
    if (is_graph(item)) {
        int v = item->action == ACT_GRAPH_UP ? 1 : 0;
        graph.views[v].item = i;
        build_graph_view(v);
        return;
    }

    // Information rows: no icon, the name on the left and the value on the right
    if (item->action == ACT_INFO || item->action == ACT_VPN_STATUS) {
        int left = item_rect.x + px(ITEM_ICON_INSET);
        int right = item_rect.x + item_rect.w - px(ITEM_ICON_INSET);
        views[i].label = render_text_texture(item_label(item), &item_info, &views[i].label_rect, NULL);
        if (views[i].label != NULL) {
            views[i].label_rect.x = left;
            views[i].label_rect.y = item_y + (item_hs[i] - views[i].label_rect.h) / 2;
        }
        int label_w = views[i].label != NULL ? views[i].label_rect.w : 0;
        TextInfo value_info = item_info;
        value_info.max_width = right - left - label_w - px(ITEM_TEXT_GAP);     // long names get shortened
        SDL_Color unused_color;
        const char *value = (item->action == ACT_VPN_STATUS) ? vpn_value_text(&unused_color) : item->value;
        if (value != NULL && value_info.max_width > px(ITEM_FONT)) {
            views[i].value = render_text_texture(value, &value_info, &views[i].value_rect, NULL);
            if (views[i].value != NULL) {
                views[i].value_rect.x = right - views[i].value_rect.w;
                views[i].value_rect.y = item_y + (item_hs[i] - views[i].value_rect.h) / 2;
            }
        }
        return;
    }

    // A Bluetooth device: its name on the left (no icon, so it starts at the edge, like the divider line), connected / paired on the right
    if (item->action == ACT_BT_DEVICE) {
        int left = item_rect.x + px(ITEM_ICON_INSET);
        int right = item_rect.x + item_rect.w - px(ITEM_ICON_INSET);
        SDL_Color unused_color;
        views[i].value = render_text_texture(bt_device_value(item->cmd, &unused_color), &item_info, &views[i].value_rect, NULL);
        int value_w = 0;
        if (views[i].value != NULL) {
            views[i].value_rect.x = right - views[i].value_rect.w;
            views[i].value_rect.y = item_y + (line_h - views[i].value_rect.h) / 2;
            value_w = views[i].value_rect.w;
        }
        TextInfo label_info = item_info;
        label_info.max_width = right - left - value_w - px(ITEM_TEXT_GAP);       // a long name is shortened
        if (label_info.max_width > px(ITEM_FONT))
            views[i].label = render_text_texture(item->label, &label_info, &views[i].label_rect, NULL);
        if (views[i].label != NULL) {
            views[i].label_rect.x = left;
            views[i].label_rect.y = item_y + (line_h - views[i].label_rect.h) / 2;
        }
        return;
    }

    const char *svg_text = item_svg(item);
    if (svg_text != NULL) {
        char *svg = strdup(svg_text);       // the SVG parser edits the text it is given
        if (svg != NULL) {
            SDL_Rect unused;
            views[i].icon = rasterize_svg(svg, icon_size, icon_size, &unused);
            free(svg);
        }
    }
    views[i].icon_rect = (SDL_Rect) {
        item_rect.x + px(ITEM_ICON_INSET), item_y + (line_h - icon_size) / 2, icon_size, icon_size
    };

    views[i].label = render_text_texture(item_label(item), &item_info, &views[i].label_rect, NULL);
    if (views[i].label != NULL) {
        views[i].label_rect.x = views[i].icon_rect.x + icon_size + px(ITEM_TEXT_GAP);
        views[i].label_rect.y = item_y + (line_h - views[i].label_rect.h) / 2;
    }

    if (item->action == ACT_VOLUME && have_audio) {
        char text[16];
        snprintf(text, sizeof(text), "%d%%", volume_percent);
        views[i].value = render_text_texture(text, &item_info, &views[i].value_rect, NULL);
        if (views[i].value != NULL) {
            views[i].value_rect.x = item_rect.x + item_rect.w - px(ITEM_ICON_INSET) - views[i].value_rect.w;
            views[i].value_rect.y = item_y + (line_h - views[i].value_rect.h) / 2;
        }
    }
}

// Rebuild everything that depends on the volume state
static void refresh_volume_items(void)
{
    build_bar();
    for (int i = 0; i < current->num_items; i++) {
        ItemAction action = current->items[i].action;
        if (action == ACT_VOLUME || action == ACT_MUTE)
            build_item(i);
    }
}

// Read the real volume again (after we changed it), so the panel shows what the system really has
static void reread_volume(void)
{
    int percent;
    bool is_muted;
    if (audio_get(&percent, &is_muted)) {
        volume_percent = percent;
        muted = is_muted;
    }
}

static void add_info(PanelDef *def, const char *label, const char *value)
{
    int n = def->num_items;
    if (n >= MAX_ITEMS - 6)         // leave room for the two graphs, the two NordVPN rows, Refresh and Close
        return;
    snprintf(network_values[n], sizeof(network_values[n]), "%s", value);
    network_items[n] = (ItemDef) { label, ACT_INFO, NULL, NULL, network_values[n] };
    def->num_items = n + 1;
}

// Read the network and fill in the rows of the network panel
static void load_network(PanelDef *def)
{
    NetInfo info;
    char text[100];
    def->num_items = 0;
    network_device[0] = '\0';
    nord_recheck();                         // a VPN may have been installed (or removed) since the last time

    if (!net_read(&info))
        add_info(def, "Network", tr("Can't read the network"));
    else if (!info.connected)
        add_info(def, "Network", tr("Not connected"));
    else {
        const char *label = info.wifi ? "Wi-Fi" : info.ethernet ? "Ethernet" : "Network";
        const char *name = info.name[0] != '\0' ? info.name : info.wifi ? tr("Connected") : info.device;
        add_info(def, label, name);
        if (info.wifi && info.signal >= 0) {
            snprintf(text, sizeof(text), "%d%%", info.signal);
            add_info(def, "Signal", text);
        }
        add_info(def, "IP address", info.ip[0] != '\0' ? info.ip : tr("Unknown"));
        if (info.gateway[0] != '\0')
            add_info(def, "Gateway", info.gateway);
        if (info.has_bytes) {
            snprintf(network_device, sizeof(network_device), "%s", info.device);
            network_items[def->num_items++] = (ItemDef) { "Download", ACT_GRAPH, NULL, NULL, NULL };
            network_items[def->num_items++] = (ItemDef) { "Upload", ACT_GRAPH_UP, NULL, NULL, NULL };
        }
    }
    if (nord_installed()) {                 // only people who have a VPN (and have not turned it off) see these rows
        network_items[def->num_items++] = (ItemDef) { "VPN status", ACT_VPN_STATUS, NULL, NULL, NULL };
        network_items[def->num_items++] = (ItemDef) { "VPN", ACT_VPN_TOGGLE, NULL, NULL, NULL };
    }
    network_items[def->num_items++] = (ItemDef) { "Refresh", ACT_REFRESH, NULL, SVG_RESTART, NULL };
    network_items[def->num_items++] = (ItemDef) { "Close", ACT_CLOSE, NULL, SVG_CANCEL, NULL };
}

static void bt_add_info(PanelDef *def, const char *label, const char *value)
{
    int n = def->num_items;
    snprintf(bt_labels[n], sizeof(bt_labels[n]), "%s", value);
    bt_items[n] = (ItemDef) { label, ACT_INFO, NULL, NULL, bt_labels[n] };
    def->num_items = n + 1;
}

// Fill in the rows of the Bluetooth panel from what bluetoothctl last said
static void load_bluetooth(PanelDef *def)
{
    def->num_items = 0;
    BtState state = bt_state();
    if (bt_error() != NULL)
        bt_add_info(def, "Error", bt_error());
    if (state == BT_UNKNOWN)
        bt_add_info(def, "Bluetooth", tr("Checking..."));
    else if (state == BT_NO_ADAPTER)
        bt_add_info(def, "Bluetooth", tr("No adapter found"));
    else {
        if (state == BT_ON) {
            int shown = 0;
            for (int i = 0; i < bt_count() && shown < BT_MAX_DEVICES; i++, shown++) {
                const BtDevice *device = bt_device(i);
                int n = def->num_items;
                snprintf(bt_labels[n], sizeof(bt_labels[n]), "%s", device->name);
                snprintf(bt_macs[n], sizeof(bt_macs[n]), "%s", device->mac);
                bt_items[n] = (ItemDef) { bt_labels[n], ACT_BT_DEVICE, bt_macs[n], NULL, NULL };
                def->num_items = n + 1;
            }
        }
        bt_items[def->num_items++] = (ItemDef) { "Bluetooth", ACT_BT_POWER, NULL, NULL, NULL };      // below the devices
        if (state == BT_ON)
            bt_items[def->num_items++] = (ItemDef) { "Scan for devices", ACT_BT_SCAN, NULL, NULL, NULL };
    }
    bt_items[def->num_items++] = (ItemDef) { "Close", ACT_CLOSE, NULL, SVG_CANCEL, NULL };
}

// Information and the graph are only shown, they can't be selected
static bool selectable(const ItemDef *item)
{
    return item->action != ACT_INFO && !is_graph(item) && item->action != ACT_VPN_STATUS;
}

// Extra space in front of item i: the NordVPN status row and the item after it stand a little apart from their neighbors
static int section_space(const PanelDef *def, int i)
{
    if (i > 0 && (def->items[i].action == ACT_VPN_STATUS || def->items[i - 1].action == ACT_VPN_STATUS))
        return px(SECTION_GAP);
    if (i > 0 && def->items[i - 1].action == ACT_BT_DEVICE && def->items[i].action != ACT_BT_DEVICE)
        return px(SECTION_GAP);         // the Bluetooth buttons stand apart from the list of devices
    return 0;
}

static int item_height(const PanelDef *def, const ItemDef *item)
{
    if (item->action == ACT_INFO || item->action == ACT_VPN_STATUS)
        return px(INFO_HEIGHT);
    if (is_graph(item))
        return px(INFO_HEIGHT);         // as slim as an information row
    if (item->action == ACT_VOLUME && have_audio)
        return px(ITEM_HEIGHT) + px(BAR_EXTRA);
    return def->compact ? px(COMPACT_HEIGHT) : px(ITEM_HEIGHT);
}

// The blue highlight for an item of height h. They are made when first needed and kept until the panel closes.
static SDL_Texture *get_highlight(int h)
{
    for (int i = 0; i < 4; i++) {
        if (highlights[i].texture != NULL && highlights[i].h == h)
            return highlights[i].texture;
    }
    for (int i = 0; i < 4; i++) {
        if (highlights[i].texture == NULL) {
            highlights[i].h = h;
            highlights[i].texture = rounded_rect(item_rect.w, h, px(ITEM_RADIUS), config.focus_color, 0);
            return highlights[i].texture;
        }
    }
    return NULL;
}

bool panel_active(void)
{
    return current != NULL;
}

bool panel_open(const char *name)
{
    PanelDef *def = NULL;
    for (size_t i = 0; i < NUM_PANELS; i++) {
        if (MATCH(panels[i].name, name))
            def = &panels[i];
    }
    if (def == NULL)
        return false;
    if (MATCH(def->name, "options")) {
        bool is_favorite = false, can_favorite = false, in_recent = false;
        if (!rows_options_target(options_title, sizeof(options_title), &is_favorite, &can_favorite, &in_recent))
            return false;
        int n = 0;
        if (can_favorite)
            options_items[n++] = is_favorite ? (ItemDef) { "Remove from Favorites", ACT_COMMAND, SCMD_FAVORITE " remove", SVG_STAR_OFF, NULL }
                                             : (ItemDef) { "Add to Favorites", ACT_COMMAND, SCMD_FAVORITE " add", SVG_STAR, NULL };
        if (in_recent)
            options_items[n++] = (ItemDef) { "Remove from Recent", ACT_COMMAND, SCMD_RECENT " remove", SVG_CLOCK_OFF, NULL };
        options_items[n++] = (ItemDef) { "Cancel", ACT_CLOSE, NULL, SVG_CANCEL, NULL };
        def->num_items = n;
    }
    if (current != NULL)
        panel_close();
    if (MATCH(def->name, "network"))
        load_network(def);
    if (MATCH(def->name, "bluetooth"))
        load_bluetooth(def);
    if (def->num_items > MAX_ITEMS)
        return false;

    // Does this panel need the volume?
    have_audio = false;
    volume_percent = 0;
    muted = false;
    for (int i = 0; i < def->num_items; i++) {
        if (def->items[i].action == ACT_VOLUME || def->items[i].action == ACT_MUTE) {
            int percent;
            bool is_muted;
            if (audio_available() && audio_get(&percent, &is_muted)) {
                have_audio = true;
                volume_percent = percent;
                muted = is_muted;
            }
            else
                log_error("Could not read the volume (is wpctl or pactl installed?)");
            break;
        }
    }

    // Sizes
    int pad = px(PANEL_PAD);
    int width = px(def->width);
    if (width > geo.screen_width * 9 / 10)
        width = geo.screen_width * 9 / 10;
    int inner_w = width - 2 * pad;
    int item_h = px(ITEM_HEIGHT);
    item_gap = px(ITEM_GAP);

    TextInfo title_info;
    init_text_info(&title_info, px(TITLE_FONT), inner_w);
    init_text_info(&item_info, px(ITEM_FONT), inner_w - px(ITEM_ICON_INSET) - px(ITEM_ICON) - px(ITEM_TEXT_GAP));

    title_texture = render_text_texture(tr(def->title), &title_info, &title_rect, NULL);
    int title_h = title_texture != NULL ? title_rect.h : 0;

    // The volume item has a second line for the bar, so it is taller than the others
    int items_h = 0;
    for (int i = 0; i < def->num_items; i++) {
        item_hs[i] = item_height(def, &def->items[i]);
        items_h += item_hs[i] + (i > 0 ? item_gap + section_space(def, i) : 0);
    }
    int height = pad + title_h + px(TITLE_GAP) + items_h + pad;
    box_rect = (SDL_Rect) { (geo.screen_width - width) / 2, (geo.screen_height - height) / 2, width, height };
    first_item_y = box_rect.y + pad + title_h + px(TITLE_GAP);
    item_rect = (SDL_Rect) { box_rect.x + pad, 0, inner_w, item_h };
    for (int i = 0, y = first_item_y; i < def->num_items; i++) {
        y += section_space(def, i);
        item_ys[i] = y;
        y += item_hs[i] + item_gap;
    }
    title_rect.x = box_rect.x + pad;
    title_rect.y = box_rect.y + pad;

    // The box and the highlight behind the selected item
    box_texture = rounded_rect(box_rect.w, box_rect.h, px(PANEL_RADIUS), config.tile_color, 0);
    if (box_texture != NULL)
        SDL_SetTextureAlphaMod(box_texture, (Uint8) (config.submenu_opacity_pct * 255 / 100));

    // The volume bar (only used by a volume slider)
    int bar_h = px(BAR_HEIGHT);
    if (bar_h < 4)
        bar_h = 4;
    track_rect = (SDL_Rect) {       // as wide as the item's contents, below the first line
        item_rect.x + px(ITEM_ICON_INSET), 0,
        item_rect.w - 2 * px(ITEM_ICON_INSET), bar_h
    };
    SDL_Color white = { 0xFF, 0xFF, 0xFF, 0xFF };
    track_texture = rounded_rect(track_rect.w, track_rect.h, bar_h / 2, white, 0);
    if (track_texture != NULL)
        SDL_SetTextureAlphaMod(track_texture, (Uint8) TRACK_ALPHA);

    // The traffic graph keeps its history while refreshing, otherwise it starts empty
    graph.active = false;
    reset_graph_views();
    for (int i = 0; i < def->num_items; i++) {
        if (def->items[i].action == ACT_GRAPH)
            graph.active = true;
    }
    if (graph.active && !(keep_graph && !strcmp(graph.device, network_device))) {
        graph.count = 0;
        graph.have_baseline = false;
    }
    if (graph.active)
        snprintf(graph.device, sizeof(graph.device), "%s", network_device);

    current = def;
    if (!silent_reload) {
        pop_reset(&open_pop);
        glide_reset(&highlight_y);
        glide_reset(&highlight_h);
        selected = 0;
        while (selected < def->num_items - 1 && !selectable(&def->items[selected]))
            selected++;                 // start on the first item that can be selected
    }
    for (int i = 0; i < def->num_items; i++)
        build_item(i);
    build_bar();
    update_graph();                     // takes the first reading, so the speeds can be worked out a second later
    vpn_active = false;
    for (int i = 0; i < def->num_items; i++) {
        if (def->items[i].action == ACT_VPN_STATUS)
            vpn_active = true;
    }
    if (vpn_active) {
        nord_refresh();                 // the answer arrives a moment later and the rows update by themselves
        vpn_last_refresh = SDL_GetTicks();
    }
    bt_active = MATCH(def->name, "bluetooth");
    if (bt_active) {
        if (!silent_reload)
            bt_refresh();               // the answer arrives a moment later and the rows update by themselves
        bt_last_refresh = SDL_GetTicks();
    }
    log_debug("Panel '%s' opened", def->name);
    return true;
}

void panel_close(void)
{
    if (current == NULL)
        return;
    log_debug("Panel '%s' closed", current->name);
    if (!silent_reload && config.submenu_open_ms > 0 && pop_begin(&open_pop)) {          // one last picture of it, to fade out
        panel_draw_content();
        pop_close_start(&open_pop, box_rect.x + box_rect.w / 2, box_rect.y + box_rect.h / 2, 0.94F, 0);
    }
    free_textures();
    graph.active = false;
    vpn_active = false;
    bt_active = false;
    current = NULL;
}

void panel_move(int dy)
{
    if (current == NULL)
        return;
    for (int target = selected + dy; target >= 0 && target < current->num_items; target += dy) {
        if (selectable(&current->items[target])) {
            selected = target;
            sound_navigate();
            return;
        }
    }
}

// Left/Right: change the volume while the slider is selected
void panel_adjust(int dx)
{
    if (current == NULL || current->items[selected].action != ACT_VOLUME || !have_audio)
        return;
    int target = volume_percent + dx * VOLUME_STEP;
    if (target < 0)
        target = 0;
    if (target > 100)
        target = 100;
    if (target == volume_percent)
        return;
    if (audio_set_volume(target)) {
        volume_percent = target;
        reread_volume();
    }
    refresh_volume_items();
}

// Enter: returns the command to run, or NULL. Panels that should disappear are closed here.
const char *panel_activate(void)
{
    if (current == NULL)
        return NULL;
    const ItemDef *item = &current->items[selected];
    switch (item->action) {
        case ACT_COMMAND: {
            const char *cmd = item->cmd;    // points into a constant table, still valid after closing
            panel_close();
            return cmd;
        }
        case ACT_CLOSE:
            panel_close();
            return NULL;
        case ACT_MUTE:
            if (have_audio && audio_toggle_mute()) {
                muted = !muted;
                reread_volume();
                refresh_volume_items();
            }
            return NULL;
        case ACT_REFRESH: {
            char name[32];
            snprintf(name, sizeof(name), "%s", current->name);
            panel_close();
            keep_graph = true;
            bool reopened = panel_open(name);
            keep_graph = false;
            if (reopened) {                 // reading everything again may change the number of rows
                for (int i = 0; i < current->num_items; i++) {
                    if (current->items[i].action == ACT_REFRESH)
                        selected = i;
                }
            }
            return NULL;
        }
        case ACT_VPN_TOGGLE:
            if (vpn_busy_action() != NULL)
                return NULL;                // already connecting or disconnecting
            if (nord_state() == NORD_CONNECTED || nord_state() == NORD_CONNECTING)
                nord_disconnect();
            else if (nord_state() != NORD_LOGGED_OUT)
                nord_connect();
            return NULL;
        case ACT_BT_POWER:
            if (!bt_working())
                bt_power(bt_state() != BT_ON);
            return NULL;
        case ACT_BT_SCAN:
            if (!bt_working())
                bt_scan();
            return NULL;
        case ACT_BT_DEVICE:
            if (!bt_working()) {
                for (int i = 0; i < bt_count(); i++) {
                    const BtDevice *device = bt_device(i);
                    if (device != NULL && !strcmp(device->mac, item->cmd)) {
                        if (device->connected)
                            bt_disconnect(device->mac);
                        else
                            bt_connect(device->mac, device->paired);
                        break;
                    }
                }
            }
            return NULL;
        case ACT_INFO:
        case ACT_VPN_STATUS:
        case ACT_GRAPH:
        case ACT_GRAPH_UP:
        case ACT_VOLUME:
        default:
            return NULL;
    }
}

// NordVPN: when its answer changes, rewrite the two rows. Every few seconds ask again.
static void update_vpn(bool changed)
{
    if (!vpn_active)
        return;
    if (changed) {
        for (int i = 0; i < current->num_items; i++) {
            if (current->items[i].action == ACT_VPN_STATUS || current->items[i].action == ACT_VPN_TOGGLE)
                build_item(i);
        }
    }
    Uint32 now = SDL_GetTicks();
    if (nord_busy() == NULL && now - vpn_last_refresh > VPN_REFRESH_MS) {
        nord_refresh();
        vpn_last_refresh = now;
    }
}

// Bluetooth: when its answer changes, rebuild the rows in place (keeping the selection). Every few seconds ask again.
static void bt_reload(void)
{
    char key_mac[18] = "";
    ItemAction key_action = ACT_INFO;
    int old_selected = selected;
    int choices = 0;
    for (int i = 0; i < current->num_items; i++) {
        if (selectable(&current->items[i]))
            choices++;
    }
    if (selected >= 0 && selected < current->num_items) {
        key_action = current->items[selected].action;
        if (key_action == ACT_BT_DEVICE)
            snprintf(key_mac, sizeof(key_mac), "%s", current->items[selected].cmd);
    }
    if (choices <= 1)
        key_action = ACT_INFO;          // there was only "Close" (still checking): start on the first real item now
    silent_reload = true;
    panel_close();
    bool opened = panel_open("bluetooth");
    silent_reload = false;
    if (!opened)
        return;
    int found = -1;
    for (int i = 0; i < current->num_items; i++) {
        if (current->items[i].action == key_action && (key_action != ACT_BT_DEVICE || !strcmp(current->items[i].cmd, key_mac))) {
            found = i;
            break;
        }
    }
    if (found < 0 && key_action == ACT_INFO) {
        found = 0;
        while (found < current->num_items - 1 && !selectable(&current->items[found]))
            found++;
    }
    else if (found < 0) {
        found = old_selected < current->num_items ? old_selected : current->num_items - 1;
        while (found > 0 && !selectable(&current->items[found]))
            found--;
        while (found < current->num_items - 1 && !selectable(&current->items[found]))
            found++;
    }
    selected = found;
}

static void update_bt(bool changed)
{
    if (!bt_active)
        return;
    if (changed) {
        bt_reload();
        if (!bt_active)
            return;
    }
    Uint32 now = SDL_GetTicks();
    if (bt_busy() == NULL && now - bt_last_refresh > BT_REFRESH_MS) {
        bt_refresh();
        bt_last_refresh = now;
    }
}

void panel_draw(void)
{
    bool bt_changed = bt_poll();        // also keeps a command moving when the panel has been closed
    bool vpn_changed = nord_poll();     // also keeps a connect or disconnect moving when the panel has been closed
    if (current == NULL) {
        float c = pop_closing(&open_pop, config.submenu_open_ms);       // fading out after it was closed
        if (c < 1.0F) {
            Uint8 r, g, b, a;
            SDL_BlendMode old_mode;
            SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a);
            SDL_GetRenderDrawBlendMode(renderer, &old_mode);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, (Uint8) ((float) DIM_ALPHA * (1.0F - c)));
            SDL_RenderFillRect(renderer, NULL);
            SDL_SetRenderDrawBlendMode(renderer, old_mode);
            SDL_SetRenderDrawColor(renderer, r, g, b, a);
            pop_draw_closing(&open_pop, c);
        }
        return;
    }
    update_graph();
    update_vpn(vpn_changed);
    update_bt(bt_changed);
    if (current == NULL)
        return;

    // Dim everything behind the panel. The draw color and blend mode are put back afterwards.
    Uint8 r, g, b, a;
    SDL_BlendMode old_mode;
    SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a);
    SDL_GetRenderDrawBlendMode(renderer, &old_mode);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    float open_t = pop_progress(&open_pop, config.submenu_open_ms);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, (Uint8) ((float) DIM_ALPHA * open_t));      // the dimming fades in too
    SDL_RenderFillRect(renderer, NULL);
    SDL_SetRenderDrawBlendMode(renderer, old_mode);
    SDL_SetRenderDrawColor(renderer, r, g, b, a);

    // The panel itself fades in and grows a little
    bool off = open_t < 1.0F && pop_begin(&open_pop);
    panel_draw_content();
    if (off)
        pop_end(&open_pop, open_t, box_rect.x + box_rect.w / 2, box_rect.y + box_rect.h / 2, 0.94F, 0);
}

static void panel_draw_content(void)
{
    if (box_texture != NULL)
        SDL_RenderCopy(renderer, box_texture, NULL, &box_rect);
    if (title_texture != NULL)
        SDL_RenderCopy(renderer, title_texture, NULL, &title_rect);

    // The highlight is drawn first (below the texts), and glides to the selected item
    if (selected >= 0 && selected < current->num_items) {
        SDL_Texture *highlight_texture = get_highlight(item_hs[selected]);
        if (highlight_texture != NULL) {
            SDL_Rect highlight = { item_rect.x, glide_to(&highlight_y, item_ys[selected], config.submenu_focus_anim_ms), item_rect.w,
                                   glide_to(&highlight_h, item_hs[selected], config.submenu_focus_anim_ms) };
            SDL_RenderCopy(renderer, highlight_texture, NULL, &highlight);
        }
    }
    for (int i = 0; i < current->num_items; i++) {
        bool focused = (i == selected);
        int item_y = item_ys[i];
        if (is_graph(&current->items[i])) {
            draw_graph(current->items[i].action == ACT_GRAPH_UP ? 1 : 0);
            continue;
        }
        if (i > 0 && current->items[i - 1].action == ACT_BT_DEVICE && current->items[i].action != ACT_BT_DEVICE)
            draw_divider(item_ys[i] - (item_gap + section_space(current, i)) / 2);     // a line between the devices and the buttons
        if (current->items[i].action == ACT_VPN_STATUS) {       // a line above and below, to set the NordVPN rows apart
            draw_divider(item_ys[i] - item_gap / 2);
            draw_divider(item_ys[i] + item_hs[i] + item_gap / 2);
        }
        bool info = (current->items[i].action == ACT_INFO || current->items[i].action == ACT_VPN_STATUS);
        Uint8 alpha = (focused || info) ? 0xFF : (Uint8) UNFOCUSED_ALPHA;
        if (info)
            alpha = (Uint8) UNFOCUSED_ALPHA;                // the name of an information row is a little dimmer than its value
        if ((current->items[i].action == ACT_BT_POWER || current->items[i].action == ACT_BT_SCAN) && bt_working())
            alpha = 120;                                    // a button that can't be used right now
        if (views[i].icon != NULL) {
            SDL_SetTextureAlphaMod(views[i].icon, alpha);
            SDL_RenderCopy(renderer, views[i].icon, NULL, &views[i].icon_rect);
        }
        if (views[i].label != NULL) {
            SDL_SetTextureAlphaMod(views[i].label, alpha);
            SDL_RenderCopy(renderer, views[i].label, NULL, &views[i].label_rect);
        }
        if (current->items[i].action == ACT_VOLUME && have_audio) {
            // On the blue highlight the bar is drawn white, otherwise blue
            int bar_y = item_y + item_rect.h + px(BAR_OFFSET) - track_rect.h / 2;
            if (track_texture != NULL) {
                SDL_Rect track = track_rect;
                track.y = bar_y;
                SDL_RenderCopy(renderer, track_texture, NULL, &track);
            }
            if (fill_texture != NULL) {
                SDL_Rect fill = fill_rect;
                fill.y = bar_y;
                SDL_SetTextureColorMod(fill_texture, focused ? 0xFF : config.focus_color.r, focused ? 0xFF : config.focus_color.g, focused ? 0xFF : config.focus_color.b);
                SDL_SetTextureAlphaMod(fill_texture, muted ? (Uint8) MUTED_BAR_ALPHA : 0xFF);
                SDL_RenderCopy(renderer, fill_texture, NULL, &fill);
            }
        }
        if (current->items[i].action == ACT_VPN_TOGGLE && vpn_busy_action() != NULL)
            alpha = 120;                    // a button that can't be used right now

        if (views[i].icon != NULL && current->items[i].action == ACT_VPN_TOGGLE)
            SDL_SetTextureAlphaMod(views[i].icon, alpha);
        if (views[i].label != NULL && current->items[i].action == ACT_VPN_TOGGLE)
            SDL_SetTextureAlphaMod(views[i].label, alpha);
        if (views[i].value != NULL) {
            if (current->items[i].action == ACT_VPN_STATUS) {
                SDL_Color value_color;
                vpn_value_text(&value_color);
                SDL_SetTextureColorMod(views[i].value, value_color.r, value_color.g, value_color.b);
            }
            if (current->items[i].action == ACT_BT_DEVICE) {
                SDL_Color value_color;
                bt_device_value(current->items[i].cmd, &value_color);
                SDL_SetTextureColorMod(views[i].value, value_color.r, value_color.g, value_color.b);
            }
            SDL_SetTextureAlphaMod(views[i].value, info ? 0xFF : alpha);
            SDL_RenderCopy(renderer, views[i].value, NULL, &views[i].value_rect);
        }
    }
}
