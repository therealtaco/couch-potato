#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <time.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <SDL_image.h>
#include <SDL_ttf.h>
#include <SDL_thread.h>
#include "launcher.h"
#include <launcher_config.h>
#include "image.h"
#include "util.h"
#include "osk.h"
#include "saver.h"
#include "debug.h"
#include "clock.h"
#include "rows.h"
#include "settings.h"
#include "sidemenu.h"
#include "lang.h"
#ifdef __unix__
#include <unistd.h>
#endif
#include "header.h"
#include "panel.h"
#include "sound.h"
#include "music.h"
#include "wallpaper.h"
#include "platform/platform.h"

static void init_sdl(void);
static void init_sdl_image(void);
static void create_window(void);
static void init_sdl_ttf(void);
static int load_menu(Menu *menu, bool set_back_menu, bool reset_position);
static int load_menu_by_name(const char *menu_name, bool set_back_menu, bool reset_position);
static void update_slideshow(void);
static void resume_slideshow(void);
static void update_screensaver(void);
static void update_clock(bool block);
static void init_slideshow(void);
static void init_screensaver(void);
static void calculate_button_geometry(Entry *entry, int buttons);
static void render_buttons(Menu *menu);
static void move_left(void);
static void move_right(void);
static void move_up(void);
static void move_down(void);
static void load_submenu(const char *submenu);
static void load_back_menu(Menu *menu);
static void draw_screen(void);
static void handle_keypress(SDL_Keysym *key);
static void execute_command(const char *command);
static void run_menu_script(const char *script);
static void activate_selected(void);
static void go_back(void);
static void poll_gamepad(void);
static void poll_osk_buttons(void);
static void pad_command(const char *cmd);
static bool wake_swallow(void);
static void init_gamepad(Gamepad **gamepad, int device_index);
static void connect_gamepad(int device_index, bool open, bool raise_error);
static void disconnect_gamepad(int id, bool disconnect, bool remove);
static void open_controller(Gamepad *gamepad, bool raise_error);
static void cleanup(void);

// Initialize default settings
Config config = {
    .default_menu                     = NULL,
    .background_image                 = NULL,
    .slideshow_directory              = NULL,
    .title_font_path                  = NULL,
    .vsync                            = true,
    .fps_limit                        = -1,
    .application_timeout              = DEFAULT_APPLICATION_TIMEOUT * 1000,
    .titles_enabled                   = DEFAULT_TITLES_ENABLED,
    .title_font_size                  = DEFAULT_FONT_SIZE,
    .title_font_color.r               = DEFAULT_TITLE_FONT_COLOR_R,
    .title_font_color.g               = DEFAULT_TITLE_FONT_COLOR_G,
    .title_font_color.b               = DEFAULT_TITLE_FONT_COLOR_B,
    .title_font_color.a               = DEFAULT_TITLE_FONT_COLOR_A,
    .title_shadows                    = DEFAULT_TITLE_SHADOWS,
    .title_shadow_color.r             = DEFAULT_TITLE_SHADOW_COLOR_R,
    .title_shadow_color.g             = DEFAULT_TITLE_SHADOW_COLOR_G,
    .title_shadow_color.b             = DEFAULT_TITLE_SHADOW_COLOR_B,
    .title_shadow_color.a             = DEFAULT_TITLE_SHADOW_COLOR_A,
    .background_mode                  = BACKGROUND_COLOR,
    .background_color.r               = DEFAULT_BACKGROUND_COLOR_R,
    .background_color.g               = DEFAULT_BACKGROUND_COLOR_G,
    .background_color.b               = DEFAULT_BACKGROUND_COLOR_B,
    .chroma_key_color.r               = DEFAULT_CHROMA_KEY_COLOR_R,
    .chroma_key_color.g               = DEFAULT_CHROMA_KEY_COLOR_G,
    .chroma_key_color.b               = DEFAULT_CHROMA_KEY_COLOR_B,
    .chroma_key_color.a               = DEFAULT_CHROMA_KEY_COLOR_A,
    .background_color.a               = 0xFF,
    .background_overlay               = DEFAULT_BACKGROUND_OVERLAY,
    .background_overlay_color.r       = DEFAULT_BACKGROUND_OVERLAY_COLOR_R,
    .background_overlay_color.g       = DEFAULT_BACKGROUND_OVERLAY_COLOR_G,
    .background_overlay_color.b       = DEFAULT_BACKGROUND_OVERLAY_COLOR_B,
    .background_overlay_color.a       = DEFAULT_BACKGROUND_OVERLAY_COLOR_A,
    .background_overlay_opacity[0]    = '\0',
    .highlight                        = true,
    .icon_size                        = DEFAULT_ICON_SIZE,
    .highlight_fill_color.r           = DEFAULT_HIGHLIGHT_FILL_COLOR_R,
    .highlight_fill_color.g           = DEFAULT_HIGHLIGHT_FILL_COLOR_G,
    .highlight_fill_color.b           = DEFAULT_HIGHLIGHT_FILL_COLOR_B,
    .highlight_fill_color.a           = DEFAULT_HIGHLIGHT_FILL_COLOR_A,
    .highlight_outline_color.r        = DEFAULT_HIGHLIGHT_OUTLINE_COLOR_R,
    .highlight_outline_color.g        = DEFAULT_HIGHLIGHT_OUTLINE_COLOR_G,
    .highlight_outline_color.b        = DEFAULT_HIGHLIGHT_OUTLINE_COLOR_B,
    .highlight_outline_color.a        = DEFAULT_HIGHLIGHT_OUTLINE_COLOR_A,
    .highlight_outline_size           = DEFAULT_HIGHLIGHT_OUTLINE_SIZE,
    .highlight_rx                     = DEFAULT_HIGHLIGHT_CORNER_RADIUS,
    .title_padding                    = -1,
    .max_buttons                      = DEFAULT_MAX_BUTTONS,
    .icon_spacing                     = -1,
    .highlight_vpadding               = -1,
    .highlight_hpadding               = -1,
    .title_opacity[0]                 = '\0',
    .highlight_fill_opacity[0]        = '\0',
    .highlight_outline_opacity[0]     = '\0',
    .vcenter[0]             = '\0',
    .icon_spacing_str[0]              = '\0',
    .scroll_indicators                = DEFAULT_SCROLL_INDICATORS,
    .scroll_indicator_fill_color.r    = DEFAULT_SCROLL_INDICATOR_FILL_COLOR_R,
    .scroll_indicator_fill_color.g    = DEFAULT_SCROLL_INDICATOR_FILL_COLOR_G,
    .scroll_indicator_fill_color.b    = DEFAULT_SCROLL_INDICATOR_FILL_COLOR_B,
    .scroll_indicator_fill_color.a    = DEFAULT_SCROLL_INDICATOR_FILL_COLOR_A,
    .scroll_indicator_outline_size    = DEFAULT_SCROLL_INDICATOR_OUTLINE_SIZE,
    .scroll_indicator_outline_color.r = DEFAULT_SCROLL_INDICATOR_OUTLINE_COLOR_R,
    .scroll_indicator_outline_color.g = DEFAULT_SCROLL_INDICATOR_OUTLINE_COLOR_G,
    .scroll_indicator_outline_color.b = DEFAULT_SCROLL_INDICATOR_OUTLINE_COLOR_B,
    .scroll_indicator_outline_color.a = DEFAULT_SCROLL_INDICATOR_OUTLINE_COLOR_A,
    .scroll_indicator_opacity[0]      = '\0',
    .title_oversize_mode              = OVERSIZE_TRUNCATE,
    .wrap_entries                     = DEFAULT_WRAP_ENTRIES,
    .reset_on_back                    = DEFAULT_RESET_ON_BACK,
    .mouse_select                     = DEFAULT_MOUSE_SELECT,
    .inhibit_os_screensaver           = DEFAULT_INHIBIT_OS_SCREENSAVER,
    .startup_cmd                      = NULL,
    .quit_cmd                         = NULL,
    .screensaver_enabled              = false,
    .screensaver_type                 = SAVER_DIM,
    .weather_enabled                  = true,
    .weather_location                 = NULL,
    .weather_side                     = ALIGNMENT_LEFT,
    .weather_fahrenheit               = true,
    .weather_refresh_minutes          = 15,
    .weather_size_pct                 = 100,
    .weather_spacing                  = 20,
    .screensaver_idle_time            = DEFAULT_SCREENSAVER_IDLE_TIME*1000,
    .screensaver_intensity_str[0]     = '\0',
    .screensaver_pause_slideshow      = DEFAULT_SCREENSAVER_PAUSE_SLIDESHOW,
    .gamepad_enabled                  = DEFAULT_GAMEPAD_ENABLED,
    .gamepad_device                   = DEFAULT_GAMEPAD_DEVICE,
    .gamepad_mappings_file            = NULL,
    .on_launch                        = ON_LAUNCH_BLANK,
    .debug                            = false,
    .recent_count                     = 8,
    .recent_title                     = NULL,
    .favorites_title                  = NULL,
    .picks_enabled                    = false,
    .picks_hero                       = true,
    .picks_tile_width_pct             = 125,
    .picks_tile_height_pct            = 0,
    .picks_tile_radius_pct            = -1,
    .picks_logo_size_pct              = 100,
    .picks_name_size_pct              = -1,
    .picks_subtitle_size_pct          = -1,
    .picks_hero_height_pct            = 53,
    .picks_hero_opacity               = 100,
    .picks_hero_fade                  = 60,
    .picks_refresh_minutes            = 30,
    .picks_title                      = NULL,
    .picks_helper                     = NULL,
    .tile_color                       = { 0x3B, 0x3B, 0x40, 0xFF },
    .tile_bg_type                     = TILE_BG_COLOR,
    .tile_grad1                       = { 0x4A, 0x4A, 0x54, 0xFF },
    .tile_grad2                       = { 0x2A, 0x2A, 0x2E, 0xFF },
    .tile_grad_horizontal             = false,
    .tile_grad_center                 = 50,
    .tile_bg_image                    = NULL,
    .focus_color                      = { 0x3D, 0xAE, 0xE9, 0xFF },
    .text_color                       = { 0xFF, 0xFF, 0xFF, 0xFF },
    .time_zone                        = NULL,
    .language                         = NULL,
    .header_layout                    = HEADER_SPLIT,
    .header_side                      = ALIGNMENT_LEFT,
    .tile_background                  = true,
    .tile_width_pct                   = 100,
    .tile_height_pct                  = 100,
    .tile_icon_pct                    = 52,
    .shadow_icons                     = { true,  40, 8, 0, 6 },      // only the app icons have a shadow until you ask for more
    .shadow_clock                     = { false, 60, 3, 0, 2 },
    .shadow_header_icons              = { false, 50, 4, 0, 3 },
    .shadow_weather                   = { false, 60, 3, 0, 2 },
    .shadow_row_titles                = { false, 60, 3, 0, 2 },
    .shadow_app_titles                = { false, 60, 3, 0, 2 },
    .shadow_subtitles                 = { false, 60, 3, 0, 2 },
    .shadow_setting_rows              = { true,  40, 8, 0, 6 },
    .shadow_menu_buttons              = { true,  40, 6, 0, 4 },
    .shadow_confirm_buttons           = { true,  40, 6, 0, 4 },
    .tile_title_align                 = TEXT_ALIGN_LEFT,
    .tile_subtitle_align              = TEXT_ALIGN_LEFT,
    .tile_radius_pct                  = 4,
    .tile_name_size_pct               = 100,
    .tile_subtitle_size_pct           = 100,
    .row_title_size_pct               = 100,
    .vpn_mode                         = NULL,
    .vpn_name                         = NULL,
    .vpn_connection                   = NULL,
    .sound_enabled                    = true,
    .sound_volume_pct                 = 100,
    .navigate_sound                   = NULL,
    .select_sound                     = NULL,
    .back_sound                       = NULL,
    .error_sound                      = NULL,
    .menu_open_sound                  = NULL,
    .menu_close_sound                 = NULL,
    .launch_sound                     = NULL,
    .music_file                       = NULL,
    .music_volume_pct                 = 50,
    .submenu_open_ms                  = 160,
    .header_focus_anim_ms             = 120,
    .submenu_focus_anim_ms            = 120,
    .focus_anim_ms                    = 130,
    .scroll_ms                        = 130,
    .tile_opacity_pct                 = 100,
    .color_picker_opacity_pct         = 70,
    .submenu_opacity_pct              = 96,
    .side_menu_ms                     = 250,
    .side_menu_dim_pct                = 45,
    .side_menu_blur                   = 2,
    .settings_sidebar_transparency_pct = 40,
    .header_clock_stacked             = false,
    .header_icon_color                = { 0xFF, 0xFF, 0xFF, 0xFF },
    .header_color_ids                 = NULL,
    .header_colors                    = NULL,
    .num_header_colors                = 0,
    .header_show_clock                = true,
    .header_show_date                 = true,
    .header_buttons                   = NULL,
    .header_cmd_ids                   = NULL,
    .header_cmds                      = NULL,
    .num_header_cmds                  = 0,
    .wallpaper_blur                   = 0,
    .wallpaper_type                   = WALLPAPER_PICTURE,
    .wallpaper_color                  = { 0x12, 0x14, 0x22, 0xFF },
    .wallpaper_color1                 = { 0x2B, 0x3A, 0x67, 0xFF },
    .wallpaper_color2                 = { 0x0B, 0x0B, 0x14, 0xFF },
    .wallpaper_gradient_horizontal    = false,
    .wallpaper_gradient_center        = 50,
    .wallpaper_slideshow_dir          = NULL,
    .wallpaper_video                  = NULL,
    .video_decoder                    = NULL,
    .wallpaper_slideshow_seconds      = 30,
    .wallpaper_dim_top                = 0.15F,
    .wallpaper_dim_bottom             = 0.80F,
    .wallpaper_gradient_start         = 0.30F,
    .wallpaper_gradient_end           = 0.75F,
    .wallpaper_dim_color              = { 0x0A, 0x0A, 0x14, 0xFF },
    .exe_path                         = NULL,
    .first_menu                       = NULL,
    .num_menus                        = 0,
    .clock_enabled                    = DEFAULT_CLOCK_ENABLED,
    .clock_show_date                  = DEFAULT_CLOCK_SHOW_DATE,
    .clock_alignment                  = DEFAULT_CLOCK_ALIGNMENT,
    .clock_font_path                  = NULL,
    .clock_margin_str[0]              = '\0',
    .clock_margin                     = -1,
    .clock_font_color.r               = DEFAULT_CLOCK_FONT_COLOR_R,
    .clock_font_color.g               = DEFAULT_CLOCK_FONT_COLOR_G,
    .clock_font_color.b               = DEFAULT_CLOCK_FONT_COLOR_B,
    .clock_font_color.a               = DEFAULT_CLOCK_FONT_COLOR_A,
    .clock_shadows                    = DEFAULT_CLOCK_SHADOWS,
    .clock_shadow_color.r             = DEFAULT_CLOCK_SHADOW_COLOR_R,
    .clock_shadow_color.g             = DEFAULT_CLOCK_SHADOW_COLOR_G,
    .clock_shadow_color.b             = DEFAULT_CLOCK_SHADOW_COLOR_B,
    .clock_shadow_color.a             = DEFAULT_CLOCK_SHADOW_COLOR_A,
    .clock_opacity[0]                 = '\0',
    .clock_font_size                  = DEFAULT_CLOCK_FONT_SIZE,
    .clock_time_format                = DEFAULT_CLOCK_TIME_FORMAT,
    .clock_date_format                = DEFAULT_CLOCK_DATE_FORMAT,
    .clock_include_weekday            = DEFAULT_CLOCK_INCLUDE_WEEKDAY,
    .slideshow_image_duration         = DEFAULT_SLIDESHOW_IMAGE_DURATION,
    .slideshow_transition_time        = DEFAULT_SLIDESHOW_TRANSITION_TIME
};

