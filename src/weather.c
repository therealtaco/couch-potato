// The weather widget. The weather comes from Open-Meteo (open-meteo.com, free, no account needed).
// The program "curl" fetches it in a background thread, so the launcher never waits for the internet.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <strings.h>
#include <ctype.h>
#include <math.h>
#include <SDL.h>
#include <SDL_ttf.h>
#include "launcher.h"
#include "shadow.h"
#include <launcher_config.h>
#include "util.h"
#include "image.h"
#include "debug.h"
#include "lang.h"
#include "rows.h"
#include "weather.h"

extern Config config;
extern Geometry geo;
extern SDL_Renderer *renderer;

#define FONT_SIZE        0.0300F    // fractions of the screen height, like everywhere else
#define ICON_PX          0.0400F
#define ICON_GAP         0.0100F
#define MIN_FONT_SIZE    8
#define RETRY_SECONDS    60         // when the weather could not be fetched
#define MAX_REPLY        65536
#define FETCH_TIMEOUT    10         // seconds

typedef enum {
    ICON_SUN, ICON_MOON, ICON_PARTLY_DAY, ICON_PARTLY_NIGHT, ICON_CLOUD, ICON_FOG, ICON_RAIN, ICON_SNOW, ICON_THUNDER, NUM_WEATHER_ICONS
} WeatherIcon;

// The picture of each kind of weather: 24x24 SVG shapes, drawn here so no image files are needed
#define CLOUD(fill) \
    "<circle cx=\"8\" cy=\"14\" r=\"3.6\" fill=\"" fill "\"/><circle cx=\"12.8\" cy=\"11.4\" r=\"5\" fill=\"" fill "\"/>" \
    "<circle cx=\"17.6\" cy=\"14.4\" r=\"3.6\" fill=\"" fill "\"/><rect x=\"8\" y=\"13\" width=\"9.6\" height=\"5\" fill=\"" fill "\"/>"
#define MOON_SHAPE "<path d=\"M14.5 3 A9.2 9.2 0 1 0 21 14.6 A7.4 7.4 0 0 1 14.5 3 Z\" fill=\"#F4E7A1\"/>"
#define SVG_OPEN "<svg viewBox=\"0 0 24 24\">"
#define SUN_RAYS(c) "<g stroke=\"#FFC83D\" stroke-width=\"1.8\" stroke-linecap=\"round\" fill=\"none\" transform=\"" c "\">" \
    "<line x1=\"12\" y1=\"1.8\" x2=\"12\" y2=\"4\"/><line x1=\"12\" y1=\"20\" x2=\"12\" y2=\"22.2\"/>" \
    "<line x1=\"1.8\" y1=\"12\" x2=\"4\" y2=\"12\"/><line x1=\"20\" y1=\"12\" x2=\"22.2\" y2=\"12\"/>" \
    "<line x1=\"4.8\" y1=\"4.8\" x2=\"6.4\" y2=\"6.4\"/><line x1=\"17.6\" y1=\"17.6\" x2=\"19.2\" y2=\"19.2\"/>" \
    "<line x1=\"4.8\" y1=\"19.2\" x2=\"6.4\" y2=\"17.6\"/><line x1=\"17.6\" y1=\"6.4\" x2=\"19.2\" y2=\"4.8\"/></g>"

