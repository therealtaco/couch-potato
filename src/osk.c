// On-screen keyboard for game controllers
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <SDL.h>
#include <SDL_ttf.h>
#include "launcher.h"
#include <launcher_config.h>
#include "image.h"
#include "util.h"
#include "lang.h"
#include "rows.h"
#include "osk.h"
#include "sound.h"

#define MIN_FONT_SIZE       8

extern Config config;
extern Geometry geo;
extern SDL_Renderer *renderer;

// The keyboard is a dark card in the middle of the bottom of the screen: a grid of letters, a row of function keys and a row
// with Done. Sizes are fractions of the screen height (the width: of the screen width).
#define OSK_WIDTH_FRACTION  0.66F
#define OSK_BOTTOM          0.045F      // space between the card and the bottom edge of the screen
#define OSK_RADIUS          0.014F
#define OSK_SIDE            0.026F      // space left and right of the keys
#define OSK_TOP_PAD         0.022F
#define OSK_BOTTOM_PAD      0.026F
#define OSK_KEY_HEIGHT      0.058F      // the letter keys
#define OSK_FN_HEIGHT       0.052F      // the function keys (shift, space ...) are a little slimmer
#define OSK_KEY_GAP         0.0060F
#define OSK_FONT_KEY        0.036F
#define OSK_FONT_FN         0.026F
#define OSK_FONT_CORNER     0.0155F     // the small button names in the corner of a key (LB, RB, X ...)
#define OSK_BORDER          0.0030F
#define OSK_ICON            0.030F

#define NUM_ROWS            6
#define NUM_COLS            11
#define MAX_LABELS          192
// Colors: a near-black card, gray function keys, white letters
#define COLOR_BOARD         { 0x16, 0x17, 0x1A, 0xFF }
#define COLOR_FN_KEY        { 0x32, 0x33, 0x37, 0xFF }
#define COLOR_FOCUS_KEY     { 0x4A, 0x4B, 0x50, 0xFF }
#define BOARD_ALPHA         248

typedef enum { KEY_CHAR, KEY_SHIFT, KEY_DEL, KEY_ABC, KEY_SYMBOLS, KEY_SPACE, KEY_DONE } KeyKind;

typedef struct {
    KeyKind kind;
    char text[24];       // what the key types (and shows)
    int weight;          // how many columns wide
} Key;

typedef struct {
    char text[24];
    bool small;          // drawn with the small font (the button names in the corner of a key)
    bool fn;             // a function key's label (a smaller font than a letter)
    SDL_Texture *texture;
    SDL_Rect rect;
} Label;

// The letters page and the symbols page: the first four rows are 11 keys each
static const char *letter_rows[4] = { "1234567890@", "qwertyuiop_", "asdfghjkl'-", "zxcvbnm,.?!" };
static const char *symbol_rows[4] = { "1234567890@", "#$&*()+=~|^", "[]{}<>\\`/%;", "-_\",.?'!:/=" };

// The two bottom rows have wide keys: where each starts (in columns) and how wide it is
static const int fn_start[5]  = { 0, 1, 3, 5, 9 };     // row 4: Shift, ABC, @#:, Space, Delete
static const int fn_weight[5] = { 1, 2, 2, 4, 2 };
#define DONE_START  0                                   // row 5: Done, as wide as the keyboard
#define DONE_WEIGHT NUM_COLS

static bool pad_input = false;
static bool shown = false;
static int page = 0;                   // 0 letters, 1 symbols
static bool shift = false;
static int cur_row = 1, cur_col = 0;

static bool prev_button[5];
static bool armed[5];
static int hold_x = 0;

static TextInfo key_info, fn_info, corner_info;
static SDL_Color text_color;
static Label labels[MAX_LABELS];
static int num_labels = 0;
static SDL_Texture *board_bg, *board_line;
static SDL_Texture *key_fill[NUM_COLS + 1][2], *key_focus_fill[NUM_COLS + 1][2], *key_outline[NUM_COLS + 1][2];     // [weight][0 letter key, 1 function key]
static SDL_Texture *icon_shift, *icon_shift_lit, *icon_delete;
static SDL_Rect icon_shift_rect, icon_delete_rect;
static SDL_Rect board_rect;
static bool built = false;