// Initialize default states
State state = { false };

// Global variables
SDL_Window *window                    = NULL;
SDL_Renderer *renderer                = NULL;
SDL_Texture *background_texture       = NULL;
SDL_Texture *background_overlay       = NULL;
Menu *default_menu                    = NULL;
Menu *current_menu                    = NULL;
Entry *current_entry                  = NULL;
Highlight *highlight                  = NULL;
Scroll *scroll                        = NULL;
Slideshow *slideshow                  = NULL;
Screensaver *screensaver              = NULL;
FILE *log_file                        = NULL;
Gamepad *gamepads                     = NULL;
GamepadControl *gamepad_controls      = NULL;
Hotkey *hotkeys                       = NULL;
Clock *clk                            = NULL;
TTF_Font *clock_font                  = NULL;
SDL_Thread *Slideshowhread            = NULL;
SDL_Thread *clock_thread              = NULL;
SDL_Event event;
SDL_SysWMinfo wm_info;
SDL_DisplayMode display_mode;
TextInfo title_info;
Ticks ticks;
Geometry geo;
Uint32 refresh_period;
Uint32 delay_period;
Uint32 repeat_period;


// A function to initialize SDL
static void init_sdl()
{    
    // Set flags, hints
    Uint32 sdl_flags = SDL_INIT_VIDEO;
#ifdef __unix__
    SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");
#endif
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, config.inhibit_os_screensaver ? "0" : "1");
    if (config.gamepad_enabled)
        sdl_flags |= SDL_INIT_GAMECONTROLLER;

    // Initialize SDL
    if (SDL_Init(sdl_flags) < 0)
        log_fatal("Could not initialize SDL\n%s", SDL_GetError());

    sound_init();                           // not fatal: without a sound card the launcher is just quiet
    music_init();

    SDL_GetDesktopDisplayMode(0, &display_mode);
    geo.screen_width = display_mode.w;
    geo.screen_height = display_mode.h;
    if (config.windowed) {
        // Development mode: lay everything out for the requested window size
        geo.screen_width = config.window_width;
        geo.screen_height = config.window_height;
    }
    refresh_period = 1000 / (Uint32) display_mode.refresh_rate;
    geo.screen_margin = (int) (SCREEN_MARGIN * (float) geo.screen_height);
}

// A function to create the window and renderer
static void create_window()
{
    Uint32 window_flags = SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_BORDERLESS;
    int window_w = 0;
    int window_h = 0;
    if (config.windowed) {
        window_flags = 0;
        window_w = config.window_width;
        window_h = config.window_height;
    }
    window = SDL_CreateWindow(PROJECT_NAME,
                 SDL_WINDOWPOS_UNDEFINED,
                 SDL_WINDOWPOS_UNDEFINED,
                 window_w,
                 window_h,
                 window_flags
             );
    if (window == NULL)
        log_fatal("Could not create SDL Window\n%s", SDL_GetError());
    if (!config.windowed)
        SDL_ShowCursor(SDL_DISABLE);

    // Create HW accelerated renderer, get screen resolution for geometry calculations
    Uint32 renderer_flags = SDL_RENDERER_ACCELERATED;
    if (!config.vsync) {
        if (config.fps_limit > MIN_FPS_LIMIT && config.fps_limit <= display_mode.refresh_rate)
            refresh_period = 1000 / (Uint32) config.fps_limit;
        else
            config.vsync = true;
    }
    if (config.vsync) {
        refresh_period = 1000 / (Uint32) display_mode.refresh_rate;
        renderer_flags |= SDL_RENDERER_PRESENTVSYNC;
    }
    if (config.gamepad_enabled) {
        delay_period = GAMEPAD_REPEAT_DELAY / refresh_period;
        repeat_period = GAMEPAD_REPEAT_INTERVAL / refresh_period;
        if (!repeat_period)
            repeat_period = 1;
    }
    if (slideshow != NULL)
        slideshow->transition_change_rate = 255.0f / ((float) config.slideshow_transition_time / (float) refresh_period);

    renderer = SDL_CreateRenderer(window, -1, renderer_flags);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    if (renderer == NULL)
        log_fatal("Could not initialize renderer\n%s", SDL_GetError());

    // Set background color
    set_draw_color();

#ifdef _WIN32
    SDL_VERSION(&wm_info.version);
    SDL_GetWindowWMInfo(window, &wm_info);
    if (config.background_mode == BACKGROUND_TRANSPARENT)
        make_window_transparent();
#endif
}