static const char *const ICON_SVG[NUM_WEATHER_ICONS] = {
    // sun
    SVG_OPEN "<circle cx=\"12\" cy=\"12\" r=\"4.8\" fill=\"#FFC83D\"/>" SUN_RAYS("") "</svg>",
    // moon
    SVG_OPEN MOON_SHAPE "</svg>",
    // sun behind a cloud
    SVG_OPEN "<circle cx=\"9\" cy=\"9\" r=\"3.6\" fill=\"#FFC83D\"/>" SUN_RAYS("translate(9 9) scale(0.6) translate(-12 -12)")
    "<g transform=\"translate(2.4 4.2) scale(0.84)\">" CLOUD("#E8EEF5") "</g></svg>",
    // moon behind a cloud
    SVG_OPEN "<path d=\"M10.5 1.8 A6.2 6.2 0 1 0 15.6 9.6 A5 5 0 0 1 10.5 1.8 Z\" fill=\"#F4E7A1\"/>"
    "<g transform=\"translate(2.4 4.2) scale(0.84)\">" CLOUD("#C9D3E0") "</g></svg>",
    // cloud
    SVG_OPEN "<g transform=\"translate(0 -0.5)\">" CLOUD("#E8EEF5") "</g></svg>",
    // fog
    SVG_OPEN "<g transform=\"translate(0 -3.2)\">" CLOUD("#C9D3E0") "</g>"
    "<g stroke=\"#C9D3E0\" stroke-width=\"1.8\" stroke-linecap=\"round\"><line x1=\"5\" y1=\"17.2\" x2=\"19\" y2=\"17.2\"/><line x1=\"8\" y1=\"20.6\" x2=\"21\" y2=\"20.6\"/></g></svg>",
    // rain
    SVG_OPEN "<g transform=\"translate(0 -3.4)\">" CLOUD("#C9D3E0") "</g>"
    "<g stroke=\"#4FB3FF\" stroke-width=\"1.9\" stroke-linecap=\"round\"><line x1=\"8\" y1=\"16.4\" x2=\"6.8\" y2=\"20\"/><line x1=\"12.6\" y1=\"16.4\" x2=\"11.4\" y2=\"20\"/>"
    "<line x1=\"17.2\" y1=\"16.4\" x2=\"16\" y2=\"20\"/></g></svg>",
    // snow
    SVG_OPEN "<g transform=\"translate(0 -3.4)\">" CLOUD("#C9D3E0") "</g>"
    "<g fill=\"#FFFFFF\"><circle cx=\"7.6\" cy=\"17.6\" r=\"1.4\"/><circle cx=\"12.2\" cy=\"20\" r=\"1.4\"/><circle cx=\"16.8\" cy=\"17.6\" r=\"1.4\"/></g></svg>",
    // thunderstorm
    SVG_OPEN "<g transform=\"translate(0 -3.6)\">" CLOUD("#9FAABB") "</g>"
    "<path d=\"M13.4 12.6 L8.6 18.6 H12 L10.8 23 L16.2 16.6 H12.8 Z\" fill=\"#FFD54A\"/></svg>"
};

// What the background thread found
typedef struct {
    double celsius;
    int code;               // the WMO weather code, see weather_icon_for()
    bool is_day;
} Reading;

static SDL_mutex *lock = NULL;
static bool fetching = false;          // a thread is working (guarded by lock)
static bool have_result = false;       // a new reading is waiting to be picked up (guarded by lock)
static bool fetch_failed = false;      // (guarded by lock)
static Reading pending;                // (guarded by lock)
static double lat = 0.0, lon = 0.0;    // where, once the place name has been looked up (only the thread uses these, one at a time)
static bool have_place = false;

static bool have_reading = false;      // the main thread's copy
static Reading reading;
static Uint32 next_fetch = 0;          // when to fetch again
static bool ever_started = false;

static SDL_Texture *icon_texture = NULL;
static WeatherIcon icon_kind = NUM_WEATHER_ICONS;
static SDL_Rect icon_rect;
static SDL_Texture *text_texture = NULL;
static SDL_Rect text_rect;
static TextInfo text_info;
static SDL_Color text_color = { 0xFF, 0xFF, 0xFF, 0xFF };
static int top_y = 0;
static int icon_size = 0;
static int cap_center = 0;          // see weather_init()

static int px(float fraction)
{
    return (int) (fraction * (float) geo.screen_height + 0.5F);
}

// ---- reading what Open-Meteo sends (JSON, picked apart by hand: only a few values are needed) ----

// Find "key": in the text. Returns a pointer to what follows the colon, or NULL.
static const char *json_find(const char *text, const char *key)
{
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\":", key);
    const char *at = strstr(text, pattern);
    if (at == NULL)
        return NULL;
    at += strlen(pattern);
    while (*at == ' ')
        at++;
    return at;
}

static bool json_number(const char *text, const char *key, double *out)
{
    const char *at = json_find(text, key);
    if (at == NULL)
        return false;
    char *end = NULL;
    double value = strtod(at, &end);
    if (end == at)
        return false;
    *out = value;
    return true;
}