static int px(float fraction)
{
    return (int) (fraction * (float) geo.screen_height + 0.5F);
}

static void init_text_info(TextInfo *info, int font_size, int max_width, ModeOversize oversize)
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
        .oversize_mode = oversize
    };
    load_font(info, FILENAME_DEFAULT_FONT);
}

// ---- the keys ----

static int row_size(int row)
{
    return row < 4 ? NUM_COLS : row == 4 ? 5 : 1;
}

// What is at one place of the keyboard right now
static Key key_at(int row, int col)
{
    Key key = { KEY_CHAR, "", 1 };
    if (row < 4) {
        const char *src = page == 0 ? letter_rows[row] : symbol_rows[row];
        key.text[0] = src[col];
    }
    else if (row == 4) {
        key.weight = fn_weight[col];
        switch (col) {
            case 0:
                key.kind = KEY_SHIFT;
                snprintf(key.text, sizeof key.text, "%s", tr("Shift"));
                break;
            case 1:
                key.kind = KEY_ABC;
                snprintf(key.text, sizeof key.text, "%s", "ABC");
                break;
            case 2:
                key.kind = KEY_SYMBOLS;
                snprintf(key.text, sizeof key.text, "%s", "@#:");
                break;
            case 3:
                key.kind = KEY_SPACE;
                snprintf(key.text, sizeof key.text, "%s", tr("Space"));
                break;
            default:
                key.kind = KEY_DEL;
                snprintf(key.text, sizeof key.text, "%s", tr("Del"));
                break;
        }
    }
    else {
        key.kind = KEY_DONE;
        key.weight = DONE_WEIGHT;
        snprintf(key.text, sizeof key.text, "%s", tr("Done"));
    }
    if (key.kind == KEY_CHAR && page == 0 && shift && key.text[0] >= 'a' && key.text[0] <= 'z')
        key.text[0] = (char) (key.text[0] - 'a' + 'A');
    return key;
}

// The first column a key covers
static int first_col(int row, int col)
{
    if (row < 4)
        return col;
    return row == 4 ? fn_start[col] : DONE_START;
}

// The middle of a key as a number of columns from the left edge of the keyboard
static float key_center(int row, int col)
{
    Key key = key_at(row, col);
    return (float) first_col(row, col) + (float) key.weight / 2.0F;
}

// ---- what the keys do ----

static void emit(const char *text)
{
    if (rows_renaming())
        rows_rename_text(text);
    else
        rows_search_text(text);
}

static void press_delete(void)
{
    if (rows_renaming())
        rows_rename_key(SDLK_BACKSPACE);
    else if (rows_search_has_text())
        rows_search_backspace();                // (with nothing typed this would close the search, so it is skipped)
}

static void press_done(void)
{
    if (rows_renaming())
        rows_rename_key(SDLK_RETURN);
    else
        rows_apps_move(0, 1);                   // on to the results (stays here if there are none)
}

// B / Esc: with something typed, go on to the results (so there is always a way off the keyboard);
// with nothing typed, or no results, leave the search.
static void press_cancel(void)
{
    if (rows_renaming()) {
        rows_rename_key(SDLK_ESCAPE);
        return;
    }
    if (rows_search_has_text()) {
        rows_apps_move(0, 1);
        if (!rows_search_on_box())
            return;                             // now on the results
    }
    rows_apps_back();
}

static void toggle_shift(void)
{
    if (page == 0)
        shift = !shift;
}

static void toggle_symbols(void)
{
    page = 1 - page;
    shift = false;
}