// A function to initialize the SDL_image library
static void init_sdl_image()
{
    int img_flags = IMG_INIT_PNG | IMG_INIT_JPG | IMG_INIT_WEBP;
    if (!(IMG_Init(img_flags) & img_flags))
        log_fatal("Could not initialize SDL_image\n%s", IMG_GetError());
}

// A function to set the color of the renderer
void set_draw_color()
{
    SDL_Color *color = NULL;
    if (config.background_mode == BACKGROUND_COLOR)
        color = &config.background_color;
    else if (config.background_mode == BACKGROUND_TRANSPARENT)
        color = &config.chroma_key_color;

    if (color == NULL)
        SDL_SetRenderDrawColor(renderer, 0xFF, 0xFF, 0xFF, 0xFF);
    else
        SDL_SetRenderDrawColor(renderer,
            color->r,
            color->g,
            color->b,
            color->a
        );
}

// A function to initialize SDL's TTF subsystem
static void init_sdl_ttf()
{
    if (TTF_Init() == -1)
        log_fatal("Could not initialize SDL_ttf\n%s", TTF_GetError());
    
    title_info = (TextInfo) { 
        .font_size = (int) config.title_font_size,
        .shadow = config.title_shadows,
        .font_path = &config.title_font_path,
        .max_width = config.icon_size,
        .oversize_mode = config.title_oversize_mode,
        .color = &config.title_font_color
    };
    if (config.title_shadows) {
        title_info.shadow_color = &config.title_shadow_color;
        calculate_shadow_alpha(title_info);
    }
    else
        title_info.shadow_color = NULL;

    int error = load_font(&title_info, FILENAME_DEFAULT_FONT);
    if (error)
        log_fatal("Could not load title font");
    geo.font_height = config.titles_enabled ? TTF_FontHeight(title_info.font) : 0;
}

// A function to close subsystems and free memory before quitting
static void cleanup()
{
    // Wait until all threads have completed
    SDL_WaitThread(Slideshowhread, NULL);
    SDL_WaitThread(clock_thread, NULL);
    
    // Destroy renderer and window
    if (renderer != NULL) {
        SDL_DestroyRenderer(renderer);
        renderer = NULL;
    }
    if (window != NULL) {
        SDL_DestroyWindow(window);
        window = NULL;
    }

    // Quit subsystems
    wallpaper_stop();
    music_free();
    sound_free();
    sidemenu_free();
    SDL_Quit();
    IMG_Quit();
    TTF_Quit();
    quit_svg();
    if (config.background_mode == BACKGROUND_SLIDESHOW)
        quit_slideshow();

    // Close log file if open
    if (log_file != NULL)
        fclose(log_file);

    // Free dynamically allocated memory
    free(config.default_menu);
    free(config.weather_location);
    free(config.background_image);
    free(config.title_font_path);
    free(config.language);
    free(config.time_zone);
    for (size_t i = 0; i < config.num_header_colors; i++)
        free(config.header_color_ids[i]);
    free(config.header_color_ids);
    free(config.header_colors);
    lang_free();
    free(config.exe_path);
    free(config.slideshow_directory);
    free(config.clock_font_path);
    free(config.gamepad_mappings_file);
    free(config.startup_cmd);
    for (int i = 0; i < 3; i++)
        free(config.side_menu_cmd[i]);
    free(config.quit_cmd);
    free(highlight);
    free(scroll);
    free(screensaver);
    free(clk);

    // Free menu and entry linked lists
    Entry *entry = NULL;
    Entry *tmp_entry = NULL;
    Menu *menu = config.first_menu;
    Menu *tmp_menu = NULL;
    for (size_t i = 0; i < config.num_menus; i++) {
        free(menu->name);
        entry = menu->first_entry;
        for(size_t j = 0; j < menu->num_entries; j++) {
            free(entry->title);
            free(entry->icon_path);
            free(entry->icon_selected_path);
            free(entry->cmd);
            tmp_entry = entry;
            entry = entry->next;
            free(tmp_entry);
        }
        tmp_menu = menu;
        menu = menu->next;
        free(tmp_menu);
    }

    // Free hotkey linked list
    Hotkey *tmp_hotkey = NULL;
    for(Hotkey *i = hotkeys; i != NULL; i = i->next) {
        free(tmp_hotkey);
        free(i->cmd);
        tmp_hotkey = i;
    }
    free(tmp_hotkey);

    // Free gamepad control linked list
    GamepadControl *tmp_gamepad = NULL;
    for (GamepadControl *i = gamepad_controls; i != NULL; i = i->next) {
        free(tmp_gamepad);
        free(i->cmd);
        tmp_gamepad = i;
    }
    free(tmp_gamepad);

    if (config.gamepad_enabled)
        disconnect_gamepad(-1, false, true);
}

// The options menu (B key): a small pop-up for the highlighted app, with "Add to Favorites" in it
static void open_options_menu(void)
{
    if (!rows_enabled() || panel_active() || settings_active() || rows_editing() || rows_renaming() || rows_search_active() ||
        header_has_focus())
        return;
    if (!panel_open("options"))
        log_debug("No app is highlighted, so there are no options to show");
}

// A function to handle key presses from keyboard
static void handle_keypress(SDL_Keysym *key)
{
    if (config.debug)
        log_debug("Key %s (#%X) detected", SDL_GetKeyName(key->sym), key->sym);

    // The on-screen keyboard (OnScreenKeyboard=Always) is steered with the arrow keys, Enter and Esc
    if (osk_key((int) key->sym)) {
        if (rows_enabled())
            current_entry = rows_current_entry();
        return;
    }

    // Typing a new row name: every key belongs to the text box (no hotkeys, no movement)
    if (rows_renaming()) {
        rows_rename_key(key->sym);
        return;
    }

    // Searching: the letters arrive as text (see SDL_TEXTINPUT below), so only the keys that move around,
    // Enter, Esc and Backspace are used. Everything else is ignored so that hotkeys cannot fire while typing.
    if (rows_search_active()) {
        if (key->sym == SDLK_BACKSPACE) {
            rows_search_backspace();
            return;
        }
        if (key->sym != SDLK_LEFT && key->sym != SDLK_RIGHT && key->sym != SDLK_UP && key->sym != SDLK_DOWN &&
            key->sym != SDLK_RETURN && key->sym != SDLK_ESCAPE)
            return;
    }

    // Check default keys
    if (key->sym == SDLK_LEFT)
        move_left();
    else if (key->sym == SDLK_RIGHT)
        move_right();
    else if (key->sym == SDLK_UP)
        move_up();
    else if (key->sym == SDLK_DOWN)
        move_down();
    else if (key->sym == SDLK_RETURN && (header_has_focus() || panel_active() || rows_editing() || rows_apps_active() || settings_active() || sidemenu_active()))
        activate_selected();
    else if (key->sym == SDLK_RETURN) {
        log_debug("Selected Entry:\n"
            "Title: %s\n"
            "Icon Path: %s\n"
            "Command: %s", 
            current_entry->title, 
            current_entry->icon_path, 
            current_entry->cmd
        );
        
        if (!(current_entry->cmd[0] != ':' && sound_launch_on()))
            sound_select();
        execute_command(current_entry->cmd);
    }
    else if (key->sym == SDLK_BACKSPACE)
        go_back();
    else if (key->sym == SDLK_ESCAPE && (panel_active() || rows_editing() || rows_apps_active() || settings_active() || sidemenu_active()))
        go_back();

    //Check hotkeys
    else {
        bool used = false;
        for (Hotkey *i = hotkeys; i != NULL; i = i->next) {
            if (key->sym == i->keycode) {
                execute_command(i->cmd);
                used = true;
                break;
            }
        }
        // B opens the options menu of the highlighted app, unless you gave that key another job
        if (!used && key->sym == SDLK_b)
            open_options_menu();
    }
}

// A function to quit the slideshow mode in case of error or program exit
void quit_slideshow()
{
    // Free allocated image paths
    for (int i = 0; i < slideshow->num_images; i++)
        free(slideshow->images[i]);
    free(slideshow->images);
    free(slideshow->order);
    free(slideshow);
}

// A function to initialize the slideshow background mode
static void init_slideshow()
{
    if (!directory_exists(config.slideshow_directory)) {
        log_error("Slideshow directory '%s' does not exist, "
            "Switching to color background mode",
            config.slideshow_directory
        );
        config.background_mode = BACKGROUND_COLOR;
        set_draw_color();
        return;
    }
    // Allocate and initialize slideshow struct
    slideshow = malloc(sizeof(Slideshow));
    *slideshow = (Slideshow) {
        .i = -1,
        .num_images = 0,
        .transition_surface = NULL,
        .transition_texture = NULL,
        .transition_alpha = 0.f,
        .transition_change_rate = 0.f,
        .images = NULL,
        .order = NULL
    };

    // Find background images from directory
    scan_slideshow_directory(slideshow, config.slideshow_directory);
    
    // Handle errors
    if (!slideshow->num_images) {
        log_error("No images found in slideshow directory '%s', "
            "Changing background mode to color", 
            config.slideshow_directory
        );
        config.background_mode = BACKGROUND_COLOR;
        quit_slideshow();
    } 
    else if (slideshow->num_images == 1) {
        log_error("Only one image found in slideshow directory %s"
            "Changing background mode to single image", 
            config.slideshow_directory
        );
        free(config.background_image);
        config.background_image = strdup(slideshow->images[0]);
        config.background_mode = BACKGROUND_IMAGE;
        quit_slideshow();
    }

    // Generate array of random numbers for image order, load first image
    else {
        slideshow->order = malloc(sizeof(int) * (size_t) slideshow->num_images);
        random_array(slideshow->order, slideshow->num_images);
        if (config.debug)
            debug_slideshow(slideshow);
    }
}

