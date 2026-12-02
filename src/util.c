#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <stdbool.h>
#include <time.h>
#include <getopt.h>
#ifdef __unix__
#include <errno.h>
#include <sys/stat.h>
#endif
#include <SDL.h>
#include <SDL_syswm.h>
#include "launcher.h"
#include <launcher_config.h>
#include "util.h"
#include "debug.h"
#include "platform/platform.h"
#include <ini.h>

static void add_gamepad_control(const char *label, const char *cmd);
static bool parse_mode_setting(ModeSettingType type, const char *value, int *setting);
static Menu *create_menu(const char *menu_name, size_t *num_menus);
#ifdef __unix__
static char *install_user_config(const char *system_config);
static void make_user_folders(const char *directory);
#endif

extern Config          config;
extern GamepadControl  *gamepad_controls;
extern Hotkey          *hotkeys;
Menu                   *menu  = NULL;
Entry                  *entry = NULL;

static const char *mode_settings[][7] = {
    {"Color", "Image", "Slideshow", "Transparent", NULL}, // Background Mode
    {"Blank", "None", "Quit", NULL, NULL},                // OnLaunch
    {"Truncated", "Shrink", "None", NULL, NULL},          // OversizeMode
    {"Left", "Right", NULL, NULL, NULL},                  // Clock Alignment
    {"24hr", "12hr", "Auto", NULL, NULL},                 // Clock Format
    {"Big", "Little", "Auto", "MDY", "DMY", "YMD", NULL}  // Date Format
};

// A function to handle the arguments from the command line
void handle_arguments(int argc, char *argv[], char **config_file_path)
{
    // Parse command line arguments
    if (argc > 1) {
        bool version = false;
        bool help = false;
        int rc;
        const char *short_opts = "hvc:dw:";
        static const struct option long_opts[] = {
            { "help",         no_argument,       NULL, 'h' },
            { "version",      no_argument,       NULL, 'v' },
            { "config",       required_argument, NULL, 'c' },
            { "debug",        no_argument,       NULL, 'd' },
            { "windowed",     required_argument, NULL, 'w' },
            { 0, 0, 0, 0 }
        };
    
        while ((rc = getopt_long(argc, argv, short_opts, long_opts, NULL)) != -1) {
            switch (rc) {
                case 'h':
                    help = true;
                    break;

                case 'v':
                    version = true;
                    break;

                case 'c':
                    if (file_exists(optarg))
                        *config_file_path = strdup(optarg);
                    else
                        log_fatal("Config file '%s' not found", optarg);
                    break;

                case 'd':
                    config.debug = true;
                    break;

                case 'w':
                    if (sscanf(optarg, "%dx%d", &config.window_width, &config.window_height) != 2 ||
                    config.window_width < 320 || config.window_height < 240)
                        log_fatal("Invalid --windowed size '%s', use WIDTHxHEIGHT, e.g. 1280x720", optarg);
                    config.windowed = true;
                    break;
            }
        }

        // Check version, help flags
#ifdef __unix__
        if (version) {
            print_version(stdout);
            fputs("\n", stdout);
            print_compiler_info(stdout);
            quit(EXIT_SUCCESS);
        }
        if (help) {
            print_usage();
            quit(EXIT_SUCCESS);
        }
#endif
    }

    // Try to find config file if none is specified on the command line
    if (*config_file_path == NULL) {
#ifdef __unix__
        const char *prefixes[4];
        char home_config_buffer[MAX_PATH_CHARS + 1];
        prefixes[0] = CURRENT_DIRECTORY;
        prefixes[1] = config.exe_path;
        prefixes[2] = join_paths(home_config_buffer, sizeof(home_config_buffer), 3, getenv("HOME"), ".config", EXECUTABLE_TITLE);
        prefixes[3] = PATH_CONFIG_SYSTEM;
        *config_file_path = find_file(FILENAME_DEFAULT_CONFIG, 4, prefixes);

        // First run: if the only config found is the system-wide default, give the user
        // their own editable copy in ~/.config/<program name>/ and use that from now on
        if (*config_file_path != NULL && !strncmp(*config_file_path, PATH_CONFIG_SYSTEM, strlen(PATH_CONFIG_SYSTEM))) {
            char *user_config = install_user_config(*config_file_path);
            if (user_config != NULL) {
                free(*config_file_path);
                *config_file_path = user_config;
            }
        }
        // The folders for your own icons, wallpapers, scripts and sounds (made again if you deleted them)
        else if (*config_file_path != NULL && !strncmp(*config_file_path, prefixes[2], strlen(prefixes[2])))
            make_user_folders(prefixes[2]);
#else
        char *prefixes[2];
        prefixes[0] = CURRENT_DIRECTORY;
        prefixes[1] = config.exe_path;
        *config_file_path = find_file(FILENAME_DEFAULT_CONFIG, 2, prefixes);
#endif

        if (*config_file_path == NULL)
            log_fatal("No config file found");
    }
    log_debug("Config file found: %s", *config_file_path);
}

#ifdef __unix__
// The folders next to config.ini that are for you: icons, wallpapers (and wallpapers/slideshow), scripts, sounds.
// Errors do not matter: they are only a convenience.
static void make_user_folders(const char *directory)
{
    static const char *const names[] = { "icons", "wallpapers", "wallpapers/slideshow", "scripts", "sounds" };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        char path[MAX_PATH_CHARS + 1];
        join_paths(path, sizeof(path), 2, directory, names[i]);
        mkdir(path, 0755);
    }
}

// Copies the system-wide default config to ~/.config/<program name>/config.ini.
// Never overwrites an existing file. Returns the new path (caller frees), or NULL if it
// could not be done (then the launcher just keeps using the system-wide config).
static char *install_user_config(const char *system_config)
{
    const char *home = getenv("HOME");
    if (home == NULL || *home == '\0')
        return NULL;

    // Make ~/.config and ~/.config/<program name> if they don't exist yet
    char parent[MAX_PATH_CHARS + 1];
    char directory[MAX_PATH_CHARS + 1];
    char destination[MAX_PATH_CHARS + 1];
    join_paths(parent, sizeof(parent), 2, home, ".config");
    join_paths(directory, sizeof(directory), 3, home, ".config", EXECUTABLE_TITLE);
    join_paths(destination, sizeof(destination), 2, directory, FILENAME_DEFAULT_CONFIG);
    if ((mkdir(parent, 0755) != 0 && errno != EEXIST) || (mkdir(directory, 0755) != 0 && errno != EEXIST))
        return NULL;

    make_user_folders(directory);

    FILE *in = fopen(system_config, "rb");
    if (in == NULL)
        return NULL;
    FILE *out = fopen(destination, "wbx");   // "x": fail instead of overwriting
    if (out == NULL) {
        fclose(in);
        return NULL;
    }

    char buffer[4096];
    size_t bytes;
    bool ok = true;
    while ((bytes = fread(buffer, 1, sizeof(buffer), in)) > 0) {
        if (fwrite(buffer, 1, bytes, out) != bytes) {
            ok = false;
            break;
        }
    }
    if (ferror(in))
        ok = false;
    fclose(in);
    if (fclose(out) != 0)
        ok = false;
    if (!ok) {
        remove(destination);
        return NULL;
    }
    log_debug("Created your config file: %s", destination);
    return strdup(destination);
}
#endif

// The config file the program is using (the pencil button saves the order of your rows and tiles into it)
static char *config_file_in_use = NULL;

const char *get_config_file_path(void)
{
    return config_file_in_use;
}

// A function to parse the config file and store the settings into the config struct
void parse_config_file(const char *config_file_path)
{
    free(config_file_in_use);
    config_file_in_use = strdup(config_file_path);
    FILE *file = fopen(config_file_path, "r");
    if (file == NULL)
        log_fatal("Could not open config file");
    int error = ini_parse_file(file, config_handler, NULL);
    fclose(file);
    
    if (error < 0)
        log_fatal("Could not parse config file");
}

// A function to handle config file parsing
// Read a percentage like "35" or "35%" and return it as a fraction between 0 and 1
static float parse_fraction(const char *value, float fallback)
{
    char *end = NULL;
    float number = strtof(value, &end);
    if (end == value) {
        log_error("Invalid percentage '%s'", value);
        return fallback;
    }
    if (number < 0.0F)
        number = 0.0F;
    if (number > 100.0F)
        number = 100.0F;
    return number / 100.0F;
}

// Handle a line in the [Wallpaper] section
// Turn a path written in config.ini into one the program can open (takes over the string it is given):
//   ~/pic.jpg        becomes /home/you/pic.jpg
//   icons/pic.png    is looked for next to config.ini first (so short paths work), otherwise left as it is
static char *resolve_config_path(char *path)
{
    if (path == NULL)
        return NULL;
    const char *home = getenv("HOME");
    if (path[0] == '~' && path[1] == '/' && home != NULL) {
        char *expanded = NULL;
        sprintf_alloc(&expanded, "%s%s", home, path + 1);
        if (expanded == NULL)
            return path;
        free(path);
        return expanded;
    }
    if (path[0] != '/' && path[0] != '\\' && config_file_in_use != NULL) {
        const char *slash = strrchr(config_file_in_use, '/');
        if (slash != NULL) {
            char *candidate = NULL;
            sprintf_alloc(&candidate, "%.*s/%s", (int) (slash - config_file_in_use), config_file_in_use, path);
            if (candidate != NULL) {
                FILE *file = fopen(candidate, "rb");
                if (file != NULL) {
                    fclose(file);
                    free(path);
                    return candidate;
                }
                free(candidate);
            }
        }
    }
    return path;
}

// Font files: a path from config.ini, with "~" and short paths understood, checked so a typo is reported
static bool clock_font_chosen = false;
static void set_font_path(char **target, const char *value)
{
    if (value[0] == '\0') {                                  // "Font=" with nothing after it: the built-in font
        free(*target);
        *target = NULL;
        return;
    }
    char *path = strdup(value);
    if (path == NULL)
        return;
    clean_path(path);
    path = resolve_config_path(path);
    FILE *file = fopen(path, "rb");
    if (file == NULL)
        log_error("Font file '%s' was not found, the built-in font will be used", path);
    else
        fclose(file);
    free(*target);
    *target = path;
}

// Two words are the same, ignoring capital letters ("vertical" = "Vertical")
static bool same_word(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        char x = *a >= 'A' && *a <= 'Z' ? (char) (*a - 'A' + 'a') : *a;
        char y = *b >= 'A' && *b <= 'Z' ? (char) (*b - 'A' + 'a') : *b;
        if (x != y)
            return false;
        a++;
        b++;
    }
    return *a == *b;
}

static void parse_number(const char *section, const char *name, const char *value, int min, int max, int *out);

