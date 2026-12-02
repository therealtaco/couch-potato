// Color masking bit logic
#if SDL_BYTEORDER == SDL_BIG_ENDIAN
#define RMASK 0xff000000
#define GMASK 0x00ff0000
#define BMASK 0x0000ff00
#define AMASK 0x000000ff
#else
#define RMASK 0x000000ff
#define GMASK 0x0000ff00
#define BMASK 0x00ff0000
#define AMASK 0xff000000
#endif
#define COLOR_MASKS RMASK, GMASK, BMASK, AMASK

// Launcher parameters
#define MIN_FPS_LIMIT 10
#define MIN_ICON_SIZE 32
#define MAX_ICON_SIZE 1024
#define MIN_RX_SIZE 0
#define MAX_RX_SIZE 100
#define PERCENT_MAX_CHARS 10
#define GAMEPAD_DEADZONE 10000
#define GAMEPAD_REPEAT_DELAY 500
#define GAMEPAD_REPEAT_INTERVAL 25
#define CLOCK_UPDATE_PERIOD 1000
#define SCROLL_INDICATOR_HEIGHT 0.11F
#define MAX_SCROLL_INDICATOR_OUTLINE 0.01F
#define SCREEN_MARGIN 0.05F
#define MAX_CLOCK_MARGIN 0.1F
#define MIN_VCENTER 0.25F
#define MAX_VCENTER 0.75F
#define MIN_SLIDESHOW_IMAGE_DURATION 5000
#define MAX_SLIDESHOW_IMAGE_DURATION 3600000
#define MAX_SLIDESHOW_TRANSITION_TIME 3000
#define MIN_SCREENSAVER_IDLE_TIME 3
#define MAX_SCREENSAVER_IDLE_TIME 900
#define SCREENSAVER_TRANSITION_TIME 1500
#define APPLICATION_WAIT_PERIOD 100
#define MIN_APPLICATION_TIMEOUT 3
#define MAX_APPLICATION_TIMEOUT 30
#define MAX_WALLPAPER_BLUR 5

// Special commands
// When the on-screen keyboard appears (the OnScreenKeyboard setting)
#define OSK_AUTO   0      // only when the last input was a game controller
#define OSK_ALWAYS 1      // whenever you type, even if the input is a keyboard (a remote that acts like one)
#define OSK_NEVER  2      // never

#define SCMD_SELECT ":select"
#define SCMD_SUBMENU ":submenu"
#define SCMD_FORK ":fork"
#define SCMD_EXIT ":exit"
#define SCMD_LEFT ":left"
#define SCMD_RIGHT ":right"
#define SCMD_UP ":up"
#define SCMD_DOWN ":down"
#define SCMD_PANEL ":panel"
#define SCMD_EDIT ":edit"
#define SCMD_APPS ":apps"
#define SCMD_SETTINGS ":settings"
#define SCMD_SEARCH ":search"
#define SCMD_OPTIONS ":options"
#define SCMD_FAVORITE ":favorite"
#define SCMD_RECENT ":recent"
#define SCMD_HOME ":home"
#define SCMD_BACK ":back"
#define SCMD_QUIT ":quit"
#define SCMD_SHUTDOWN ":shutdown"
#define SCMD_RESTART ":restart"
#define SCMD_SLEEP ":sleep"

typedef enum {
    MODE_SETTING_BACKGROUND,
    MODE_SETTING_ON_LAUNCH,
    MODE_SETTING_OVERSIZE,
    MODE_SETTING_ALIGNMENT,
    MODE_SETTING_TIME_FORMAT,
    MODE_SETTING_DATE_FORMAT
} ModeSettingType;

typedef enum {
    BACKGROUND_COLOR,
    BACKGROUND_IMAGE,
    BACKGROUND_SLIDESHOW,
    BACKGROUND_TRANSPARENT
} ModeBackground;

// One kind of drop shadow (the [Shadows] section): each thing on the screen has its own
typedef struct {
    bool enabled;
    int opacity;                       // 0 to 100
    int blur;                          // how far the soft edge spreads (pixels on a 1080-high screen)
    int x;                             // how far the shadow is moved to the right (pixels on a 1080-high screen)
    int y;                             // ... and down
} ShadowStyle;