// A function to initialize the screensaver feature
static void init_screensaver()
{
    // Allocate memory for structure
    screensaver = malloc(sizeof(Screensaver));
    
    // Convert intensity string to float (the clock and blank screensavers always go fully black)
    char intensity[PERCENT_MAX_CHARS];
    if (config.screensaver_type != SAVER_DIM)
        copy_string(intensity, "100%", sizeof(intensity));
    else if (config.screensaver_intensity_str[0] != '\0')
        copy_string(intensity, config.screensaver_intensity_str, sizeof(intensity));
    else
        copy_string(intensity, DEFAULT_SCREENSAVER_INTENSITY, sizeof(intensity));
    size_t length = strlen(intensity);
    intensity[length - 1] = '\0';
    float percent = (float) atof(intensity);

    // Calculate alpha end value
    screensaver->alpha_end_value = 255.0f * percent / 100.0f;
    if (screensaver->alpha_end_value < 1.0f) {
        log_error("Invalid screensaver intensity value, disabling feature");
        config.screensaver_enabled = false;
        free(screensaver);
        screensaver = NULL;
        return;
    }
    else if (screensaver->alpha_end_value >= 255.0f)
        screensaver->alpha_end_value = 255.0f;

    screensaver->transition_change_rate = screensaver->alpha_end_value / ((float) SCREENSAVER_TRANSITION_TIME / (float) refresh_period);
    
    // Render texture
    SDL_Surface *surface = NULL;
    surface = SDL_CreateRGBSurfaceWithFormat(0, 
                  geo.screen_width, 
                  geo.screen_height, 
                  32,
                  SDL_PIXELFORMAT_ARGB8888
              );
    Uint32 color = SDL_MapRGBA(surface->format, 0, 0, 0, 0xFF);
    SDL_FillRect(surface, NULL, color);
    screensaver->texture = load_texture(surface);
    screensaver->alpha = 0.0f;
    SDL_SetTextureAlphaMod(screensaver->texture, 0.0f);
}

// A function to resume the slideshow after a launched application returns
static void resume_slideshow()
{
    ticks.slideshow_load = ticks.main;
}

// A function to load a menu
static int load_menu(Menu *menu, bool set_back_menu, bool reset_position)
{
    if (menu == NULL)
        return 1;

    unsigned int buttons;
    Menu *previous_menu = current_menu;

    current_menu = menu;
    log_debug("Loading menu '%s'", current_menu->name);

    // Return error if the menu doesn't contain entires
    if (current_menu->num_entries == 0) {
        log_error("No valid entries found for Menu '%s'", current_menu->name);
        current_menu = previous_menu;
        return 1;
    }

    // Render the menu if not already rendered
    if (current_menu->rendered == false)
        render_buttons(current_menu);

    // Set menu properties
    if (set_back_menu)
        current_menu->back = previous_menu;

    if (reset_position) {
        current_entry = current_menu->first_entry;
        current_menu->root_entry = current_entry;
        current_menu->highlight_position = 0;
        current_menu->page = 0;
    }
    else
        current_entry = current_menu->last_selected_entry;

    buttons = current_menu->num_entries - (current_menu->page)*config.max_buttons;
    if (buttons > config.max_buttons)
        buttons = config.max_buttons;
    
    // Recalculate the screen geometry
    calculate_button_geometry(current_menu->root_entry, (int) buttons);
    if (config.highlight) {
        highlight->rect.x = current_entry->icon_rect.x - config.highlight_hpadding;
        highlight->rect.y = current_entry->icon_rect.y - config.highlight_vpadding;
    }
    return 0;
}

// A function to load a menu by its name
static int load_menu_by_name(const char *menu_name, bool set_back_menu, bool reset_position)
{
    Menu *menu = get_menu(menu_name);
    return load_menu(menu, set_back_menu, reset_position);
}

// A function to calculate the layout of the buttons
static void calculate_button_geometry(Entry *entry, int buttons)
{
    // Calculate proper spacing
    geo.x_margin = (geo.screen_width - config.icon_size*buttons -
                   buttons*config.icon_spacing + config.icon_spacing) / 2;
    geo.x_advance = config.icon_size + config.icon_spacing;
    geo.num_buttons = buttons;

    // Assign values to entries
    for (int i = 0; i < geo.num_buttons; i++) {
            entry->icon_rect.x = geo.x_margin + i*geo.x_advance;
            entry->icon_rect.y = geo.y_margin;
            entry->icon_rect.w = config.icon_size;
            entry->icon_rect.h = config.icon_size;
            entry->text_rect.x = entry->icon_rect.x +
                                 (entry->icon_rect.w - entry->text_rect.w) / 2;
            entry->text_rect.y = entry->icon_rect.y + config.icon_size + entry->title_offset + 
                                 config.title_padding;
            entry = entry->next;
    }
}

// A function to render all buttons (icon and text) for a menu
static void render_buttons(Menu *menu)
{
    Entry *entry;
    int h;
    for (entry = menu->first_entry; entry != NULL; entry = entry->next) {
        entry->icon = load_texture_from_file(entry->icon_path);
        entry->icon_selected = (entry->icon_selected_path != NULL) ? load_texture_from_file(entry->icon_selected_path) : NULL;
        if (config.titles_enabled) {
            entry->title_texture = render_text_texture(entry->title, &title_info, &entry->text_rect, &h);
            if (config.title_oversize_mode == OVERSIZE_SHRINK && h != geo.font_height)
                entry->title_offset = (geo.font_height - h) / 2;
        }
    }
    menu->rendered = true;
}

// A function to move the selection left when clicked by user
static void move_left()
{
    if (sidemenu_active()) {
        sidemenu_left();
        return;
    }
    if (panel_active()) {
        panel_adjust(-1);
        return;
    }
    if (settings_active()) {
        settings_move(-1, 0);
        return;
    }
    if (rows_apps_active() && !header_has_focus()) {
        if (rows_apps_at_left() && sidemenu_open())
            return;
        rows_apps_move(-1, 0);
        current_entry = rows_current_entry();
        return;
    }
    if (rows_editing()) {
        rows_edit_move(-1, 0);
        current_entry = rows_current_entry();
        return;
    }
    if (rows_enabled()) {
        if (header_has_focus()) {
            if (header_at_left() && sidemenu_open())
                return;
            header_move(-1);
        }
        else if (rows_at_left() && sidemenu_open())
            return;
        else {
            rows_move(-1, 0);
            current_entry = rows_current_entry();
        }
        return;
    }
    // If we are not in leftmost position, move highlight left
    if (current_menu->highlight_position > 0) {
        if (config.highlight)
            highlight->rect.x -= geo.x_advance;
        current_menu->highlight_position--;
        current_entry = current_entry->previous;
    }

    // If we are in leftmost position...
    else if (current_menu->highlight_position == 0 && (current_menu->page > 0 || config.wrap_entries)) {
        unsigned int buttons;
        current_entry = current_entry->previous;

        // Load the previous page if there is a valid previous entry
        if (current_entry) {
            buttons = config.max_buttons;
            current_menu->root_entry = advance_entries(current_menu->root_entry, (int) buttons, DIRECTION_LEFT);
            current_menu->page--;
        }

        // If the user has the wrap entries setting, select the last entry in the menu
        else {
            current_entry = advance_entries(current_menu->first_entry, (int) current_menu->num_entries - 1, DIRECTION_RIGHT);
            unsigned int num_pages = DIV_ROUND_UP(current_menu->num_entries, config.max_buttons);
            current_menu->root_entry = advance_entries(current_menu->root_entry,
                (int) ((num_pages - 1 - current_menu->page) * config.max_buttons),
                DIRECTION_RIGHT
            );
            current_menu->page = num_pages - 1;
            buttons = current_menu->num_entries - current_menu->page * config.max_buttons;
        }

        calculate_button_geometry(current_menu->root_entry, (int) buttons);
        if (config.highlight)
            highlight->rect.x = current_entry->icon_rect.x - config.highlight_hpadding;
        current_menu->highlight_position = buttons - 1;
    }
}

// A function to move the selection right when clicked by the user
static void move_right()
{
    if (sidemenu_active()) {
        sidemenu_right();
        return;
    }
    if (panel_active()) {
        panel_adjust(1);
        return;
    }
    if (settings_active()) {
        settings_move(1, 0);
        return;
    }
    if (rows_apps_active() && !header_has_focus()) {
        rows_apps_move(1, 0);
        current_entry = rows_current_entry();
        return;
    }
    if (rows_editing()) {
        rows_edit_move(1, 0);
        current_entry = rows_current_entry();
        return;
    }
    if (rows_enabled()) {
        if (header_has_focus())
            header_move(1);
        else {
            rows_move(1, 0);
            current_entry = rows_current_entry();
        }
        return;
    }
    // If we are not in the rightmost position, move highlight right
    if ((int) current_menu->highlight_position < (geo.num_buttons - 1)) {
        if (config.highlight)
            highlight->rect.x += geo.x_advance;
        current_menu->highlight_position++;
        current_entry = current_entry->next;
    }

    // If we are in the rightmost postion, but there are more entries in the menu, load next page
    else if (current_menu->highlight_position + current_menu->page*config.max_buttons <
    (current_menu->num_entries - 1)) {
        unsigned int buttons = current_menu->num_entries - (current_menu->page + 1)*config.max_buttons;
        if (buttons > config.max_buttons)
            buttons = config.max_buttons;
        current_entry = current_entry->next;
        current_menu->root_entry = current_entry;
        calculate_button_geometry(current_menu->root_entry, (int) buttons);
        if (config.highlight)
            highlight->rect.x = current_entry->icon_rect.x - config.highlight_hpadding;
        current_menu->page++;
        current_menu->highlight_position = 0;
    }

    // If user has the wrap entries setting, reset menu to first entry
    else if (config.wrap_entries) {
        current_entry = current_menu->first_entry;
        current_menu->root_entry = current_entry;
        current_menu->highlight_position = 0;
        current_menu->page = 0;
        if (config.highlight)
            highlight->rect.x = current_entry->icon_rect.x - config.highlight_hpadding;
        calculate_button_geometry(current_menu->root_entry, (int) MIN(current_menu->num_entries, config.max_buttons));
    }
}