static void parse_wallpaper_option(const char *name, const char *value)
{
    if (MATCH(name, "Type")) {
        if (same_word(value, "Picture"))
            config.wallpaper_type = WALLPAPER_PICTURE;
        else if (same_word(value, "Color"))
            config.wallpaper_type = WALLPAPER_COLOR;
        else if (same_word(value, "Gradient"))
            config.wallpaper_type = WALLPAPER_GRADIENT;
        else if (same_word(value, "Slideshow"))
            config.wallpaper_type = WALLPAPER_SLIDESHOW;
        else if (same_word(value, "Video"))
            config.wallpaper_type = WALLPAPER_VIDEO;
        else
            log_error("Type '%s' in [Wallpaper] must be Picture, Color, Gradient, Slideshow or Video", value);
    }
    else if (MATCH(name, "Color")) {
        if (!hex_to_color(value, &config.wallpaper_color))
            log_error("Invalid wallpaper Color '%s', use the format #RRGGBB", value);
    }
    else if (MATCH(name, "GradientColor1")) {
        if (!hex_to_color(value, &config.wallpaper_color1))
            log_error("Invalid GradientColor1 '%s', use the format #RRGGBB", value);
    }
    else if (MATCH(name, "GradientColor2")) {
        if (!hex_to_color(value, &config.wallpaper_color2))
            log_error("Invalid GradientColor2 '%s', use the format #RRGGBB", value);
    }
    else if (MATCH(name, "GradientDirection")) {
        if (same_word(value, "Vertical"))
            config.wallpaper_gradient_horizontal = false;
        else if (same_word(value, "Horizontal"))
            config.wallpaper_gradient_horizontal = true;
        else
            log_error("GradientDirection '%s' in [Wallpaper] must be Vertical or Horizontal", value);
    }
    else if (MATCH(name, "GradientCenter"))
        parse_number("Wallpaper", name, value, 0, 100, &config.wallpaper_gradient_center);
    else if (MATCH(name, "SlideshowTime"))
        parse_number("Wallpaper", name, value, 3, 86400, &config.wallpaper_slideshow_seconds);
    else if (MATCH(name, "SlideshowFolder")) {
        char *path = strdup(value);
        if (path == NULL)
            return;
        clean_path(path);
        free(config.wallpaper_slideshow_dir);
        config.wallpaper_slideshow_dir = path[0] != '\0' ? resolve_config_path(path) : (free(path), NULL);
    }
    else if (MATCH(name, "Blur")) {
        int blur = atoi(value);
        if (blur < 0)
            blur = 0;
        if (blur > MAX_WALLPAPER_BLUR)
            blur = MAX_WALLPAPER_BLUR;
        config.wallpaper_blur = blur;
    }
    else if (MATCH(name, "Image")) {
        char *path = strdup(value);
        if (path == NULL)
            return;
        clean_path(path);   // removes quotes around the path
        free(config.wallpaper_image);
        config.wallpaper_image = resolve_config_path(path);
    }
    else if (MATCH(name, "VideoDecoder")) {
        static const char *const known[] = { "auto", "software", "vaapi", "cuda", "vdpau" };
        char *word = strdup(value);
        if (word == NULL)
            return;
        clean_path(word);
        for (char *c = word; *c != '\0'; c++)
            if (*c >= 'A' && *c <= 'Z')
                *c = (char) (*c - 'A' + 'a');
        bool found = false;
        for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++)
            if (!strcmp(word, known[i]))
                found = true;
        if (!found) {
            log_error("VideoDecoder '%s' in [Wallpaper] must be Auto, Software, VAAPI, CUDA or VDPAU", value);
            free(word);
            return;
        }
        free(config.video_decoder);
        config.video_decoder = word;
    }
    else if (MATCH(name, "Video")) {
        char *path = strdup(value);
        if (path == NULL)
            return;
        clean_path(path);
        free(config.wallpaper_video);
        config.wallpaper_video = path[0] != '\0' ? resolve_config_path(path) : (free(path), NULL);
    }
    else if (MATCH(name, "DimTop"))
        config.wallpaper_dim_top = parse_fraction(value, config.wallpaper_dim_top);
    else if (MATCH(name, "DimBottom"))
        config.wallpaper_dim_bottom = parse_fraction(value, config.wallpaper_dim_bottom);
    else if (MATCH(name, "GradientStart"))
        config.wallpaper_gradient_start = parse_fraction(value, config.wallpaper_gradient_start);
    else if (MATCH(name, "GradientEnd"))
        config.wallpaper_gradient_end = parse_fraction(value, config.wallpaper_gradient_end);
    else if (MATCH(name, "DimColor")) {
        if (!hex_to_color(value, &config.wallpaper_dim_color))
            log_error("Invalid DimColor '%s', use the format #RRGGBB", value);
    }
    else
        log_error("Unknown setting '%s' in [Wallpaper] section", name);
}

// A whole number between min and max. Anything else is reported and leaves the setting as it was.
static void parse_number(const char *section, const char *name, const char *value, int min, int max, int *out)
{
    char *end = NULL;
    long number = strtol(value, &end, 10);
    if (end == value || *end != '\0' || number < min || number > max)
        log_error("%s in [%s] must be a whole number from %d to %d (you wrote '%s')", name, section, min, max, value);
    else
        *out = (int) number;
}

// BackgroundType: Color, Gradient or Image. Returns 0 if the word is not one of them.
static int parse_tile_bg_type(const char *value)
{
    if (same_word(value, "Color") || same_word(value, "Colour") || same_word(value, "Solid"))
        return TILE_BG_COLOR;
    if (same_word(value, "Gradient"))
        return TILE_BG_GRADIENT;
    if (same_word(value, "Image") || same_word(value, "Picture"))
        return TILE_BG_IMAGE;
    return TILE_BG_INHERIT;
}

// Handle a line in the [Tiles] section
static void parse_tiles_option(const char *name, const char *value)
{
    if (MATCH(name, "TileColor")) {
        hex_to_color(value, &config.tile_color);
        return;
    }
    if (MATCH(name, "BackgroundType")) {
        int type = parse_tile_bg_type(value);
        if (type == TILE_BG_INHERIT)
            log_error("BackgroundType '%s' in [Tiles] must be Color, Gradient or Image", value);
        else
            config.tile_bg_type = type;
        return;
    }
    if (MATCH(name, "GradientColor1")) {
        if (!hex_to_color(value, &config.tile_grad1))
            log_error("Invalid GradientColor1 '%s' in [Tiles], use the format #RRGGBB", value);
        return;
    }
    if (MATCH(name, "GradientColor2")) {
        if (!hex_to_color(value, &config.tile_grad2))
            log_error("Invalid GradientColor2 '%s' in [Tiles], use the format #RRGGBB", value);
        return;
    }
    if (MATCH(name, "GradientDirection")) {
        if (same_word(value, "Vertical"))
            config.tile_grad_horizontal = false;
        else if (same_word(value, "Horizontal"))
            config.tile_grad_horizontal = true;
        else
            log_error("GradientDirection '%s' in [Tiles] must be Vertical or Horizontal", value);
        return;
    }
    if (MATCH(name, "GradientCenter")) {
        parse_number("Tiles", name, value, 0, 100, &config.tile_grad_center);
        return;
    }
    if (MATCH(name, "BackgroundImage")) {
        char *path = strdup(value);
        if (path == NULL)
            return;
        clean_path(path);
        free(config.tile_bg_image);
        config.tile_bg_image = path[0] != '\0' ? resolve_config_path(path) : (free(path), NULL);
        return;
    }
    if (MATCH(name, "Background"))
        convert_bool(value, &config.tile_background);
    else if (MATCH(name, "Width"))
        parse_number("Tiles", name, value, 40, 200, &config.tile_width_pct);
    else if (MATCH(name, "Height"))
        parse_number("Tiles", name, value, 40, 200, &config.tile_height_pct);
    else if (MATCH(name, "IconSize"))
        parse_number("Tiles", name, value, 10, 100, &config.tile_icon_pct);
    else if (MATCH(name, "ShadowOpacity"))                      // the older place for the icon shadow (now [Shadows])
        parse_number("Tiles", name, value, 0, 100, &config.shadow_icons.opacity);
    else if (MATCH(name, "ShadowBlur")) {
        int steps = 3;
        parse_number("Tiles", name, value, 0, 6, &steps);
        config.shadow_icons.blur = steps > 0 ? 1 << steps : 0;
    }
    else if (MATCH(name, "ShadowOffsetX"))
        parse_number("Tiles", name, value, -100, 100, &config.shadow_icons.x);
    else if (MATCH(name, "ShadowOffsetY"))
        parse_number("Tiles", name, value, -100, 100, &config.shadow_icons.y);
    else if (MATCH(name, "FocusAnimationMs"))
        parse_number("Tiles", name, value, 0, 1000, &config.focus_anim_ms);
    else if (MATCH(name, "ScrollMs"))
        parse_number("Tiles", name, value, 0, 1000, &config.scroll_ms);
    else if (MATCH(name, "TitleAlign") || MATCH(name, "SubtitleAlign")) {
        TextAlign *target = MATCH(name, "TitleAlign") ? &config.tile_title_align : &config.tile_subtitle_align;
        if (same_word(value, "Left"))
            *target = TEXT_ALIGN_LEFT;
        else if (same_word(value, "Center") || same_word(value, "Centre") || same_word(value, "Middle"))
            *target = TEXT_ALIGN_CENTER;
        else if (same_word(value, "Right"))
            *target = TEXT_ALIGN_RIGHT;
        else
            log_error("%s '%s' in [Tiles] must be Left, Center or Right", name, value);
    }
    else if (MATCH(name, "BackgroundShape")) {
        if (same_word(value, "Circle"))
            config.tile_circle = true;
        else if (same_word(value, "Square"))
            config.tile_circle = false;
        else
            log_error("BackgroundShape '%s' in [Tiles] must be Square or Circle", value);
    }
    else if (MATCH(name, "CornerRadius"))
        parse_number("Tiles", name, value, 0, 50, &config.tile_radius_pct);
    else if (MATCH(name, "NameSize"))
        parse_number("Tiles", name, value, 30, 300, &config.tile_name_size_pct);
    else if (MATCH(name, "SubtitleSize"))
        parse_number("Tiles", name, value, 30, 300, &config.tile_subtitle_size_pct);
    else if (MATCH(name, "Opacity"))
        parse_number("Tiles", name, value, 0, 100, &config.tile_opacity_pct);
    else
        log_error("Unknown setting '%s' in [Tiles] section", name);
}