static bool json_string(const char *text, const char *key, char *out, size_t size)
{
    const char *at = json_find(text, key);
    if (at == NULL || *at != '"')
        return false;
    at++;
    size_t n = 0;
    while (*at != '\0' && *at != '"' && n + 1 < size) {
        if (*at == '\\' && at[1] != '\0')
            at++;
        out[n++] = *at++;
    }
    out[n] = '\0';
    return true;
}

// Which picture goes with a WMO weather code (the numbers Open-Meteo uses)
static WeatherIcon weather_icon_for(int code, bool is_day)
{
    if (code == 0 || code == 1)
        return is_day ? ICON_SUN : ICON_MOON;
    if (code == 2)
        return is_day ? ICON_PARTLY_DAY : ICON_PARTLY_NIGHT;
    if (code == 3)
        return ICON_CLOUD;
    if (code == 45 || code == 48)
        return ICON_FOG;
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82))
        return ICON_RAIN;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86)
        return ICON_SNOW;
    if (code >= 95 && code <= 99)
        return ICON_THUNDER;
    return ICON_CLOUD;
}

static bool parse_forecast(const char *json, Reading *out)
{
    const char *current = strstr(json, "\"current\":{");     // (not "current_units")
    if (current == NULL)
        return false;
    double temperature, code, day = 1;
    if (!json_number(current, "temperature_2m", &temperature) || !json_number(current, "weather_code", &code))
        return false;
    json_number(current, "is_day", &day);
    out->celsius = temperature;
    out->code = (int) code;
    out->is_day = day != 0;
    return true;
}

static const struct { const char *abbreviation; const char *name; } US_STATES[] = {
    {"AL","Alabama"},{"AK","Alaska"},{"AZ","Arizona"},{"AR","Arkansas"},{"CA","California"},{"CO","Colorado"},{"CT","Connecticut"},
    {"DE","Delaware"},{"FL","Florida"},{"GA","Georgia"},{"HI","Hawaii"},{"ID","Idaho"},{"IL","Illinois"},{"IN","Indiana"},{"IA","Iowa"},
    {"KS","Kansas"},{"KY","Kentucky"},{"LA","Louisiana"},{"ME","Maine"},{"MD","Maryland"},{"MA","Massachusetts"},{"MI","Michigan"},
    {"MN","Minnesota"},{"MS","Mississippi"},{"MO","Missouri"},{"MT","Montana"},{"NE","Nebraska"},{"NV","Nevada"},{"NH","New Hampshire"},
    {"NJ","New Jersey"},{"NM","New Mexico"},{"NY","New York"},{"NC","North Carolina"},{"ND","North Dakota"},{"OH","Ohio"},{"OK","Oklahoma"},
    {"OR","Oregon"},{"PA","Pennsylvania"},{"RI","Rhode Island"},{"SC","South Carolina"},{"SD","South Dakota"},{"TN","Tennessee"},{"TX","Texas"},
    {"UT","Utah"},{"VT","Vermont"},{"VA","Virginia"},{"WA","Washington"},{"WV","West Virginia"},{"WI","Wisconsin"},{"WY","Wyoming"}
};

static bool contains_nocase(const char *text, const char *part)
{
    size_t n = strlen(part);
    if (n == 0)
        return true;
    for (; *text != '\0'; text++) {
        if (!strncasecmp(text, part, n))
            return true;
    }
    return false;
}

// Does one part of the written location ("Iowa", "IA", "USA", "United Kingdom") describe this result?
static bool part_matches(const char *part, const char *admin1, const char *admin2, const char *country, const char *code)
{
    char wanted[96];
    snprintf(wanted, sizeof(wanted), "%s", part);
    if (strlen(wanted) == 2) {
        for (size_t i = 0; i < sizeof(US_STATES) / sizeof(US_STATES[0]); i++) {
            if (!strcasecmp(wanted, US_STATES[i].abbreviation) && !strcasecmp(code, "US")) {
                snprintf(wanted, sizeof(wanted), "%s", US_STATES[i].name);
                break;
            }
        }
    }
    static const struct { const char *written; const char *code; } COUNTRY_NAMES[] = {
        {"USA", "US"}, {"U.S.A.", "US"}, {"U.S.", "US"}, {"America", "US"}, {"United States of America", "US"}, {"UK", "GB"},
        {"Great Britain", "GB"}, {"England", "GB"}, {"Scotland", "GB"}, {"Wales", "GB"}
    };
    for (size_t i = 0; i < sizeof(COUNTRY_NAMES) / sizeof(COUNTRY_NAMES[0]); i++) {
        if (!strcasecmp(wanted, COUNTRY_NAMES[i].written) && !strcasecmp(code, COUNTRY_NAMES[i].code))
            return true;
    }
    return !strcasecmp(wanted, code) || !strcasecmp(wanted, country) || !strcasecmp(wanted, admin1) || !strcasecmp(wanted, admin2) ||
        (strlen(wanted) >= 4 && (contains_nocase(admin1, wanted) || contains_nocase(country, wanted) || contains_nocase(admin2, wanted)));
}