// A function to load a submenu
static void load_submenu(const char *submenu)
{
    current_menu->last_selected_entry = current_entry;
    load_menu_by_name(submenu, true, true);
}

// A function to load the previous menu
static void load_back_menu(Menu *menu)
{
    load_menu(menu->back, false, config.reset_on_back);
}

// A function to update the screen with all visible textures
// Up/down only do something when the row layout is active.
// Going up from the first row moves the focus into the header buttons.
static void move_up()
{
    if (sidemenu_active()) {
        sidemenu_move(-1);
        return;
    }
    if (panel_active()) {
        panel_move(-1);
        return;
    }
    if (settings_active()) {
        settings_move(0, -1);
        return;
    }
    if (rows_apps_active() && !header_has_focus()) {
        if (rows_apps_on_top() && header_set_focus(true)) {      // up from the top line of the apps page: the header buttons
            rows_set_focus(false);
            return;
        }
        rows_apps_move(0, -1);
        current_entry = rows_current_entry();
        return;
    }
    if (rows_editing()) {
        rows_edit_move(0, -1);
        current_entry = rows_current_entry();
        return;
    }
    if (!rows_enabled() || header_has_focus())
        return;
    if (rows_at_top() && header_set_focus(true))
        rows_set_focus(false);
    else {
        rows_move(0, -1);
        current_entry = rows_current_entry();
    }
}

static void move_down()
{
    if (sidemenu_active()) {
        sidemenu_move(1);
        return;
    }
    if (panel_active()) {
        panel_move(1);
        return;
    }
    if (settings_active()) {
        settings_move(0, 1);
        return;
    }
    if (rows_apps_active() && !header_has_focus()) {
        rows_apps_move(0, 1);
        current_entry = rows_current_entry();
        return;
    }
    if (rows_editing()) {
        rows_edit_move(0, 1);
        current_entry = rows_current_entry();
        return;
    }
    if (!rows_enabled())
        return;
    if (header_has_focus()) {
        header_set_focus(false);
        rows_set_focus(true);
    }
    else {
        rows_move(0, 1);
        current_entry = rows_current_entry();
    }
}

// Run the command of the focused header button, or of the selected tile
static void activate_selected()
{
    // Settings has its own opening sound, and so does starting an app (if LaunchFile is set), so the click for Enter
    // is left out then (the two played on top of each other)
    bool own_sound = false;
    if (sidemenu_active())
        own_sound = sidemenu_on_settings();
    else if (!panel_active() && !settings_active() && !rows_editing() &&
             (!rows_apps_active() || (!rows_apps_on_top() && !rows_search_on_box()))) {
        const char *shortcut = header_has_focus() ? header_current_cmd() : (current_entry != NULL ? current_entry->cmd : NULL);
        if (shortcut != NULL)
            own_sound = !strncmp(shortcut, SCMD_SETTINGS, strlen(SCMD_SETTINGS)) || (shortcut[0] != ':' && sound_launch_on());
    }
    if (!own_sound)
        sound_select();
    // The menu on the left: Home closes it, Search and Settings run their command
    if (sidemenu_active()) {
        const char *menu_cmd = sidemenu_activate();
        if (menu_cmd != NULL) {
            if (config.windowed && (!strcmp(menu_cmd, SCMD_SHUTDOWN) || !strcmp(menu_cmd, SCMD_RESTART) || !strcmp(menu_cmd, SCMD_SLEEP)))
                log_debug("Test window (--windowed): not running '%s'", menu_cmd);
            else if (menu_cmd[0] == ':')
                execute_command(menu_cmd);
            else
                run_menu_script(menu_cmd);      // Backup / Update System: your own scripts
        }
        return;
    }
    // Inside a panel: run the chosen item (this closes the panel)
    if (panel_active()) {
        const char *panel_cmd = panel_activate();
        if (panel_cmd == NULL)
            return;

        // In a test window (--windowed) the power commands are only logged, so that
        // trying out the panel can't shut down the computer you are developing on
        if (config.windowed && (!strcmp(panel_cmd, SCMD_SHUTDOWN) || !strcmp(panel_cmd, SCMD_RESTART) || !strcmp(panel_cmd, SCMD_SLEEP))) {
            log_debug("Test window (--windowed): not running '%s'", panel_cmd);
            return;
        }
        execute_command(panel_cmd);
        return;
    }
    // The settings page: Enter opens the highlighted setting, or picks the highlighted choice
    if (settings_active()) {
        settings_activate();
        return;
    }
    // The list of apps: Enter on a tile starts that app, Enter on a sort choice applies it
    if (rows_apps_active() && !header_has_focus()) {
        const char *app_cmd = rows_apps_activate();
        if (app_cmd != NULL)
            execute_command(app_cmd);
        return;
    }
    // Edit mode: Enter picks the highlighted tile up, or puts it down
    if (rows_editing()) {
        rows_edit_enter();
        return;
    }
    const char *cmd = header_has_focus() ? header_current_cmd() : current_entry->cmd;
    if (cmd != NULL)
        execute_command(cmd);
}

// Back: close the panel if one is open, finish editing, otherwise go back one menu
static void go_back()
{
    sound_back();
    if (sidemenu_active())
        sidemenu_back();
    else if (panel_active())
        panel_close();
    else if (settings_active())
        settings_back();
    else if (rows_apps_active()) {
        if (header_has_focus()) {                   // back from the header buttons: leave the apps page
            header_set_focus(false);
            rows_set_focus(true);
        }
        rows_apps_back();
    }
    else if (rows_editing())
        rows_edit_back();
    else
        load_back_menu(current_menu);
}

static void draw_screen()
{
    // Draw background
    sidemenu_update();
    SDL_RenderClear(renderer);
    if (!(state.application_launching && config.on_launch == ON_LAUNCH_BLANK)) {
        if (wallpaper_enabled())
            wallpaper_draw();
        else if (config.background_mode == BACKGROUND_IMAGE || config.background_mode == BACKGROUND_SLIDESHOW)
            SDL_RenderCopy(renderer, background_texture, NULL, NULL);

        if (config.background_mode == BACKGROUND_SLIDESHOW && state.slideshow_transition)
            SDL_RenderCopy(renderer, slideshow->transition_texture, NULL, NULL);

        // Draw background overlay
        if (config.background_overlay)
            SDL_RenderCopy(renderer, background_overlay, NULL, NULL);

        // Beside the menu on the left the wallpaper is blurred and dimmed
        sidemenu_draw_backdrop();

        // Draw scroll indicators
        if (!rows_enabled() && config.scroll_indicators &&
        (current_menu->page*config.max_buttons + (unsigned int) geo.num_buttons) <= (current_menu->num_entries - 1))
            SDL_RenderCopy(renderer, scroll->texture, NULL, &scroll->rect_right);

        if (!rows_enabled() && config.scroll_indicators && current_menu->page > 0)
            SDL_RenderCopyEx(renderer, scroll->texture, NULL, &scroll->rect_left, 0, NULL, SDL_FLIP_HORIZONTAL);

        // Draw clock (the row layout has its own clock in the header)
        if (config.clock_enabled && !rows_enabled()) {
            SDL_RenderCopy(renderer, clk->time_texture, NULL, &clk->time_rect);
            if (config.clock_show_date)
                SDL_RenderCopy(renderer, clk->date_texture, NULL, &clk->date_rect);
        }

        // Draw highlight
        if (config.highlight && !rows_enabled())
            SDL_RenderCopy(renderer,
                highlight->texture,
                NULL,
                &highlight->rect
            );

        // Draw buttons
        Entry *entry = current_menu->root_entry;
        SDL_Texture *icon;
        for (int i = 0; i < geo.num_buttons && !rows_enabled(); i++) {
            icon = (entry->icon_selected != NULL && i == (int) current_menu->highlight_position) ? entry->icon_selected : entry->icon;
            SDL_RenderCopy(renderer, icon, NULL, &entry->icon_rect);
            if (config.titles_enabled)
                SDL_RenderCopy(renderer, entry->title_texture, NULL, &entry->text_rect);
            entry = entry-> next;
        }

        // Draw the rows (when enabled, they replace the single row of buttons)
        if (rows_enabled()) {
            if (settings_active())              // the settings page covers the whole screen
                settings_draw();
            else {
                float home_alpha = sidemenu_home_alpha();       // the home screen fades away while the menu on the left is open
                if (home_alpha > 0.0F) {
                    bool faded = home_alpha < 1.0F && sidemenu_home_begin();
                    rows_draw();
                    header_draw();
                    settings_draw();            // the page that was just closed fades out over the home screen
                    if (faded)
                        sidemenu_home_end(home_alpha);
                }
            }
            panel_draw();
            osk_draw();
            sidemenu_draw();
        }

        // Draw screensaver
        if (state.screensaver_active) {
            SDL_RenderCopy(renderer, screensaver->texture, NULL, NULL);
            if (config.screensaver_type == SAVER_CLOCK)
                saver_clock_draw((Uint8) (screensaver->alpha > 255.0F ? 255.0F : screensaver->alpha), ticks.main);
        }
    }
    else
        SDL_RenderFillRect(renderer, NULL);

    // Output to screen
    SDL_RenderPresent(renderer);
    if (!config.vsync) {
        Uint32 sleep_time = refresh_period - (SDL_GetTicks() - ticks.main);
        if (sleep_time > 0)
            SDL_Delay(sleep_time);
    }
}