// Handle a line in the [Header] section
static void parse_header_option(const char *name, const char *value)
{
    if (MATCH(name, "FocusAnimationMs"))
        parse_number("Header", name, value, 0, 1000, &config.header_focus_anim_ms);
    else if (MATCH(name, "Layout")) {
        if (MATCH(value, "split"))
            config.header_layout = HEADER_SPLIT;
        else if (MATCH(value, "stacked-top"))
            config.header_layout = HEADER_STACKED_TOP;
        else if (MATCH(value, "stacked-bottom"))
            config.header_layout = HEADER_STACKED_BOTTOM;
        else
            log_error("Invalid header Layout '%s', use split, stacked-top or stacked-bottom", value);
    }
    else if (MATCH(name, "ClockSide")) {
        if (MATCH(value, "left"))
            config.header_side = ALIGNMENT_LEFT;
        else if (MATCH(value, "right"))
            config.header_side = ALIGNMENT_RIGHT;
        else
            log_error("Invalid header ClockSide '%s', use left or right", value);
    }
    else if (MATCH(name, "ClockStacked"))
        convert_bool(value, &config.header_clock_stacked);
    else if (MATCH(name, "ButtonColor")) {
        if (!hex_to_color(value, &config.header_icon_color))
            log_error("Invalid ButtonColor '%s', use the format #RRGGBB", value);
    }
    else if (!strncmp(name, "ButtonColor.", 12)) {
        SDL_Color color;
        if (!hex_to_color(value, &color))
            log_error("Invalid %s '%s', use the format #RRGGBB", name, value);
        else {
            char **ids = realloc(config.header_color_ids, (config.num_header_colors + 1) * sizeof(char *));
            if (ids == NULL)
                return;
            config.header_color_ids = ids;
            SDL_Color *colors = realloc(config.header_colors, (config.num_header_colors + 1) * sizeof(SDL_Color));
            if (colors == NULL)
                return;
            config.header_colors = colors;
            config.header_color_ids[config.num_header_colors] = strdup(name + 12);
            config.header_colors[config.num_header_colors] = color;
            config.num_header_colors++;
        }
    }
    else if (MATCH(name, "Clock"))
        convert_bool(value, &config.header_show_clock);
    else if (MATCH(name, "Date"))
        convert_bool(value, &config.header_show_date);
    else if (MATCH(name, "Buttons")) {
        free(config.header_buttons);
        config.header_buttons = strdup(value);
    }
    else if (!strncmp(name, "Button.", 7)) {
        char **ids = realloc(config.header_cmd_ids, (config.num_header_cmds + 1) * sizeof(char *));
        if (ids == NULL)
            return;
        config.header_cmd_ids = ids;
        char **cmds = realloc(config.header_cmds, (config.num_header_cmds + 1) * sizeof(char *));
        if (cmds == NULL)
            return;
        config.header_cmds = cmds;
        config.header_cmd_ids[config.num_header_cmds] = strdup(name + 7);
        config.header_cmds[config.num_header_cmds] = strdup(value);
        config.num_header_cmds++;
    }
    else
        log_error("Unknown setting '%s' in [Header] section", name);
}

// Handle a line in the [Appearance] section: TextColor=#RRGGBB, AccentColor=#RRGGBB
static void parse_appearance_option(const char *name, const char *value)
{
    if (MATCH(name, "TextColor")) {
        if (!hex_to_color(value, &config.text_color))
            log_error("Invalid TextColor '%s', use the format #RRGGBB", value);
    }
    else if (MATCH(name, "AccentColor")) {
        if (!hex_to_color(value, &config.focus_color))
            log_error("Invalid AccentColor '%s', use the format #RRGGBB", value);
    }
    else if (MATCH(name, "Font")) {
        set_font_path(&config.title_font_path, value);
        if (!clock_font_chosen)
            set_font_path(&config.clock_font_path, value);
    }
    else if (MATCH(name, "SubmenuOpenMs"))
        parse_number("Appearance", name, value, 0, 1000, &config.submenu_open_ms);
    else if (MATCH(name, "SubmenuAnimationMs"))
        parse_number("Appearance", name, value, 0, 1000, &config.submenu_focus_anim_ms);
    else if (MATCH(name, "SubmenuOpacity"))
        parse_number("Appearance", name, value, 0, 100, &config.submenu_opacity_pct);
    else if (MATCH(name, "SideMenuMs"))
        parse_number("Appearance", name, value, 0, 2000, &config.side_menu_ms);
    else if (MATCH(name, "SideMenuDim"))
        parse_number("Appearance", name, value, 0, 100, &config.side_menu_dim_pct);
    else if (MATCH(name, "SideMenuBlur"))
        parse_number("Appearance", name, value, 0, 10, &config.side_menu_blur);
    else if (MATCH(name, "ColorPickerOpacity"))
        parse_number("Appearance", name, value, 0, 100, &config.color_picker_opacity_pct);
    else if (MATCH(name, "SettingsSidebarTransparency"))
        parse_number("Appearance", name, value, 0, 100, &config.settings_sidebar_transparency_pct);
    else
        log_error("Unknown setting '%s' in [Appearance] section", name);
}

// Handle a line in the [Weather] section
static void set_text_option(char **target, const char *value)
{
    char *text = strdup(value);
    if (text == NULL)
        return;
    clean_path(text);               // takes quotes off
    free(*target);
    *target = text[0] != '\0' ? text : (free(text), NULL);
}

static void parse_network_option(const char *name, const char *value)
{
    if (MATCH(name, "Vpn"))
        set_text_option(&config.vpn_mode, value);
    else if (MATCH(name, "VpnName"))
        set_text_option(&config.vpn_name, value);
    else if (MATCH(name, "VpnConnection"))
        set_text_option(&config.vpn_connection, value);
    else
        log_error("Unknown [Network] setting '%s'", name);
}

// Handle a line in the [Animations] section (the older names in [Tiles], [Header] and [Appearance] still work)
static void parse_animations_option(const char *name, const char *value)
{
    if (MATCH(name, "TileHighlightMs"))
        parse_number("Animations", name, value, 0, 1000, &config.focus_anim_ms);
    else if (MATCH(name, "ScrollMs"))
        parse_number("Animations", name, value, 0, 1000, &config.scroll_ms);
    else if (MATCH(name, "HeaderHighlightMs"))
        parse_number("Animations", name, value, 0, 1000, &config.header_focus_anim_ms);
    else if (MATCH(name, "SubmenuHighlightMs"))
        parse_number("Animations", name, value, 0, 1000, &config.submenu_focus_anim_ms);
    else if (MATCH(name, "SubmenuOpenMs"))
        parse_number("Animations", name, value, 0, 1000, &config.submenu_open_ms);
    else
        log_error("Unknown [Animations] setting '%s'", name);
}

// A sound line: "default" is the standard sound, a path is your own file, empty or "none" (or no line at all) is no sound
static void set_sound_file(char **target, const char *value)
{
    char *path = strdup(value);
    if (path == NULL)
        return;
    clean_path(path);
    free(*target);
    if (path[0] == '\0' || !strcmp(path, "none") || !strcmp(path, "off")) {
        free(path);
        *target = NULL;
    }
    else if (!strcmp(path, "default")) {
        free(path);
        *target = strdup("default");
    }
    else
        *target = resolve_config_path(path);
}

// The [Shadows] section: for each thing there are five lines, like IconsShadow, IconsOpacity, IconsBlur, IconsOffsetX, IconsOffsetY
static void parse_shadows_option(const char *name, const char *value)
{
    static const struct {
        const char *prefix;
        ShadowStyle *style;
    } kinds[] = {
        { "Icons",       &config.shadow_icons },
        { "Clock",       &config.shadow_clock },
        { "HeaderIcons", &config.shadow_header_icons },
        { "Weather",     &config.shadow_weather },
        { "RowTitles",   &config.shadow_row_titles },
        { "AppTitles",   &config.shadow_app_titles },
        { "Subtitles",   &config.shadow_subtitles },
        { "SettingRows", &config.shadow_setting_rows },
        { "MenuButtons", &config.shadow_menu_buttons },
        { "ConfirmButtons", &config.shadow_confirm_buttons },
    };
    for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
        size_t length = strlen(kinds[i].prefix);
        if (strncmp(name, kinds[i].prefix, length) != 0)
            continue;
        const char *what = name + length;
        ShadowStyle *style = kinds[i].style;
        if (MATCH(what, "Shadow"))
            convert_bool(value, &style->enabled);
        else if (MATCH(what, "Opacity"))
            parse_number("Shadows", name, value, 0, 100, &style->opacity);
        else if (MATCH(what, "Blur"))
            parse_number("Shadows", name, value, 0, 20, &style->blur);
        else if (MATCH(what, "OffsetX"))
            parse_number("Shadows", name, value, -100, 100, &style->x);
        else if (MATCH(what, "OffsetY"))
            parse_number("Shadows", name, value, -100, 100, &style->y);
        else
            break;
        return;
    }
    log_error("Unknown [Shadows] setting '%s'", name);
}

// [SideMenu]: the scripts behind the extra buttons of the menu on the left. A button only exists while its line points at something.
static void parse_side_menu_option(const char *name, const char *value)
{
    static const char *const KEYS[3] = { "BackupDocker", "BackupSystem", "UpdateSystem" };
    for (int i = 0; i < 3; i++) {
        if (!MATCH(name, KEYS[i]))
            continue;
        free(config.side_menu_cmd[i]);
        config.side_menu_cmd[i] = NULL;
        if (value[0] == '\0')
            return;
        const char *home = getenv("HOME");
        if (value[0] == '~' && value[1] == '/' && home != NULL) {          // ~/scripts/backup.sh
            size_t length = strlen(home) + strlen(value);
            config.side_menu_cmd[i] = malloc(length + 1);
            if (config.side_menu_cmd[i] != NULL)
                snprintf(config.side_menu_cmd[i], length + 1, "%s%s", home, value + 1);
        }
        else
            config.side_menu_cmd[i] = strdup(value);
        return;
    }
    log_error("Unknown [SideMenu] setting '%s'", name);
}