static void press_selected(void)
{
    Key key = key_at(cur_row, cur_col);
    switch (key.kind) {
        case KEY_CHAR:
            emit(key.text);
            shift = false;
            break;
        case KEY_SHIFT:
            toggle_shift();
            break;
        case KEY_DEL:
            press_delete();
            break;
        case KEY_ABC:
            page = 0;
            break;
        case KEY_SYMBOLS:
            page = 1;
            shift = false;
            break;
        case KEY_SPACE:
            emit(" ");
            break;
        case KEY_DONE:
            press_done();
            break;
    }
}

static void move_cursor_inner(int dx, int dy);

static void move_cursor(int dx, int dy)
{
    int row = cur_row, col = cur_col;
    move_cursor_inner(dx, dy);
    if (row != cur_row || col != cur_col)
        sound_navigate();
}

static void move_cursor_inner(int dx, int dy)
{
    if (dx != 0) {
        // Left and right go from key to key. On the bottom row the wide keys count as one.
        int col = cur_col + dx;
        if (col >= 0 && col < row_size(cur_row))
            cur_col = col;
        return;
    }
    int row = cur_row + dy;
    if (row < 0)
        return;
    if (row >= NUM_ROWS) {
        if (!rows_renaming())
            rows_apps_move(0, 1);               // below the keyboard: the search results
        return;
    }
    if (cur_row == 5 && row == 4) {                 // up from Done: Space, the biggest key
        cur_row = 4;
        cur_col = 3;
        return;
    }
    // The key in the new row whose middle is closest to where we are
    float here = key_center(cur_row, cur_col);
    int best = 0;
    float best_distance = 1000.0F;
    for (int c = 0; c < row_size(row); c++) {
        float d = key_center(row, c) - here;
        if (d < 0)
            d = -d;
        if (d < best_distance) {
            best_distance = d;
            best = c;
        }
    }
    cur_row = row;
    cur_col = best;
}

// ---- the interface to the launcher ----

void osk_note_input(bool from_pad)
{
    pad_input = from_pad;
}

bool osk_active(void)
{
    if (config.osk_mode == OSK_NEVER)
        return false;
    if (config.osk_mode == OSK_AUTO && !pad_input)
        return false;
    return rows_renaming() || rows_search_on_box();
}

void osk_update(void)
{
    bool visible = osk_active();
    if (visible && !shown) {
        page = 0;
        shift = false;
        cur_row = 1;
        cur_col = 0;
    }
    shown = visible;
}

bool osk_command(const char *cmd)
{
    if (cmd == NULL || !osk_active())
        return false;
    if (!strcmp(cmd, SCMD_LEFT))
        move_cursor(-1, 0);
    else if (!strcmp(cmd, SCMD_RIGHT))
        move_cursor(1, 0);
    else if (!strcmp(cmd, SCMD_UP))
        move_cursor(0, -1);
    else if (!strcmp(cmd, SCMD_DOWN))
        move_cursor(0, 1);
    else if (!strcmp(cmd, SCMD_SELECT))
        press_selected();
    else if (!strcmp(cmd, SCMD_BACK))
        press_cancel();
    // Every other command is ignored while the keyboard is up, so that a button
    // you press to type can't also open the settings or quit the launcher.
    return true;
}

// Keys from a real keyboard (or a remote that acts like one) while the keyboard is up (OnScreenKeyboard=Always).
// Letters still arrive as typed text, and Backspace deletes as usual, so only the moving keys are used here.
bool osk_key(int keycode)
{
    if (!osk_active())
        return false;
    switch (keycode) {
        case SDLK_LEFT:
            return osk_command(SCMD_LEFT);
        case SDLK_RIGHT:
            return osk_command(SCMD_RIGHT);
        case SDLK_UP:
            return osk_command(SCMD_UP);
        case SDLK_DOWN:
            return osk_command(SCMD_DOWN);
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            return osk_command(SCMD_SELECT);
        case SDLK_ESCAPE:
            return osk_command(SCMD_BACK);
        case SDLK_TAB:                              // Tab: on to the results (or Done when renaming)
            if (rows_renaming())
                return false;
            press_done();
            return true;
        default:
            return false;
    }
}