// An app was started: the Recent row remembers it
static void note_launch(const char *command)
{
    if (!rows_enabled())
        return;
    rows_note_launch(command);
    current_entry = rows_current_entry();       // the row was rebuilt, so look up the highlighted tile again
}

// A function to execute the user's command
// Runs one of your scripts from the menu on the left in the background, like a program started from a terminal:
// the launcher stays on screen, and everything the script prints (and its exit status) is added to
// ~/.cache/couch-potato-scripts.log, so that you can see why one did not do what it should.
// A script that is a file without the "executable" permission is run with bash.
static void run_menu_script(const char *script)
{
    const char *home = getenv("HOME");
    char log_path[MAX_PATH_CHARS + 1];
    snprintf(log_path, sizeof(log_path), "%s/.cache/couch-potato-scripts.log", home != NULL ? home : "/tmp");

    // A plain file that is not marked executable is run with bash; anything else (a command with arguments, ...) as it is
    bool plain_file = strchr(script, ' ') == NULL && access(script, F_OK) == 0 && access(script, X_OK) != 0;
    char command[MAX_PATH_CHARS * 2 + 256];
    snprintf(command, sizeof(command),
        "mkdir -p \"$(dirname '%s')\"; { echo \"=== $(date): start\"; %s%s ; echo \"=== exit status $?\"; } >> '%s' 2>&1",
        log_path, plain_file ? "bash " : "", script, log_path);
    log_debug("Running the script '%s' (its output goes to %s)", script, log_path);
    if (!start_process(command, false))
        sound_error();
}

static void execute_command(const char *command)
{
    // Copy command into separate buffer
    char *cmd = strdup(command);

    // Parse special commands
    if (cmd[0] == ':') {
        char *delimiter = " ";
        char *special_command = strtok(cmd, delimiter);
        if (!strcmp(special_command, SCMD_SUBMENU)) {
            char *submenu = strtok(NULL, "");
            if (submenu != NULL)
                load_submenu(submenu);
        }
        else if (!strcmp(special_command, SCMD_FORK)) {
            char *fork_command = strtok(NULL, "");
            if (fork_command != NULL && start_process(fork_command, false))
                note_launch(command);
            else
                sound_error();
        }
        else if (!strcmp(special_command, SCMD_LEFT))
            move_left();
        else if (!strcmp(special_command, SCMD_RIGHT))
            move_right();
        else if (!strcmp(special_command, SCMD_UP))
            move_up();
        else if (!strcmp(special_command, SCMD_DOWN))
            move_down();
        else if (!strcmp(special_command, SCMD_SELECT))
            activate_selected();
        else if (!strcmp(special_command, SCMD_HOME))
            load_menu(default_menu, false, true);
        else if (!strcmp(special_command, SCMD_BACK))
            go_back();
        else if (!strcmp(special_command, SCMD_PANEL)) {
            char *panel_name = strtok(NULL, "");
            if (panel_name == NULL || !rows_enabled() || !panel_open(panel_name)) {
                sound_error();
                log_error("Could not open the panel '%s'", panel_name != NULL ? panel_name : "");
            }
        }
        else if (!strcmp(special_command, SCMD_EDIT)) {
            if (!rows_enabled() || !rows_edit_begin()) {
                sound_error();
                log_error("The edit mode needs the row layout");
            } else {
                header_set_focus(false);        // the arrow keys now move rows and tiles, so leave the header
                rows_set_focus(true);
                current_entry = rows_current_entry();
            }
        }
        else if (!strcmp(special_command, SCMD_OPTIONS))
            open_options_menu();
        else if (!strcmp(special_command, SCMD_FAVORITE)) {
            const char *what = strtok(NULL, "");
            bool ok = what != NULL && rows_enabled() &&
                      (!strcmp(what, "add") ? rows_favorite_add() : !strcmp(what, "remove") ? rows_favorite_remove() : false);
            if (!ok) {
                sound_error();
                log_error("Could not change the favorites ('%s')", what != NULL ? what : "");
            } else if (rows_enabled())
                current_entry = rows_current_entry();
        }
        else if (!strcmp(special_command, SCMD_RECENT)) {
            const char *what = strtok(NULL, "");
            bool ok = what != NULL && rows_enabled() && !strcmp(what, "remove") && rows_recent_remove();
            if (!ok) {
                sound_error();
                log_error("Could not change the recent apps ('%s')", what != NULL ? what : "");
            } else if (rows_enabled())
                current_entry = rows_current_entry();
        }
        else if (!strcmp(special_command, SCMD_SEARCH)) {
            if (!rows_enabled() || !rows_search_open()) {
                sound_error();
                log_error("The search needs the row layout and at least one app");
            } else {
                header_set_focus(false);        // the arrow keys now move around the results
                rows_set_focus(true);
                current_entry = rows_current_entry();
            }
        }
        else if (!strcmp(special_command, SCMD_SETTINGS)) {
            char *which = strtok(NULL, "");
            if (!rows_enabled() || !settings_open_named(which)) {
                sound_error();
                log_error("The settings page needs the row layout");
            } else {
                sound_menu_open();              // the settings page opens with the sound of the menu
                header_set_focus(false);        // the arrow keys now move around the settings
                rows_set_focus(true);
                current_entry = rows_current_entry();
            }
        }
        else if (!strcmp(special_command, SCMD_APPS)) {
            if (!rows_enabled() || !rows_apps_open()) {
                sound_error();
                log_error("The apps list needs the row layout and at least one app");
            } else {
                header_set_focus(false);        // the arrow keys now move around the list
                rows_set_focus(true);
                current_entry = rows_current_entry();
            }
        }
        else if (!strcmp(special_command, SCMD_QUIT))
            quit(EXIT_SUCCESS);
        else if (!strcmp(special_command, SCMD_SHUTDOWN))
            scmd_shutdown();
        else if (!strcmp(special_command, SCMD_RESTART))
            scmd_restart();
        else if (!strcmp(special_command, SCMD_SLEEP))
            scmd_sleep();
    }

    // Launch external application
    else {
        SDL_Delay(50);
        if (!start_process(cmd, true))
            sound_error();
        else {
            sound_launch();
            note_launch(command);
            state.application_launching = true;
            ticks.application_launched = ticks.main;
            if (config.on_launch == ON_LAUNCH_BLANK)
                SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0xFF);
            else if (config.on_launch == ON_LAUNCH_QUIT)
                quit(EXIT_SUCCESS);
        }
    }
    free(cmd);
}

// A function to initialize the gamepad struct
static void init_gamepad(Gamepad **gamepad, int device_index)
{
    *gamepad = malloc(sizeof(Gamepad));
    **gamepad = (Gamepad) {
        .device_index = device_index,
        .id = (int) SDL_JoystickGetDeviceInstanceID(device_index),
        .controller = NULL,
        .next = NULL,
        .previous = NULL,
    };
}

// A function to open the SDL controller
static void open_controller(Gamepad *gamepad, bool raise_error)
{
    gamepad->controller = SDL_GameControllerOpen(gamepad->device_index);
    if (gamepad->controller == NULL) {
        if (raise_error)
            log_error("Could not open gamepad at device index %i", config.gamepad_device);
        return;
    }
    if (config.debug && raise_error) {
        char *mapping = SDL_GameControllerMapping(gamepad->controller);
        log_debug("Gamepad Mapping:\n%s", mapping);
        SDL_free(mapping);
    }
}

// A function to connect gamepad(s)
static void connect_gamepad(int device_index, bool open, bool raise_error)
{
    if (device_index >= 0) {
        Gamepad *gamepad = NULL;
        for (gamepad = gamepads; gamepad != NULL; gamepad = gamepad->next) {
            if (gamepad->id == device_index)
                break;
        }
        if (gamepad == NULL) {
            init_gamepad(&gamepad, device_index);
            if (gamepads == NULL)
                gamepads = gamepad;

            // Add to end of the linked list
            else {
                Gamepad *i;
                for (i = gamepads; i->next != NULL; i = i->next);
                i->next = gamepad;
                gamepad->previous = i;
            }
        }
        if (open)
            open_controller(gamepad, raise_error);
    }
    else if (open) {
        for (Gamepad *i = gamepads; i != NULL; i = i->next)
            open_controller(i, raise_error);
    }
}

// A function to disconnect gamepad(s)
static void disconnect_gamepad(int id, bool disconnect, bool remove)
{
    for (Gamepad *i = gamepads; i != NULL;) {
        if (id < 0 || i->id == id) {
            if (disconnect)
                SDL_GameControllerClose(i->controller);
            if (remove) {
                if (i->next != NULL)
                    i->next->previous = i->previous;
                if (i->previous != NULL)
                    i->previous->next = i->next;
                if (i == gamepads)
                    gamepads = i->next;
                Gamepad *tmp = i->next;
                free(i);
                i = tmp;
            } else {
                i->controller = NULL;
                i = i->next;
            }
        }
        else
            i = i->next;
    }
}

// A function to poll the connected gamepad for commands
static void poll_gamepad()
{
    int value_multiplier; // Handles positive or negative axis
    bool pressed;
    for (GamepadControl *i = gamepad_controls; i != NULL; i = i->next) {
        pressed = false;
        for (Gamepad *gamepad = gamepads; gamepad != NULL; gamepad = gamepad->next) {

            // Check if axis value exceeds dead zone
            if (i->type == TYPE_AXIS_POS || i->type == TYPE_AXIS_NEG) {
                if (i->type == TYPE_AXIS_POS)
                    value_multiplier = 1;
                else if (i->type == TYPE_AXIS_NEG)
                    value_multiplier = -1;
                if (value_multiplier*SDL_GameControllerGetAxis(gamepad->controller, i->index) > GAMEPAD_DEADZONE) {
                    i->repeat++;
                    pressed = true;
                    break;
                }
            }

            // Check buttons
            else if (i->type == TYPE_BUTTON) {
                if (SDL_GameControllerGetButton(gamepad->controller, i->index)) {
                    i->repeat++;
                    pressed = true;
                    break;
                }
            }
        }
        if (!pressed) {
            i->repeat = 0;
            continue;
        }

        // Execute command if first press or valid repeat
        if (i->repeat == 1) {
            log_debug("Gamepad %s detected", i->label);
            ticks.last_input = ticks.main;
            pad_command(i->cmd);
        }
        else if (i->repeat == delay_period) {
            ticks.last_input = ticks.main;
            pad_command(i->cmd);
            i->repeat -= repeat_period;
        }
    }
}