// What is behind everything (the [Wallpaper] Type setting)
typedef enum {
    WALLPAPER_PICTURE,
    WALLPAPER_COLOR,
    WALLPAPER_GRADIENT,
    WALLPAPER_SLIDESHOW,
    WALLPAPER_VIDEO
} WallpaperType;

// What the screensaver does (the [Screensaver] Type setting)
typedef enum {
    SAVER_DIM,
    SAVER_CLOCK,
    SAVER_BLANK
} ScreensaverType;

typedef enum {
    ON_LAUNCH_BLANK,
    ON_LAUNCH_NONE,
    ON_LAUNCH_QUIT
} ModeOnLaunch;

typedef enum {
    OVERSIZE_TRUNCATE,
    OVERSIZE_SHRINK,
    OVERSIZE_NONE
} ModeOversize;

typedef enum {
    ALIGNMENT_LEFT,
    ALIGNMENT_RIGHT,
} Alignment;

typedef enum {
    TEXT_ALIGN_LEFT,
    TEXT_ALIGN_CENTER,
    TEXT_ALIGN_RIGHT
} TextAlign;

typedef enum {
    FORMAT_TIME_24HR,
    FORMAT_TIME_12HR,
    FORMAT_TIME_AUTO
} TimeFormat;

typedef enum {
    FORMAT_DATE_BIG,        // November 12, 2026
    FORMAT_DATE_LITTLE,     // 12 November 2026
    FORMAT_DATE_AUTO,
    FORMAT_DATE_MDY,        // 11/12/2026
    FORMAT_DATE_DMY,        // 12/11/2026
    FORMAT_DATE_YMD         // 2026-11-12
} DateFormat;

typedef enum {
    TYPE_BUTTON,
    TYPE_AXIS_POS,
    TYPE_AXIS_NEG,
} ControlType;

typedef enum {
    DIRECTION_LEFT,
    DIRECTION_RIGHT,
} Direction;

typedef enum {
    HEADER_SPLIT,           // clock on one side, buttons on the other
    HEADER_STACKED_TOP,     // buttons above the clock
    HEADER_STACKED_BOTTOM   // buttons below the clock
} HeaderLayout;

// Program states
typedef struct {
    bool application_launching;
    bool application_running;
    bool has_focus;
    bool slideshow_transition;
    bool slideshow_background_rendering;
    bool slideshow_background_ready;
    bool slideshow_paused;
    bool screensaver_active;
    bool screensaver_transition;
    bool clock_rendering;
    bool clock_ready;
} State;

// Timing information
typedef struct {
    Uint32 main;
    Uint32 program_start;
    Uint32 application_launched;
    Uint32 slideshow_load;
    Uint32 last_input;
    Uint32 clock_update;
    Uint32 application_exited;
} Ticks;

// Linked list for menu entries
// What a tile's background is made of
enum {
    TILE_BG_INHERIT = 0,               // (an app only) the same as the [Tiles] setting
    TILE_BG_COLOR,
    TILE_BG_GRADIENT,
    TILE_BG_IMAGE
};