// [TopPicks]: the row of YouTube and Jellyfin suggestions. The helper script reads the rest of this section itself.
static void parse_toppicks_option(const char *name, const char *value)
{
    if (MATCH(name, "Enabled"))
        convert_bool(value, &config.picks_enabled);
    else if (MATCH(name, "Hero"))
        convert_bool(value, &config.picks_hero);
    else if (MATCH(name, "TileWidthPercent"))
        parse_number("TopPicks", name, value, 40, 250, &config.picks_tile_width_pct);
    else if (MATCH(name, "TileHeightPercent"))
        parse_number("TopPicks", name, value, 0, 250, &config.picks_tile_height_pct);
    else if (MATCH(name, "TileCornerRadius"))
        parse_number("TopPicks", name, value, -1, 50, &config.picks_tile_radius_pct);
    else if (MATCH(name, "LogoSize"))
        parse_number("TopPicks", name, value, 30, 200, &config.picks_logo_size_pct);
    else if (MATCH(name, "TileNameSize"))
        parse_number("TopPicks", name, value, -1, 300, &config.picks_name_size_pct);
    else if (MATCH(name, "TileSubtitleSize"))
        parse_number("TopPicks", name, value, -1, 300, &config.picks_subtitle_size_pct);
    else if (MATCH(name, "HeroHeight"))
        parse_number("TopPicks", name, value, 20, 100, &config.picks_hero_height_pct);
    else if (MATCH(name, "HeroOpacity"))
        parse_number("TopPicks", name, value, 0, 100, &config.picks_hero_opacity);
    else if (MATCH(name, "HeroFade"))
        parse_number("TopPicks", name, value, 0, 100, &config.picks_hero_fade);
    else if (MATCH(name, "RefreshMinutes"))
        parse_number("TopPicks", name, value, 5, 1440, &config.picks_refresh_minutes);
    else if (MATCH(name, "Title")) {
        char *copy = strdup(value);
        if (copy != NULL) {
            free(config.picks_title);
            config.picks_title = copy;
        }
    }
    else if (MATCH(name, "Helper")) {
        char *copy = strdup(value);
        if (copy != NULL) {
            free(config.picks_helper);
            config.picks_helper = copy;
        }
    }
}

static void parse_sound_option(const char *name, const char *value)
{
    if (MATCH(name, "Enabled"))
        convert_bool(value, &config.sound_enabled);
    else if (MATCH(name, "Volume"))
        parse_number("Sound", name, value, 0, 100, &config.sound_volume_pct);
    else if (MATCH(name, "NavigateFile"))
        set_sound_file(&config.navigate_sound, value);
    else if (MATCH(name, "SelectFile"))
        set_sound_file(&config.select_sound, value);
    else if (MATCH(name, "BackFile"))
        set_sound_file(&config.back_sound, value);
    else if (MATCH(name, "ErrorFile"))
        set_sound_file(&config.error_sound, value);
    else if (MATCH(name, "MenuOpenFile"))
        set_sound_file(&config.menu_open_sound, value);
    else if (MATCH(name, "MenuCloseFile"))
        set_sound_file(&config.menu_close_sound, value);
    else if (MATCH(name, "LaunchFile"))
        set_sound_file(&config.launch_sound, value);
    else if (MATCH(name, "MusicFile")) {
        char *path = strdup(value);
        if (path == NULL)
            return;
        clean_path(path);
        free(config.music_file);
        config.music_file = path[0] != '\0' ? resolve_config_path(path) : (free(path), NULL);
    }
    else if (MATCH(name, "MusicVolume"))
        parse_number("Sound", name, value, 0, 100, &config.music_volume_pct);
    else
        log_error("Unknown [Sound] setting '%s'", name);
}

// The Settings page switches the sound lines on and off while the launcher runs
void sound_config_apply(const char *name, const char *value)
{
    parse_sound_option(name, value);
}

static void parse_weather_option(const char *name, const char *value)
{
    if (MATCH(name, "Enabled"))
        convert_bool(value, &config.weather_enabled);
    else if (MATCH(name, "Location")) {
        char *text = strdup(value);
        if (text == NULL)
            return;
        clean_path(text);       // takes quotes off
        free(config.weather_location);
        config.weather_location = text;
    }
    else if (MATCH(name, "Unit")) {
        if (same_word(value, "F") || same_word(value, "Fahrenheit"))
            config.weather_fahrenheit = true;
        else if (same_word(value, "C") || same_word(value, "Celsius"))
            config.weather_fahrenheit = false;
        else
            log_error("Unit '%s' in [Weather] must be F or C", value);
    }
    else if (MATCH(name, "Side")) {
        if (same_word(value, "Left")) {
            config.weather_side = ALIGNMENT_LEFT;
            config.weather_enabled = true;
        }
        else if (same_word(value, "Right")) {
            config.weather_side = ALIGNMENT_RIGHT;
            config.weather_enabled = true;
        }
        else if (same_word(value, "Off") || same_word(value, "Hidden"))
            config.weather_enabled = false;
        else
            log_error("Side '%s' in [Weather] must be Left, Right or Off", value);
    }
    else if (MATCH(name, "RefreshMinutes"))
        parse_number("Weather", name, value, 5, 1440, &config.weather_refresh_minutes);
    else if (MATCH(name, "Size"))
        parse_number("Weather", name, value, 50, 300, &config.weather_size_pct);
    else if (MATCH(name, "Spacing"))
        parse_number("Weather", name, value, -100, 300, &config.weather_spacing);
    else
        log_error("Unknown setting '%s' in [Weather] section", name);
}

// Handle a line in the [Regional] section: TimeZone=America/Chicago, Language=en
static void parse_regional_option(const char *name, const char *value)
{
    if (MATCH(name, "TimeZone")) {
        free(config.time_zone);
        config.time_zone = NULL;
        if (value[0] != '\0' && !MATCH(value, "System"))        // empty or "System" means: follow the computer
            config.time_zone = strdup(value);
    }
    else if (MATCH(name, "Language")) {
        free(config.language);
        config.language = value[0] != '\0' ? strdup(value) : NULL;
    }
    else
        log_error("Unknown setting '%s' in [Regional] section", name);
}

// Handle a line in the [Rows] section: Row1=<menu name>, Row2=..., plus appearance settings
static void parse_rows_option(const char *name, const char *value)
{
    if (!strncmp(name, "Row", 3) && name[3] >= '0' && name[3] <= '9') {
        char **tmp = realloc(config.row_names, (config.num_row_names + 1) * sizeof(char *));
        if (tmp == NULL)
            return;
        config.row_names = tmp;
        config.row_names[config.num_row_names++] = strdup(value);
    }
    else if (MATCH(name, "RowTitleSize"))
        parse_number("Rows", name, value, 30, 300, &config.row_title_size_pct);
    else if (MATCH(name, "RecentCount")) {
        char *end = NULL;
        long count = strtol(value, &end, 10);
        if (end == value || count < 0 || count > 30)
            log_error("RecentCount must be a number from 0 to 30 (you wrote '%s')", value);
        else
            config.recent_count = (int) count;
    }
    else if (MATCH(name, "RecentTitle")) {
        char *title = strdup(value);
        if (title != NULL) {
            free(config.recent_title);
            config.recent_title = title;
        }
    }
    else if (MATCH(name, "FavoritesTitle")) {
        char *title = strdup(value);
        if (title != NULL) {
            free(config.favorites_title);
            config.favorites_title = title;
        }
    }
    else if (MATCH(name, "TileColor"))
        hex_to_color(value, &config.tile_color);
    else if (MATCH(name, "FocusColor"))
        hex_to_color(value, &config.focus_color);
    else
        log_error("Unknown setting '%s' in [Rows] section", name);
}

// Handle menu options (Title=...) and per-entry options (Entry1.Subtitle=..., Entry1.Color=...).
// Per-entry options apply to the entry defined most recently in the menu.
// Returns true if the line was consumed, false if it is a normal entry line.
static bool parse_menu_option(Menu *m, const char *name, const char *value)
{
    if (MATCH(name, "Title")) {
        free(m->display_title);
        m->display_title = strdup(value);
        return true;
    }

    const char *dot = strrchr(name, '.');
    if (dot == NULL)
        return false;
    if (m->num_entries == 0 || entry == NULL) {
        log_error("Option '%s' has no entry to apply to", name);
        return true;
    }
    if (MATCH(dot, ".Subtitle")) {
        free(entry->subtitle);
        entry->subtitle = strdup(value);
    }
    else if (MATCH(dot, ".IconSize")) {
        int size = 0;
        parse_number("Entry", name, value, 10, 200, &size);
        if (size != 0)
            entry->icon_size_pct = size;
    }
    else if (MATCH(dot, ".BackgroundType")) {
        int type = parse_tile_bg_type(value);
        if (type == TILE_BG_INHERIT)
            log_error("%s '%s' must be Color, Gradient or Image", name, value);
        else
            entry->bg_type = type;
    }
    else if (MATCH(dot, ".GradientColor1") || MATCH(dot, ".GradientColor2")) {
        bool first = MATCH(dot, ".GradientColor1");
        SDL_Color color = { 0, 0, 0, 0xFF };
        if (!hex_to_color(value, &color))
            log_error("Invalid color '%s' for '%s', use the format #RRGGBB", value, name);
        else if (first) {
            entry->grad1 = color;
            entry->has_grad1 = true;
        }
        else {
            entry->grad2 = color;
            entry->has_grad2 = true;
        }
    }
    else if (MATCH(dot, ".GradientDirection")) {
        if (same_word(value, "Vertical"))
            entry->grad_dir = 1;
        else if (same_word(value, "Horizontal"))
            entry->grad_dir = 2;
        else
            log_error("%s '%s' must be Vertical or Horizontal", name, value);
    }
    else if (MATCH(dot, ".GradientCenter")) {
        int center = -1;
        parse_number("Entry", name, value, 0, 100, &center);
        if (center >= 0) {
            entry->grad_center = center;
            entry->has_grad_center = true;
        }
    }
    else if (MATCH(dot, ".BackgroundImage")) {
        char *path = strdup(value);
        if (path != NULL) {
            clean_path(path);
            free(entry->bg_image);
            entry->bg_image = path[0] != '\0' ? resolve_config_path(path) : (free(path), NULL);
        }
    }
    else if (MATCH(dot, ".Color")) {
        SDL_Color color = { 0, 0, 0, 0xFF };
        if (hex_to_color(value, &color)) {
            entry->color = color;
            entry->has_color = true;
        }
        else
            log_error("Invalid color '%s' for '%s', use the format #RRGGBB", value, name);
    }
    else
        log_error("Unknown entry option '%s'", name);
    return true;
}