// Choose the right place from the geocoding answer. "Springfield, Illinois, USA" asks for the Springfield
// whose state and country match the parts after the first comma (each part may be a state, county, country or
// country code). The result that matches the most parts wins; with no parts, or no match, the first result is used.
static bool pick_place(const char *json, const char *filter, double *out_lat, double *out_lon)
{
    char parts[4][96];
    int num_parts = 0;
    char copy_of_filter[256];
    snprintf(copy_of_filter, sizeof(copy_of_filter), "%s", filter);
    for (char *piece = strtok(copy_of_filter, ","); piece != NULL && num_parts < 4; piece = strtok(NULL, ",")) {
        while (*piece == ' ')
            piece++;
        size_t n = strlen(piece);
        while (n > 0 && piece[n - 1] == ' ')
            piece[--n] = '\0';
        if (n > 0)
            snprintf(parts[num_parts++], sizeof(parts[0]), "%s", piece);
    }

    bool found = false;
    int best_score = -1;
    const char *chunk = strstr(json, "{\"id\":");
    while (chunk != NULL) {
        const char *next = strstr(chunk + 1, "{\"id\":");
        size_t length = next != NULL ? (size_t) (next - chunk) : strlen(chunk);
        char *copy = malloc(length + 1);
        if (copy == NULL)
            return false;
        memcpy(copy, chunk, length);
        copy[length] = '\0';

        double place_lat, place_lon;
        if (json_number(copy, "latitude", &place_lat) && json_number(copy, "longitude", &place_lon)) {
            char admin1[96] = "", admin2[96] = "", country[96] = "", code[8] = "";
            json_string(copy, "admin1", admin1, sizeof(admin1));
            json_string(copy, "admin2", admin2, sizeof(admin2));
            json_string(copy, "country", country, sizeof(country));
            json_string(copy, "country_code", code, sizeof(code));
            int score = 0;
            for (int i = 0; i < num_parts; i++) {
                if (part_matches(parts[i], admin1, admin2, country, code))
                    score++;
            }
            if (score > best_score) {           // (the first of equal results stays: they come biggest first)
                best_score = score;
                *out_lat = place_lat;
                *out_lon = place_lon;
                found = true;
            }
        }
        free(copy);
        if (found && best_score == num_parts)
            return true;
        chunk = next;
    }
    return found;
}

// "41.97, -91.67" -> the numbers. Anything else is a place name.
static bool parse_coordinates(const char *text, double *out_lat, double *out_lon)
{
    char *end = NULL;
    double a = strtod(text, &end);
    if (end == text)
        return false;
    while (*end == ' ')
        end++;
    if (*end != ',')
        return false;
    end++;
    char *end2 = NULL;
    double b = strtod(end, &end2);
    if (end2 == end)
        return false;
    while (*end2 == ' ')
        end2++;
    if (*end2 != '\0' || a < -90 || a > 90 || b < -180 || b > 180)
        return false;
    *out_lat = a;
    *out_lon = b;
    return true;
}

static void url_encode(const char *text, char *out, size_t size)
{
    size_t n = 0;
    for (; *text != '\0' && n + 4 < size; text++) {
        unsigned char c = (unsigned char) *text;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
            out[n++] = (char) c;
        else
            n += (size_t) snprintf(out + n, size - n, "%%%02X", c);
    }
    out[n] = '\0';
}

// ---- fetching ----