// While the screensaver is showing, the first button press only wakes the screen and does nothing else
// (so waking a TV with the remote can't start an app by accident)
static bool wake_swallow()
{
    if (!state.screensaver_active)
        return false;
    ticks.last_input = ticks.main;
    return true;
}

// A command from a controller button. While the on-screen keyboard is up it gets the command first.
static void pad_command(const char *cmd)
{
    if (wake_swallow())
        return;
    osk_note_input(true);
    if (osk_command(cmd)) {
        if (rows_enabled())
            current_entry = rows_current_entry();
        return;
    }
    execute_command(cmd);
}

// The extra buttons the on-screen keyboard uses (delete, space, done, shift, symbols)
static void poll_osk_buttons()
{
    bool x = false, y = false, start = false, lb = false, rb = false;
    for (Gamepad *gamepad = gamepads; gamepad != NULL; gamepad = gamepad->next) {
        x = x || SDL_GameControllerGetButton(gamepad->controller, SDL_CONTROLLER_BUTTON_X);
        y = y || SDL_GameControllerGetButton(gamepad->controller, SDL_CONTROLLER_BUTTON_Y);
        start = start || SDL_GameControllerGetButton(gamepad->controller, SDL_CONTROLLER_BUTTON_START);
        lb = lb || SDL_GameControllerGetButton(gamepad->controller, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        rb = rb || SDL_GameControllerGetButton(gamepad->controller, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    }
    osk_buttons(x, y, start, lb, rb);
}

// A function to update the slideshow
static void update_slideshow()
{
    // If image duration time has elapsed, load the next image and start the transition
    if (!state.slideshow_transition && (ticks.main - ticks.slideshow_load > config.slideshow_image_duration) &&
    !state.slideshow_paused) {
        
        // Render the new background image in a separate thread so we don't block the main thread
        if (!state.slideshow_background_rendering && !state.slideshow_background_ready) {
            Slideshowhread = SDL_CreateThread(load_next_slideshow_background_async, "Slideshow Thread", (void*) slideshow);
            state.slideshow_background_rendering = true;
        }

        // Convert background to texture after the rendering thread has completed
        else if (state.slideshow_background_ready) {
            SDL_WaitThread(Slideshowhread, NULL);
            Slideshowhread = NULL;
            if (config.slideshow_transition_time > 0) {
                slideshow->transition_texture = load_texture(slideshow->transition_surface);
                SDL_SetTextureAlphaMod(slideshow->transition_texture, 0);
                state.slideshow_transition = true;
            } else {
                SDL_DestroyTexture(background_texture);
                background_texture = load_texture(slideshow->transition_surface);
                ticks.slideshow_load = ticks.main;
            }
        slideshow->transition_surface = NULL;
        state.slideshow_background_ready = false;
        }
    }
    else if (state.slideshow_transition) {
        
        // Increase the transparency
        slideshow->transition_alpha += slideshow->transition_change_rate;
        
        // If transition is done, destroy old background and replace it with the new one
        if (slideshow->transition_alpha >= 255.0f) {
            SDL_SetTextureAlphaMod(slideshow->transition_texture, 0xFF);
            slideshow->transition_alpha = 0.0f;
            SDL_DestroyTexture(background_texture);
            background_texture = slideshow->transition_texture;
            slideshow->transition_texture = NULL;
            state.slideshow_transition = false;
            ticks.slideshow_load = ticks.main;
        }
        else
            SDL_SetTextureAlphaMod(slideshow->transition_texture, (Uint8) slideshow->transition_alpha);
    }
}

// A function to update the screensaver
static void update_screensaver()
{
    // Activate the screensaver if the launcher has been idle for the required time
    if (!state.screensaver_active && ticks.main - ticks.last_input > config.screensaver_idle_time) {
        state.screensaver_active = true;
        state.screensaver_transition = true;
        if (config.background_mode == BACKGROUND_SLIDESHOW && config.screensaver_pause_slideshow)
            state.slideshow_paused = true;
    }
    else {

        // Transition the screen to dark
        if (state.screensaver_transition) {
            screensaver->alpha += screensaver->transition_change_rate;
            if (screensaver->alpha >= screensaver->alpha_end_value) {
                SDL_SetTextureAlphaMod(screensaver->texture, (Uint8) screensaver->alpha_end_value);
                state.screensaver_transition = false;
            } else
                SDL_SetTextureAlphaMod(screensaver->texture, (Uint8) screensaver->alpha);
        }

        // User has pressed input, deactivate the screensaver
        if (state.screensaver_active && ticks.last_input == ticks.main) {
            SDL_SetTextureAlphaMod(screensaver->texture, 0);
            screensaver->alpha = 0.0f;
            state.screensaver_active = false;
            state.screensaver_transition = false;
            if (config.background_mode == BACKGROUND_SLIDESHOW) {
                state.slideshow_paused = false;
                
                // Reset the slideshow time so we don't have a transition immediately 
                // after coming out of screensaver mode
                ticks.slideshow_load = ticks.main;
            }
        }
    }
}

// A function to update the clock display
static void update_clock(bool block)
{
    if (ticks.main - ticks.clock_update > CLOCK_UPDATE_PERIOD) {
        if (!state.clock_rendering) {

            // Check to see if the time has changed
            get_time(clk);
            if (clk->render_time) {
                state.clock_rendering = true;
                if (block)
                    render_clock(clk);
                else
                    clock_thread = SDL_CreateThread(render_clock_async, "Clock Thread", (void*) clk); 
            } else
                ticks.clock_update = ticks.main;
        }

        // Render texture
        if (state.clock_ready) {
            SDL_WaitThread(clock_thread, NULL);
            clock_thread = NULL;
            SDL_DestroyTexture(clk->time_texture);
            clk->time_texture = load_texture(clk->time_surface);
            clk->time_surface = NULL;
            if (clk->render_date) {
                SDL_DestroyTexture(clk->date_texture);
                clk->date_texture = load_texture(clk->date_surface);
                clk->date_surface = NULL;
            }
            ticks.clock_update = ticks.main;
            clk->render_time = false;
            clk->render_date = false;
            state.clock_rendering = false;
            state.clock_ready = false;
        }
    }
}

static inline void pre_launch()
{
    music_pause();                          // the program that was started has its own sound
    wallpaper_pause();

    if (gamepads != NULL)
        disconnect_gamepad(-1, true, false);

// Initialize exit hotkey for Windows
#ifdef _WIN32
    if (has_exit_hotkey())
        SDL_EventState(SDL_SYSWMEVENT, SDL_ENABLE);
#endif
}

static inline void post_launch()
{
    // Rebaseline the timing after the program is done
    ticks.main = SDL_GetTicks();
    ticks.last_input = ticks.main;

    // Post-application updates
    music_resume();
    wallpaper_resume();
    if (config.gamepad_enabled)
        connect_gamepad(-1, true, false);
    if (config.clock_enabled)
        update_clock(true);
    if (config.background_mode == BACKGROUND_SLIDESHOW)
        resume_slideshow();
    if (config.on_launch == ON_LAUNCH_BLANK)
        set_draw_color();

#ifdef _WIN32
    SDL_EventState(SDL_SYSWMEVENT, SDL_DISABLE);
    if (config.background_mode == BACKGROUND_TRANSPARENT)
        hide_cursor(current_entry);
#endif
}

// A function to quit the launcher
// The command line the program was started with, so that it can start itself again
static char **saved_argv = NULL;

// Start the program again with the same command line. Colors and the language are built into every picture
// and text on the screen, so this is how a change of those is applied. `reopen` ("settings:3") tells the new
// program which page to open straight away. If this works it does not return.
void launcher_relaunch(const char *reopen)
{
#ifdef __unix__
    if (saved_argv == NULL) {
        log_error("Cannot start the program again: the command line is not known");
        return;
    }
    log_debug("Starting the program again to apply the new settings");
    setenv("COUCH_POTATO_RELAUNCH", reopen != NULL ? reopen : "", 1);
    execv("/proc/self/exe", saved_argv);
    unsetenv("COUCH_POTATO_RELAUNCH");
    log_error("Could not start the program again");
#else
    (void) reopen;
    log_error("Starting the program again is not supported here");
#endif
}

void quit(int status)
{
    log_debug("Quitting program");
    if (status != EXIT_SUCCESS)
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, 
            PROJECT_NAME, 
            "A critical error occurred. Check the log file for details.", 
            NULL
        );
    if (config.quit_cmd != NULL) {
        execute_command(config.quit_cmd);
        free(config.quit_cmd);
    }
    cleanup();
    exit(status);
}

// A function to print the version and other info to command line
void print_version(FILE *stream)
{
    SDL_version sdl_version;
    SDL_GetVersion(&sdl_version);
    const SDL_version *img_version = IMG_Linked_Version();
    const SDL_version *ttf_version = TTF_Linked_Version();
    fprintf(stream, PROJECT_NAME " version " PROJECT_VERSION ", using:" endline);
    fprintf(stream, "  SDL       %u.%u.%u" endline, sdl_version.major, sdl_version.minor, sdl_version.patch);
    fprintf(stream, "  SDL_image %u.%u.%u" endline, img_version->major, img_version->minor, img_version->patch);
    fprintf(stream, "  SDL_ttf   %u.%u.%u" endline, ttf_version->major, ttf_version->minor, ttf_version->patch);
}

int main(int argc, char *argv[]) 
{
    int error;
    char *config_file_path = NULL;
    saved_argv = argv;
    config.exe_path = SDL_GetBasePath();

    // Handle command line arguments, find config file
    handle_arguments(argc, argv, &config_file_path);

    // Parse config file for settings and menu entries
    parse_config_file(config_file_path);
    if (config.gamepad_enabled && gamepad_controls == NULL)
        add_default_gamepad_controls();     // no [Gamepad] buttons in the config file: use the built-in ones
    free(config_file_path);
    settings_startup();                     // use the time zone and the language from the config

    // Get default menu
    // DefaultMenu is optional: without it (or if it names a menu that does not exist) the first row is used
    if (config.default_menu != NULL) {
        default_menu = get_menu(config.default_menu);
        if (default_menu == NULL)
            log_error("Default menu %s not found in config file, using the first row instead", config.default_menu);
    }
    if (default_menu == NULL) {
        for (size_t i = 0; i < config.num_row_names && default_menu == NULL; i++)
            default_menu = get_menu(config.row_names[i]);
        if (default_menu == NULL)
            default_menu = config.first_menu;
        if (default_menu == NULL)
            log_fatal("No default menu defined in config file, and there is no row to use instead");
        free(config.default_menu);
        config.default_menu = strdup(default_menu->name);
    }

    // Initialize SDL, verify all settings are in their allowable range
    init_sdl();
    init_sdl_image();
    init_sdl_ttf();
    validate_settings(&geo);
    
    // Initialize slideshow
    if (config.background_mode == BACKGROUND_SLIDESHOW)
        init_slideshow();

    // Initialize Nanosvg, create window and renderer
    init_svg();
    create_window();

    // Initialize timing
    ticks.main = SDL_GetTicks();
    ticks.last_input = ticks.main;
    ticks.program_start = ticks.main;

    // Load gamepad overrides
    if (config.gamepad_enabled && config.gamepad_mappings_file != NULL) {
        error = SDL_GameControllerAddMappingsFromFile(config.gamepad_mappings_file);
        if (error < 0) {
            log_error("Could not load gamepad mappings from %s\n%s", 
                config.gamepad_mappings_file,
                SDL_GetError()
            );
        }
    }

    // Render background
    if (config.background_mode == BACKGROUND_IMAGE) {
        if (config.background_image == NULL)
            log_error("Background 'Image' setting not specified in config file");
        else
            background_texture = load_texture_from_file(config.background_image);

        // Switch to color mode if loading background image failed
        if (background_texture == NULL) {
            config.background_mode = BACKGROUND_COLOR;
            log_error("Couldn't load background image, defaulting to color background");
            set_draw_color();
        }
    }

    // Render first slideshow image
    else if (config.background_mode == BACKGROUND_SLIDESHOW) {
        SDL_Surface *surface = load_next_slideshow_background(slideshow, false);
        background_texture = load_texture(surface);
    }

    // Initialize screensaver
    if (config.screensaver_enabled)
        init_screensaver();

    // Initialize clock
    if (config.clock_enabled) {
        clk = malloc(sizeof(Clock));
        init_clock(clk);
        ticks.clock_update = ticks.main;
    }
    
    // Render highlight
    if (config.highlight) {
        int button_height = config.icon_size + config.title_padding + geo.font_height;
        highlight = malloc(sizeof(Highlight));
        highlight->texture = render_highlight(config.icon_size + 2*config.highlight_hpadding,
                                button_height + 2*config.highlight_vpadding,
                                &highlight->rect
                            );
    }

    // Render scroll indicators
    if (config.scroll_indicators) {
        scroll = malloc(sizeof(Scroll));
        scroll->texture = NULL;
        int scroll_indicator_height = (int) ((float) geo.screen_height * SCROLL_INDICATOR_HEIGHT);
        render_scroll_indicators(scroll, scroll_indicator_height, &geo);
    }

    // Render background overlay
    if (config.background_overlay) {
        SDL_Surface *overlay_surface = NULL;
        overlay_surface = SDL_CreateRGBSurfaceWithFormat(0, 
                              geo.screen_width, 
                              geo.screen_height, 
                              32,
                              SDL_PIXELFORMAT_ARGB8888
                          );
        Uint32 overlay_color = SDL_MapRGBA(overlay_surface->format, 
                                   config.background_overlay_color.r, 
                                   config.background_overlay_color.g, 
                                   config.background_overlay_color.b, 
                                   config.background_overlay_color.a
                               );
        SDL_FillRect(overlay_surface, NULL, overlay_color);
        background_overlay = load_texture(overlay_surface);
    }

    // Register exit hotkey with Windows
#ifdef _WIN32
    if (has_exit_hotkey())
        register_exit_hotkey();
#endif

    // Print debug info to log
    if (config.debug) {
        debug_video(renderer, &display_mode);
        debug_settings();
        debug_gamepad(gamepad_controls);
        debug_hotkeys(hotkeys);    
        debug_menu_entries(config.first_menu, config.num_menus);
    }

    // Load the default menu and display it
    error = load_menu(default_menu, false, true);
    if (error)
        log_fatal("Could not load default menu %s", config.default_menu);

    // Build the header and the rows (they do nothing unless the config has a [Rows] section)
    if (config.num_row_names > 0)
        header_init();
    rows_init();
    if (rows_enabled()) {
        current_entry = rows_current_entry();
        wallpaper_init();
    }

    // Started again by the settings page (to apply a color or a language): go back to where it was
    // and do not run the startup command a second time
    bool relaunched = false;
    const char *relaunch = getenv("COUCH_POTATO_RELAUNCH");
    if (relaunch != NULL) {
        relaunched = true;
        if (rows_enabled() && !strncmp(relaunch, "settings", 8)) {
            int item = relaunch[8] == ':' ? atoi(relaunch + 9) : -1;
            if (settings_open(item)) {
                header_set_focus(false);
                rows_set_focus(true);
            }
        }
        unsetenv("COUCH_POTATO_RELAUNCH");
    }

    // Execute startup command
    if (config.startup_cmd != NULL && !relaunched)
        execute_command(config.startup_cmd);
    
    // Main program loop
    log_debug("Begin program loop");
    while (1) {
        ticks.main = SDL_GetTicks();
        while (SDL_PollEvent(&event)) {
            switch(event.type) {
                case SDL_QUIT:
                    quit(EXIT_SUCCESS);
                    break;

                case SDL_KEYDOWN:
                    ticks.last_input = ticks.main;
                    osk_note_input(false);
                    if (wake_swallow())
                        break;
                    handle_keypress(&event.key.keysym);
                    break;
                
                case SDL_TEXTINPUT:
                    osk_note_input(false);
                    if (wake_swallow())
                        break;
                    if (rows_renaming()) {
                        ticks.last_input = ticks.main;
                        rows_rename_text(event.text.text);
                    }
                    else if (rows_search_active()) {
                        ticks.last_input = ticks.main;
                        rows_search_text(event.text.text);
                    }
                    break;

                case SDL_MOUSEBUTTONDOWN:
                    osk_note_input(false);
                    if (wake_swallow())
                        break;
                    if (event.button.button == SDL_BUTTON_LEFT && rows_edit_click(event.button.x, event.button.y)) {
                        ticks.last_input = ticks.main;      // the Rename button
                        break;
                    }
                    if (config.mouse_select && event.button.button == SDL_BUTTON_LEFT) {
                        ticks.last_input = ticks.main;
                        activate_selected();
                    }
                    break;

                case SDL_JOYDEVICEADDED:
                    if (SDL_IsGameController(event.jdevice.which) == SDL_TRUE) {
                        log_debug("Gamepad connected with device index %i", event.jdevice.which);
                        if (config.gamepad_device < 0 || config.gamepad_device == event.jdevice.which)
                            connect_gamepad(event.jdevice.which, !state.application_running, true);
                    }
                    break;

                case SDL_JOYDEVICEREMOVED:
                    if (SDL_IsGameController(event.jdevice.which) == SDL_TRUE || 1) {
                        log_debug("Gamepad disconnected");
                        if (config.gamepad_device < 0 || config.gamepad_device == event.jdevice.which)
                            disconnect_gamepad(event.jdevice.which, true, true);
                    }
                    break;

                case SDL_WINDOWEVENT:
                    if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                        log_debug("Lost keyboard focus");
                        state.has_focus = false;
                        if (state.application_launching) {
                            log_debug("Application detected");
                            state.application_launching = false;
                            state.application_running = true;
                            pre_launch();
                        }
#ifdef _WIN32
                        // Sometimes the launcher will lose focus on Windows when autostarting
                        // So if we lose the window focus within 10 seconds of the launcher starting
                        // we will grab back th Window focus. This is a bit of a hack
                        else if (ticks.main - ticks.program_start < 10000)
                            set_foreground_window();
#endif
                    }
                    else if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                        log_debug("Gained keyboard focus");
                        state.has_focus = true;
                    }
                    else if (event.window.event == SDL_WINDOWEVENT_LEAVE)
                        log_debug("Lost mouse focus");
                    break;
#ifdef _WIN32
                case SDL_SYSWMEVENT:
                    check_exit_hotkey(event.syswm.msg);
                    break;
#endif
            }
        }

        // Update application state
        if (state.application_running && state.has_focus) {
            state.application_running = false;
            post_launch();
            log_debug("Application finished");
        }

        // Post-event loop updates
        if (!(state.application_running || state.application_launching)) {
            if (gamepads != NULL) {
                poll_osk_buttons();
                poll_gamepad();
            }
            osk_update();
            if (config.background_mode == BACKGROUND_SLIDESHOW)
                update_slideshow();
            if (config.screensaver_enabled)
                update_screensaver();
            if (config.clock_enabled)
                update_clock(false);
        }
        if (state.application_launching &&
        ticks.main - ticks.application_launched > config.application_timeout) {
            state.application_launching = false;
            if (config.on_launch == ON_LAUNCH_BLANK)
                set_draw_color();
        }
        if (state.application_running)
            SDL_Delay(APPLICATION_WAIT_PERIOD);
        else
            draw_screen();
    }
    quit(EXIT_SUCCESS);
}