int config_handler(void *user, const char *section, const char *name, const char *value)
{
    UNUSED(user);

    if (MATCH(section, "General")) {
        if (MATCH(name, SETTING_DEFAULT_MENU))
            config.default_menu = strdup(value);
        else if (MATCH(name, SETTING_VSYNC))
            convert_bool(value, &config.vsync);
        else if(MATCH(name, SETTING_FPS_LIMIT)) {
            int fps = atoi(value);
            if (fps > MIN_FPS_LIMIT)
                config.fps_limit = fps;
        }
        else if (MATCH(name, SETTING_APPLICATION_TIMEOUT)) {
            Uint32 application_timeout = (Uint32) atoi(value);
            if (application_timeout >= MIN_APPLICATION_TIMEOUT
                && application_timeout <= MAX_APPLICATION_TIMEOUT) {
                config.application_timeout = 1000 * application_timeout;
            }
        }
        else if (MATCH(name, SETTING_ON_LAUNCH))
            parse_mode_setting(MODE_SETTING_ON_LAUNCH, value, (int*) &config.on_launch);
        else if (MATCH(name, SETTING_WRAP_ENTRIES))
            convert_bool(value, &config.wrap_entries);
        else if (MATCH(name, SETTING_RESET_ON_BACK))
            convert_bool(value, &config.reset_on_back);
        else if (MATCH(name, SETTING_MOUSE_SELECT))
            convert_bool(value, &config.mouse_select);
        else if (MATCH(name, SETTING_INHIBIT_OS_SCREENSAVER))
            convert_bool(value, &config.inhibit_os_screensaver);
        else if (MATCH(name, SETTING_STARTUP_CMD))
            config.startup_cmd = strdup(value);
        else if (MATCH(name, SETTING_QUIT_CMD))
            config.quit_cmd = strdup(value);
    }

    else if (MATCH(section, "Layout")) {
        if (MATCH(name, SETTING_MAX_BUTTONS)) {
            int max_buttons = atoi(value);
            if (max_buttons > 0)
                config.max_buttons = (unsigned int) max_buttons;
        }
        else if (MATCH(name, SETTING_ICON_SIZE)) {
            Uint16 icon_size = (Uint16) atoi(value);
            if (icon_size >= MIN_ICON_SIZE && icon_size <= MAX_ICON_SIZE)
                config.icon_size = icon_size;
        }
        else if (MATCH(name, SETTING_ICON_SPACING)) {
            if (is_percent(value))
                copy_string(config.icon_spacing_str, value, sizeof(config.icon_spacing_str));
            else {
                int icon_spacing = atoi(value);
                if (icon_spacing > 0 || MATCH(value, "0"))
                    config.icon_spacing = icon_spacing;
            }
        }
        else if (MATCH(name, SETTING_VCENTER)) {
            if (is_percent(value))
                copy_string(config.vcenter, value, sizeof(config.vcenter));
        }
    }

    else if (MATCH(section, "Background")) {
        if (MATCH(name, SETTING_BACKGROUND_MODE))
            parse_mode_setting(MODE_SETTING_BACKGROUND, value, (int*) &config.background_mode);
        else if (MATCH(name, SETTING_BACKGROUND_COLOR))
            hex_to_color(value, &config.background_color);
        else if (MATCH(name, SETTING_BACKGROUND_IMAGE)) {
            config.background_image = strdup(value);
            clean_path(config.background_image);
        }
        else if (MATCH(name, SETTING_SLIDESHOW_DIRECTORY)) {
            config.slideshow_directory = strdup(value);
            clean_path(config.slideshow_directory);
        }
        else if (MATCH(name, SETTING_SLIDESHOW_IMAGE_DURATION)) {
            Uint32 slideshow_image_duration = ((Uint32) atoi(value))*1000;
            if (slideshow_image_duration >= MIN_SLIDESHOW_IMAGE_DURATION && 
            slideshow_image_duration <= MAX_SLIDESHOW_IMAGE_DURATION)
                config.slideshow_image_duration = slideshow_image_duration;
        }
        else if (MATCH(name, SETTING_SLIDESHOW_TRANSITION_TIME)) {
            Uint32 slideshow_transition_time = (Uint32) (atof(value)*1000.0f);
            if (slideshow_transition_time <= MAX_SLIDESHOW_TRANSITION_TIME)
                config.slideshow_transition_time = slideshow_transition_time;
        }
        else if (MATCH(name, SETTING_CHROMA_KEY_COLOR))
            hex_to_color(value, &config.chroma_key_color);
        else if (MATCH(name, SETTING_BACKGROUND_OVERLAY))
            convert_bool(value, &config.background_overlay);
        else if (MATCH(name, SETTING_BACKGROUND_OVERLAY_COLOR))
            hex_to_color(value, &config.background_overlay_color);
        else if (MATCH(name, SETTING_BACKGROUND_OVERLAY_OPACITY)) {
            if (is_percent(value))
                copy_string(config.background_overlay_opacity, value, sizeof(config.background_overlay_opacity));
        }
    }

    else if (MATCH(section, "Titles")) {
        if (MATCH(name, SETTING_TITLES_ENABLED))
            convert_bool(value, &config.titles_enabled);
        else if (MATCH(name, SETTING_TITLE_FONT)) {
            set_font_path(&config.title_font_path, value);
        }
        else if (MATCH(name, SETTING_TITLE_FONT_SIZE))
            config.title_font_size = (unsigned int) atoi(value);
        else if (MATCH(name, SETTING_TITLE_FONT_COLOR))
            hex_to_color(value, &config.title_font_color);
        else if (MATCH(name, SETTING_TITLE_OPACITY)) {
            if (is_percent(value))
                copy_string(config.title_opacity, value, sizeof(config.title_opacity));
        }
        else if (MATCH(name, SETTING_TITLE_SHADOWS))
            convert_bool(value, &config.title_shadows);
        else if (MATCH(name, SETTING_TITLE_SHADOW_COLOR))
            hex_to_color(value, &config.title_shadow_color);
        else if (MATCH(name, SETTING_TITLE_OVERSIZE_MODE))
            parse_mode_setting(MODE_SETTING_OVERSIZE, value, (int*) &config.title_oversize_mode);
        else if (MATCH(name, SETTING_TITLE_PADDING)) {
            int title_padding = atoi(value);
            if (title_padding >= 0)
                config.title_padding = title_padding;
        }
    }

    else if (MATCH(section, "Highlight")) {
        if (MATCH(name, SETTING_HIGHLIGHT_ENABLED))
            convert_bool(value, &config.highlight);
        else if (MATCH(name, SETTING_HIGHLIGHT_FILL_COLOR))
            hex_to_color(value, &config.highlight_fill_color);
        else if (MATCH(name, SETTING_HIGHLIGHT_OUTLINE_COLOR))
            hex_to_color(value, &config.highlight_outline_color);
        else if (MATCH(name, SETTING_HIGHLIGHT_OUTLINE_SIZE)) {
            int highlight_outline_size = atoi(value);
            if (highlight_outline_size >= 0)
                config.highlight_outline_size = highlight_outline_size;
        }
        else if (MATCH(name, SETTING_HIGHLIGHT_CORNER_RADIUS)) {
            int rx = atoi(value);
            if (rx >= MIN_RX_SIZE && rx <= MAX_RX_SIZE)
                config.highlight_rx = (Uint16) rx;
        }
        else if (MATCH(name, SETTING_HIGHLIGHT_FILL_OPACITY)) {
            if (is_percent(value))
                copy_string(config.highlight_fill_opacity, value, sizeof(config.highlight_fill_opacity));
        }
        else if (MATCH(name, SETTING_HIGHLIGHT_OUTLINE_OPACITY)) {
            if (is_percent(value))
                copy_string(config.highlight_outline_opacity, value, sizeof(config.highlight_outline_opacity));
        }
        else if (MATCH(name, SETTING_HIGHLIGHT_VPADDING)) {
            int highlight_vpadding = atoi(value);
            if (highlight_vpadding > 0 || MATCH(value,"0"))
                config.highlight_vpadding = highlight_vpadding;
        }
        else if (MATCH(name, SETTING_HIGHLIGHT_HPADDING)) {
            int highlight_hpadding = atoi(value);
            if (highlight_hpadding > 0 || MATCH(value,"0"))
                config.highlight_hpadding = highlight_hpadding;
        }
    }

    else if (MATCH(section, "Scroll Indicators")) {
        if (MATCH(name,SETTING_SCROLL_INDICATORS))
            convert_bool(value, &config.scroll_indicators);
        else if (MATCH(name,SETTING_SCROLL_INDICATOR_FILL_COLOR))
            hex_to_color(value, &config.scroll_indicator_fill_color);
        else if (MATCH(name, SETTING_SCROLL_INDICATOR_OUTLINE_SIZE)) {
            int scroll_indicator_outline_size = atoi(value);
            if (scroll_indicator_outline_size >= 0)
                config.scroll_indicator_outline_size = scroll_indicator_outline_size;
        }
        else if (MATCH(name,SETTING_SCROLL_INDICATOR_OUTLINE_COLOR))
            hex_to_color(value, &config.scroll_indicator_outline_color);
        else if (MATCH(name,SETTING_SCROLL_INDICATOR_OPACITY)) {
            if (is_percent(value))
                copy_string(config.scroll_indicator_opacity, value, sizeof(config.scroll_indicator_opacity));
        }
    }

    else if (MATCH(section, "Clock")) {
        if (MATCH(name, SETTING_CLOCK_ENABLED))
            convert_bool(value, &config.clock_enabled);
        else if (MATCH(name, SETTING_CLOCK_SHOW_DATE))
            convert_bool(value, &config.clock_show_date);
        else if (MATCH(name, SETTING_CLOCK_ALIGNMENT))
            parse_mode_setting(MODE_SETTING_ALIGNMENT, value, (int*) &config.clock_alignment);
        else if (MATCH(name, SETTING_CLOCK_FONT)) {
            set_font_path(&config.clock_font_path, value);
            clock_font_chosen = true;
        }
        else if (MATCH(name, SETTING_CLOCK_MARGIN)) {
            if (is_percent(value))
                copy_string(config.clock_margin_str, value, sizeof(config.clock_margin_str));
            else {
                int clock_margin = atoi(value);
                if (clock_margin > 0 || MATCH(value,"0"))
                    config.clock_margin = clock_margin;
            }
        }
        else if (MATCH(name, SETTING_CLOCK_FONT_COLOR))
            hex_to_color(value, &config.clock_font_color);
        else if (MATCH(name, SETTING_CLOCK_SHADOW_COLOR))
            hex_to_color(value, &config.clock_shadow_color);
        else if (MATCH(name, SETTING_CLOCK_SHADOWS))
            convert_bool(value, &config.clock_shadows);
        else if (MATCH(name, SETTING_CLOCK_OPACITY)) {
            if (is_percent(value))
                copy_string(config.clock_opacity, value, sizeof(config.clock_opacity));
        }
        else if (MATCH(name, SETTING_CLOCK_FONT_SIZE)) {
            unsigned int font_size = (unsigned int) atoi(value);
            if (font_size)
                config.clock_font_size = font_size;
        }
        else if (MATCH(name, SETTING_CLOCK_TIME_FORMAT))
            parse_mode_setting(MODE_SETTING_TIME_FORMAT, value, (int*) &config.clock_time_format);
        else if (MATCH(name, SETTING_CLOCK_DATE_FORMAT))
            parse_mode_setting(MODE_SETTING_DATE_FORMAT, value, (int*) &config.clock_date_format);
        else if (MATCH(name, SETTING_CLOCK_INCLUDE_WEEKDAY))
            convert_bool(value, &config.clock_include_weekday);
    }

    else if (MATCH(section, "Screensaver")) {
        if (MATCH(name, SETTING_SCREENSAVER_ENABLED))
            convert_bool(value, &config.screensaver_enabled);
        else if (MATCH(name, SETTING_SCREENSAVER_IDLE_TIME)) {
            Uint32 screensaver_idle_time = (Uint32) atoi(value);
            if (screensaver_idle_time >= MIN_SCREENSAVER_IDLE_TIME &&
            screensaver_idle_time <= MAX_SCREENSAVER_IDLE_TIME)
                config.screensaver_idle_time = screensaver_idle_time*1000; // Convert to ms
        }
        else if (MATCH(name, SETTING_SCREENSAVER_INTENSITY)) {
            if (is_percent(value))
                copy_string(config.screensaver_intensity_str, value, sizeof(config.screensaver_intensity_str));
        }
        else if (MATCH(name, SETTING_SCREENSAVER_PAUSE_SLIDESHOW))
            convert_bool(value, &config.screensaver_pause_slideshow);
        else if (MATCH(name, "Type")) {
            if (same_word(value, "Dim"))
                config.screensaver_type = SAVER_DIM;
            else if (same_word(value, "Clock"))
                config.screensaver_type = SAVER_CLOCK;
            else if (same_word(value, "Blank"))
                config.screensaver_type = SAVER_BLANK;
            else
                log_error("Type '%s' in [Screensaver] must be Dim, Clock or Blank", value);
        }
    }
    
    else if (MATCH(section, "Hotkeys")) {
        char *keycode = strtok((char*) value, ";");
        if (keycode != NULL) {
            char *cmd = strtok(NULL, "");
            if (cmd != NULL)
                add_hotkey(keycode, cmd);
        }
    }

    else if (MATCH(section, "Gamepad")) {
        if (MATCH(name, SETTING_GAMEPAD_ENABLED))
            convert_bool(value, &config.gamepad_enabled);
        else if (MATCH(name, SETTING_GAMEPAD_DEVICE))
            config.gamepad_device = atoi(value);
        else if (MATCH(name, "OnScreenKeyboard")) {
            if (MATCH(value, "Auto"))
                config.osk_mode = OSK_AUTO;
            else if (MATCH(value, "Always"))
                config.osk_mode = OSK_ALWAYS;
            else if (MATCH(value, "Never"))
                config.osk_mode = OSK_NEVER;
            else
                log_error("OnScreenKeyboard value '%s' invalid, must be Auto, Always or Never", value);
        }
        else if (MATCH(name, SETTING_GAMEPAD_MAPPINGS_FILE)) {
            config.gamepad_mappings_file = strdup(value);
            clean_path(config.gamepad_mappings_file);
        }

        // Parse gamepad controls
        else
            add_gamepad_control(name, value);
    }

    // Parse the row layout
    else if (MATCH(section, "Rows"))
        parse_rows_option(name, value);

    else if (MATCH(section, "Tiles"))
        parse_tiles_option(name, value);

    // Parse the colors and the language / time zone (the settings page writes these)
    else if (MATCH(section, "Appearance"))
        parse_appearance_option(name, value);
    else if (MATCH(section, "Regional"))
        parse_regional_option(name, value);
    else if (MATCH(section, "Weather"))
        parse_weather_option(name, value);
    else if (MATCH(section, "Sound"))
        parse_sound_option(name, value);
    else if (MATCH(section, "SideMenu"))
        parse_side_menu_option(name, value);
    else if (MATCH(section, "TopPicks"))
        parse_toppicks_option(name, value);
    else if (MATCH(section, "Shadows"))
        parse_shadows_option(name, value);
    else if (MATCH(section, "Animations"))
        parse_animations_option(name, value);
    else if (MATCH(section, "Network"))
        parse_network_option(name, value);

    // Parse the header (clock and icon buttons)
    else if (MATCH(section, "Header"))
        parse_header_option(name, value);

    // Parse the wallpaper settings
    else if (MATCH(section, "Wallpaper"))
        parse_wallpaper_option(name, value);

    // Parse menus/entries
    else {
        Entry *previous_entry = NULL;

        // Check if menu struct exists for current section
        if (config.first_menu == NULL) {
            config.first_menu = create_menu(section, &config.num_menus);
            menu = config.first_menu;
        }
        else {
            bool menu_exists = false;
            for (Menu *tmp = config.first_menu; tmp != NULL;
            tmp = tmp->next) {
                if (MATCH(tmp->name,section)) {
                    menu_exists = true;
                    break;
                }
            }

        // Create menu if it doesn't already exist
            if (menu_exists == false) {
                menu->next = create_menu(section, &config.num_menus);
                menu = menu->next;
            }
        }

        // Menu options (Title=) and per-entry options (Entry1.Subtitle=, Entry1.Color=)
        if (parse_menu_option(menu, name, value))
            return 0;

        // Parse entry line for title, icon path, command
        char *string = (char*) value;
        char *token;
        char *delimiter = ";";
        token = strtok(string, delimiter);
        if (token != NULL) {

            // Create first entry in the menu if none exists
            if (menu->first_entry == NULL) {
                menu->first_entry = calloc(1, sizeof(Entry));
                entry = menu->first_entry;
                entry->next = NULL;
            }

            // Add entry to the end of the linked list
            else {
                previous_entry = entry;
                entry = entry->next;
                entry = calloc(1, sizeof(Entry));
                previous_entry->next = entry;
                entry->next = NULL;
            }
            entry->title_offset = 0;
        }

        // Store data in entry struct
        int i;
        for (i = 0;i < 3 && token != NULL; i++) {
            if (i == 0)
                entry->title = strdup(token);
            else if (i == 1) {
                entry->icon_path = strdup(token);
                clean_path(entry->icon_path);
                entry->icon_path = resolve_config_path(entry->icon_path);
                delimiter = "";
            }
            else if (i == 2)
                entry->cmd = strdup(token);

            token = strtok(NULL, delimiter);
        }

        // Delete entry if parse failed to find 3 valid tokens
        if (i != 3 || MATCH(":select", entry->cmd)) {
            if (menu->num_entries == 0) {
                free(menu->first_entry);
                menu->first_entry = NULL;
            }
            else {
                free(entry);
                entry = previous_entry;
                entry->next = NULL;
            }
        }
        else {
            if (menu->num_entries == 0)
                entry->previous = NULL;
            else
                entry->previous = previous_entry;
            menu->num_entries++;
            entry->icon_selected_path = selected_path(entry->icon_path);
        }
    }
    return 0;
}