// Run curl on an address (which only has safe characters in it) and return what it printed, or NULL
static char *download(const char *url)
{
    char command[1024];
    snprintf(command, sizeof(command), "curl -s -f -m %i -A couch-potato '%s' 2>/dev/null", FETCH_TIMEOUT, url);
    FILE *pipe = popen(command, "r");
    if (pipe == NULL)
        return NULL;
    char *reply = malloc(MAX_REPLY);
    size_t length = 0;
    if (reply != NULL) {
        size_t got;
        while (length < MAX_REPLY - 1 && (got = fread(reply + length, 1, MAX_REPLY - 1 - length, pipe)) > 0)
            length += got;
        reply[length] = '\0';
    }
    int status = pclose(pipe);
    if (reply != NULL && (status != 0 || length == 0)) {
        free(reply);
        return NULL;
    }
    return reply;
}

static bool find_place(void)
{
    const char *location = config.weather_location;
    if (location == NULL || location[0] == '\0')
        return false;
    if (parse_coordinates(location, &lat, &lon))
        return true;

    char name[128];
    snprintf(name, sizeof(name), "%s", location);
    char *comma = strchr(name, ',');
    char filter[96] = "";
    if (comma != NULL) {
        *comma = '\0';
        const char *rest = comma + 1;
        while (*rest == ' ')
            rest++;
        snprintf(filter, sizeof(filter), "%s", rest);
        size_t n = strlen(filter);
        while (n > 0 && filter[n - 1] == ' ')
            filter[--n] = '\0';
    }
    size_t n = strlen(name);
    while (n > 0 && name[n - 1] == ' ')
        name[--n] = '\0';

    char encoded[256];
    url_encode(name, encoded, sizeof(encoded));
    char url[512];
    snprintf(url, sizeof(url), "https://geocoding-api.open-meteo.com/v1/search?name=%s&count=10&language=en&format=json", encoded);
    char *reply = download(url);
    if (reply == NULL)
        return false;
    bool found = pick_place(reply, filter, &lat, &lon);
    free(reply);
    if (!found)
        log_error("Weather: the place '%s' was not found. Try a bigger nearby town, or write the coordinates like 41.97,-91.67", location);
    return found;
}

static int fetch_thread(void *unused)
{
    (void) unused;
    Reading result = { 0.0, 0, true };
    bool ok = false;
    if (!have_place)
        have_place = find_place();
    if (have_place) {
        char url[512];
        snprintf(url, sizeof(url), "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m,weather_code,is_day",
            lat, lon);
        char *reply = download(url);
        if (reply != NULL) {
            ok = parse_forecast(reply, &result);
            free(reply);
        }
    }
    if (!ok)
        log_debug("Weather: could not get the weather (no internet, or curl is not installed). Trying again later");
    SDL_LockMutex(lock);
    if (ok) {
        pending = result;
        have_result = true;
    }
    fetch_failed = !ok;
    fetching = false;
    SDL_UnlockMutex(lock);
    return 0;
}

static void start_fetch(void)
{
    SDL_LockMutex(lock);
    fetching = true;
    SDL_UnlockMutex(lock);
    SDL_Thread *thread = SDL_CreateThread(fetch_thread, "Weather", NULL);
    if (thread == NULL) {
        SDL_LockMutex(lock);
        fetching = false;
        SDL_UnlockMutex(lock);
        return;
    }
    SDL_DetachThread(thread);
}

// ---- drawing ----

static void build_text(void)
{
    if (text_texture != NULL) {
        SDL_DestroyTexture(text_texture);
        text_texture = NULL;
    }
    if (!have_reading)
        return;
    double value = config.weather_fahrenheit ? reading.celsius * 9.0 / 5.0 + 32.0 : reading.celsius;
    char text[32];
    snprintf(text, sizeof(text), "%ld\xC2\xB0%s", lround(value), config.weather_fahrenheit ? "F" : "C");     // 38°F
    text_color = config.text_color;
    text_texture = render_text_texture(text, &text_info, &text_rect, NULL);
}

static void build_icon(void)
{
    if (!have_reading)
        return;
    WeatherIcon kind = weather_icon_for(reading.code, reading.is_day);
    if (kind == icon_kind && icon_texture != NULL)
        return;
    if (icon_texture != NULL) {
        SDL_DestroyTexture(icon_texture);
        icon_texture = NULL;
    }
    char *svg = strdup(ICON_SVG[kind]);      // the SVG parser edits the text it is given
    if (svg == NULL)
        return;
    icon_texture = rasterize_svg(svg, icon_size, icon_size, &icon_rect);
    free(svg);
    icon_kind = kind;
}