typedef struct entry {
    char           *title;
    char           *icon_path;
    char           *icon_selected_path;
    char           *cmd;
    SDL_Texture    *icon;
    SDL_Texture    *icon_selected;
    SDL_Rect       icon_rect;
    SDL_Texture    *title_texture;
    SDL_Rect       text_rect;
    int            title_offset;
    char           *subtitle;          // optional second line of text under the name
    int            icon_size_pct;      // this app's icon size (percent of the tile), 0 = the [Tiles] IconSize
    bool           has_color;          // true if the config gave this tile a color
    SDL_Color      color;
    int            bg_type;            // this tile's own background: 0 = follow [Tiles], else TILE_BG_COLOR / _GRADIENT / _IMAGE
    bool           has_grad1;          // true if this tile has its own first / second gradient color
    bool           has_grad2;
    SDL_Color      grad1;
    SDL_Color      grad2;
    int            grad_dir;           // 0 = follow [Tiles], 1 = vertical, 2 = horizontal
    bool           has_grad_center;
    int            grad_center;        // where the middle of this tile's gradient is, 0 to 100
    char           *bg_image;          // this tile's own background picture (NULL = follow [Tiles])
    SDL_Texture    *tile_bg;           // rounded rectangle behind the icon
    SDL_Texture    *tile_bg_focus;     // the same, a little bigger, for when the tile is selected (made when first needed)
    int             tile_bg_focus_pad; // how much bigger (in pixels) tile_bg_focus was made: the highlight grows and shrinks in steps
    SDL_Texture    *icon_shadow;       // the blurred shadow of the icon (NULL: no shadow)
    int            shadow_icon_w;      // the width the icon had when the shadow was made
    int            shadow_margin;      // how much bigger the shadow picture is than the icon, on every side
    SDL_Texture    *name_texture;
    SDL_Rect       name_rect;
    SDL_Texture    *subtitle_texture;
    SDL_Rect       subtitle_rect;
    float          focus_t;            // 0 to 1: how far the highlight has grown onto this tile (it eases in and out)
    float          slide;              // edit mode: how far (in tiles) the tile is still sliding towards its place
    struct entry   *next;
    struct entry   *previous;
} Entry;

// Linked list for menus
typedef struct menu {
    char         *name;
    char         *display_title;       // optional Title= shown for the row, defaults to name
    unsigned int num_entries;
    bool         rendered;
    unsigned int page;
    unsigned int highlight_position;
    Entry        *first_entry;
    Entry        *root_entry;
    Entry        *last_selected_entry;
    struct menu  *next;
    struct menu  *back;
} Menu;

typedef struct gamepad {
    SDL_GameController *controller;
    int device_index;
    int id;
    struct gamepad *previous;
    struct gamepad *next;
} Gamepad;

// Linked list of gamepad controls
typedef struct gamepad_control {
    ControlType            type;
    int                    index;
    Uint32                 repeat;
    const char             *label;
    char                   *cmd;
    struct gamepad_control *next;
} GamepadControl;

// Linked list of hotkeys
typedef struct hotkey {
    SDL_Keycode   keycode;
    char          *cmd;
    struct hotkey *next;
} Hotkey;

// Struct for the geometry parameters of the onscreen buttons
typedef struct {
    int screen_width;
    int screen_height;
    int screen_margin;
    int font_height;
    int x_margin; // Distance between left edge of screen and x coordinate of root_entry icon
    int y_margin; // Distance between top edge of screen and y coordinate of all entry icons
    int x_advance; // Distance between icon x coordinate of adjacent entries
    int num_buttons; // Number of buttons shown on the screen
} Geometry;

// Struct for highlight 
typedef struct {
    SDL_Texture *texture;
    SDL_Rect rect;
} Highlight;

//Struct for scroll indicators
typedef struct {
    SDL_Texture *texture;
    SDL_Rect rect_right;
    SDL_Rect rect_left;
} Scroll;

// Slideshow
typedef struct {
    char **images;
    int *order;
    int i;
    int num_images;
    float transition_alpha;
    float transition_change_rate;
    SDL_Surface *transition_surface;
    SDL_Texture *transition_texture;
} Slideshow;

// Screensaver
typedef struct {
    float alpha;
    float alpha_end_value;
    float transition_change_rate;
    SDL_Texture *texture;
} Screensaver;