static bool parse_mode_setting(ModeSettingType type, const char *value, int *setting)
{
    const char **arr = mode_settings[type];
    for (int i = 0; arr[i] != NULL; i++) {
        if (MATCH(arr[i], value)) {
            *setting = i;
            return true;
        }
    }
    return false;
}

const char *get_mode_setting(int type, int value)
{
    return mode_settings[type][value];
}

// A function to determine if a string is a percent value
bool is_percent(const char *string)
{
    size_t length = strlen(string);
    if (length > 0 && length < PERCENT_MAX_CHARS && strchr(string, '%') == string + length - 1)
        return true;
    else
        return false;
}

// A function to remove quotation marks that enclose a path
// because SDL cannot handle them
void clean_path(char *path)
{
    size_t length = strlen(path);
    if (length >= 3 && path[0] == '"' && path[length - 1] == '"') {
        path[length - 1] = '\0';
        for (size_t i = 1; i <= length; i++)
            *(path + i - 1) = *(path + i);
    }    
}

// A function to get the selected path 
char *selected_path(const char *path)
{
    char buffer[MAX_PATH_CHARS + 1];
    size_t length = strlen(path);
    char *out = NULL;

    // Find file extension
    if (length + LEN(SELECTED_SUFFIX) + 1 > sizeof(buffer))
        return out;
    char *p = (char*) path + length - 1;
    while (*p != '.' && p > path)
        p--;
    if (p == path)
        return out;

    // Assemble path with suffix
    strcpy(buffer, path);
    buffer[p - path] = '\0';
    strcat(buffer, SELECTED_SUFFIX);
    strcat(buffer, p);

    if (file_exists(buffer))
        out = strdup(buffer);
    return out;
}

// A function to convert a hex-formatted string into a color struct
bool hex_to_color(const char *string, SDL_Color *color)
{
    if (*string != '#')
        return false;
    char *p = (char*) string + 1;

    // If strtoul returned 0, and the hex string wasn't 000..., then there was an error
    size_t length = strlen(p);
    Uint32 hex = (Uint32) strtoul(p, NULL, 16);
    if ((!hex && strcmp(p,"000000")) || (length != 6))
        return false;

    // Convert int to SDL_Color struct via bitwise logic
    color->r = (Uint8) (hex >> 16);
    color->g = (Uint8) ((hex & 0x0000ff00) >> 8);
    color->b = (Uint8) (hex & 0x000000ff);
    return true;
}

// A function to convert a string into a bool
bool convert_bool(const char *string, bool *setting)
{
    if (MATCH(string, "true") || MATCH(string, "True")) {
        *setting = true;
        return true;
    }
    else if (MATCH(string, "false") || MATCH(string, "False")) {
        *setting = false;
        return true;
    }
    return false;
}

// A function to copy a string into an existing buffer
void copy_string(char *dest, const char *string, size_t size)
{
    strncpy(dest, string, size);
    dest[size - 1] = '\0';
}

// A function to join paths together
char *join_paths(char *buffer, size_t bytes, int num_paths, ...)
{
    va_list list;
    char *arg;
    size_t length;
    va_start(list, num_paths);

    // Add each subdirectory to path
    for (int i = 0; i < num_paths && bytes > 1; i++) {
        arg = va_arg(list, char*);
        length = strlen(arg);
        if (length > bytes - 1)
            length = bytes - 1;
        if (i == 0) {
            copy_string(buffer, arg, bytes);
            bytes -= length;
            if (bytes == 1)
                break;
        }
        else {

            // Don't copy preceding slash if present
            if (*arg == '/' || *arg == '\\') {
                strncat(buffer, arg + 1, bytes - 1);
                bytes -= (length - 1);
            }
            else {
                strncat(buffer, arg, bytes - 1);
                bytes -= length;
            }
        }

        // Add trailing slash if not present, except last argument
        if ((i != num_paths - 1) && bytes > 1 && *(buffer + strlen(buffer) - 1) != '/' &&
        *(buffer + strlen(buffer) - 1) != '\\') {
            strncat(buffer, PATH_SEPARATOR, bytes - 1);
            bytes -= 1;
        }
    }
    va_end(list);
    return buffer;
}