// X = delete (it repeats when held), Y = space, Start = done, LB = shift, RB = 123/abc.
// A press that begins while the keyboard is not up (the press that opened it) is ignored until the button is let go.
void osk_buttons(bool x, bool y, bool start, bool lb, bool rb)
{
    bool now[5] = { x, y, start, lb, rb };
    bool visible = osk_active();
    bool fire[5] = { false, false, false, false, false };
    for (int i = 0; i < 5; i++) {
        if (!now[i]) {
            armed[i] = true;
            if (i == 0)
                hold_x = 0;
        }
        else if (!prev_button[i] && !visible)
            armed[i] = false;
        if (now[i] && armed[i] && visible) {
            if (!prev_button[i])
                fire[i] = true;
            else if (i == 0) {
                hold_x++;
                if (hold_x >= 30 && (hold_x - 30) % 4 == 0)
                    fire[i] = true;
            }
        }
        prev_button[i] = now[i];
    }
    if (fire[0])
        press_delete();
    if (fire[1])
        emit(" ");
    if (fire[2])
        press_done();
    if (fire[3])
        toggle_shift();
    if (fire[4])
        toggle_symbols();
}

// ---- drawing ----

static void destroy_texture(SDL_Texture **texture)
{
    if (*texture != NULL)
        SDL_DestroyTexture(*texture);
    *texture = NULL;
}

static Label *get_label(const char *text, bool small, bool fn)
{
    for (int i = 0; i < num_labels; i++)
        if (!strcmp(labels[i].text, text) && labels[i].small == small && labels[i].fn == fn)
            return &labels[i];
    if (num_labels >= MAX_LABELS)
        return NULL;
    Label *label = &labels[num_labels++];
    snprintf(label->text, sizeof label->text, "%s", text);
    label->small = small;
    label->fn = fn;
    label->texture = render_text_texture(text, small ? &corner_info : fn ? &fn_info : &key_info, &label->rect, NULL);
    return label;
}

// The key width for a key that is `weight` columns wide
static int key_width(int weight, int column_width, int gap)
{
    return weight * column_width + (weight - 1) * gap;
}

// The card is centered; the keys fill it, leaving a margin on each side
static int board_width(void)
{
    return (int) (OSK_WIDTH_FRACTION * (float) geo.screen_width);
}

static int grid_width(void)
{
    return board_width() - 2 * px(OSK_SIDE);
}

static int column_width(void)
{
    return (grid_width() - (NUM_COLS - 1) * px(OSK_KEY_GAP)) / NUM_COLS;
}

static int row_height(int row)
{
    return row < 4 ? px(OSK_KEY_HEIGHT) : px(OSK_FN_HEIGHT);
}

static SDL_Texture *make_icon(const char *svg_text, int size, SDL_Rect *rect)
{
    char *svg = strdup(svg_text);       // the SVG parser edits the text it is given
    if (svg == NULL)
        return NULL;
    SDL_Texture *texture = rasterize_svg(svg, size, size, rect);
    free(svg);
    return texture;
}