void weather_init(void)
{
    float scale = (float) config.weather_size_pct / 100.0F;
    icon_size = px(ICON_PX * scale);
    int font_size = px(FONT_SIZE * scale);
    text_color = config.text_color;
    text_info = (TextInfo) {
        .font = NULL,
        .font_size = font_size < MIN_FONT_SIZE ? MIN_FONT_SIZE : font_size,
        .font_path = &config.title_font_path,
        .color = &text_color,
        .shadow = false,
        .shadow_color = NULL,
        .max_width = geo.screen_width,
        .oversize_mode = OVERSIZE_NONE
    };
    load_font(&text_info, FILENAME_DEFAULT_FONT);
    // Where the middle of the capital letters and digits is, measured down from the top of the text picture.
    // The text is lined up by that, not by the picture's own middle, so it looks centered next to the icon.
    cap_center = text_info.font_size / 2;
    if (text_info.font != NULL) {
        int min_x, max_x, min_y, max_y, advance;
        int ascent = TTF_FontAscent(text_info.font);
        if (TTF_GlyphMetrics(text_info.font, 'H', &min_x, &max_x, &min_y, &max_y, &advance) == 0)
            cap_center = ascent - max_y / 2;
        else
            cap_center = ascent * 6 / 10;
    }
    if (config.weather_location == NULL || config.weather_location[0] == '\0') {
        if (config.weather_location != NULL)
            log_error("There is no Location in the [Weather] section of config.ini, so the weather is not shown");
        else
            log_debug("Weather: no Location set in config.ini, so it is not shown");
        return;
    }
    lock = SDL_CreateMutex();
    if (lock == NULL)
        return;
    next_fetch = SDL_GetTicks();
    ever_started = true;
}

void weather_free(void)
{
    // A fetch that is still running is left to finish by itself; it only uses its own memory
    if (icon_texture != NULL)
        SDL_DestroyTexture(icon_texture);
    if (text_texture != NULL)
        SDL_DestroyTexture(text_texture);
    icon_texture = NULL;
    text_texture = NULL;
}

bool weather_enabled(void)
{
    return config.weather_enabled && ever_started;
}

bool weather_on_right(void)
{
    return config.weather_side == ALIGNMENT_RIGHT;
}

void weather_set_top(int y)
{
    top_y = y;
}

int weather_height(void)
{
    return weather_enabled() ? icon_size : 0;
}

void weather_apply_settings(void)
{
    build_text();
}

void weather_draw(void)
{
    if (!weather_enabled())
        return;

    Uint32 now = SDL_GetTicks();
    SDL_LockMutex(lock);
    bool busy = fetching;
    if (have_result) {
        reading = pending;
        have_result = false;
        have_reading = true;
        next_fetch = now + (Uint32) config.weather_refresh_minutes * 60000U;
        SDL_UnlockMutex(lock);
        build_icon();
        build_text();
    }
    else {
        if (fetch_failed && !busy) {
            fetch_failed = false;
            next_fetch = now + RETRY_SECONDS * 1000U;       // try again soon
        }
        SDL_UnlockMutex(lock);
    }
    if (!busy && (Sint32) (now - next_fetch) >= 0)
        start_fetch();

    if (!have_reading || icon_texture == NULL || text_texture == NULL)
        return;

    int gap = px(ICON_GAP);
    int width = icon_rect.w + gap + text_rect.w;
    int margin = (int) (LAYOUT_SIDE_MARGIN * (float) geo.screen_width + 0.5F);
    int x = config.weather_side == ALIGNMENT_RIGHT ? geo.screen_width - margin - width : margin;
    int height = icon_size;
    SDL_Rect icon = { x, top_y + (height - icon_rect.h) / 2, icon_rect.w, icon_rect.h };
    SDL_Rect text = { x + icon_rect.w + gap, top_y + height / 2 - cap_center, text_rect.w, text_rect.h };
    shadow_draw(icon_texture, NULL, &icon, &config.shadow_weather);
    shadow_draw(text_texture, NULL, &text, &config.shadow_weather);
    SDL_RenderCopy(renderer, icon_texture, NULL, &icon);
    SDL_RenderCopy(renderer, text_texture, NULL, &text);
}