// A function to find a file from a filename and list of path prefixes
char *find_file(const char *file, int num_prefixes, const char **prefixes)
{
    char buffer[MAX_PATH_CHARS + 1];
    for (int i = 0; i < num_prefixes; i++) {
        if (prefixes[i] != NULL) {
            join_paths(buffer, sizeof(buffer), 2, prefixes[i], file);
            if (file_exists(buffer)) {
                char *output;
                output = strdup(buffer);
                return output;
            }
        }
    }
    return NULL;
}

// Calculates the length of a utf-8 encoded string
int utf8_length(const char *string)
{
    int length = 0;
    char *ptr = (char*) string;
    while (*ptr != '\0') {
        // If byte is 0xxxxxxx, then it's a 1 byte (ASCII) char
        if ((*ptr & 0x80) == 0)
            ptr++;

        // If byte is 110xxxxx, then it's a 2 byte char
        else if ((*ptr & 0xE0) == 0xC0)
            ptr +=2;

        // If byte is 1110xxxx, then it's a 3 byte char
        else if ((*ptr & 0xF0) == 0xE0)
            ptr +=3;

        // If byte is 11110xxx, then it's a 4 byte char
        else if ((*ptr & 0xF8) == 0xF0)
            ptr+=4;

    length++;
    }
    return length;
}

// A function to truncate a utf-8 encoded string to max number of pixels
void utf8_truncate(char *string, int width, int max_width)
{
    int string_length = utf8_length(string);
    int avg_width = width / string_length;
    int num_chars = max_width / avg_width;
    int spaces = (string_length - num_chars) + 3; // Number of spaces to go back
    char *ptr = string + strlen(string); // Change to null character of string
    int chars = 0;

    // Go back required number of spaces
    do {
        ptr--;
        if (!(*ptr & 0x80)) // ASCII characters have 0 as most significant bit
            chars++;
        else { // Non-ASCII character detected
            do {
                ptr--;
            } while (ptr > string && (*ptr & 0xC0) == 0x80); // Non-ASCII most significant byte begins with 0b11
            chars++;
        }
    } while (chars < spaces);

    // Add "..." to end of string to inform user of truncation
    if (strlen(ptr) > 2) {
        *ptr = '.';
        *(ptr + 1) = '.';
        *(ptr + 2) = '.';
        *(ptr + 3) = '\0';
    }
}

// A function to extract the Unicode code point from the first character in a UTF-8 string
Uint16 get_unicode_code_point(const char *p, int *bytes)
{
    Uint16 result;

    // 1 byte ASCII char
    if ((*p & 0x80) == 0) {
        result = (Uint16) *p;
        *bytes = 1;
    }

    // If byte is 110xxxxx, then it's a 2 byte char
    else if ((*p & 0xE0) == 0xC0) {
        Uint8 byte1 = *p & 0x1F;
        Uint8 byte2 = *(p + 1) & 0x3F;
        result = (Uint16) ((byte1 << 6) + byte2);
        *bytes = 2;
    }

    // If byte is 1110xxxx, then it's a 3 byte char
    else if ((*p & 0xF0) == 0xE0) {
        Uint8 byte1 = *p & 0x0F;
        Uint8 byte2 = *(p + 1) & 0x3F;
        Uint8 byte3 = *(p + 2) & 0x3F;
        result = (Uint16) ((byte1 << 12) + (byte2 << 6) + byte3);
        *bytes = 3;
    }
    else {
        result = 0;
        *bytes = 1;
    }
    return result;
}

// A function to generate an array of random indices
void random_array(int *array, int array_size)
{
    // Fill array with initial indices
    for (int i = 0; i < array_size; i++)
        array[i] = i;

    // Shuffle array indices randomly, see https://en.wikipedia.org/wiki/Fisher%E2%80%93Yates_shuffle
    srand((unsigned int) time(NULL));
    int tmp;
    for (int i = 0; i < array_size - 1; i++) {
        int j = (rand() % (array_size - i)) + i;
        tmp = array[i];
        array[i] = array[j];
        array[j] = tmp;
    }
}

// A function to calculate the total width of all screen objects
unsigned int calculate_width(int buttons, int icon_spacing, int icon_size, int highlight_hpadding)
{
    return (unsigned int) ((buttons - 1)*icon_spacing + buttons*icon_size + 2*highlight_hpadding);
}

// A function to add a hotkey to the linked list
void add_hotkey(const char *keycode, const char *cmd)
{
    if (keycode[0] != '#')
        return;
    char *p = (char*) keycode + 1;

    // Convert hex string to binary
    static Hotkey *current_hotkey = NULL;
    SDL_Keycode code = (SDL_Keycode) strtol(p, NULL, 16);

    // Check if exit hotkey for Windows
#ifdef _WIN32
    if (MATCH(cmd, SCMD_EXIT)) {
        set_exit_hotkey(code);
        return;
    }
#endif

    // Create first node if not initialized, else add to end of linked list
    if (current_hotkey == NULL) {
        hotkeys = malloc(sizeof(Hotkey));
        current_hotkey = hotkeys;
    }
    else {
        current_hotkey->next = malloc(sizeof(Hotkey));
        current_hotkey = current_hotkey->next;
    }
    current_hotkey->keycode = code;
    current_hotkey->cmd = strdup(cmd);
    current_hotkey->next = NULL;
}

// The controller buttons used when the config file has no controller controls of its own
void add_default_gamepad_controls(void)
{
    static const struct { const char *label; const char *cmd; } defaults[] = {
        {SETTING_GAMEPAD_LSTICK_XM,      SCMD_LEFT},
        {SETTING_GAMEPAD_LSTICK_XP,      SCMD_RIGHT},
        {SETTING_GAMEPAD_LSTICK_YM,      SCMD_UP},
        {SETTING_GAMEPAD_LSTICK_YP,      SCMD_DOWN},
        {SETTING_GAMEPAD_BUTTON_DPAD_LEFT,  SCMD_LEFT},
        {SETTING_GAMEPAD_BUTTON_DPAD_RIGHT, SCMD_RIGHT},
        {SETTING_GAMEPAD_BUTTON_DPAD_UP,    SCMD_UP},
        {SETTING_GAMEPAD_BUTTON_DPAD_DOWN,  SCMD_DOWN},
        {SETTING_GAMEPAD_BUTTON_A,       SCMD_SELECT},
        {SETTING_GAMEPAD_BUTTON_B,       SCMD_BACK},
        {SETTING_GAMEPAD_BUTTON_X,       SCMD_SEARCH},
        {SETTING_GAMEPAD_BUTTON_Y,       SCMD_APPS},
        {SETTING_GAMEPAD_BUTTON_RIGHT_SHOULDER, SCMD_OPTIONS},
        {SETTING_GAMEPAD_BUTTON_START,   SCMD_SETTINGS},
        {SETTING_GAMEPAD_BUTTON_BACK,    SCMD_EDIT}
    };
    for (size_t i = 0; i < sizeof(defaults) / sizeof(defaults[0]); i++)
        add_gamepad_control(defaults[i].label, defaults[i].cmd);
}

// A function to add a gamepad control to the linked list
static void add_gamepad_control(const char *label, const char *cmd)
{
    if (cmd[0] == '\0')
        return;
    
    // Table of gamepad info
    static const struct gamepad_info info[] = {
        {SETTING_GAMEPAD_LSTICK_XM,             TYPE_AXIS_NEG, SDL_CONTROLLER_AXIS_LEFTX},
        {SETTING_GAMEPAD_LSTICK_XP,             TYPE_AXIS_POS, SDL_CONTROLLER_AXIS_LEFTX},
        {SETTING_GAMEPAD_LSTICK_YM,             TYPE_AXIS_NEG, SDL_CONTROLLER_AXIS_LEFTY},
        {SETTING_GAMEPAD_LSTICK_YP,             TYPE_AXIS_POS, SDL_CONTROLLER_AXIS_LEFTY},
        {SETTING_GAMEPAD_RSTICK_XM,             TYPE_AXIS_NEG, SDL_CONTROLLER_AXIS_RIGHTX},
        {SETTING_GAMEPAD_RSTICK_XP,             TYPE_AXIS_POS, SDL_CONTROLLER_AXIS_RIGHTX},
        {SETTING_GAMEPAD_RSTICK_YM,             TYPE_AXIS_NEG, SDL_CONTROLLER_AXIS_RIGHTY},
        {SETTING_GAMEPAD_RSTICK_YP,             TYPE_AXIS_POS, SDL_CONTROLLER_AXIS_RIGHTY},
        {SETTING_GAMEPAD_LTRIGGER,              TYPE_AXIS_POS, SDL_CONTROLLER_AXIS_TRIGGERLEFT},
        {SETTING_GAMEPAD_RTRIGGER,              TYPE_AXIS_POS, SDL_CONTROLLER_AXIS_TRIGGERRIGHT},
        {SETTING_GAMEPAD_BUTTON_A,              TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_A},
        {SETTING_GAMEPAD_BUTTON_B,              TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_B},
        {SETTING_GAMEPAD_BUTTON_X,              TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_X},
        {SETTING_GAMEPAD_BUTTON_Y,              TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_Y},
        {SETTING_GAMEPAD_BUTTON_BACK,           TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_BACK},
        {SETTING_GAMEPAD_BUTTON_GUIDE,          TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_GUIDE},
        {SETTING_GAMEPAD_BUTTON_START,          TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_START},
        {SETTING_GAMEPAD_BUTTON_LEFT_STICK,     TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_LEFTSTICK},
        {SETTING_GAMEPAD_BUTTON_RIGHT_STICK,    TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_RIGHTSTICK},
        {SETTING_GAMEPAD_BUTTON_LEFT_SHOULDER,  TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_LEFTSHOULDER},
        {SETTING_GAMEPAD_BUTTON_RIGHT_SHOULDER, TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_RIGHTSHOULDER},
        {SETTING_GAMEPAD_BUTTON_DPAD_UP,        TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_DPAD_UP},
        {SETTING_GAMEPAD_BUTTON_DPAD_DOWN,      TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_DPAD_DOWN},
        {SETTING_GAMEPAD_BUTTON_DPAD_LEFT,      TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_DPAD_LEFT},
        {SETTING_GAMEPAD_BUTTON_DPAD_RIGHT,     TYPE_BUTTON,   SDL_CONTROLLER_BUTTON_DPAD_RIGHT}
    };

    // Find correct gamepad info for label, return if none found
    size_t i;
    for (i = 0; i < sizeof(info) / sizeof(info[0]); i++) {
        if (MATCH(info[i].label, label))
            break;
    }
    if (i == sizeof(info) / sizeof(info[0]))
        return;

    // Begin the linked list if none exists
    static GamepadControl *current_gamepad_control = NULL;
    if (current_gamepad_control == NULL) {
        gamepad_controls = malloc(sizeof(GamepadControl));
        current_gamepad_control = gamepad_controls;
    }

    // Add another node to the linked list
    else {
        current_gamepad_control->next = malloc(sizeof(GamepadControl));
        current_gamepad_control = current_gamepad_control->next;
    }

    // Copy the parameters in the struct
    *current_gamepad_control = (GamepadControl) { 
        .type     = info[i].type,
        .index    = info[i].index,
        .label    = info[i].label,
        .repeat   = 0,
        .next     = NULL
    };
    current_gamepad_control->cmd = strdup(cmd);
}