static void build(void)
{
    if (built)
        return;
    built = true;
    int gap = px(OSK_KEY_GAP);
    int column = column_width();
    init_text_info(&key_info, px(OSK_FONT_KEY), column * 2, OVERSIZE_SHRINK);
    init_text_info(&fn_info, px(OSK_FONT_FN), column * 4, OVERSIZE_SHRINK);
    init_text_info(&corner_info, px(OSK_FONT_CORNER), column * 2, OVERSIZE_SHRINK);

    // The card: centered, standing a little above the bottom edge
    int keys_h = 4 * px(OSK_KEY_HEIGHT) + 2 * px(OSK_FN_HEIGHT) + (NUM_ROWS - 1) * gap;
    board_rect.w = board_width();
    board_rect.h = px(OSK_TOP_PAD) + keys_h + px(OSK_BOTTOM_PAD);
    board_rect.x = (geo.screen_width - board_rect.w) / 2;
    board_rect.y = geo.screen_height - px(OSK_BOTTOM) - board_rect.h;

    SDL_Color board_color = COLOR_BOARD;
    SDL_Color fn_color = COLOR_FN_KEY;
    SDL_Color focus_color = COLOR_FOCUS_KEY;
    SDL_Color white = { 0xFF, 0xFF, 0xFF, 0xFF };
    board_bg = rounded_rect(board_rect.w, board_rect.h, px(OSK_RADIUS), board_color, 0);
    if (board_bg != NULL)
        SDL_SetTextureAlphaMod(board_bg, BOARD_ALPHA);
    board_line = rounded_rect(4, 4, 0, white, 0);       // a white dot, stretched into the underline of the current page

    int border = (px(OSK_BORDER) / 2) * 2;
    if (border < 2)
        border = 2;
    static const int weights[] = { 1, 2, 4, NUM_COLS };
    for (int h = 0; h < 2; h++) {
        int key_h = h == 0 ? px(OSK_KEY_HEIGHT) : px(OSK_FN_HEIGHT);
        int radius = key_h / 7;
        for (int w = 0; w < 4; w++) {
            int kw = key_width(weights[w], column, gap);
            int n = weights[w];
            key_fill[n][h] = rounded_rect(kw, key_h, radius, fn_color, 0);
            key_focus_fill[n][h] = rounded_rect(kw, key_h, radius, focus_color, 0);
            key_outline[n][h] = rounded_rect(kw, key_h, radius, white, border);
        }
    }

    int icon = px(OSK_ICON);
    icon_shift = make_icon("<svg viewBox=\"0 0 24 24\"><path d=\"M12 3.5 L21 13 H16 V20 H8 V13 H3 Z\" fill=\"none\" stroke=\"#FFFFFF\" "
                           "stroke-width=\"1.8\" stroke-linejoin=\"round\"/></svg>", icon, &icon_shift_rect);
    icon_shift_lit = make_icon("<svg viewBox=\"0 0 24 24\"><path d=\"M12 3.5 L21 13 H16 V20 H8 V13 H3 Z\" fill=\"#FFFFFF\" stroke=\"#FFFFFF\" "
                               "stroke-width=\"1.8\" stroke-linejoin=\"round\"/></svg>", icon, &icon_shift_rect);
    icon_delete = make_icon("<svg viewBox=\"0 0 24 24\"><path d=\"M8.5 5.5 H20.5 V18.5 H8.5 L2.5 12 Z\" fill=\"none\" stroke=\"#FFFFFF\" "
                            "stroke-width=\"1.8\" stroke-linejoin=\"round\"/><g stroke=\"#FFFFFF\" stroke-width=\"1.8\" stroke-linecap=\"round\">"
                            "<line x1=\"11.5\" y1=\"9.2\" x2=\"16.5\" y2=\"14.8\"/><line x1=\"16.5\" y1=\"9.2\" x2=\"11.5\" y2=\"14.8\"/></g></svg>",
                            icon, &icon_delete_rect);
}

// The name of the controller button that presses a key, drawn small in its top right corner
static const char *corner_name(KeyKind kind)
{
    switch (kind) {
        case KEY_SHIFT: return "LB";
        case KEY_ABC:
        case KEY_SYMBOLS: return "RB";
        case KEY_SPACE: return "Y";
        case KEY_DEL: return "X";
        case KEY_DONE: return "Start";
        default: return NULL;
    }
}