// Configuration settings
typedef struct {
    char *default_menu;
    unsigned int max_buttons;
    bool vsync;
    int fps_limit;
    Uint32 application_timeout;
    ModeBackground background_mode; // Defines image or color background mode
    SDL_Color background_color; // Background color
    SDL_Color chroma_key_color;
    char *background_image; // Path to background image
    char *slideshow_directory;
    bool background_overlay;
    SDL_Color background_overlay_color;
    char background_overlay_opacity[PERCENT_MAX_CHARS];
    Uint16 icon_size;
    int icon_spacing;
    char icon_spacing_str[PERCENT_MAX_CHARS];
    bool titles_enabled;
    char *title_font_path; // Path to title TTF font file
    unsigned int title_font_size;
    SDL_Color title_font_color; // Color struct for title text
    bool title_shadows;
    SDL_Color title_shadow_color;
    char title_opacity[PERCENT_MAX_CHARS];
    ModeOversize title_oversize_mode; 
    int title_padding;
    bool highlight;
    SDL_Color highlight_fill_color;
    SDL_Color highlight_outline_color;
    int highlight_outline_size;
    char highlight_fill_opacity[PERCENT_MAX_CHARS];
    char highlight_outline_opacity[PERCENT_MAX_CHARS];
    unsigned int highlight_rx;
    int highlight_vpadding;
    int highlight_hpadding;
    char vcenter[PERCENT_MAX_CHARS];
    bool scroll_indicators;
    SDL_Color scroll_indicator_fill_color;
    int scroll_indicator_outline_size;
    SDL_Color scroll_indicator_outline_color;
    char scroll_indicator_opacity[PERCENT_MAX_CHARS];
    bool wrap_entries;
    bool reset_on_back;
    bool mouse_select;
    bool inhibit_os_screensaver;
    char *startup_cmd;
    char *side_menu_cmd[3];           // the scripts behind the optional buttons of the left menu: Backup Docker, Backup System, Update System (NULL: no button)
    char *quit_cmd;
    ModeOnLaunch on_launch;
    bool screensaver_enabled;
    Uint32 screensaver_idle_time;
    char screensaver_intensity_str[PERCENT_MAX_CHARS];
    bool screensaver_pause_slideshow;
    ScreensaverType screensaver_type;  // Dim, Clock or Blank
    bool weather_enabled;              // the weather widget under the header icons
    char *weather_location;            // "Cedar Rapids, Iowa" or "41.97,-91.67"; NULL if not set
    Alignment weather_side;            // which edge the widget sits on
    bool weather_fahrenheit;           // true: F, false: C
    int weather_refresh_minutes;       // how often the weather is looked up again
    int weather_size_pct;              // size of the widget, percent of standard
    int weather_spacing;               // gap between the widget and what is above it, in pixels on a 1080-high screen
    bool gamepad_enabled;
    int gamepad_device;
    char *gamepad_mappings_file;
    int osk_mode;                      // when the on-screen keyboard shows: OSK_AUTO, OSK_ALWAYS or OSK_NEVER
    bool debug;
    bool windowed;
    int window_width;
    int window_height;
    char **row_names;                  // menu names listed in the [Rows] section, in order
    size_t num_row_names;
    int recent_count;                  // how many tiles the Recent row shows (0 = no Recent row)
    char *favorites_title;             // the name shown above the Favorites row, NULL means "Favorites"
    char *recent_title;                // the name shown above the Recent row, NULL means "Recent"
    int picks_tile_width_pct;          // [TopPicks] TileWidthPercent: the width of its tiles as a percent of the standard width
    int picks_tile_height_pct;         // [TopPicks] TileHeightPercent: the height as a percent, 0 means 16:9 from the width
    int picks_tile_radius_pct;         // [TopPicks] TileCornerRadius: the corner radius, -1 means the same as [Tiles]
    int picks_logo_size_pct;           // [TopPicks] LogoSize: how big the logo above the Jellyfin artwork is, in percent of the standard size
    int picks_name_size_pct;           // [TopPicks] TileNameSize: size of the names under the tiles, -1 means the same as [Tiles]
    int picks_subtitle_size_pct;       // [TopPicks] TileSubtitleSize: the same for the small text under the names
    int picks_hero_height_pct;         // [TopPicks] HeroHeight: how far down the screen the artwork reaches before it has faded away, in percent
    int picks_hero_opacity;            // [TopPicks] HeroOpacity: how solid the big artwork is, 0 to 100
    int picks_hero_fade;               // [TopPicks] HeroFade: how much of the artwork fades into the wallpaper, 0 to 100
    bool picks_hero;                   // [TopPicks] Hero: big artwork above the row for the highlighted pick
    bool picks_enabled;                // [TopPicks] Enabled: show the Top Picks row (YouTube and Jellyfin suggestions)
    int picks_refresh_minutes;         // how often the helper looks for new picks
    char *picks_title;                 // the name shown above the Top Picks row, NULL means "Top Picks for You"
    char *picks_helper;                // the command that fetches the picks, NULL means couch-potato-picks
    SDL_Color tile_color;              // default tile color
    int tile_bg_type;                  // what the tile backgrounds are made of: TILE_BG_COLOR, TILE_BG_GRADIENT or TILE_BG_IMAGE
    SDL_Color tile_grad1;              // the gradient's first and second color
    SDL_Color tile_grad2;
    bool tile_grad_horizontal;         // true: the gradient runs from left to right, false: from top to bottom
    int tile_grad_center;              // where the middle of the gradient is, 0 to 100 (percent)
    char *tile_bg_image;               // the picture used when the tile background is an image
    bool tile_circle;                  // true: the tile backgrounds are circles (or pills, if the tiles are not square), false: rounded squares
    bool tile_background;              // false: the tiles have no background, only the icon
    int tile_width_pct;                // the tile's width as a percent of the standard width
    int tile_height_pct;               // the same for the height
    int tile_icon_pct;                 // the icon's size as a percent of the tile's height
    ShadowStyle shadow_icons;          // the shadows ([Shadows]): app icons,
    ShadowStyle shadow_clock;          // the clock and date,
    ShadowStyle shadow_header_icons;   // the icons at the top,
    ShadowStyle shadow_weather;        // the weather,
    ShadowStyle shadow_row_titles;     // the row titles,
    ShadowStyle shadow_app_titles;     // the app names
    ShadowStyle shadow_subtitles;      // and the small text under them
    ShadowStyle shadow_setting_rows;   // the settings on the right of the settings page,
    ShadowStyle shadow_menu_buttons;   // the buttons of the menu on the left
    ShadowStyle shadow_confirm_buttons;   // and the Yes / No buttons of "Are you sure?"
    TextAlign tile_title_align;        // where an app's name sits under its tile
    TextAlign tile_subtitle_align;     // the same for the small text under the name
    int tile_radius_pct;               // how round the tile's corners are, as a percent of the tile's height
    int tile_name_size_pct;            // [Tiles] NameSize: size of the names under the tiles, in percent of the standard size
    int tile_subtitle_size_pct;        // [Tiles] SubtitleSize: the same for the small text under the names
    int row_title_size_pct;            // [Rows] RowTitleSize: size of the row names, in percent of the standard size
    char *vpn_mode;                   // [Network] Vpn: NULL or Auto (look for one), Off, or the name of one
    char *vpn_name;                   // what to call the VPN on screen (NULL: the name of the program)
    char *vpn_connection;             // the NetworkManager connection to use (NULL: the first VPN there)
    bool sound_enabled;               // play sounds (the click while moving around the menus)
    int sound_volume_pct;             // how loud, 0 to 100
    char *navigate_sound;             // moving around: NULL = no sound, "default" = the standard one, otherwise your own file
    char *select_sound;               // ... Enter
    char *back_sound;                 // ... going back
    char *error_sound;                // ... errors
    char *menu_open_sound;            // ... the menu on the left sliding in
    char *menu_close_sound;           // ... and out again
    char *launch_sound;               // ... an app being started (no standard file: only your own)
    char *music_file;                 // background music (NULL: none)
    int music_volume_pct;             // its volume, 0 to 100
    int submenu_open_ms;              // how long a submenu takes to fade and grow in when it opens (0: it just appears)
    int header_focus_anim_ms;         // how long the ring takes to move between the buttons in the top right (0: instantly)
    int submenu_focus_anim_ms;        // the same for the highlight in the submenus (panels, the Settings page and its lists)
    int focus_anim_ms;                // how long the highlight takes to move from one tile to the next (0: instantly)
    int scroll_ms;                    // how long scrolling takes (smaller is snappier)
    int tile_opacity_pct;              // how solid the tile backgrounds are: 100 solid, 0 invisible
    int color_picker_opacity_pct;      // how solid the color picker windows of the Settings page are: 100 solid, 0 invisible
    int submenu_opacity_pct;           // the same for the submenus (the power panel, the Settings lists, the sort list)
    int side_menu_ms;                 // how long the menu on the left takes to slide in and out (0: it just appears)
    int side_menu_dim_pct;            // how much the wallpaper beside that menu is darkened, 0 to 100
    int side_menu_blur;               // how blurred the wallpaper beside it is, 0 (sharp) to 10
    int settings_sidebar_transparency_pct;   // how much of the wallpaper shows through the Settings page's list of categories: 0 solid, 100 invisible
    SDL_Color focus_color;             // the accent color: outline of the focused tile and every other selection
    SDL_Color text_color;              // the color of all text
    char *time_zone;                   // time zone name like America/Chicago, NULL = follow the system
    char *language;                    // language code like en or es, NULL = English
    HeaderLayout header_layout;
    Alignment header_side;             // which edge the clock sits on
    bool header_clock_stacked;         // true: the time above the date. false: side by side
    SDL_Color header_icon_color;       // the color of the header icons, unless an icon has its own
    char **header_color_ids;           // ButtonColor.<name>=#RRGGBB settings
    SDL_Color *header_colors;
    size_t num_header_colors;
    bool header_show_clock;
    bool header_show_date;
    char *header_buttons;              // comma separated button names, NULL for the default set
    char **header_cmd_ids;             // Button.<name>=<command> settings
    char **header_cmds;
    size_t num_header_cmds;
    int wallpaper_blur;                // 0 = sharp, each step doubles the blur
    float wallpaper_dim_top;           // darkness (0 to 1) at the top of the screen
    float wallpaper_dim_bottom;        // darkness (0 to 1) at the bottom of the screen
    float wallpaper_gradient_start;    // where the darkening begins, as a fraction of the screen height
    float wallpaper_gradient_end;      // where it reaches the bottom value
    SDL_Color wallpaper_dim_color;
    char *wallpaper_image;             // path to the wallpaper picture, NULL if not set
    char *wallpaper_video;             // path to the wallpaper video (Type=Video), NULL if not set
    char *video_decoder;               // how the video is decoded: NULL or "auto", "software", "vaapi", "cuda", "vdpau"
    WallpaperType wallpaper_type;      // Picture, Color or Gradient
    SDL_Color wallpaper_color;         // the solid background color
    SDL_Color wallpaper_color1;        // the gradient's first color (left, or top)
    SDL_Color wallpaper_color2;        // the gradient's second color (right, or bottom)
    bool wallpaper_gradient_horizontal;// true: left to right, false: top to bottom
    int wallpaper_gradient_center;     // where the middle of the gradient is, 0 to 100 (percent)
    char *wallpaper_slideshow_dir;     // the slideshow folder, NULL for wallpapers/slideshow next to config.ini
    int wallpaper_slideshow_seconds;   // how long each slideshow picture is shown
    char *exe_path;
    Menu *first_menu;
    size_t num_menus;
    bool clock_enabled;
    bool clock_show_date;
    Alignment clock_alignment;
    char *clock_font_path;
    char clock_margin_str[PERCENT_MAX_CHARS];
    int clock_margin;
    SDL_Color clock_font_color;
    char clock_opacity[PERCENT_MAX_CHARS];
    unsigned int clock_font_size;
    bool clock_shadows;
    SDL_Color clock_shadow_color;
    TimeFormat clock_time_format;
    DateFormat clock_date_format;
    bool clock_include_weekday;
    Uint32 slideshow_image_duration;
    Uint32 slideshow_transition_time;
} Config;

void quit_slideshow(void);
void set_draw_color(void);
void quit(int status);
void launcher_relaunch(const char *reopen);   // start the program again (to apply new colors or a new language)
void print_version(FILE *stream);