// A function to convert a string percent setting to an int value
void convert_percent_to_int(char *string, int *result, int max_value)
{
    size_t length = strlen(string);
    char tmp[PERCENT_MAX_CHARS];
    copy_string(tmp, string, sizeof(tmp));
    tmp[length - 1] = '\0';
    float percent = (float) atof(tmp);
    if (percent >= 0.0F && percent <= 100.0F)
        *result = (int) ((percent / 100.0F) * (float) max_value);
}

// A function to make sure all settings are in their correct range
void validate_settings(Geometry *geo)
{
    // Reduce number of buttons if they can't all fit on screen
    if (config.icon_size * config.max_buttons > (unsigned int) geo->screen_width) {
        unsigned int i;
        for (i = config.max_buttons; i * config.icon_size > (unsigned int) geo->screen_width && i > 0; i--);
        log_error(
            "Not enough screen space for %i buttons, reducing to %i", 
            config.max_buttons, 
            i
        );
        config.max_buttons = i; 
    }

    if (!config.titles_enabled)
        config.title_padding = 0;

    // Convert % opacity settings to 0-255
    if (config.title_opacity[0] != '\0') {
        int title_opacity = INVALID_PERCENT_VALUE;
        convert_percent_to_int(config.title_opacity, &title_opacity, 255);
        if (title_opacity != INVALID_PERCENT_VALUE)
            config.title_font_color.a = (Uint8) title_opacity;
    }
    if (config.background_overlay_opacity[0] != '\0') {
        int background_overlay_opacity = INVALID_PERCENT_VALUE;
        convert_percent_to_int(config.background_overlay_opacity, &background_overlay_opacity, 255);
        if (background_overlay_opacity != INVALID_PERCENT_VALUE)
            config.background_overlay_color.a = (Uint8) background_overlay_opacity;
    }

    if (config.highlight_fill_opacity[0] != '\0') {
        int highlight_fill_opacity = INVALID_PERCENT_VALUE;
        convert_percent_to_int(config.highlight_fill_opacity, &highlight_fill_opacity, 255);
        if (highlight_fill_opacity != INVALID_PERCENT_VALUE)
            config.highlight_fill_color.a = (Uint8) highlight_fill_opacity;
    }
    if (config.highlight_outline_opacity[0] != '\0') {
        int highlight_outline_opacity = INVALID_PERCENT_VALUE;
        convert_percent_to_int(config.highlight_outline_opacity, &highlight_outline_opacity, 255);
        if (highlight_outline_opacity != INVALID_PERCENT_VALUE)
            config.highlight_outline_color.a = (Uint8) highlight_outline_opacity;
    }
    if (config.scroll_indicator_opacity[0] != '\0') {
        int scroll_indicator_opacity = INVALID_PERCENT_VALUE;
        convert_percent_to_int(config.scroll_indicator_opacity, &scroll_indicator_opacity, 255);
        if (scroll_indicator_opacity != INVALID_PERCENT_VALUE) {
            config.scroll_indicator_fill_color.a = (Uint8) scroll_indicator_opacity;
            config.scroll_indicator_outline_color.a = config.scroll_indicator_fill_color.a;
        }
    }
    if (config.clock_opacity[0] != '\0') {
        int clock_opacity = INVALID_PERCENT_VALUE;
        convert_percent_to_int(config.clock_opacity, &clock_opacity, 255);
        if (clock_opacity != INVALID_PERCENT_VALUE)
            config.clock_font_color.a = (Uint8) clock_opacity;
    }

    // Set default IconSpacing if none is in the config file
    if (config.icon_spacing < 0) {
        int icon_spacing = INVALID_PERCENT_VALUE;
        if (config.icon_spacing_str[0] != '\0')
            convert_percent_to_int(config.icon_spacing_str, &icon_spacing, geo->screen_width);
        if (icon_spacing == INVALID_PERCENT_VALUE)
            convert_percent_to_int(DEFAULT_ICON_SPACING, &icon_spacing, geo->screen_width);
        config.icon_spacing = icon_spacing;
    }
    
    // Convert clock margin setting and check limits
    if (config.clock_margin < 0) {
        int clock_margin = INVALID_PERCENT_VALUE;
        if (config.clock_margin_str[0] != '\0')
            convert_percent_to_int(config.clock_margin_str, &clock_margin, geo->screen_height);
        if (clock_margin == INVALID_PERCENT_VALUE)
            convert_percent_to_int(DEFAULT_CLOCK_MARGIN, &clock_margin, geo->screen_height);
        config.clock_margin = clock_margin;
    }
    int clock_margin_limit = (int) ((float) geo->screen_height*MAX_CLOCK_MARGIN);
    if (config.clock_margin > clock_margin_limit)
        config.clock_margin = clock_margin_limit;

    // Reduce highlight hpadding to prevent overlaps
    if (config.highlight_hpadding > (config.icon_spacing / 2))
        config.highlight_hpadding = config.icon_spacing / 2;

    // Reduce icon spacing and highlight padding if too large to fit onscreen
    unsigned int required_length = calculate_width((int) config.max_buttons,
                                       config.icon_spacing,
                                       config.icon_size,
                                       config.highlight_hpadding
                                   );
    int highlight_hpadding = config.highlight_hpadding;
    int icon_spacing = config.icon_spacing;
    for (int i = 0; i < 100 && required_length > (unsigned int) geo->screen_width; i++) {
        if (highlight_hpadding > 0)
            highlight_hpadding = (highlight_hpadding * 9) / 10;
        if (icon_spacing > 0)
            icon_spacing = (icon_spacing * 9) / 10;
        required_length = calculate_width((int) config.max_buttons,icon_spacing,config.icon_size,highlight_hpadding);
    }
    if (config.highlight_hpadding != highlight_hpadding) {
        log_error("Highlight padding value %i too large to fit screen, shrinking to %i",
            config.highlight_hpadding, 
            highlight_hpadding
        );
        config.highlight_hpadding = highlight_hpadding;
    }
    if (config.icon_spacing != icon_spacing) {
        log_error("Icon spacing value %i too large to fit screen, shrinking to %i",
            config.icon_spacing, 
            icon_spacing
        );
        config.icon_spacing = icon_spacing;
    }

    // Make sure title padding is in valid range
    if (config.title_padding < 0 || config.title_padding > config.icon_size / 2) {
        int title_padding = config.icon_size / 10;
        if (config.title_padding != -1)   // -1 just means "not set in config.ini"
            log_error("Text padding value %i invalid, changing to %i",
                config.title_padding,
                title_padding
            );
        config.title_padding = title_padding;
    }

    // Calculate y margin for buttons from centerline setting string, check limits
    int vcenter = INVALID_PERCENT_VALUE;
    int button_height = config.icon_size + config.title_padding + geo->font_height;
    float f_screen_height = (float) geo->screen_height;
    int lower_limit = (int) (MIN_VCENTER*f_screen_height);
    int upper_limit = (int) (MAX_VCENTER*f_screen_height);

    // Convert percent to int
    if (config.vcenter[0] != '\0')
        convert_percent_to_int(config.vcenter, &vcenter, geo->screen_height);
    if (vcenter == INVALID_PERCENT_VALUE)
        convert_percent_to_int(DEFAULT_VCENTER, &vcenter, geo->screen_height);

    // Check limits, calculate margin
    if (vcenter < lower_limit)
        vcenter = lower_limit;
    else if (vcenter > upper_limit)
        vcenter = upper_limit;
    geo->y_margin = vcenter - button_height / 2;

    // Max highlight outline
    int max_highlight_outline_size = (config.highlight_hpadding < config.highlight_vpadding) 
                                     ? config.highlight_hpadding : config.highlight_vpadding;
    if (config.highlight_outline_size > max_highlight_outline_size)
        config.highlight_outline_size = max_highlight_outline_size;

    // Max scroll indicator outline
    int max_scroll_indicator_outline_size = (int) ((float) geo->screen_height * MAX_SCROLL_INDICATOR_OUTLINE);
    if (config.scroll_indicator_outline_size > max_scroll_indicator_outline_size)
        config.scroll_indicator_outline_size = max_scroll_indicator_outline_size;

    // Don't allow rounded rectangle with outline due to Nanosvg bug
    if (config.highlight_rx && config.highlight_outline_size)
        config.highlight_rx = 0;
}

// A function to retreive menu struct from the linked list via the menu name
Menu *get_menu(const char *menu_name)
{
    for (Menu *menu = config.first_menu; menu != NULL; menu = menu->next) {
        if (MATCH(menu_name, menu->name))
            return menu;
    }
    log_error("Menu '%s' not found in config file", menu_name);
    return NULL;
}

// A function to allocate memory to and initialize a menu struct
Menu *create_menu(const char *menu_name, size_t *num_menus)
{
    Menu *menu = malloc(sizeof(Menu));
    *menu = (Menu) {
        .first_entry = NULL,
        .next = NULL,
        .back = NULL,
        .root_entry = NULL,
        .num_entries = 0,
        .page = 0,
        .highlight_position = 0,
        .rendered = false
    };
    menu->name = strdup(menu_name);
    (*num_menus)++;
    
    return menu;
}

// A function to advance X spaces in the entry linked list (left or right)
Entry *advance_entries(Entry *entry, int spaces, Direction direction)
{
    if (direction == DIRECTION_LEFT) {
        for (int i = 0; i < spaces; i++)
            entry = entry->previous;
    }
    else if (direction == DIRECTION_RIGHT) {
        for (int i = 0; i < spaces; i++)
            entry = entry->next;
    }
    return entry;
}

// A function to dynamically allocate a buffer for and copy a formatted string
void sprintf_alloc(char **buffer, const char *format, ...)
{
    va_list args1, args2;
    va_start(args1, format);
    va_copy(args2, args1);
    
    size_t length = (size_t) vsnprintf(NULL, 0, format, args1);
    if (length) {
        *buffer = malloc(length + 1);
        vsnprintf(*buffer, length + 1, format, args2);
    }
    va_end(args1);
    va_end(args2);
}