void osk_draw(void)
{
    if (!osk_active())
        return;
    build();
    int gap = px(OSK_KEY_GAP);
    int column = column_width();
    int grid_x = board_rect.x + px(OSK_SIDE);
    int keys_y = board_rect.y + px(OSK_TOP_PAD);

    if (board_bg != NULL)
        SDL_RenderCopy(renderer, board_bg, NULL, &board_rect);
    int y = keys_y;
    for (int r = 0; r < NUM_ROWS; r++) {
        int key_h = row_height(r);
        int h_class = r < 4 ? 0 : 1;
        for (int c = 0; c < row_size(r); c++) {
            Key key = key_at(r, c);
            SDL_Rect rect = { grid_x + first_col(r, c) * (column + gap), y, key_width(key.weight, column, gap), key_h };
            bool focused = (r == cur_row && c == cur_col);
            bool function_key = key.kind != KEY_CHAR;
            bool lit = (key.kind == KEY_SHIFT && shift);       // a lit Shift shows that the next letter will be a capital

            // Letter keys are flat, function keys have a faint fill, the selected key a brighter one and an outline
            SDL_Texture *fill = focused || lit ? key_focus_fill[key.weight][h_class] : function_key ? key_fill[key.weight][h_class] : NULL;
            if (fill != NULL)
                SDL_RenderCopy(renderer, fill, NULL, &rect);
            if (focused && key_outline[key.weight][h_class] != NULL)
                SDL_RenderCopy(renderer, key_outline[key.weight][h_class], NULL, &rect);

            // The label: Shift and Delete are drawn as pictures
            SDL_Texture *icon = key.kind == KEY_SHIFT ? (lit ? icon_shift_lit : icon_shift) : key.kind == KEY_DEL ? icon_delete : NULL;
            if (icon != NULL) {
                SDL_Rect where = key.kind == KEY_SHIFT ? icon_shift_rect : icon_delete_rect;
                where.x = rect.x + (rect.w - where.w) / 2;
                where.y = rect.y + (rect.h - where.h) / 2;
                SDL_SetTextureAlphaMod(icon, 0xFF);
                SDL_RenderCopy(renderer, icon, NULL, &where);
            }
            else {
                Label *label = get_label(key.text, false, function_key);
                if (label != NULL && label->texture != NULL) {
                    SDL_Rect text = { rect.x + (rect.w - label->rect.w) / 2, rect.y + (rect.h - label->rect.h) / 2, label->rect.w, label->rect.h };
                    SDL_SetTextureAlphaMod(label->texture, 0xFF);
                    SDL_RenderCopy(renderer, label->texture, NULL, &text);
                    // The page that is showing is underlined
                    bool current_page = (key.kind == KEY_ABC && page == 0) || (key.kind == KEY_SYMBOLS && page == 1);
                    if (current_page && board_line != NULL) {
                        SDL_Rect underline = { rect.x + rect.w / 8, rect.y + rect.h - 4, rect.w * 3 / 4, 3 };
                        SDL_RenderCopy(renderer, board_line, NULL, &underline);
                    }
                }
            }

            // With a controller, the button that presses the key is named in its corner
            const char *corner = pad_input ? corner_name(key.kind) : NULL;
            if (corner != NULL) {
                Label *small = get_label(corner, true, false);
                if (small != NULL && small->texture != NULL) {
                    SDL_Rect text = { rect.x + rect.w - small->rect.w - px(0.006F), rect.y + px(0.004F), small->rect.w, small->rect.h };
                    SDL_SetTextureAlphaMod(small->texture, 150);
                    SDL_RenderCopy(renderer, small->texture, NULL, &text);
                }
            }
        }
        y += key_h + gap;
    }
}

void osk_free(void)
{
    for (int i = 0; i < num_labels; i++)
        destroy_texture(&labels[i].texture);
    num_labels = 0;
    destroy_texture(&board_bg);
    destroy_texture(&board_line);
    destroy_texture(&icon_shift);
    destroy_texture(&icon_shift_lit);
    destroy_texture(&icon_delete);
    for (int w = 0; w <= NUM_COLS; w++) {
        for (int h = 0; h < 2; h++) {
            destroy_texture(&key_fill[w][h]);
            destroy_texture(&key_focus_fill[w][h]);
            destroy_texture(&key_outline[w][h]);
        }
    }
    built = false;
    shown = false;
}
