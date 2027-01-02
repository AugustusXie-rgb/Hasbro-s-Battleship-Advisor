#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include "advisor.h"
#include "engine.h"

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define ID_MISS 101
#define ID_HIT 102
#define ID_SUNK 103
#define ID_CLEAR 104
#define ID_UNDO 105
#define ID_NEW 106
#define ID_HELP 107
#define ID_APPLY_FLEET 108
#define ID_TOUCH 109
#define ID_ANNOUNCE 110
#define ID_RECALC 111
#define ID_OPENING 112
#define ID_SAVE 113

#define ID_LAY_RESET 301
#define ID_LAY_ADOPT 302
#define ID_LAY_CLOSE 304

#define IDM_HIT 201
#define IDM_MISS 202
#define IDM_UNKNOWN 203

#define MAX_UNDO 256
#define SIDE_W 400
#define MIN_CELL 26
#define MAX_CELL 140

static const wchar_t *SHIP_NAMES[5] = {
    L"航空母舰(5)", L"战列舰(4)", L"驱逐舰(3)", L"潜艇(3)", L"巡逻艇(2)"};

typedef struct {
    int placed;
    int row;
    int col;
    int vertical;
    int before[6];
} ShipIcon;

typedef struct {
    BsBoard board;
    ShipIcon icon[BS_MAX_SHIPS];
    int cover[BS_CELLS];
    int own_ready;
    BsLayout own_layout;
    int shot_n;
    int shot_cell[BS_CELLS];
    int shot_hit[BS_CELLS];
} Snapshot;

typedef struct {
    int cell;
    int board_x;
    int board_y;
    int side_x;
    int side_y;
    int content_w;
    int content_h;
    int status_y;
    int help_y;
    int status_h;
    int help_h;
    int text_w;
    int note_y;
} Layout;

static HWND g_hwnd;
static HWND g_popup;
static HWND g_dialog;
static int g_dialog_done;
static int g_dialog_result;
static int g_dialog_kind;
static wchar_t g_dialog_title[160];
static wchar_t g_dialog_text[2048];
static int g_dialog_text_h;
static int g_dialog_wrap_w;
static int g_dialog_show_board;
static BsLayout g_dialog_layout;
static int g_dialog_cell;
static int g_dialog_label_w;
static int g_dialog_label_h;
static int g_dialog_legend_h;
static int g_dialog_board_x;
static int g_dialog_board_y;
static HWND g_status;
static HWND g_help;
static HWND g_note;
static HWND g_fleet_label;
static HWND g_fleet_edit[5];
static HWND g_touch;
static HWND g_announce;
static HWND g_btn_miss;
static HWND g_btn_hit;
static HWND g_btn_clear;
static HWND g_btn_undo;
static HWND g_btn_new;
static HWND g_btn_help;
static HWND g_btn_recalc;
static HWND g_btn_apply;
static HWND g_btn_opening;
static HWND g_btn_save;
static HWND g_layout_hwnd;
static HWND g_lay_reset;
static HWND g_lay_adopt;
static HWND g_lay_close;
static HFONT g_lay_text_font;
static HFONT g_font;
static HFONT g_font_small;
static HFONT g_font_title;
static HFONT g_font_cell;
static BsConfig g_cfg;
static BsBoard g_board;
static BsResult g_result;
static Snapshot g_undo[MAX_UNDO];
static int g_undo_n;
static int g_sel = 0;
static int g_scroll_x;
static int g_scroll_y;
static int g_scroll_dir;
static int g_menu_cell = -1;
static int g_laying_out;
static int g_footer_h;
static Layout g_layout;
static int g_ui_scale = 100;
static int g_font_scale;
static int g_side_w = SIDE_W;
static int g_margin = 16;
static int g_title_h = 40;
static int g_label_w = 28;
static int g_label_h = 22;
static int g_gap = 18;
static int g_head_h = 220;
static int g_font_px = 18;
static int g_font_small_px = 15;
static int g_font_title_px = 24;
static int g_side_stretch;
static int g_tray_cell;
static ShipIcon g_icon[BS_MAX_SHIPS];
static int g_cover[BS_CELLS];
static RECT g_tray_rc[BS_MAX_SHIPS];
static int g_drag_ship = -1;
static int g_drag_from_board;
static int g_drag_vertical;
static int g_drag_x;
static int g_drag_y;
static BsDatabase g_db;
static wchar_t g_db_path[MAX_PATH];
static wchar_t g_db_dir[MAX_PATH];
static wchar_t g_algo_path[MAX_PATH];
static wchar_t g_last_game_path[MAX_PATH];
static int g_shot_n;
static int g_shot_cell[BS_CELLS];
static int g_shot_hit[BS_CELLS];

int hba_bind_algorithm(const wchar_t *dll_path);
static BsOpeningPick g_opening;
static int g_opening_ready;
static int g_own_ready;
static BsLayout g_own_layout;
static unsigned g_open_seed = 1;

static void layout_controls(HWND hwnd);
static void show_layout_window(HWND owner);
static void recommend_opening(HWND hwnd);
static void adopt_opening(HWND hwnd);
static void save_finished_game(HWND hwnd);
static void layout_window_refresh(void);

static int cell_at(int row, int col) { return row * BS_SIZE + col; }

static int scale_px(int v) {
    int n = (v * g_ui_scale + 50) / 100;
    return n < 1 ? 1 : n;
}

static int choose_ui_scale(int client_w, int client_h) {
    int scale_w = client_w * 100 / 1240;
    int scale_h = client_h * 100 / 760;
    int scale = scale_w < scale_h ? scale_w : scale_h;
    if (scale < 100) {
        scale = 100;
    }
    if (scale > 190) {
        scale = 190;
    }
    return scale;
}

static void apply_font(HWND hwnd, HFONT font) {
    if (hwnd && font) {
        SendMessageW(hwnd, WM_SETFONT, (WPARAM)font, TRUE);
    }
}

static void refresh_control_fonts(void) {
    apply_font(g_btn_miss, g_font);
    apply_font(g_btn_hit, g_font);
    apply_font(g_btn_clear, g_font);
    apply_font(g_btn_undo, g_font);
    apply_font(g_btn_new, g_font);
    apply_font(g_btn_help, g_font);
    apply_font(g_btn_recalc, g_font);
    apply_font(g_btn_apply, g_font);
    apply_font(g_btn_opening, g_font);
    apply_font(g_btn_save, g_font);
    apply_font(g_fleet_label, g_font);
    for (int i = 0; i < 5; i++) {
        apply_font(g_fleet_edit[i], g_font);
    }
    apply_font(g_touch, g_font);
    apply_font(g_announce, g_font);
    apply_font(g_status, g_font);
    apply_font(g_note, g_font_small);
    apply_font(g_help, g_font_small);
    if (g_layout_hwnd) {
        layout_window_refresh();
    }
}

static void ensure_ui_fonts(int scale) {
    if (scale == g_font_scale && g_font && g_font_small && g_font_title) {
        return;
    }
    int font_px = (18 * scale + 50) / 100;
    int small_px = (15 * scale + 50) / 100;
    int title_px = (24 * scale + 50) / 100;
    if (font_px < 18) {
        font_px = 18;
    }
    if (small_px < 15) {
        small_px = 15;
    }
    if (title_px < 24) {
        title_px = 24;
    }
    HFONT font = CreateFontW(-font_px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                             L"Microsoft YaHei");
    HFONT small = CreateFontW(-small_px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                              L"Microsoft YaHei");
    HFONT title = CreateFontW(-title_px, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                              L"Microsoft YaHei");
    if (!font || !small || !title) {
        if (font) {
            DeleteObject(font);
        }
        if (small) {
            DeleteObject(small);
        }
        if (title) {
            DeleteObject(title);
        }
        return;
    }
    if (g_font) {
        DeleteObject(g_font);
    }
    if (g_font_small) {
        DeleteObject(g_font_small);
    }
    if (g_font_title) {
        DeleteObject(g_font_title);
    }
    g_font = font;
    g_font_small = small;
    g_font_title = title;
    g_font_px = font_px;
    g_font_small_px = small_px;
    g_font_title_px = title_px;
    g_font_scale = scale;
    refresh_control_fonts();
}

static void update_scale_metrics(void) {
    g_margin = scale_px(16);
    g_title_h = scale_px(40);
    if (g_title_h < g_font_title_px + scale_px(12)) {
        g_title_h = g_font_title_px + scale_px(12);
    }
    g_label_w = scale_px(28);
    g_label_h = scale_px(22);
    if (g_label_h < g_font_small_px + scale_px(6)) {
        g_label_h = g_font_small_px + scale_px(6);
    }
    g_gap = scale_px(18);
    g_head_h = scale_px(360);
}

static int side_line_h(void) {
    int line_h = scale_px(20);
    if (line_h < g_font_px + scale_px(2)) {
        line_h = g_font_px + scale_px(2);
    }
    return line_h;
}

static int side_tray_h(void) {
    int cell = g_tray_cell > 0 ? g_tray_cell : (g_layout.cell > 0 ? g_layout.cell : scale_px(26));
    int tray_h = cell + scale_px(6);
    if (tray_h < side_line_h() + scale_px(2)) {
        tray_h = side_line_h() + scale_px(2);
    }
    return tray_h;
}

static int measure_text_w(HWND hwnd, HFONT font, const wchar_t *text);

static int longest_ship_len(void) {
    int longest = 1;
    for (int i = 0; i < g_cfg.n_ships; i++) {
        if (g_cfg.lengths[i] > longest) {
            longest = g_cfg.lengths[i];
        }
    }
    return longest;
}

static int tray_icon_need(HWND hwnd, int cell) {
    int name_w = measure_text_w(hwnd, g_font, L"航空母舰(5)");
    for (int i = 0; i < g_cfg.n_ships; i++) {
        const wchar_t *name = i < 5 ? SHIP_NAMES[i] : L"自定义舰";
        int width = measure_text_w(hwnd, g_font, name);
        if (width > name_w) {
            name_w = width;
        }
    }
    if (cell < MIN_CELL) {
        cell = MIN_CELL;
    }
    return scale_px(12) + longest_ship_len() * cell + scale_px(8) + name_w + scale_px(8);
}

static int wrapped_text_height(HWND hwnd, HFONT font, const wchar_t *text, int width);
static int painted_wrap_height(HWND hwnd, HFONT font, const wchar_t *text, int width);

static int side_head_height(HWND hwnd, int side_w) {
    int line_h = side_line_h();
    int text_w = side_w - scale_px(8);
    if (text_w < 80) {
        text_w = 80;
    }
    int hint_h = wrapped_text_height(hwnd, g_font_small, L"按住左键时右键旋转。已放下的舰标变暗，只能拖回此处。", text_w);
    int legend_h = painted_wrap_height(hwnd, g_font, L"格子数字 = 命中概率(%)", text_w) +
                   painted_wrap_height(hwnd, g_font, L"红色越深 = 越推荐下一步", text_w) +
                   painted_wrap_height(hwnd, g_font, L"黑叉标出推荐射击的格子", text_w) +
                   painted_wrap_height(hwnd, g_font, L"推荐看整盘期望，不只看当前最高概率", text_w);
    int tray_title_h = painted_wrap_height(hwnd, g_font, L"敌方舰标：左键拖到棋盘", text_w);
    return scale_px(22) + 5 * line_h + scale_px(4) + legend_h + scale_px(4) + tray_title_h + 5 * side_tray_h() + hint_h +
           scale_px(6);
}

static int clamp_int(int v, int lo, int hi) {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

static void set_status(const wchar_t *text) {
    if (g_status) {
        SetWindowTextW(g_status, text);
    }
}

static void capture_snapshot(Snapshot *snap) {
    snap->board = g_board;
    memcpy(snap->icon, g_icon, sizeof(g_icon));
    memcpy(snap->cover, g_cover, sizeof(g_cover));
    snap->own_ready = g_own_ready;
    snap->own_layout = g_own_layout;
    snap->shot_n = g_shot_n;
    memcpy(snap->shot_cell, g_shot_cell, sizeof(g_shot_cell));
    memcpy(snap->shot_hit, g_shot_hit, sizeof(g_shot_hit));
}

static void restore_snapshot(const Snapshot *snap) {
    g_board = snap->board;
    memcpy(g_icon, snap->icon, sizeof(g_icon));
    memcpy(g_cover, snap->cover, sizeof(g_cover));
    g_own_ready = snap->own_ready;
    g_own_layout = snap->own_layout;
    g_shot_n = snap->shot_n;
    memcpy(g_shot_cell, snap->shot_cell, sizeof(g_shot_cell));
    memcpy(g_shot_hit, snap->shot_hit, sizeof(g_shot_hit));
}

static void push_undo(void) {
    if (g_undo_n < MAX_UNDO) {
        capture_snapshot(&g_undo[g_undo_n]);
        g_undo_n++;
    } else {
        memmove(&g_undo[0], &g_undo[1], sizeof(Snapshot) * (MAX_UNDO - 1));
        capture_snapshot(&g_undo[MAX_UNDO - 1]);
    }
}

static void clear_shots(void) {
    g_shot_n = 0;
    memset(g_shot_cell, 0, sizeof(g_shot_cell));
    memset(g_shot_hit, 0, sizeof(g_shot_hit));
}

static void forget_shot(int cell) {
    int write = 0;
    for (int i = 0; i < g_shot_n; i++) {
        if (g_shot_cell[i] == cell) {
            continue;
        }
        g_shot_cell[write] = g_shot_cell[i];
        g_shot_hit[write] = g_shot_hit[i];
        write++;
    }
    g_shot_n = write;
}

static void note_shot(int cell, int hit) {
    if (cell < 0 || cell >= BS_CELLS) {
        return;
    }
    for (int i = 0; i < g_shot_n; i++) {
        if (g_shot_cell[i] == cell) {
            g_shot_hit[i] = hit ? 1 : 0;
            return;
        }
    }
    if (g_shot_n < BS_CELLS) {
        g_shot_cell[g_shot_n] = cell;
        g_shot_hit[g_shot_n] = hit ? 1 : 0;
        g_shot_n++;
    }
}

static void apply_history_to_recommendation(void) {
    bs_apply_history(&g_db, &g_board, &g_result);
}

static void analyze_now(void) {
    bs_analyze(&g_cfg, &g_board, &g_result);
    apply_history_to_recommendation();
    wchar_t buf[512];
    wchar_t best[8] = L"—";
    wchar_t greedy[8] = L"—";
    if (g_result.best_cell >= 0) {
        swprintf(best, 8, L"%c%d", L'A' + g_result.best_cell / 10, (g_result.best_cell % 10) + 1);
    }
    if (g_result.greedy_cell >= 0) {
        swprintf(greedy, 8, L"%c%d", L'A' + g_result.greedy_cell / 10, (g_result.greedy_cell % 10) + 1);
    }
    const wchar_t *mode = L"搜索";
    if (strcmp(g_result.mode, "target") == 0) {
        mode = L"追击已命中舰";
    } else if (strcmp(g_result.mode, "done") == 0) {
        mode = L"已结束";
    }
    const wchar_t *how = g_result.exact ? L"精确枚举" : L"一致布局抽样";
    int hist_games = 0;
    bs_enemy_history(&g_db, NULL, &hist_games);
    if (hist_games > 0 && strcmp(g_result.mode, "hunt") == 0) {
        swprintf(buf, 512,
                 L"推荐下一步：%ls    最高命中率格：%ls\n模式：%ls    计算：%ls    布局数：%llu\n搜索推荐已结合本地 %d 局的逐步命中记录；历史命中率明显偏低的格子会降低推荐，格子数字仍是当前命中概率。",
                 best, greedy, mode, how, (unsigned long long)g_result.configurations, hist_games);
    } else {
        swprintf(buf, 512, L"推荐下一步：%ls    最高命中率格：%ls\n模式：%ls    计算：%ls    布局数：%llu", best, greedy,
                 mode, how, (unsigned long long)g_result.configurations);
    }
    set_status(buf);
    if (g_hwnd) {
        layout_controls(g_hwnd);
    }
}

static int wrapped_text_height(HWND hwnd, HFONT font, const wchar_t *text, int width);
static int show_app_dialog(HWND owner, const wchar_t *title, const wchar_t *text, int kind);

static void reset_icons(void) {
    memset(g_icon, 0, sizeof(g_icon));
    for (int i = 0; i < BS_CELLS; i++) {
        g_cover[i] = -1;
    }
}

static int icon_cells(int ship, int row, int col, int vertical, int *cells) {
    if (ship < 0 || ship >= g_cfg.n_ships) {
        return 0;
    }
    return bs_ship_cells(row, col, g_cfg.lengths[ship], vertical, cells);
}

static int placement_overlaps_other(int ship, const int *cells, int n) {
    for (int other = 0; other < g_cfg.n_ships; other++) {
        if (other == ship || !g_icon[other].placed) {
            continue;
        }
        int other_cells[6];
        int on = icon_cells(other, g_icon[other].row, g_icon[other].col, g_icon[other].vertical, other_cells);
        if (bs_cells_overlap(cells, n, other_cells, on)) {
            return 1;
        }
    }
    return 0;
}

static void return_icon_to_tray(int ship) {
    if (ship < 0 || ship >= g_cfg.n_ships || !g_icon[ship].placed) {
        return;
    }
    int cells[6];
    int n = icon_cells(ship, g_icon[ship].row, g_icon[ship].col, g_icon[ship].vertical, cells);
    for (int k = 0; k < n; k++) {
        int cell = cells[k];
        g_board.cells[cell] = g_icon[ship].before[k];
        g_board.sunk_owner[cell] = -1;
        g_board.hit_ship[cell] = -1;
        g_cover[cell] = -1;
        if (g_board.cells[cell] == BS_HIT) {
            note_shot(cell, 1);
        } else if (g_board.cells[cell] == BS_MISS) {
            note_shot(cell, 0);
        } else {
            forget_shot(cell);
        }
    }
    g_board.sunk_mask &= ~(1 << ship);
    g_icon[ship].placed = 0;
}

static int try_place_icon(HWND hwnd, int ship, int row, int col, int vertical) {
    int cells[6];
    int n = icon_cells(ship, row, col, vertical, cells);
    if (n != g_cfg.lengths[ship]) {
        show_app_dialog(hwnd, L"无法放下舰标", L"这艘舰会超出棋盘。请换一个格子，或先右键旋转。", 0);
        return 0;
    }
    if (placement_overlaps_other(ship, cells, n)) {
        show_app_dialog(hwnd, L"无法放下舰标", L"这里会和另一艘已放下的舰标重叠。请换位置，或先把那艘舰标拖回右侧。", 0);
        return 0;
    }
    for (int k = 0; k < n; k++) {
        if (g_board.cells[cells[k]] == BS_MISS) {
            show_app_dialog(hwnd, L"无法放下舰标", L"舰标不能盖住已经标成未命中的格子。", 0);
            return 0;
        }
    }
    push_undo();
    g_icon[ship].placed = 1;
    g_icon[ship].row = row;
    g_icon[ship].col = col;
    g_icon[ship].vertical = vertical;
    for (int k = 0; k < n; k++) {
        int cell = cells[k];
        g_icon[ship].before[k] = g_board.cells[cell];
        g_board.cells[cell] = BS_SUNK;
        g_board.sunk_owner[cell] = ship;
        g_board.hit_ship[cell] = ship;
        g_cover[cell] = ship;
        note_shot(cell, 1);
    }
    g_board.sunk_mask |= 1 << ship;
    analyze_now();
    InvalidateRect(hwnd, NULL, FALSE);
    return 1;
}

static void paint_cell(HWND hwnd, int cell, int state) {
    if (cell < 0 || cell >= BS_CELLS) {
        return;
    }
    if (g_cover[cell] >= 0) {
        show_app_dialog(hwnd, L"格子已锁定", L"这格被已击沉的舰标盖住，按命中计算，不能改标注。把该舰标拖回右侧即可恢复原来的命中、未命中或未射击状态。", 0);
        return;
    }
    push_undo();
    g_board.cells[cell] = state;
    if (state == BS_HIT) {
        note_shot(cell, 1);
    } else if (state == BS_MISS) {
        note_shot(cell, 0);
    } else {
        forget_shot(cell);
    }
    if (state != BS_HIT) {
        g_board.hit_ship[cell] = -1;
    }
    g_board.sunk_owner[cell] = -1;
    analyze_now();
    InvalidateRect(hwnd, NULL, FALSE);
}

static COLORREF rec_color(double strength) {
    if (strength <= 0.02) {
        return RGB(248, 244, 238);
    }
    if (strength > 1.0) {
        strength = 1.0;
    }
    int r = 255;
    int g = (int)(236 - strength * 206);
    int b = (int)(230 - strength * 200);
    if (g < 24) {
        g = 24;
    }
    if (b < 24) {
        b = 24;
    }
    return RGB(r, g, b);
}

static int painted_only(HWND hwnd) {
    return hwnd == g_note || hwnd == g_status || hwnd == g_help;
}

static int g_paint_footer;
static int g_wrap_unclipped;

static int view_bottom_px(void) {
    RECT rc;
    if (!g_hwnd) {
        return 0;
    }
    GetClientRect(g_hwnd, &rc);
    int bottom = rc.bottom - g_footer_h;
    return bottom > 0 ? bottom : 0;
}

static int intersects_view(int x, int y, int w, int h) {
    RECT rc;
    if (!g_hwnd) {
        return 1;
    }
    GetClientRect(g_hwnd, &rc);
    int sx = x - g_scroll_x;
    int sy = y - g_scroll_y;
    int bottom = g_paint_footer ? rc.bottom : view_bottom_px();
    return sx + w > 0 && sy + h > 0 && sx < rc.right && sy < bottom;
}

static int fully_in_view(int x, int y, int w, int h) {
    RECT rc;
    if (!g_hwnd) {
        return 1;
    }
    GetClientRect(g_hwnd, &rc);
    if (g_paint_footer) {
        return x >= 0 && y >= 0 && x + w <= rc.right && y + h <= rc.bottom;
    }
    int sx = x - g_scroll_x;
    int sy = y - g_scroll_y;
    int bottom = view_bottom_px();
    return sx >= 0 && sy >= 0 && sx + w <= rc.right && sy + h <= bottom;
}

static void place(HWND hwnd, int x, int y, int w, int h) {
    if (!hwnd) {
        return;
    }
    int sx = x - g_scroll_x;
    int sy = y - g_scroll_y;
    if (!painted_only(hwnd) && g_footer_h > 0 && g_hwnd) {
        RECT rc;
        GetClientRect(g_hwnd, &rc);
        int view_bottom = rc.bottom - g_footer_h;
        if (sy < 0 || sy + h > view_bottom) {
            ShowWindow(hwnd, SW_HIDE);
            MoveWindow(hwnd, sx, sy, w, h, FALSE);
            return;
        }
        ShowWindow(hwnd, SW_SHOW);
    } else if (!painted_only(hwnd) && !IsWindowVisible(hwnd)) {
        ShowWindow(hwnd, SW_SHOW);
    }
    MoveWindow(hwnd, sx, sy, w, h, TRUE);
}

static int wrap_text(HDC hdc, const wchar_t *text, int width, int x, int y, int line_h, int draw) {
    int lines = 0;
    const wchar_t *p = text ? text : L"";
    if (width < 8) {
        width = 8;
    }
    for (;;) {
        const wchar_t *nl = wcschr(p, L'\n');
        int para_len = nl ? (int)(nl - p) : (int)wcslen(p);
        if (para_len <= 0) {
            lines++;
        } else {
            int offset = 0;
            while (offset < para_len) {
                int fit = 0;
                SIZE sz;
                int remain = para_len - offset;
                if (!GetTextExtentExPointW(hdc, p + offset, remain, width, &fit, NULL, &sz) || fit < 1) {
                    fit = 1;
                }
                if (fit > remain) {
                    fit = remain;
                }
                while (fit > 1) {
                    SIZE used;
                    if (!GetTextExtentPoint32W(hdc, p + offset, fit, &used) || used.cx <= width) {
                        break;
                    }
                    fit--;
                }
                if (fit < remain) {
                    int br = fit;
                    int limit = fit > 8 ? fit - 8 : 1;
                    for (int i = fit; i >= limit; i--) {
                        wchar_t ch = p[offset + i - 1];
                        if (ch == L' ' || ch == L'，' || ch == L'。' || ch == L'、' || ch == L'；' || ch == L'：' ||
                            ch == L'”' || ch == L'）' || ch == L'\\' || ch == L'/' || ch == L'-') {
                            br = i;
                            break;
                        }
                    }
                    fit = br;
                }
                if (fit < remain && fit > 1) {
                    int rest = remain - fit;
                    int punct_only = rest > 0 && rest <= 2;
                    for (int i = 0; punct_only && i < rest; i++) {
                        wchar_t ch = p[offset + fit + i];
                        if (ch != L'。' && ch != L'，' && ch != L'、' && ch != L'；' && ch != L'：' && ch != L'）' &&
                            ch != L'”') {
                            punct_only = 0;
                        }
                    }
                    if (punct_only) {
                        fit -= 1;
                    }
                }
                if (draw) {
                    int line_y = y + lines * line_h;
                    if (g_wrap_unclipped || g_paint_footer || fully_in_view(x, line_y, width, line_h)) {
                        TextOutW(hdc, x, line_y, p + offset, fit);
                    }
                }
                lines++;
                offset += fit;
            }
        }
        if (!nl) {
            break;
        }
        p = nl + 1;
    }
    return lines < 1 ? 1 : lines;
}

static int text_line_height(HDC hdc) {
    TEXTMETRICW tm;
    if (!GetTextMetricsW(hdc, &tm) || tm.tmHeight < 12) {
        return 22;
    }
    return tm.tmHeight + tm.tmExternalLeading;
}

static int footer_text_width(int client_w) {
    int inset = g_margin > 8 ? g_margin : 8;
    int text_w = client_w - inset * 2 - scale_px(12);
    int limit = client_w - inset - scale_px(18);
    if (text_w > limit) {
        text_w = limit;
    }
    if (text_w < 48) {
        text_w = client_w > 20 ? client_w - 20 : 48;
    }
    if (text_w < 8) {
        text_w = 8;
    }
    return text_w;
}

static int note_text_width(int side_w) {
    int note_w = side_w - scale_px(22);
    if (note_w < 48) {
        note_w = side_w > 10 ? side_w - 10 : side_w;
    }
    if (note_w < 8) {
        note_w = 8;
    }
    return note_w;
}

static int wrapped_text_height(HWND hwnd, HFONT font, const wchar_t *text, int width) {
    if (!text || !text[0]) {
        return 24;
    }
    HDC hdc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(hdc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    int line_h = text_line_height(hdc);
    int lines = wrap_text(hdc, text, width > 8 ? width : 8, 0, 0, line_h, 0);
    SelectObject(hdc, old);
    ReleaseDC(hwnd, hdc);
    int h = lines * line_h + 8;
    return h < 24 ? 24 : h;
}

static int measure_text_w(HWND hwnd, HFONT font, const wchar_t *text) {
    if (!hwnd || !text || !text[0]) {
        return 0;
    }
    HDC hdc = GetDC(hwnd);
    if (!hdc) {
        return 0;
    }
    HGDIOBJ old = SelectObject(hdc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    SIZE sz;
    sz.cx = 0;
    sz.cy = 0;
    GetTextExtentPoint32W(hdc, text, (int)wcslen(text), &sz);
    SelectObject(hdc, old);
    ReleaseDC(hwnd, hdc);
    return sz.cx;
}

static int painted_wrap_height(HWND hwnd, HFONT font, const wchar_t *text, int width) {
    if (!hwnd || !text || !text[0]) {
        return side_line_h();
    }
    HDC hdc = GetDC(hwnd);
    if (!hdc) {
        return side_line_h();
    }
    HGDIOBJ old = SelectObject(hdc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    int line_h = text_line_height(hdc);
    if (line_h < side_line_h()) {
        line_h = side_line_h();
    }
    int lines = wrap_text(hdc, text, width > 40 ? width : 40, 0, 0, line_h, 0);
    SelectObject(hdc, old);
    ReleaseDC(hwnd, hdc);
    return (lines < 1 ? 1 : lines) * line_h;
}

static void fleet_metrics(HWND hwnd, int side_w, int *label_w, int *edit_w, int *edit_step, int *apply_w, int *rows) {
    int label = measure_text_w(hwnd, g_font, L"舰队长度") + scale_px(10);
    if (label < scale_px(78)) {
        label = scale_px(78);
    }
    int apply = measure_text_w(hwnd, g_font, L"应用舰队") + scale_px(24);
    if (apply < scale_px(84)) {
        apply = scale_px(84);
    }
    int edit = scale_px(30);
    int step = edit + scale_px(4);
    int need = label + scale_px(6) + 5 * step + scale_px(6) + apply;
    int row_count = need <= side_w ? 1 : 2;
    if (row_count == 2) {
        int second = 5 * step + scale_px(6) + apply;
        if (second > side_w && side_w > apply + scale_px(6) + 5 * scale_px(22)) {
            edit = scale_px(24);
            step = edit + scale_px(3);
        }
    }
    *label_w = label;
    *edit_w = edit;
    *edit_step = step;
    *apply_w = apply;
    *rows = row_count;
}

static int side_min_width(HWND hwnd) {
    int label_w = 0;
    int edit_w = 0;
    int edit_step = 0;
    int apply_w = 0;
    int rows = 1;
    fleet_metrics(hwnd, 10000, &label_w, &edit_w, &edit_step, &apply_w, &rows);
    int need = label_w + scale_px(6) + 5 * edit_step + scale_px(6) + apply_w;
    const wchar_t *lines[] = {
        L"推荐看整盘期望，不只看当前最高概率",
        L"航空母舰(5)  长5  仍在",
        L"敌方舰标：左键拖到棋盘",
        L"允许舰只相邻（官方规则）",
        L"对局通报命中/击沉舰种",
    };
    for (int i = 0; i < 5; i++) {
        int extra = i >= 3 ? scale_px(28) : scale_px(12);
        int width = measure_text_w(hwnd, i >= 3 ? g_font : g_font, lines[i]) + extra;
        if (width > need) {
            need = width;
        }
    }
    if (need < scale_px(280)) {
        need = scale_px(280);
    }
    int tray_need = tray_icon_need(hwnd, MIN_CELL);
    if (tray_need > need) {
        need = tray_need;
    }
    return need;
}

static int side_controls_height(HWND hwnd, int side_w, int note_h) {
    int btn_h = scale_px(26);
    int check_h = g_font_px + scale_px(6);
    int row = btn_h + scale_px(4);
    int label_w = 0;
    int edit_w = 0;
    int edit_step = 0;
    int apply_w = 0;
    int fleet_rows = 1;
    fleet_metrics(hwnd, side_w, &label_w, &edit_w, &edit_step, &apply_w, &fleet_rows);
    int fleet_h = fleet_rows * btn_h + (fleet_rows - 1) * scale_px(4);
    int controls = 3 * row + btn_h + scale_px(8) + fleet_h + scale_px(6) + check_h + scale_px(3) + check_h +
                   scale_px(6) + note_h;
    int minimum = scale_px(220) + note_h;
    return controls > minimum ? controls : minimum;
}

static int board_row_top(int row);
static void pad_scroll_to_full_rows(int client_h);

static void compute_layout(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int client_w = rc.right - rc.left;
    int client_h = rc.bottom - rc.top;
    if (client_w < 1) {
        client_w = 1;
    }
    if (client_h < 1) {
        client_h = 1;
    }

    int scale = choose_ui_scale(client_w, client_h);
    int margin = 16;
    int text_w = 180;
    int status_h = 48;
    int help_h = 56;
    int note_h = 24;
    int side_needed = 400;
    int board_y = 80;
    int reserved_below = 120;
    int bottom_pad = 16;
    int cell = MIN_CELL;
    int board_px = cell * 10;
    int board_x = 40;
    int side_x = 0;
    int side_y = board_y;
    int block_bottom = 0;
    int stacked = 0;
    wchar_t status_text[512] = L"";
    wchar_t help_text[512] = L"";
    wchar_t note_text[256] = L"";
    if (g_status) {
        GetWindowTextW(g_status, status_text, 512);
    }
    if (g_help) {
        GetWindowTextW(g_help, help_text, 512);
    }
    if (g_note) {
        GetWindowTextW(g_note, note_text, 256);
    }

    for (int pass = 0; pass < 16; pass++) {
        g_ui_scale = scale;
        ensure_ui_fonts(g_ui_scale);
        update_scale_metrics();

        margin = g_margin;
        text_w = footer_text_width(client_w);
        status_h = wrapped_text_height(hwnd, g_font, status_text, text_w);
        help_h = wrapped_text_height(hwnd, g_font_small, help_text, text_w) + scale_px(8);
        bottom_pad = margin;
        if (bottom_pad < scale_px(16)) {
            bottom_pad = scale_px(16);
        }
        int min_side = side_min_width(hwnd);
        int note_w = note_text_width(min_side);
        note_h = wrapped_text_height(hwnd, g_font_small, note_text, note_w);
        board_y = margin + g_title_h + g_label_h;
        reserved_below = scale_px(12) + status_h + scale_px(4) + help_h + bottom_pad;
        int min_two_col = margin * 2 + g_label_w + MIN_CELL * 10 + g_gap + min_side;
        stacked = client_w < min_two_col;
        int cell_by_w = stacked ? (client_w - margin * 2 - g_label_w) / 10
                                : (client_w - margin * 2 - g_label_w - g_gap - min_side) / 10;
        if (cell_by_w < MIN_CELL) {
            cell_by_w = MIN_CELL;
        }
        int cell_by_h = (client_h - board_y - reserved_below) / 10;
        cell = cell_by_w < cell_by_h ? cell_by_w : cell_by_h;
        cell = clamp_int(cell, MIN_CELL, MAX_CELL);
        /* Tray icons use the board cell size. Keep the larger UI scale first;
           only shrink cells after the scale is already at 100 and the side
           panel would still push the fleet controls below the window. */
        if (!stacked && scale <= 100) {
            for (int fit_pass = 0; fit_pass < MAX_CELL && cell > MIN_CELL; fit_pass++) {
                g_tray_cell = cell;
                int trial_side = client_w - margin - (margin + g_label_w + cell * 10 + g_gap);
                if (trial_side < 160) {
                    trial_side = 160;
                }
                int trial_note_w = note_text_width(trial_side);
                int trial_note = wrapped_text_height(hwnd, g_font_small, note_text, trial_note_w);
                int trial_head = side_head_height(hwnd, trial_side);
                int trial_need = trial_head + side_controls_height(hwnd, trial_side, trial_note) + scale_px(6);
                int budget = client_h - board_y - reserved_below;
                if (trial_need <= budget) {
                    break;
                }
                cell--;
            }
        }
        g_tray_cell = cell;

        board_px = cell * 10;
        board_x = margin + g_label_w;
        side_y = board_y;
        if (stacked) {
            side_x = margin;
            side_y = board_y + board_px + scale_px(12);
            g_side_w = client_w - margin * 2;
            if (g_side_w < 160) {
                g_side_w = client_w > margin ? client_w - margin : client_w;
            }
            if (side_x + g_side_w > client_w) {
                g_side_w = client_w - side_x;
            }
        } else {
            side_x = board_x + board_px + g_gap;
            g_side_w = client_w - margin - side_x;
            if (g_side_w < 160) {
                g_side_w = 160;
            }
            if (side_x + g_side_w + margin > client_w) {
                g_side_w = client_w - margin - side_x;
            }
        }
        if (g_side_w < 120) {
            g_side_w = 120;
        }
        if (!stacked) {
            int need = tray_icon_need(hwnd, cell);
            if (g_side_w < need) {
                int room = client_w - margin * 2 - g_label_w - g_gap - need;
                int fit = room / 10;
                if (fit >= MIN_CELL && fit < cell) {
                    cell = fit;
                    g_tray_cell = cell;
                    board_px = cell * 10;
                    side_x = board_x + board_px + g_gap;
                    g_side_w = client_w - margin - side_x;
                }
            }
        }
        /* The shortest window cannot keep MIN_CELL and still show all ten rows
           above the status footer. Shrink only as far as needed, and keep the
           tray icons on that same cell size. */
        {
            int room = client_h - board_y - reserved_below;
            int fit = room / 10;
            if (fit < 18) {
                fit = 18;
            }
            if (fit < cell) {
                cell = fit;
                g_tray_cell = cell;
                board_px = cell * 10;
                board_x = margin + g_label_w;
                if (stacked) {
                    side_x = margin;
                    side_y = board_y + board_px + scale_px(12);
                    g_side_w = client_w - margin * 2;
                    if (g_side_w < 160) {
                        g_side_w = client_w > margin ? client_w - margin : client_w;
                    }
                } else {
                    side_x = board_x + board_px + g_gap;
                    side_y = board_y;
                    g_side_w = client_w - margin - side_x;
                    if (g_side_w < 120) {
                        g_side_w = 120;
                    }
                }
            }
        }
        note_w = note_text_width(g_side_w);
        note_h = wrapped_text_height(hwnd, g_font_small, note_text, note_w);
        g_head_h = side_head_height(hwnd, g_side_w);
        side_needed = g_head_h + side_controls_height(hwnd, g_side_w, note_h) + scale_px(6);
        if (stacked) {
            block_bottom = side_y + side_needed;
        } else {
            int board_bottom = board_y + board_px;
            int side_bottom = side_y + side_needed;
            block_bottom = board_bottom > side_bottom ? board_bottom : side_bottom;
        }

        int footer_need = board_y + side_needed + reserved_below;
        if (!stacked && footer_need > client_h && scale > 100) {
            scale -= 6;
            if (scale < 100) {
                scale = 100;
            }
            continue;
        }
        break;
    }

    if (stacked && client_w > board_px + g_label_w + margin * 2) {
        board_x = margin + g_label_w + (client_w - (margin * 2 + g_label_w + board_px)) / 2;
        side_x = margin;
        g_side_w = client_w - margin * 2;
        if (side_x + g_side_w > client_w) {
            g_side_w = client_w - side_x;
        }
        int note_w = note_text_width(g_side_w);
        note_h = wrapped_text_height(hwnd, g_font_small, note_text, note_w);
        g_head_h = side_head_height(hwnd, g_side_w);
        side_needed = g_head_h + side_controls_height(hwnd, g_side_w, note_h) + scale_px(6);
        side_y = board_y + board_px + scale_px(12);
        block_bottom = side_y + side_needed;
    }

    g_side_stretch = 0;
    if (!stacked) {
        int natural = g_head_h + side_controls_height(hwnd, g_side_w, note_h) + scale_px(6);
        if (board_px > natural) {
            g_side_stretch = board_px - natural;
        }
    }

    g_layout.status_h = status_h;
    g_layout.help_h = help_h;
    g_layout.text_w = text_w;
    g_layout.cell = cell;
    g_layout.board_x = board_x;
    g_layout.board_y = board_y;
    g_layout.side_x = side_x;
    g_layout.side_y = side_y;
    g_layout.note_y = side_y + g_head_h + side_controls_height(hwnd, g_side_w, note_h) - note_h;
    g_layout.status_y = block_bottom + scale_px(12);
    g_layout.help_y = g_layout.status_y + status_h + scale_px(4);
    g_layout.content_w = client_w;
    g_layout.content_h = g_layout.help_y + help_h + bottom_pad;
    g_footer_h = 0;
    if (g_layout.board_x < g_label_w) {
        g_layout.board_x = g_label_w;
    }
    if (g_layout.board_x + g_layout.cell * BS_SIZE > client_w && g_layout.cell > 18) {
        int fit = (client_w - g_layout.board_x) / BS_SIZE;
        if (fit < 18) {
            fit = 18;
        }
        if (fit < g_layout.cell) {
            g_layout.cell = fit;
            g_tray_cell = fit;
        }
    }

    if (g_layout.content_h <= client_h) {
        int extra = client_h - g_layout.content_h;
        g_layout.status_y += extra;
        g_layout.help_y += extra;
        g_layout.content_h = client_h;
    } else {
        int footer = scale_px(8) + status_h + scale_px(4) + help_h + bottom_pad;
        if (footer < client_h - scale_px(72)) {
            g_footer_h = footer;
            g_layout.status_y = client_h - footer + scale_px(8);
            g_layout.help_y = g_layout.status_y + status_h + scale_px(4);
            g_layout.content_h = block_bottom + scale_px(12);
        }
    }
    if (g_footer_h <= 0 && g_layout.help_y + help_h > client_h - scale_px(6)) {
        g_layout.help_y = client_h - scale_px(6) - help_h;
        if (g_layout.help_y < g_layout.status_y + status_h + scale_px(2)) {
            g_layout.help_y = g_layout.status_y + status_h + scale_px(2);
        }
    }
    pad_scroll_to_full_rows(client_h);
}

static int board_row_top(int row) {
    return g_layout.board_y + row * g_layout.cell;
}

static int aligned_scroll_y(int pos, int max_y) {
    int cell = g_layout.cell;
    if (cell < 1 || max_y <= 0) {
        return pos;
    }
    int header_top = g_layout.board_y - g_label_h;
    int board_bottom = g_layout.board_y + BS_SIZE * cell;
    if (pos > header_top && pos < g_layout.board_y) {
        if (g_scroll_dir < 0) {
            return header_top < 0 ? 0 : header_top;
        }
        if (g_layout.board_y <= max_y) {
            return g_layout.board_y;
        }
        return header_top < 0 ? 0 : header_top;
    }
    if (pos > g_layout.board_y && pos < board_bottom) {
        int rel = pos - g_layout.board_y;
        int row = rel / cell;
        int rem = pos - board_row_top(row);
        if (rem != 0) {
            int prev = board_row_top(row);
            int next = board_row_top(row + 1);
            if (g_scroll_dir < 0) {
                return prev < 0 ? 0 : prev;
            }
            if (g_scroll_dir > 0 || rem * 2 >= cell) {
                if (next <= max_y) {
                    return next;
                }
            }
            return prev < 0 ? 0 : prev;
        }
    }
    return pos;
}

static void pad_scroll_to_full_rows(int client_h) {
    int cell = g_layout.cell;
    int view_h = client_h - g_footer_h;
    if (cell < 1 || view_h < 1 || g_layout.content_h <= view_h) {
        return;
    }
    int max_y = g_layout.content_h - view_h;
    int header_top = g_layout.board_y - g_label_h;
    int board_bottom = g_layout.board_y + BS_SIZE * cell;
    int target = max_y;
    if (max_y > header_top && max_y < g_layout.board_y) {
        target = g_layout.board_y;
    } else if (max_y > g_layout.board_y && max_y < board_bottom) {
        int rel = max_y - g_layout.board_y;
        int rem = rel % cell;
        if (rem != 0) {
            target = max_y + (cell - rem);
        }
    }
    if (target > max_y) {
        g_layout.content_h += target - max_y;
    }
}

static void update_scrollbars(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int client_w = rc.right;
    int client_h = rc.bottom;
    int view_h = client_h - g_footer_h;
    if (view_h < 1) {
        view_h = 1;
    }
    int max_x = g_layout.content_w - client_w;
    int max_y = g_layout.content_h - view_h;
    if (max_x < 0) {
        max_x = 0;
    }
    if (max_y < 0) {
        max_y = 0;
    }
    if (max_x == 0) {
        g_scroll_x = 0;
    } else {
        g_scroll_x = clamp_int(g_scroll_x, 0, max_x);
    }
    g_scroll_y = clamp_int(g_scroll_y, 0, max_y);
    g_scroll_y = aligned_scroll_y(g_scroll_y, max_y);
    g_scroll_y = clamp_int(g_scroll_y, 0, max_y);

    SCROLLINFO si;
    memset(&si, 0, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = g_layout.content_w > 0 ? g_layout.content_w - 1 : 0;
    si.nPage = (UINT)client_w;
    si.nPos = g_scroll_x;
    SetScrollInfo(hwnd, SB_HORZ, &si, TRUE);

    si.nMax = g_layout.content_h > 0 ? g_layout.content_h - 1 : 0;
    si.nPage = (UINT)view_h;
    si.nPos = g_scroll_y;
    SetScrollInfo(hwnd, SB_VERT, &si, TRUE);

    ShowScrollBar(hwnd, SB_HORZ, max_x > 0 ? TRUE : FALSE);
    ShowScrollBar(hwnd, SB_VERT, max_y > 0 ? TRUE : FALSE);
}

static void layout_controls(HWND hwnd) {
    if (!hwnd || g_laying_out) {
        return;
    }
    g_laying_out = 1;
    compute_layout(hwnd);
#ifdef ADVISOR_LAYOUT_LOG
    {
        RECT rc;
        GetClientRect(hwnd, &rc);
        FILE *fp = fopen("Z:\\tmp\\advisor-layout.log", "a");
        if (fp) {
            fprintf(fp, "client %ld %ld cell %d scale %d side %d scroll %d %d footer %d content %d %d head %d\n",
                    (long)rc.right, (long)rc.bottom, g_layout.cell, g_ui_scale, g_side_w, g_scroll_x, g_scroll_y,
                    g_footer_h, g_layout.content_w, g_layout.content_h, g_head_h);
            fclose(fp);
        }
    }
#endif
    update_scrollbars(hwnd);
    /* Scrollbars can change the client size; measure again with the final client. */
    compute_layout(hwnd);
    update_scrollbars(hwnd);

    int x = g_layout.side_x;
    int stretch = g_side_stretch > 0 ? g_side_stretch : 0;
    int gap_extra = stretch / 6;
    int stretch_left = stretch - gap_extra * 5;
    int y = g_layout.side_y + g_head_h + gap_extra;
    int gap_b = scale_px(6);
    int bh = scale_px(26);
    int row = bh + scale_px(4) + gap_extra;
    int bw = (g_side_w - gap_b * 2) / 3;
    if (bw < 48) {
        bw = 48;
    }
    if (bw * 3 + gap_b * 2 > g_side_w) {
        bw = (g_side_w - gap_b * 2) / 3;
    }
    place(g_btn_miss, x, y, bw, bh);
    place(g_btn_hit, x + bw + gap_b, y, bw, bh);
    place(g_btn_clear, x + (bw + gap_b) * 2, y, g_side_w - (bw + gap_b) * 2, bh);
    int bw2 = (g_side_w - gap_b * 3) / 4;
    if (bw2 < 40) {
        bw2 = 40;
    }
    if (bw2 * 4 + gap_b * 3 > g_side_w) {
        bw2 = (g_side_w - gap_b * 3) / 4;
    }
    place(g_btn_undo, x, y + row, bw2, bh);
    place(g_btn_new, x + bw2 + gap_b, y + row, bw2, bh);
    place(g_btn_help, x + (bw2 + gap_b) * 2, y + row, bw2, bh);
    place(g_btn_recalc, x + (bw2 + gap_b) * 3, y + row, g_side_w - (bw2 + gap_b) * 3, bh);
    place(g_btn_opening, x, y + row * 2, g_side_w, bh);
    place(g_btn_save, x, y + row * 3, g_side_w, bh);

    int fleet_y = y + row * 3 + bh + scale_px(8) + gap_extra;
    int label_w = 0;
    int edit_w = 0;
    int edit_step = 0;
    int apply_w = 0;
    int fleet_rows = 1;
    fleet_metrics(hwnd, g_side_w, &label_w, &edit_w, &edit_step, &apply_w, &fleet_rows);
    int edit_y = fleet_y;
    if (fleet_rows == 1) {
        place(g_fleet_label, x, fleet_y, label_w, bh);
        int edit_x = x + label_w + scale_px(6);
        for (int i = 0; i < 5; i++) {
            place(g_fleet_edit[i], edit_x + i * edit_step, fleet_y, edit_w, bh);
        }
        int apply_x = edit_x + 5 * edit_step + scale_px(6);
        if (apply_x + apply_w > x + g_side_w) {
            apply_w = x + g_side_w - apply_x;
        }
        place(g_btn_apply, apply_x, fleet_y, apply_w, bh);
    } else {
        place(g_fleet_label, x, fleet_y, g_side_w, bh);
        edit_y = fleet_y + bh + scale_px(4);
        for (int i = 0; i < 5; i++) {
            place(g_fleet_edit[i], x + i * edit_step, edit_y, edit_w, bh);
        }
        int apply_x = x + 5 * edit_step + scale_px(6);
        if (apply_x + apply_w > x + g_side_w) {
            apply_w = x + g_side_w - apply_x;
        }
        if (apply_w < scale_px(64)) {
            apply_w = scale_px(64);
        }
        place(g_btn_apply, apply_x, edit_y, apply_w, bh);
    }
    int check_h = g_font_px + scale_px(6);
    int check_w = g_side_w - scale_px(4);
    if (check_w < 80) {
        check_w = g_side_w;
    }
    int check_y = edit_y + bh + scale_px(6) + gap_extra;
    place(g_touch, x, check_y, check_w, check_h);
    place(g_announce, x, check_y + check_h + scale_px(3), check_w, check_h);
    wchar_t note_text[256] = L"";
    if (g_note) {
        GetWindowTextW(g_note, note_text, 256);
    }
    int note_w = note_text_width(g_side_w);
    int note_h = wrapped_text_height(hwnd, g_font_small, note_text, note_w);
    g_layout.note_y = check_y + check_h + scale_px(3) + check_h + scale_px(6) + stretch_left;
    place(g_note, x, g_layout.note_y, note_w, note_h);

    int status_w = g_layout.text_w > 0 ? g_layout.text_w : 180;
    int status_h = g_layout.status_h > 0 ? g_layout.status_h : 48;
    int help_h = g_layout.help_h > 0 ? g_layout.help_h : 56;
    place(g_status, g_margin, g_layout.status_y, status_w, status_h);
    place(g_help, g_margin, g_layout.help_y, status_w, help_h);

    if (g_font_cell) {
        DeleteObject(g_font_cell);
    }
    int font_px = g_layout.cell * 38 / 100;
    if (font_px < 13) {
        font_px = 13;
    }
    if (font_px > g_layout.cell - 10) {
        font_px = g_layout.cell - 10;
    }
    if (font_px < 12) {
        font_px = 12;
    }
    g_font_cell = CreateFontW(-font_px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                              L"Microsoft YaHei");
    g_laying_out = 0;
    InvalidateRect(hwnd, NULL, TRUE);
}

static void paint_wrapped_control(HDC hdc, HWND ctrl, HFONT font, int x, int y, int w, COLORREF color) {
    if (!ctrl) {
        return;
    }
    wchar_t text[512];
    GetWindowTextW(ctrl, text, 512);
    SelectObject(hdc, font);
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    wrap_text(hdc, text, w, x, y, text_line_height(hdc), 1);
}

static void draw_note(HDC hdc) {
    int note_w = note_text_width(g_side_w);
    int note_y = g_layout.note_y > 0 ? g_layout.note_y : g_layout.side_y + g_head_h + scale_px(216);
    if (g_hwnd) {
        RECT rc;
        GetClientRect(g_hwnd, &rc);
        int room = rc.right - g_layout.side_x - scale_px(16);
        if (room > 8 && note_w > room) {
            note_w = room;
        }
    }
    paint_wrapped_control(hdc, g_note, g_font_small, g_layout.side_x, note_y, note_w, RGB(40, 40, 40));
}

static void draw_status_block(HDC hdc, int client_w) {
    int text_w = footer_text_width(client_w);
    int status_y = g_layout.status_y;
    int help_y = g_layout.help_y;
    if (g_footer_h > 0) {
        g_paint_footer = 1;
    }
    g_wrap_unclipped = 1;
    paint_wrapped_control(hdc, g_status, g_font, g_margin, status_y, text_w, RGB(20, 20, 20));
    paint_wrapped_control(hdc, g_help, g_font_small, g_margin, help_y, text_w, RGB(40, 40, 40));
    g_wrap_unclipped = 0;
    g_paint_footer = 0;
}

static void draw_title(HDC hdc, int client_w) {
    const wchar_t *candidates[] = {
        L"Hasbro Battleship 战术辅助  ·  敌方棋盘",
        L"战术辅助 · 敌方棋盘",
        L"敌方棋盘",
    };
    HFONT fonts[3];
    fonts[0] = g_font_title;
    fonts[1] = g_font;
    fonts[2] = g_font_small;
    int max_w = client_w - g_margin * 2;
    if (max_w < 48) {
        max_w = 48;
    }
    const wchar_t *chosen = candidates[2];
    HFONT chosen_font = g_font_small ? g_font_small : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    int found = 0;
    for (int f = 0; f < 3 && !found; f++) {
        HFONT font = fonts[f] ? fonts[f] : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        SelectObject(hdc, font);
        for (int i = 0; i < 3; i++) {
            SIZE sz;
            if (GetTextExtentPoint32W(hdc, candidates[i], (int)wcslen(candidates[i]), &sz) && sz.cx <= max_w) {
                chosen = candidates[i];
                chosen_font = font;
                found = 1;
                break;
            }
        }
    }
    SelectObject(hdc, chosen_font);
    SetTextColor(hdc, RGB(40, 40, 40));
    RECT box = {g_margin, scale_px(4), client_w - g_margin, g_margin + g_title_h};
    if (box.right < box.left + 8) {
        box.right = box.left + 8;
    }
    if (fully_in_view(box.left, box.top, box.right - box.left, box.bottom - box.top)) {
        DrawTextW(hdc, chosen, -1, &box, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
}

static void draw_recommend_mark(HDC hdc, RECT box) {
    int w = box.right - box.left;
    int h = box.bottom - box.top;
    int inset = w >= 48 ? 7 : 4;
    int gap = w >= 48 ? w / 4 : w / 5;
    int thick = w >= 56 ? 3 : 2;
    HPEN pen = CreatePen(PS_SOLID, thick, RGB(0, 0, 0));
    HPEN old = SelectObject(hdc, pen);
    int left = box.left + inset;
    int top = box.top + inset;
    int right = box.right - inset;
    int bottom = box.bottom - inset;
    int cx = (box.left + box.right) / 2;
    int cy = (box.top + box.bottom) / 2;
    MoveToEx(hdc, left, top, NULL);
    LineTo(hdc, cx - gap, cy - gap);
    MoveToEx(hdc, right, top, NULL);
    LineTo(hdc, cx + gap, cy - gap);
    MoveToEx(hdc, left, bottom, NULL);
    LineTo(hdc, cx - gap, cy + gap);
    MoveToEx(hdc, right, bottom, NULL);
    LineTo(hdc, cx + gap, cy + gap);
    SelectObject(hdc, old);
    DeleteObject(pen);
    (void)h;
}

static void draw_board(HDC hdc) {
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    int client_w = rc.right - rc.left;
    SetBkMode(hdc, TRANSPARENT);
    draw_title(hdc, client_w > 0 ? client_w : 640);

    int cell = g_layout.cell;
    SelectObject(hdc, g_font_small);
    for (int c = 0; c < 10; c++) {
        wchar_t lab[4];
        swprintf(lab, 4, L"%d", c + 1);
        RECT box = {g_layout.board_x + c * cell, g_layout.board_y - g_label_h, g_layout.board_x + (c + 1) * cell,
                    g_layout.board_y};
        if (g_layout.board_y - g_label_h >= g_scroll_y && g_layout.board_y <= g_scroll_y + view_bottom_px() &&
            intersects_view(box.left, box.top, box.right - box.left, box.bottom - box.top)) {
            DrawTextW(hdc, lab, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }
    for (int r = 0; r < 10; r++) {
        wchar_t lab[2] = {(wchar_t)(L'A' + r), 0};
        RECT box = {g_layout.board_x - g_label_w, g_layout.board_y + r * cell, g_layout.board_x - scale_px(2),
                    g_layout.board_y + (r + 1) * cell};
        if (board_row_top(r) >= g_scroll_y && board_row_top(r) + cell <= g_scroll_y + view_bottom_px() &&
            intersects_view(box.left, box.top, box.right - box.left, box.bottom - box.top)) {
            DrawTextW(hdc, lab, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    for (int r = 0; r < 10; r++) {
        if (board_row_top(r) < g_scroll_y || board_row_top(r) + cell > g_scroll_y + view_bottom_px()) {
            continue;
        }
        for (int c = 0; c < 10; c++) {
            int i = cell_at(r, c);
            RECT box = {g_layout.board_x + c * cell, g_layout.board_y + r * cell,
                        g_layout.board_x + (c + 1) * cell - 2, g_layout.board_y + (r + 1) * cell - 2};
            if (!intersects_view(box.left, box.top, box.right - box.left + 2, box.bottom - box.top + 2)) {
                continue;
            }
            COLORREF bg = RGB(248, 244, 238);
            if (g_board.cells[i] == BS_UNKNOWN) {
                bg = rec_color(g_result.rec_score[i]);
            } else if (g_board.cells[i] == BS_MISS) {
                bg = RGB(214, 224, 230);
            } else if (g_board.cells[i] == BS_HIT) {
                bg = RGB(232, 120, 72);
            } else if (g_board.cells[i] == BS_SUNK) {
                bg = RGB(92, 28, 28);
            }
            HBRUSH br = CreateSolidBrush(bg);
            FillRect(hdc, &box, br);
            DeleteObject(br);
            HPEN pen = CreatePen(PS_SOLID, i == g_sel ? 3 : 1, i == g_sel ? RGB(20, 70, 140) : RGB(120, 120, 120));
            HPEN old = SelectObject(hdc, pen);
            HBRUSH oldb = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, box.left, box.top, box.right, box.bottom);
            SelectObject(hdc, old);
            SelectObject(hdc, oldb);
            DeleteObject(pen);

            wchar_t text[16] = L"";
            if (g_board.cells[i] == BS_UNKNOWN && g_result.hit_prob[i] >= 0) {
                swprintf(text, 16, L"%.0f", g_result.hit_prob[i] * 100.0);
                SetTextColor(hdc, g_result.rec_score[i] > 0.72 ? RGB(255, 255, 255) : RGB(50, 20, 20));
            } else if (g_board.cells[i] == BS_MISS) {
                wcscpy(text, L"○");
                SetTextColor(hdc, RGB(70, 90, 110));
            } else if (g_board.cells[i] == BS_HIT) {
                wcscpy(text, L"中");
                SetTextColor(hdc, RGB(255, 255, 255));
            } else if (g_board.cells[i] == BS_SUNK) {
                wcscpy(text, L"沉");
                SetTextColor(hdc, RGB(255, 230, 230));
            }
            SelectObject(hdc, g_font_cell ? g_font_cell : g_font);
            DrawTextW(hdc, text, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            if (g_result.rec_rank[i] == 1 && g_board.cells[i] == BS_UNKNOWN) {
                draw_recommend_mark(hdc, box);
            }
        }
    }
    for (int s = 0; s < g_cfg.n_ships; s++) {
        if (!g_icon[s].placed || (g_drag_ship == s && g_drag_from_board)) {
            continue;
        }
        int cells[6];
        int n = icon_cells(s, g_icon[s].row, g_icon[s].col, g_icon[s].vertical, cells);
        if (n <= 0) {
            continue;
        }
        int r0 = cells[0] / 10, c0 = cells[0] % 10;
        int r1 = cells[n - 1] / 10, c1 = cells[n - 1] % 10;
        RECT hull = {g_layout.board_x + c0 * cell + 3, g_layout.board_y + r0 * cell + 3,
                     g_layout.board_x + (c1 + 1) * cell - 5, g_layout.board_y + (r1 + 1) * cell - 5};
        if (!fully_in_view(hull.left, hull.top, hull.right - hull.left, hull.bottom - hull.top)) {
            continue;
        }
        HBRUSH br = CreateSolidBrush(RGB(168, 168, 172));
        FillRect(hdc, &hull, br);
        DeleteObject(br);
        HPEN pen = CreatePen(PS_SOLID, 2, RGB(90, 90, 96));
        HPEN old = SelectObject(hdc, pen);
        SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, hull.left, hull.top, hull.right, hull.bottom);
        SelectObject(hdc, old);
        DeleteObject(pen);
    }
    if (g_drag_ship >= 0) {
        int len = g_cfg.lengths[g_drag_ship];
        int over = -1;
        if (g_drag_x >= g_layout.board_x && g_drag_y >= g_layout.board_y &&
            g_drag_x < g_layout.board_x + cell * 10 && g_drag_y < g_layout.board_y + cell * 10) {
            int c = (g_drag_x - g_layout.board_x) / cell;
            int r = (g_drag_y - g_layout.board_y) / cell;
            if (c >= 0 && c < 10 && r >= 0 && r < 10) {
                over = cell_at(r, c);
            }
        }
        COLORREF fill = g_drag_from_board ? RGB(190, 190, 194) : RGB(46, 92, 138);
        if (over >= 0 && !g_drag_from_board) {
            int row = over / 10;
            int col = over % 10;
            if (!g_drag_vertical && col + len > 10) {
                col = 10 - len;
            }
            if (g_drag_vertical && row + len > 10) {
                row = 10 - len;
            }
            int cells[6];
            int n = icon_cells(g_drag_ship, row, col, g_drag_vertical, cells);
            int bad = n != len || placement_overlaps_other(g_drag_ship, cells, n);
            if (!bad) {
                for (int k = 0; k < n; k++) {
                    if (g_board.cells[cells[k]] == BS_MISS) {
                        bad = 1;
                    }
                }
            }
            fill = bad ? RGB(176, 64, 64) : RGB(46, 92, 138);
            for (int k = 0; k < n; k++) {
                int rr = cells[k] / 10;
                int cc = cells[k] % 10;
                RECT piece = {g_layout.board_x + cc * cell + 2, g_layout.board_y + rr * cell + 2,
                              g_layout.board_x + (cc + 1) * cell - 3, g_layout.board_y + (rr + 1) * cell - 3};
                HBRUSH br = CreateSolidBrush(fill);
                FillRect(hdc, &piece, br);
                DeleteObject(br);
            }
        } else {
            int ghost_w = g_drag_vertical ? cell - 2 : len * cell - 2;
            int ghost_h = g_drag_vertical ? len * cell - 2 : cell - 2;
            RECT ghost = {g_drag_x - ghost_w / 2, g_drag_y - ghost_h / 2, g_drag_x + ghost_w / 2,
                          g_drag_y + ghost_h / 2};
            HBRUSH br = CreateSolidBrush(fill);
            FillRect(hdc, &ghost, br);
            DeleteObject(br);
            HPEN pen = CreatePen(PS_SOLID, 2, RGB(18, 42, 70));
            HPEN old = SelectObject(hdc, pen);
            SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, ghost.left, ghost.top, ghost.right, ghost.bottom);
            SelectObject(hdc, old);
            DeleteObject(pen);
        }
    }
}

static void draw_side(HDC hdc) {
    SelectObject(hdc, g_font);
    SetTextColor(hdc, RGB(30, 30, 30));
    int x = g_layout.side_x;
    int y = g_layout.side_y;
    int line_h = side_line_h();
    int text_w = g_side_w - scale_px(8);
    if (text_w < 80) {
        text_w = g_side_w > 40 ? g_side_w : 40;
    }
    if (fully_in_view(x, y, text_w, line_h)) {
        TextOutW(hdc, x, y, L"剩余舰队", 4);
    }
    y += scale_px(22);
    for (int i = 0; i < g_cfg.n_ships; i++) {
        wchar_t line[64];
        int sunk = (g_board.sunk_mask >> i) & 1;
        const wchar_t *name = i < 5 ? SHIP_NAMES[i] : L"自定义舰";
        swprintf(line, 64, L"%ls  长%d  %ls", name, g_cfg.lengths[i], sunk ? L"已击沉" : L"仍在");
        SetTextColor(hdc, sunk ? RGB(140, 140, 140) : RGB(30, 30, 30));
        if (fully_in_view(x, y, text_w, line_h)) {
            TextOutW(hdc, x, y, line, (int)wcslen(line));
        }
        y += line_h;
    }
    SetTextColor(hdc, RGB(30, 30, 30));
    y += scale_px(4);
    {
        const wchar_t *legend[] = {
            L"格子数字 = 命中概率(%)",
            L"红色越深 = 越推荐下一步",
            L"黑叉标出推荐射击的格子",
            L"推荐看整盘期望，不只看当前最高概率",
        };
        HDC measure = hdc;
        SelectObject(measure, g_font);
        int paint_h = text_line_height(measure);
        if (paint_h < line_h) {
            paint_h = line_h;
        }
        for (int i = 0; i < 4; i++) {
            wrap_text(hdc, legend[i], text_w, x, y, paint_h, 1);
            y += painted_wrap_height(g_hwnd, g_font, legend[i], text_w);
        }
        y += scale_px(4);
        wrap_text(hdc, L"敌方舰标：左键拖到棋盘", text_w, x, y, paint_h, 1);
        y += painted_wrap_height(g_hwnd, g_font, L"敌方舰标：左键拖到棋盘", text_w);
    }
    int cell = g_layout.cell > 0 ? g_layout.cell : MIN_CELL;
    int icon_h = cell;
    int tray_inset = scale_px(12);
    int tray_x = x + tray_inset;
    int tray_right_limit = x + g_side_w - scale_px(8);
    if (tray_right_limit < tray_x + cell) {
        tray_right_limit = tray_x + cell;
    }
    for (int i = 0; i < g_cfg.n_ships; i++) {
        int len = g_cfg.lengths[i];
        int placed = g_icon[i].placed;
        int dragging = g_drag_ship == i;
        int icon_top = y + (side_tray_h() - icon_h) / 2;
        if (icon_top < y) {
            icon_top = y;
        }
        g_tray_rc[i].left = tray_x;
        g_tray_rc[i].top = icon_top;
        g_tray_rc[i].right = tray_x + len * cell;
        g_tray_rc[i].bottom = icon_top + icon_h;
        RECT bar = g_tray_rc[i];
        if (intersects_view(bar.left, bar.top, bar.right - bar.left, bar.bottom - bar.top)) {
            COLORREF fill = placed || dragging ? RGB(176, 176, 176) : RGB(46, 92, 138);
            COLORREF edge = placed || dragging ? RGB(96, 96, 96) : RGB(18, 42, 70);
            for (int s = 0; s < len; s++) {
                RECT piece = {bar.left + s * cell, bar.top, bar.left + (s + 1) * cell - 2, bar.bottom - 2};
                HBRUSH br = CreateSolidBrush(fill);
                FillRect(hdc, &piece, br);
                DeleteObject(br);
                HPEN pen = CreatePen(PS_SOLID, 1, edge);
                HPEN old = SelectObject(hdc, pen);
                SelectObject(hdc, GetStockObject(NULL_BRUSH));
                Rectangle(hdc, piece.left, piece.top, piece.right, piece.bottom);
                SelectObject(hdc, old);
                DeleteObject(pen);
            }
        }
        const wchar_t *name = i < 5 ? SHIP_NAMES[i] : L"自定义舰";
        SetTextColor(hdc, placed ? RGB(120, 120, 120) : RGB(30, 30, 30));
        int name_x = bar.right + scale_px(8);
        int name_w = measure_text_w(g_hwnd, g_font, name);
        if (name_x + name_w > tray_right_limit) {
            name_x = tray_right_limit - name_w;
        }
        if (name_x < bar.right + scale_px(4)) {
            name_x = bar.right + scale_px(4);
        }
        int name_y = icon_top + (icon_h - side_line_h()) / 2;
        if (name_y < icon_top) {
            name_y = icon_top;
        }
        if (intersects_view(name_x, name_y, name_w, side_line_h())) {
            TextOutW(hdc, name_x, name_y, name, (int)wcslen(name));
        }
        y += side_tray_h();
    }
    SetTextColor(hdc, RGB(70, 70, 70));
    SelectObject(hdc, g_font_small);
    wrap_text(hdc, L"按住左键时右键旋转。已放下的舰标变暗，只能拖回此处。", text_w, x, y, text_line_height(hdc), 1);
}

#define DLG_OK 1
#define DLG_YES 2
#define DLG_NO 3
#define DLG_CANCEL 4
#define DLG_UNFINISHED 5
#define SAVE_WIN 6
#define SAVE_LOSS 7
#define SAVE_UNFINISHED 8

static COLORREF opening_ship_color(int ship) {
    static const COLORREF colors[8] = {
        RGB(46, 92, 138),  RGB(28, 122, 108), RGB(156, 92, 42),  RGB(108, 72, 140),
        RGB(46, 118, 64),  RGB(140, 64, 72),  RGB(70, 90, 120),  RGB(120, 100, 40),
    };
    if (ship < 0) {
        ship = 0;
    }
    return colors[ship % 8];
}

static int opening_legend_height(HWND hwnd, int width) {
    int swatch = scale_px(14);
    int gap = scale_px(8);
    int row_h = scale_px(22);
    int x = 0;
    int rows = 1;
    int n = g_dialog_layout.n_ships;
    if (n < 1) {
        n = g_cfg.n_ships;
    }
    for (int s = 0; s < n; s++) {
        const wchar_t *name = s < 5 ? SHIP_NAMES[s] : L"自定义舰";
        int name_w = measure_text_w(hwnd, g_font_small ? g_font_small : g_font, name);
        int need = swatch + scale_px(6) + name_w + gap;
        if (x > 0 && x + need > width) {
            rows++;
            x = 0;
        }
        x += need;
    }
    return rows * row_h;
}

static void draw_opening_board(HDC hdc) {
    int label_w = g_dialog_label_w;
    int label_h = g_dialog_label_h;
    int cell = g_dialog_cell;
    int board_x = g_dialog_board_x + label_w;
    int board_y = g_dialog_board_y + label_h;
    unsigned char owner[BS_CELLS];
    memset(owner, 0xff, sizeof(owner));
    for (int s = 0; s < g_dialog_layout.n_ships; s++) {
        int cells[6];
        int n = bs_ship_cells(g_dialog_layout.row[s], g_dialog_layout.col[s], g_dialog_layout.lengths[s],
                              g_dialog_layout.vertical[s], cells);
        for (int k = 0; k < n; k++) {
            if (cells[k] >= 0 && cells[k] < BS_CELLS) {
                owner[cells[k]] = (unsigned char)s;
            }
        }
    }

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(30, 30, 30));
    SelectObject(hdc, g_font_small ? g_font_small : g_font);
    for (int c = 0; c < BS_SIZE; c++) {
        wchar_t lab[4];
        swprintf(lab, 4, L"%d", c + 1);
        RECT box = {board_x + c * cell, g_dialog_board_y, board_x + (c + 1) * cell, board_y};
        DrawTextW(hdc, lab, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    for (int r = 0; r < BS_SIZE; r++) {
        wchar_t lab[2] = {(wchar_t)(L'A' + r), 0};
        RECT box = {g_dialog_board_x, board_y + r * cell, board_x - scale_px(2), board_y + (r + 1) * cell};
        DrawTextW(hdc, lab, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    for (int r = 0; r < BS_SIZE; r++) {
        for (int c = 0; c < BS_SIZE; c++) {
            int i = cell_at(r, c);
            RECT box = {board_x + c * cell, board_y + r * cell, board_x + (c + 1) * cell - 1,
                        board_y + (r + 1) * cell - 1};
            COLORREF fill = RGB(248, 244, 238);
            if (owner[i] != 0xff) {
                fill = opening_ship_color(owner[i]);
            }
            HBRUSH br = CreateSolidBrush(fill);
            FillRect(hdc, &box, br);
            DeleteObject(br);
            HPEN pen = CreatePen(PS_SOLID, 1, RGB(120, 120, 120));
            HPEN old = SelectObject(hdc, pen);
            SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, box.left, box.top, box.right + 1, box.bottom + 1);
            SelectObject(hdc, old);
            DeleteObject(pen);
        }
    }

    for (int s = 0; s < g_dialog_layout.n_ships; s++) {
        int cells[6];
        int n = bs_ship_cells(g_dialog_layout.row[s], g_dialog_layout.col[s], g_dialog_layout.lengths[s],
                              g_dialog_layout.vertical[s], cells);
        if (n <= 0) {
            continue;
        }
        int r0 = cells[0] / BS_SIZE, c0 = cells[0] % BS_SIZE;
        int r1 = cells[n - 1] / BS_SIZE, c1 = cells[n - 1] % BS_SIZE;
        if (r1 < r0) {
            int tmp = r0;
            r0 = r1;
            r1 = tmp;
        }
        if (c1 < c0) {
            int tmp = c0;
            c0 = c1;
            c1 = tmp;
        }
        HPEN pen = CreatePen(PS_SOLID, 2, RGB(24, 24, 28));
        HPEN old = SelectObject(hdc, pen);
        SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, board_x + c0 * cell + 1, board_y + r0 * cell + 1, board_x + (c1 + 1) * cell - 1,
                  board_y + (r1 + 1) * cell - 1);
        SelectObject(hdc, old);
        DeleteObject(pen);
    }
}

static void draw_opening_legend(HDC hdc, int x, int y, int width) {
    int swatch = scale_px(14);
    int gap = scale_px(8);
    int row_h = scale_px(22);
    int cx = x;
    int cy = y;
    SelectObject(hdc, g_font_small ? g_font_small : g_font);
    SetTextColor(hdc, RGB(30, 30, 30));
    for (int s = 0; s < g_dialog_layout.n_ships; s++) {
        const wchar_t *name = s < 5 ? SHIP_NAMES[s] : L"自定义舰";
        int name_w = measure_text_w(g_dialog ? g_dialog : g_hwnd, g_font_small ? g_font_small : g_font, name);
        int need = swatch + scale_px(6) + name_w + gap;
        if (cx > x && cx + need > x + width) {
            cx = x;
            cy += row_h;
        }
        RECT chip = {cx, cy + scale_px(3), cx + swatch, cy + scale_px(3) + swatch};
        HBRUSH br = CreateSolidBrush(opening_ship_color(s));
        FillRect(hdc, &chip, br);
        DeleteObject(br);
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(24, 24, 28));
        HPEN old = SelectObject(hdc, pen);
        SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, chip.left, chip.top, chip.right, chip.bottom);
        SelectObject(hdc, old);
        DeleteObject(pen);
        TextOutW(hdc, cx + swatch + scale_px(6), cy + scale_px(2), name, (int)wcslen(name));
        cx += need;
    }
}

static LRESULT CALLBACK DialogProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(252, 250, 246));
        FillRect(hdc, &rc, bg);
        DeleteObject(bg);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(30, 30, 30));
        SelectObject(hdc, g_font);
        TextOutW(hdc, scale_px(16), scale_px(14), g_dialog_title, (int)wcslen(g_dialog_title));
        g_wrap_unclipped = 1;
        wrap_text(hdc, g_dialog_text, g_dialog_wrap_w > 40 ? g_dialog_wrap_w : rc.right - scale_px(48), scale_px(16),
                  scale_px(48), text_line_height(hdc), 1);
        g_wrap_unclipped = 0;
        if (g_dialog_show_board) {
            draw_opening_board(hdc);
            draw_opening_legend(hdc, scale_px(16), g_dialog_board_y + g_dialog_label_h + BS_SIZE * g_dialog_cell + scale_px(8),
                                rc.right - scale_px(32));
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == DLG_OK) {
            g_dialog_result = IDOK;
        } else if (id == DLG_YES) {
            g_dialog_result = IDYES;
        } else if (id == DLG_NO) {
            g_dialog_result = IDNO;
        } else if (id == DLG_UNFINISHED) {
            g_dialog_result = SAVE_UNFINISHED;
        } else {
            g_dialog_result = IDCANCEL;
        }
        g_dialog_done = 1;
        DestroyWindow(hwnd);
        return 0;
    }
    case WM_CLOSE:
        g_dialog_result = g_dialog_kind ? IDCANCEL : IDOK;
        g_dialog_done = 1;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (g_dialog == hwnd) {
            g_dialog = NULL;
        }
        g_dialog_done = 1;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static int show_app_dialog(HWND owner, const wchar_t *title, const wchar_t *text, int kind) {
    static int registered = 0;
    if (!registered) {
        WNDCLASSW wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = DialogProc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.lpszClassName = L"BattleshipDialog";
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        RegisterClassW(&wc);
        registered = 1;
    }

    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int work_w = work.right - work.left;
    int work_h = work.bottom - work.top;
    int max_client_w = work_w - 24;
    int max_client_h = work_h - 40;
    if (max_client_w < 320) {
        max_client_w = 320;
    }
    if (max_client_h < 220) {
        max_client_h = 220;
    }

    int client_w = scale_px(640);
    g_dialog_label_w = scale_px(22);
    g_dialog_label_h = scale_px(20);
    g_dialog_cell = scale_px(28);
    g_dialog_legend_h = 0;
    if (g_dialog_show_board) {
        int board_need = scale_px(32) + g_dialog_label_w + BS_SIZE * g_dialog_cell;
        if (client_w < board_need) {
            client_w = board_need;
        }
        if (client_w < scale_px(620)) {
            client_w = scale_px(620);
        }
    }
    if (client_w > max_client_w) {
        client_w = max_client_w;
    }
    int text_w = client_w - scale_px(32);
    /* Paint and measure with the same wrap width, and keep a right margin so a
       long path cannot run into the dialog edge. */
    int wrap_w = client_w - scale_px(48);
    if (wrap_w < 80) {
        wrap_w = 80;
    }
    g_dialog_wrap_w = wrap_w;
    int text_h = wrapped_text_height(owner, g_font, text, wrap_w) + scale_px(16);
    if (text_h < 48) {
        text_h = 48;
    }
    wcsncpy(g_dialog_title, title ? title : L"", 159);
    g_dialog_title[159] = 0;
    wcsncpy(g_dialog_text, text ? text : L"", 2047);
    g_dialog_text[2047] = 0;
    g_dialog_text_h = text_h;

    int board_block = 0;
    if (g_dialog_show_board) {
        g_dialog_legend_h = opening_legend_height(owner, text_w);
        int chrome = scale_px(16) + scale_px(32) + text_h + scale_px(10) + scale_px(8) + g_dialog_legend_h +
                     scale_px(16) + scale_px(36) + scale_px(16);
        int room = max_client_h - chrome - g_dialog_label_h;
        int fit_cell = room / BS_SIZE;
        if (fit_cell < g_dialog_cell) {
            g_dialog_cell = fit_cell;
        }
        if (g_dialog_cell < scale_px(18)) {
            g_dialog_cell = scale_px(18);
        }
        int board_w = g_dialog_label_w + BS_SIZE * g_dialog_cell;
        if (board_w + scale_px(32) > client_w) {
            g_dialog_cell = (client_w - scale_px(32) - g_dialog_label_w) / BS_SIZE;
            if (g_dialog_cell < 16) {
                g_dialog_cell = 16;
            }
            board_w = g_dialog_label_w + BS_SIZE * g_dialog_cell;
        }
        g_dialog_board_x = (client_w - board_w) / 2;
        if (g_dialog_board_x < scale_px(12)) {
            g_dialog_board_x = scale_px(12);
        }
        g_dialog_board_y = scale_px(48) + text_h + scale_px(12);
        board_block = g_dialog_label_h + BS_SIZE * g_dialog_cell + scale_px(8) + g_dialog_legend_h + scale_px(8);
    }

    int client_h = scale_px(16) + scale_px(32) + text_h + board_block + scale_px(16) + scale_px(36) + scale_px(16);
    if (client_h > max_client_h) {
        client_h = max_client_h;
    }

    RECT frame = {0, 0, client_w, client_h};
    AdjustWindowRectEx(&frame, WS_POPUP | WS_BORDER, FALSE, WS_EX_DLGMODALFRAME | WS_EX_TOPMOST);
    int width = frame.right - frame.left;
    int height = frame.bottom - frame.top;
    RECT owner_rc;
    GetWindowRect(owner, &owner_rc);
    int x = owner_rc.left + ((owner_rc.right - owner_rc.left) - width) / 2;
    int y = owner_rc.top + ((owner_rc.bottom - owner_rc.top) - height) / 2;
    if (x < work.left + 8) {
        x = work.left + 8;
    }
    if (y < work.top + 8) {
        y = work.top + 8;
    }
    if (x + width > work.right - 8) {
        x = work.right - 8 - width;
    }
    if (y + height > work.bottom - 8) {
        y = work.bottom - 8 - height;
    }

    g_dialog_done = 0;
    g_dialog_kind = kind;
    g_dialog_result = kind ? IDCANCEL : IDOK;
    EnableWindow(owner, FALSE);
    g_dialog = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, L"BattleshipDialog", title,
                               WS_POPUP | WS_BORDER, x, y, width, height, owner, NULL, GetModuleHandleW(NULL), NULL);

    int btn_h = scale_px(30);
    int btn_y = client_h - scale_px(16) - btn_h;
    if (kind) {
        int btn_gap = scale_px(12);
        int btn_w = scale_px(108);
        int need = btn_w * 3 + btn_gap * 2;
        if (need > client_w - scale_px(32)) {
            btn_w = (client_w - scale_px(32) - btn_gap * 2) / 3;
        }
        int btn_x = (client_w - (btn_w * 3 + btn_gap * 2)) / 2;
        if (btn_x < scale_px(12)) {
            btn_x = scale_px(12);
        }
        HWND win_btn = CreateWindowW(L"BUTTON", L"胜利", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, btn_x, btn_y, btn_w,
                                     btn_h, g_dialog, (HMENU)(INT_PTR)DLG_YES, GetModuleHandleW(NULL), NULL);
        HWND loss_btn = CreateWindowW(L"BUTTON", L"失败", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, btn_x + btn_w + btn_gap,
                                      btn_y, btn_w, btn_h, g_dialog, (HMENU)(INT_PTR)DLG_NO, GetModuleHandleW(NULL), NULL);
        HWND open_btn = CreateWindowW(L"BUTTON", L"未结束", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      btn_x + (btn_w + btn_gap) * 2, btn_y, btn_w, btn_h, g_dialog,
                                      (HMENU)(INT_PTR)DLG_UNFINISHED, GetModuleHandleW(NULL), NULL);
        SendMessageW(win_btn, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(loss_btn, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(open_btn, WM_SETFONT, (WPARAM)g_font, TRUE);
    } else {
        HWND ok = CreateWindowW(L"BUTTON", L"确定", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, client_w - scale_px(116),
                                btn_y, scale_px(88), btn_h, g_dialog, (HMENU)(INT_PTR)DLG_OK, GetModuleHandleW(NULL),
                                NULL);
        SendMessageW(ok, WM_SETFONT, (WPARAM)g_font, TRUE);
    }

    ShowWindow(g_dialog, SW_SHOW);
    SetForegroundWindow(g_dialog);

    MSG msg;
    while (!g_dialog_done && GetMessageW(&msg, NULL, 0, 0)) {
        if (!IsDialogMessageW(g_dialog, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    return g_dialog_result;
}

static void show_help(HWND hwnd) {
    wchar_t text[2400];
    swprintf(text, 2400,
             L"概率怎么算\n"
             L"对每一个尚未射击的格子，工具会寻找与当前标注一致的合法舰队布局：舰只横竖放置、不重叠、不越界，"
             L"并且覆盖所有尚未击沉的命中格。默认按 Hasbro 经典规则，允许舰只相邻。\n"
             L"某格命中概率 = 覆盖该格的一致布局数 / 全部一致布局数。这不是“剩余舰格÷剩余空格”的均匀估计。\n"
             L"开局空棋盘使用完整枚举得到的精确占用率。之后若一致布局太多、无法在短时间内穷尽，则对一致布局抽样，状态栏会写明“精确枚举”或“一致布局抽样”。\n\n"
             L"击沉怎么记\n"
             L"把右侧敌方舰标拖到棋盘上，盖住被击沉的那一艘。两艘舰并排时，各用自己的舰标，不会再把连在一起的命中格当成一艘更长的舰。\n"
             L"舰标盖住的格子按命中计算，不能改标注。把舰标拖回右侧会恢复原来的命中、未命中或未射击状态。\n\n"
             L"开局布阵和战绩库\n"
             L"主窗口的“推荐开局布阵”打开单独的布局窗口。打开后主窗口仍可操作。布局窗口里可以拖舰标自己摆放，已经放在棋盘上的舰标可以直接拖到新位置，不必先拖回右侧。冲突或越界时舰标留在原位。也可以点“重置”再随机给出一个高胜率布局。\n"
             L"命中后可以继续射击。两艘己方舰相邻时，对方更容易顺着命中格打到旁边的舰。推荐布局会降低这种相邻。官方规则仍允许相邻，相邻布局仍然合法。\n"
             L"五艘己方舰都放下后，点布局窗口里的“采用此布阵”保存这套开局布阵。没有放完时，这套布局不会被当成已采用。“保存本局胜负”在主窗口。\n"
             L"保存本局时选择胜利、失败或未结束。三种结果都会各存成一个本地文件。每局还会记下每一步射击的格子，以及该步是命中还是未命中。某些格子的历史命中率明显偏低时，下一步射击推荐和开局布阵都会考虑这一点。失败和未结束即使没有完整敌方布阵，也会保存已记录的命中、未命中和已放下的击沉舰标。未结束的对局不计入胜负比较。\n"
             L"对局文件目录：%ls\n"
             L"算法文件：%ls\n\n"
             L"为什么不采用纯贪心\n"
             L"每一步命中概率最高的格子，并不一定让整盘期望射击次数最少。推荐分数综合考虑当前命中概率、信息量、"
             L"命中后的追击与击沉确认，以及这一枪之后的估计剩余射击。红色越饱和，越建议作为下一步。"
             L"推荐射击的格子还会画上黑色叉号，格子中间的概率数字仍然可读。\n"
             L"右键格子打开菜单，可选命中、未命中、清除标记。被已放下舰标盖住的格子不能改。",
             g_db_dir[0] ? g_db_dir : L"（尚未确定路径）", g_algo_path[0] ? g_algo_path : L"（尚未确定路径）");
    show_app_dialog(hwnd, L"说明：概率与推荐", text, 0);
}

static void exe_directory(wchar_t *dir, int dir_len) {
    GetModuleFileNameW(NULL, dir, (DWORD)dir_len);
    wchar_t *slash = wcsrchr(dir, L'\\');
    if (slash) {
        *slash = 0;
    }
}

static void resolve_db_path(void) {
    wchar_t base[MAX_PATH];
    exe_directory(base, MAX_PATH);
    swprintf(g_algo_path, MAX_PATH, L"%ls\\hba_algorithm.dll", base);
    swprintf(g_db_path, MAX_PATH, L"%ls\\data", base);
    swprintf(g_db_dir, MAX_PATH, L"%ls\\data\\games", base);
}

static int games_dir_empty(void) {
    wchar_t pattern[MAX_PATH];
    swprintf(pattern, MAX_PATH, L"%ls\\*.hbg", g_db_dir);
    WIN32_FIND_DATAW fd;
    HANDLE find = FindFirstFileW(pattern, &fd);
    if (find == INVALID_HANDLE_VALUE) {
        return 1;
    }
    FindClose(find);
    return 0;
}

static void import_legacy_games(void) {
    if (!games_dir_empty()) {
        return;
    }
    wchar_t legacy[MAX_PATH];
    wchar_t base[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        swprintf(legacy, MAX_PATH, L"%ls\\HasbroBattleshipAdvisor\\games.txt", base);
        bs_games_import_hba1_w(legacy, g_db_dir);
    }
    if (!games_dir_empty()) {
        return;
    }
    exe_directory(base, MAX_PATH);
    swprintf(legacy, MAX_PATH, L"%ls\\HasbroBattleshipAdvisor-games.txt", base);
    bs_games_import_hba1_w(legacy, g_db_dir);
}

static void load_database(void) {
    resolve_db_path();
    CreateDirectoryW(g_db_path, NULL);
    CreateDirectoryW(g_db_dir, NULL);
    import_legacy_games();
    bs_games_load_dir_w(&g_db, g_db_dir);
}

static int save_game_file(const BsGameRecord *rec) {
    CreateDirectoryW(g_db_path, NULL);
    CreateDirectoryW(g_db_dir, NULL);
    if (!bs_game_save_dir_w(rec, g_db_dir, g_last_game_path, MAX_PATH)) {
        return 0;
    }
    return bs_games_load_dir_w(&g_db, g_db_dir);
}

static wchar_t g_layout_text[1800];
static ShipIcon g_lay_icon[BS_MAX_SHIPS];
static int g_lay_cover[BS_CELLS];
static RECT g_lay_tray[BS_MAX_SHIPS];
static int g_lay_cell = 32;
static int g_lay_board_x;
static int g_lay_board_y;
static int g_lay_label_w = 24;
static int g_lay_label_h = 22;
static int g_lay_text_h = 80;
static int g_lay_drag = -1;
static int g_lay_from_board;
static int g_lay_vertical;
static int g_lay_x;
static int g_lay_y;
static HFONT g_lay_font;
static HFONT g_lay_title_font;
static HFONT g_lay_label_font;
static int g_lay_font_scale;
static int g_lay_font_px = 16;
static int g_lay_title_px = 22;
static int g_lay_label_px = 15;
static int g_lay_scroll_x;
static int g_lay_scroll_y;
static int g_lay_content_w;
static int g_lay_content_h;
static int g_lay_title_y;
static int g_lay_title_h;
static int g_lay_text_y;
static int g_lay_text_x;
static int g_lay_text_w;
static int g_lay_btn_y;
static int g_lay_btn_w;
static int g_lay_btn_h;
static int g_lay_pad;
static int g_lay_fitting;

static void layout_rebuild_cover(void) {
    for (int i = 0; i < BS_CELLS; i++) {
        g_lay_cover[i] = -1;
    }
    for (int s = 0; s < g_cfg.n_ships; s++) {
        if (!g_lay_icon[s].placed) {
            continue;
        }
        int cells[6];
        int n = bs_ship_cells(g_lay_icon[s].row, g_lay_icon[s].col, g_cfg.lengths[s], g_lay_icon[s].vertical, cells);
        for (int k = 0; k < n; k++) {
            g_lay_cover[cells[k]] = s;
        }
    }
}

static int layout_placed_count(void) {
    int n = 0;
    for (int s = 0; s < g_cfg.n_ships; s++) {
        n += g_lay_icon[s].placed ? 1 : 0;
    }
    return n;
}

static void layout_clear_placement(void) {
    memset(g_lay_icon, 0, sizeof(g_lay_icon));
    layout_rebuild_cover();
    g_own_ready = 0;
}

static void layout_apply_pick(void) {
    layout_clear_placement();
    for (int s = 0; s < g_opening.layout.n_ships && s < g_cfg.n_ships; s++) {
        g_lay_icon[s].placed = 1;
        g_lay_icon[s].row = g_opening.layout.row[s];
        g_lay_icon[s].col = g_opening.layout.col[s];
        g_lay_icon[s].vertical = g_opening.layout.vertical[s];
    }
    layout_rebuild_cover();
    g_opening_ready = 1;
}

static void layout_fill_text(void) {
    wchar_t text[1800];
    wcscpy(text, L"命中后可以继续射击。两艘己方舰相邻时，对方更容易顺着命中格打到旁边的舰。"
                 L"推荐布局会降低这种相邻。官方规则仍允许相邻，相邻布局仍然合法。\n");
    if (!g_opening_ready) {
        wcscat(text, L"还没有推荐布局。点“重置”会随机给出一个高胜率布局。");
    } else if (g_opening.db_games <= 0) {
        wchar_t extra[700];
        swprintf(extra, 700,
                 L"本地战绩库为空。下面只报告有限的先验模拟，不是实测胜率。\n"
                 L"本次只比较了 %d 个合法布局。先验按连击计算：命中后继续射击，未命中才换手；对手会顺着命中格追击相邻格。\n"
                 L"本布局只模拟了 %d 局，其中 %d 局我方不落后。样本很小，这个比例不能当成胜率。",
                 g_opening.candidates, g_opening.prior_played, g_opening.prior_wins);
        wcscat(text, extra);
    } else if (!g_opening.used_history) {
        wchar_t extra[700];
        swprintf(extra, 700,
                 L"本地已有 %d 局，但没有与此布阵足够接近的我方布阵。下面只报告有限的先验模拟，不是实测胜率。\n"
                 L"本次从 %d 个合法布局中选取。先验按连击计算：命中后继续射击。\n"
                 L"本布局只模拟了 %d 局，其中 %d 局我方不落后。样本很小，这个比例不能当成胜率。",
                 g_opening.db_games, g_opening.candidates, g_opening.prior_played, g_opening.prior_wins);
        wcscat(text, extra);
    } else {
        wchar_t extra[700];
        swprintf(extra, 700,
                 L"下面是有限样本的混合参考，不是实测胜率。先验按连击计算：命中后继续射击。\n"
                 L"先验只模拟了 %d 局，其中 %d 局我方不落后。本地相近布阵 %d 局，其中 %d 胜。本次从 %d 个合法布局中选取。",
                 g_opening.prior_played, g_opening.prior_wins, g_opening.similar_n, g_opening.similar_wins,
                 g_opening.candidates);
        wcscat(text, extra);
    }
    if (g_opening.enemy_records > 0) {
        wchar_t extra[160];
        swprintf(extra, 160, L"\n开局比较还参考了 %d 局敌方位置。历史命中率明显偏低的格子，会降低被先搜到的机会。",
                 g_opening.enemy_records);
        wcscat(text, extra);
    }
    wcscat(text, L"\n从右侧把己方舰标拖到棋盘上，已放下的舰标也可以直接拖到新位置。按住左键时右键旋转。"
                 L"不能重叠或出界；冲突时舰标留在原位。已放下的舰标也可以拖回右侧。"
                 L"五艘都放下之前，不会把这套布局当成已采用。");
    wcsncpy(g_layout_text, text, 1799);
    g_layout_text[1799] = 0;
}

static int layout_same(const BsLayout *a, const BsLayout *b) {
    if (a->n_ships != b->n_ships) {
        return 0;
    }
    for (int s = 0; s < a->n_ships; s++) {
        if (a->row[s] != b->row[s] || a->col[s] != b->col[s] || a->vertical[s] != b->vertical[s] ||
            a->lengths[s] != b->lengths[s]) {
            return 0;
        }
    }
    return 1;
}

static void recommend_opening(HWND hwnd) {
    BsLayout previous = g_opening.layout;
    int had_layout = g_opening_ready;
    int made = 0;
    for (int attempt = 0; attempt < 8; attempt++) {
        g_open_seed = g_open_seed * 1664525u + 1013904223u + (unsigned)GetTickCount() + (unsigned)attempt;
        if (!bs_recommend_opening(&g_cfg, &g_db, g_open_seed, &g_opening)) {
            continue;
        }
        made = 1;
        if (!had_layout || !layout_same(&previous, &g_opening.layout)) {
            break;
        }
    }
    if (!made) {
        show_app_dialog(hwnd, L"开局布阵", L"当前舰队无法生成合法开局布阵。", 0);
        return;
    }
    layout_apply_pick();
    layout_fill_text();
}

static void adopt_opening(HWND hwnd) {
    if (layout_placed_count() != g_cfg.n_ships) {
        show_app_dialog(hwnd, L"采用布阵", L"请先把五艘己方舰都放到布局棋盘上。没有放完时，不会把这套布局当成已采用。", 0);
        return;
    }
    BsLayout layout;
    memset(&layout, 0, sizeof(layout));
    layout.n_ships = g_cfg.n_ships;
    for (int s = 0; s < g_cfg.n_ships; s++) {
        layout.lengths[s] = g_cfg.lengths[s];
        layout.row[s] = g_lay_icon[s].row;
        layout.col[s] = g_lay_icon[s].col;
        layout.vertical[s] = g_lay_icon[s].vertical;
    }
    if (!bs_layout_legal(&g_cfg, &layout)) {
        show_app_dialog(hwnd, L"采用布阵", L"当前布局不合法。舰标不能重叠或超出棋盘。", 0);
        return;
    }
    push_undo();
    g_own_layout = layout;
    g_own_ready = 1;
    g_opening.layout = layout;
    g_opening_ready = 1;
    show_app_dialog(hwnd, L"已采用开局布阵", L"本局我方布阵已记下。对局结束后可在主窗口保存胜负，供以后的开局推荐使用。", 0);
}

static void save_finished_game(HWND hwnd) {
    int ans = show_app_dialog(hwnd, L"保存本局",
                             L"选择“胜利”、“失败”或“未结束”。失败和未结束也会保存已记录的命中、未命中、击沉位置，以及每一步射击的格子和结果。每个对局写成单独的本地文件。",
                             1);
    if (ans != IDYES && ans != IDNO && ans != SAVE_UNFINISHED) {
        return;
    }
    BsGameRecord rec;
    memset(&rec, 0, sizeof(rec));
    rec.outcome = ans == IDYES ? BS_OUTCOME_WIN : ans == SAVE_UNFINISHED ? BS_OUTCOME_UNFINISHED : BS_OUTCOME_LOSS;
    rec.win = rec.outcome == BS_OUTCOME_WIN;
    rec.has_own = g_own_ready;
    rec.n_ships = g_cfg.n_ships;
    for (int s = 0; s < g_cfg.n_ships; s++) {
        rec.lengths[s] = g_cfg.lengths[s];
    }
    if (g_own_ready) {
        bs_layout_occupancy(&g_own_layout, rec.own_occ);
    }
    int placed = 0;
    int shots = 0;
    int hits = 0;
    int misses = 0;
    for (int i = 0; i < g_cfg.n_ships; i++) {
        if (!g_icon[i].placed) {
            continue;
        }
        rec.sunk_len[placed] = g_cfg.lengths[i];
        rec.sunk_row[placed] = g_icon[i].row;
        rec.sunk_col[placed] = g_icon[i].col;
        rec.sunk_vertical[placed] = g_icon[i].vertical;
        placed++;
    }
    rec.sunk_n = placed;
    rec.enemy_complete = placed == g_cfg.n_ships;
    for (int i = 0; i < BS_CELLS; i++) {
        int mark = g_board.cells[i];
        if (g_cover[i] >= 0) {
            mark = BS_SUNK;
        }
        rec.enemy_mark[i] = (unsigned char)mark;
        if (mark == BS_HIT || mark == BS_SUNK) {
            rec.enemy_occ[i] = 1;
            hits++;
        } else if (mark == BS_MISS) {
            misses++;
        }
        if (mark != BS_UNKNOWN) {
            shots++;
            rec.enemy_known = 1;
        }
    }
    rec.shots = shots;
    rec.shot_n = 0;
    for (int s = 0; s < g_shot_n && rec.shot_n < BS_CELLS; s++) {
        int cell = g_shot_cell[s];
        int mark = (cell >= 0 && cell < BS_CELLS) ? g_board.cells[cell] : BS_UNKNOWN;
        if (cell >= 0 && cell < BS_CELLS && g_cover[cell] >= 0) {
            mark = BS_SUNK;
        }
        if (mark != BS_HIT && mark != BS_MISS && mark != BS_SUNK) {
            continue;
        }
        rec.shot_cell[rec.shot_n] = cell;
        rec.shot_hit[rec.shot_n] = (mark == BS_MISS) ? 0 : 1;
        rec.shot_n++;
    }
    for (int i = 0; i < BS_CELLS; i++) {
        int mark = g_cover[i] >= 0 ? BS_SUNK : g_board.cells[i];
        if (mark != BS_HIT && mark != BS_MISS && mark != BS_SUNK) {
            continue;
        }
        int found = 0;
        for (int s = 0; s < rec.shot_n; s++) {
            if (rec.shot_cell[s] == i) {
                found = 1;
                break;
            }
        }
        if (!found && rec.shot_n < BS_CELLS) {
            rec.shot_cell[rec.shot_n] = i;
            rec.shot_hit[rec.shot_n] = (mark == BS_MISS) ? 0 : 1;
            rec.shot_n++;
        }
    }
    if (!save_game_file(&rec)) {
        show_app_dialog(hwnd, L"保存失败", L"无法写入本地对局文件。请确认程序目录可写。", 0);
        return;
    }
    analyze_now();
    wchar_t msg[900];
    swprintf(msg, 900,
             L"已保存本局%ls。本地现有 %d 局。\n文件：\n%ls\n%ls\n已记录命中 %d 格、未命中 %d 格、击沉舰标 %d 艘，并记下 %d 步射击。\n%ls",
             rec.outcome == BS_OUTCOME_WIN ? L"胜利" : rec.outcome == BS_OUTCOME_UNFINISHED ? L"未结束" : L"失败", g_db.n,
             g_last_game_path,
             rec.outcome == BS_OUTCOME_UNFINISHED
                 ? (rec.has_own ? L"未结束的对局已记下我方布阵和已记录的敌方位置。这一局不计入胜负比较。"
                                : L"未结束的对局已保存已记录的敌方位置。本局没有采用开局布阵，所以没有保存我方布局。")
                 : rec.has_own ? L"已记录我方布阵，可用于以后的开局比较。"
                               : L"本局没有采用开局布阵，所以没有保存我方布局。这一局的胜负不会用于以后比较我方布阵。",
             hits, misses, placed, rec.shot_n,
             rec.enemy_complete ? L"五艘敌舰都已放下，这是完整敌方布阵。"
                                : L"敌方布阵还不完整，但已记录的位置会用于以后的射击推荐和开局比较。");
    show_app_dialog(hwnd, L"战绩已保存", msg, 0);
    InvalidateRect(hwnd, NULL, FALSE);
}

static void apply_fleet_from_ui(HWND hwnd) {
    int lengths[5];
    for (int i = 0; i < 5; i++) {
        wchar_t buf[16];
        GetWindowTextW(g_fleet_edit[i], buf, 16);
        lengths[i] = _wtoi(buf);
        if (lengths[i] < 1 || lengths[i] > 6) {
            show_app_dialog(hwnd, L"舰队设置", L"舰长必须是 1 到 6 的整数。", 0);
            return;
        }
    }
    push_undo();
    for (int i = 0; i < BS_MAX_SHIPS; i++) {
        return_icon_to_tray(i);
    }
    reset_icons();
    for (int i = 0; i < 5; i++) {
        g_cfg.lengths[i] = lengths[i];
    }
    g_cfg.n_ships = 5;
    g_cfg.ships_may_touch = SendMessageW(g_touch, BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_cfg.announce_hit_ship = SendMessageW(g_announce, BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_own_ready = 0;
    g_opening_ready = 0;
    layout_clear_placement();
    if (g_layout_hwnd) {
        recommend_opening(g_layout_hwnd);
        layout_window_refresh();
    }
    analyze_now();
    InvalidateRect(hwnd, NULL, TRUE);
}

static HWND make_button(HWND parent, int id, const wchar_t *text) {
    HWND h = CreateWindowW(L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, parent,
                           (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)g_font, TRUE);
    return h;
}

static void create_controls(HWND hwnd) {
    g_btn_miss = make_button(hwnd, ID_MISS, L"未命中 (M)");
    g_btn_hit = make_button(hwnd, ID_HIT, L"命中 (H)");
    g_btn_clear = make_button(hwnd, ID_CLEAR, L"未确认");
    g_btn_undo = make_button(hwnd, ID_UNDO, L"撤销");
    g_btn_new = make_button(hwnd, ID_NEW, L"新对局");
    g_btn_help = make_button(hwnd, ID_HELP, L"说明");
    g_btn_recalc = make_button(hwnd, ID_RECALC, L"重算");
    g_btn_apply = make_button(hwnd, ID_APPLY_FLEET, L"应用舰队");
    g_btn_opening = make_button(hwnd, ID_OPENING, L"推荐开局布阵");
    g_btn_save = make_button(hwnd, ID_SAVE, L"保存本局胜负");

    g_fleet_label = CreateWindowW(L"STATIC", L"舰队长度", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hwnd, NULL,
                                  GetModuleHandleW(NULL), NULL);
    SendMessageW(g_fleet_label, WM_SETFONT, (WPARAM)g_font, TRUE);
    for (int i = 0; i < 5; i++) {
        g_fleet_edit[i] = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_NUMBER, 0, 0, 10, 10,
                                        hwnd, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_fleet_edit[i], WM_SETFONT, (WPARAM)g_font, TRUE);
        wchar_t buf[8];
        swprintf(buf, 8, L"%d", g_cfg.lengths[i]);
        SetWindowTextW(g_fleet_edit[i], buf);
    }
    g_touch = CreateWindowW(L"BUTTON", L"允许舰只相邻（官方规则）", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 0, 0, 10,
                            10, hwnd, (HMENU)ID_TOUCH, GetModuleHandleW(NULL), NULL);
    g_announce = CreateWindowW(L"BUTTON", L"对局通报命中/击沉舰种", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 0, 0, 10,
                               10, hwnd, (HMENU)ID_ANNOUNCE, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_touch, WM_SETFONT, (WPARAM)g_font, TRUE);
    SendMessageW(g_announce, WM_SETFONT, (WPARAM)g_font, TRUE);
    SendMessageW(g_touch, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(g_announce, BM_SETCHECK, BST_CHECKED, 0);

    g_note = CreateWindowW(L"STATIC",
                           L"右键格子打开菜单，可选命中、未命中、清除标记。被已放下舰标盖住的格子不能改。击沉请把右侧舰标拖到棋盘上。",
                           WS_CHILD, 0, 0, 10, 10, hwnd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_note, WM_SETFONT, (WPARAM)g_font_small, TRUE);

    g_status = CreateWindowW(L"STATIC", L"", WS_CHILD, 0, 0, 10, 10, hwnd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_status, WM_SETFONT, (WPARAM)g_font, TRUE);
    g_help = CreateWindowW(
        L"STATIC",
        L"右键格子打开菜单，可选命中、未命中、清除标记。被已放下舰标盖住的格子不能改。每次标注后自动重算。"
        L"格子数字是命中概率。黑叉标出推荐射击的格子。窗口可缩放或最大化；放不下时会出现滚动条。",
        WS_CHILD, 0, 0, 10, 10, hwnd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_help, WM_SETFONT, (WPARAM)g_font_small, TRUE);
}

static int hit_test_cell(int x, int y) {
    int cx = x + g_scroll_x;
    int cy = y + g_scroll_y;
    int cell = g_layout.cell > 0 ? g_layout.cell : MIN_CELL;
    int c = (cx - g_layout.board_x) / cell;
    int r = (cy - g_layout.board_y) / cell;
    if (cx < g_layout.board_x || cy < g_layout.board_y || c < 0 || c > 9 || r < 0 || r > 9) {
        return -1;
    }
    return cell_at(r, c);
}

static LRESULT CALLBACK PopupProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        HWND owner = GetWindow(hwnd, GW_OWNER);
        DestroyWindow(hwnd);
        g_popup = NULL;
        if (owner) {
            SendMessageW(owner, WM_COMMAND, MAKEWPARAM(id, 0), 0);
        }
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE) {
            DestroyWindow(hwnd);
            g_popup = NULL;
        }
        return 0;
    case WM_DESTROY:
        if (g_popup == hwnd) {
            g_popup = NULL;
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void close_popup(void) {
    if (g_popup) {
        DestroyWindow(g_popup);
        g_popup = NULL;
    }
}

static void show_cell_menu(HWND hwnd, int cell, int screen_x, int screen_y) {
    if (cell < 0) {
        return;
    }
    close_popup();
    g_sel = cell;
    g_menu_cell = cell;
    InvalidateRect(hwnd, NULL, FALSE);

    static int registered = 0;
    if (!registered) {
        WNDCLASSW wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = PopupProc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.lpszClassName = L"BattleshipMarkPopup";
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        RegisterClassW(&wc);
        registered = 1;
    }

    const wchar_t *labels[] = {L"命中", L"未命中", L"清除标记"};
    const int ids[] = {IDM_HIT, IDM_MISS, IDM_UNKNOWN};
    int width = 240;
    HDC measure = GetDC(hwnd);
    HGDIOBJ old_font = SelectObject(measure, g_font ? g_font : GetStockObject(DEFAULT_GUI_FONT));
    for (int i = 0; i < 3; i++) {
        SIZE sz;
        if (GetTextExtentPoint32W(measure, labels[i], (int)wcslen(labels[i]), &sz) && sz.cx + 48 > width) {
            width = sz.cx + 48;
        }
    }
    SelectObject(measure, old_font);
    ReleaseDC(hwnd, measure);
    int row_h = scale_px(34);
    int height = scale_px(12) + row_h * 3;
    RECT client_rc;
    GetClientRect(hwnd, &client_rc);
    POINT origin = {0, 0};
    ClientToScreen(hwnd, &origin);
    /* Keep the popup border strictly inside the owner client area. */
    int pad = scale_px(12);
    if (pad < 12) {
        pad = 12;
    }
    RECT bounds = {origin.x + pad, origin.y + pad, origin.x + client_rc.right - pad,
                   origin.y + client_rc.bottom - pad};
    if (bounds.right < bounds.left + 1) {
        bounds.left = origin.x;
        bounds.right = origin.x + client_rc.right;
    }
    if (bounds.bottom < bounds.top + 1) {
        bounds.top = origin.y;
        bounds.bottom = origin.y + client_rc.bottom;
    }
    if (width > bounds.right - bounds.left) {
        width = bounds.right - bounds.left;
    }
    if (height > bounds.bottom - bounds.top) {
        height = bounds.bottom - bounds.top;
    }
    if (screen_x + width > bounds.right) {
        screen_x = bounds.right - width;
    }
    if (screen_y + height > bounds.bottom) {
        screen_y = bounds.bottom - height;
    }
    if (screen_x < bounds.left) {
        screen_x = bounds.left;
    }
    if (screen_y < bounds.top) {
        screen_y = bounds.top;
    }
    g_popup = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"BattleshipMarkPopup", L"标注格子",
                              WS_POPUP | WS_BORDER, screen_x, screen_y, width, height, hwnd, NULL,
                              GetModuleHandleW(NULL), NULL);
    for (int i = 0; i < 3; i++) {
        HWND btn = CreateWindowW(L"BUTTON", labels[i], WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | BS_LEFT, scale_px(6),
                                 scale_px(6) + i * row_h, width - scale_px(14), scale_px(30), g_popup,
                                 (HMENU)(INT_PTR)ids[i], GetModuleHandleW(NULL), NULL);
        SendMessageW(btn, WM_SETFONT, (WPARAM)g_font, TRUE);
    }
    ShowWindow(g_popup, SW_SHOW);
    {
        RECT placed;
        GetWindowRect(g_popup, &placed);
        int placed_w = placed.right - placed.left;
        int placed_h = placed.bottom - placed.top;
        int placed_x = placed.left;
        int placed_y = placed.top;
        if (placed_w > bounds.right - bounds.left) {
            placed_w = bounds.right - bounds.left;
        }
        if (placed_h > bounds.bottom - bounds.top) {
            placed_h = bounds.bottom - bounds.top;
        }
        if (placed_x + placed_w > bounds.right) {
            placed_x = bounds.right - placed_w;
        }
        if (placed_y + placed_h > bounds.bottom) {
            placed_y = bounds.bottom - placed_h;
        }
        if (placed_x < bounds.left) {
            placed_x = bounds.left;
        }
        if (placed_y < bounds.top) {
            placed_y = bounds.top;
        }
        if (placed_x != placed.left || placed_y != placed.top || placed_w != placed.right - placed.left ||
            placed_h != placed.bottom - placed.top) {
            SetWindowPos(g_popup, NULL, placed_x, placed_y, placed_w, placed_h, SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
    SetForegroundWindow(g_popup);
}

static void scroll_to(HWND hwnd, int bar, int pos) {
    if (bar == SB_HORZ) {
        g_scroll_x = pos;
    } else {
        g_scroll_dir = pos < g_scroll_y ? -1 : (pos > g_scroll_y ? 1 : 0);
        g_scroll_y = pos;
    }
    layout_controls(hwnd);
}

static void handle_scroll(HWND hwnd, int bar, WPARAM wParam) {
    SCROLLINFO si;
    memset(&si, 0, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_ALL;
    GetScrollInfo(hwnd, bar, &si);
    int pos = si.nPos;
    switch (LOWORD(wParam)) {
    case SB_LINELEFT:
        pos -= 24;
        break;
    case SB_LINERIGHT:
        pos += 24;
        break;
    case SB_PAGELEFT:
        pos -= (int)si.nPage;
        break;
    case SB_PAGERIGHT:
        pos += (int)si.nPage;
        break;
    case SB_THUMBTRACK:
    case SB_THUMBPOSITION:
        pos = si.nTrackPos;
        break;
    default:
        break;
    }
    scroll_to(hwnd, bar, pos);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        create_controls(hwnd);
        analyze_now();
        layout_controls(hwnd);
        return 0;
    case WM_SIZE:
    case WM_WINDOWPOSCHANGED:
    case WM_EXITSIZEMOVE:
        layout_controls(hwnd);
        if (msg != WM_SIZE) {
            break;
        }
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mmi = (MINMAXINFO *)lParam;
        mmi->ptMinTrackSize.x = 640;
        mmi->ptMinTrackSize.y = 480;
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        int width = rc.right - rc.left;
        int height = rc.bottom - rc.top;
        if (width < 1) {
            width = 1;
        }
        if (height < 1) {
            height = 1;
        }
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, width, height);
        HGDIOBJ old_bmp = SelectObject(mem, bmp);
        HBRUSH bg = CreateSolidBrush(RGB(252, 250, 246));
        FillRect(mem, &rc, bg);
        DeleteObject(bg);
        int view_bottom = rc.bottom - g_footer_h;
        if (view_bottom < 1) {
            view_bottom = 1;
        }
        HRGN clip = CreateRectRgn(0, 0, rc.right, view_bottom);
        SelectClipRgn(mem, clip);
        SetViewportOrgEx(mem, -g_scroll_x, -g_scroll_y, NULL);
        draw_board(mem);
        draw_side(mem);
        draw_note(mem);
        if (g_footer_h <= 0) {
            draw_status_block(mem, rc.right);
        }
        SelectClipRgn(mem, NULL);
        DeleteObject(clip);
        SetViewportOrgEx(mem, 0, 0, NULL);
        if (g_footer_h > 0) {
            RECT band = {0, view_bottom, rc.right, rc.bottom};
            HBRUSH band_br = CreateSolidBrush(RGB(252, 250, 246));
            FillRect(mem, &band, band_br);
            DeleteObject(band_br);
            HPEN pen = CreatePen(PS_SOLID, 1, RGB(210, 206, 198));
            HPEN old = SelectObject(mem, pen);
            MoveToEx(mem, 0, view_bottom, NULL);
            LineTo(mem, rc.right, view_bottom);
            SelectObject(mem, old);
            DeleteObject(pen);
            draw_status_block(mem, rc.right);
        }
        BitBlt(hdc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left,
               ps.rcPaint.bottom - ps.rcPaint.top, mem, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
        SelectObject(mem, old_bmp);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        SetFocus(hwnd);
        int click_y = GET_Y_LPARAM(lParam);
        RECT client_rc;
        GetClientRect(hwnd, &client_rc);
        if (g_footer_h > 0 && click_y >= client_rc.bottom - g_footer_h) {
            return 0;
        }
        int cx = GET_X_LPARAM(lParam) + g_scroll_x;
        int cy = click_y + g_scroll_y;
        int tray = -1;
        for (int i = 0; i < g_cfg.n_ships; i++) {
            if (!g_icon[i].placed && cx >= g_tray_rc[i].left && cx < g_tray_rc[i].right + scale_px(120) &&
                cy >= g_tray_rc[i].top && cy < g_tray_rc[i].bottom) {
                tray = i;
                break;
            }
        }
        int cell = hit_test_cell(GET_X_LPARAM(lParam), click_y);
        if (tray >= 0) {
            g_drag_ship = tray;
            g_drag_from_board = 0;
            g_drag_vertical = 0;
            g_drag_x = cx;
            g_drag_y = cy;
            SetCapture(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
            UpdateWindow(hwnd);
            return 0;
        }
        if (cell >= 0 && g_cover[cell] >= 0) {
            g_drag_ship = g_cover[cell];
            g_drag_from_board = 1;
            g_drag_vertical = g_icon[g_drag_ship].vertical;
            g_drag_x = cx;
            g_drag_y = cy;
            SetCapture(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
            UpdateWindow(hwnd);
            return 0;
        }
        if (cell >= 0) {
            g_sel = cell;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g_drag_ship >= 0) {
            g_drag_x = GET_X_LPARAM(lParam) + g_scroll_x;
            g_drag_y = GET_Y_LPARAM(lParam) + g_scroll_y;
            InvalidateRect(hwnd, NULL, FALSE);
            UpdateWindow(hwnd);
        }
        return 0;
    case WM_RBUTTONDOWN:
        if (g_drag_ship >= 0 && !g_drag_from_board) {
            g_drag_vertical = !g_drag_vertical;
            InvalidateRect(hwnd, NULL, FALSE);
            UpdateWindow(hwnd);
            return 0;
        }
        break;
    case WM_RBUTTONUP:
        if (g_drag_ship >= 0) {
            return 0;
        }
        {
            POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            RECT client_rc;
            GetClientRect(hwnd, &client_rc);
            if (g_footer_h > 0 && pt.y >= client_rc.bottom - g_footer_h) {
                return 0;
            }
            int cell = hit_test_cell(pt.x, pt.y);
            if (cell >= 0 && g_cover[cell] >= 0) {
                show_app_dialog(hwnd, L"格子已锁定", L"这格被已击沉的舰标盖住，不能改标注。把该舰标拖回右侧即可恢复原来的状态。", 0);
                return 0;
            }
            if (cell >= 0) {
                ClientToScreen(hwnd, &pt);
                show_cell_menu(hwnd, cell, pt.x, pt.y);
                return 0;
            }
        }
        break;
    case WM_LBUTTONUP:
        if (g_drag_ship >= 0) {
            int ship = g_drag_ship;
            int from_board = g_drag_from_board;
            int vertical = g_drag_vertical;
            g_drag_ship = -1;
            ReleaseCapture();
            int cell = hit_test_cell(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            if (from_board) {
                int cx = GET_X_LPARAM(lParam) + g_scroll_x;
                int over_tray = cell < 0 && cx >= g_layout.side_x;
                if (over_tray || (GET_X_LPARAM(lParam) + g_scroll_x >= g_layout.side_x && cell < 0)) {
                    push_undo();
                    return_icon_to_tray(ship);
                    analyze_now();
                } else if (cell >= 0) {
                    show_app_dialog(hwnd, L"舰标不能改放", L"已放下的舰标不能直接改到别的格子。请先拖回右侧，再重新放下。", 0);
                }
            } else if (cell >= 0) {
                int row = cell / 10;
                int col = cell % 10;
                int len = g_cfg.lengths[ship];
                if (!vertical && col + len > 10) {
                    col = 10 - len;
                }
                if (vertical && row + len > 10) {
                    row = 10 - len;
                }
                InvalidateRect(hwnd, NULL, FALSE);
                UpdateWindow(hwnd);
                try_place_icon(hwnd, ship, row, col, vertical);
            }
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        return 0;
    case WM_CONTEXTMENU: {
        if (g_drag_ship >= 0) {
            return 0;
        }
        if ((HWND)wParam == hwnd) {
            POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (pt.x == -1 && pt.y == -1) {
                GetCursorPos(&pt);
            }
            POINT client = pt;
            ScreenToClient(hwnd, &client);
            RECT client_rc;
            GetClientRect(hwnd, &client_rc);
            if (g_footer_h > 0 && client.y >= client_rc.bottom - g_footer_h) {
                return 0;
            }
            int cell = hit_test_cell(client.x, client.y);
            if (cell >= 0 && g_cover[cell] >= 0) {
                show_app_dialog(hwnd, L"格子已锁定", L"这格被已击沉的舰标盖住，不能改标注。把该舰标拖回右侧即可恢复原来的状态。", 0);
                return 0;
            }
            if (g_popup) {
                return 0;
            }
            if (cell < 0) {
                cell = g_sel;
                RECT box;
                GetClientRect(hwnd, &box);
                pt.x = box.left + 40;
                pt.y = box.top + 40;
                ClientToScreen(hwnd, &pt);
            }
            show_cell_menu(hwnd, cell, pt.x, pt.y);
            return 0;
        }
        break;
    }
    case WM_HSCROLL:
        handle_scroll(hwnd, SB_HORZ, wParam);
        return 0;
    case WM_VSCROLL:
        handle_scroll(hwnd, SB_VERT, wParam);
        return 0;
    case WM_MOUSEWHEEL: {
        SetFocus(hwnd);
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        int step = (delta / WHEEL_DELTA) * 48;
        g_scroll_dir = step > 0 ? -1 : (step < 0 ? 1 : 0);
        g_scroll_y -= step;
        layout_controls(hwnd);
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == IDM_HIT) {
            paint_cell(hwnd, g_menu_cell >= 0 ? g_menu_cell : g_sel, BS_HIT);
        } else if (id == IDM_MISS) {
            paint_cell(hwnd, g_menu_cell >= 0 ? g_menu_cell : g_sel, BS_MISS);
        } else if (id == IDM_UNKNOWN) {
            paint_cell(hwnd, g_menu_cell >= 0 ? g_menu_cell : g_sel, BS_UNKNOWN);
        } else if (id == ID_MISS) {
            paint_cell(hwnd, g_sel, BS_MISS);
        } else if (id == ID_HIT) {
            paint_cell(hwnd, g_sel, BS_HIT);
        } else if (id == ID_CLEAR) {
            paint_cell(hwnd, g_sel, BS_UNKNOWN);
        } else if (id == ID_UNDO) {
            if (g_undo_n > 0) {
                restore_snapshot(&g_undo[--g_undo_n]);
                analyze_now();
                InvalidateRect(hwnd, NULL, FALSE);
            }
        } else if (id == ID_NEW) {
            push_undo();
            bs_clear_board(&g_board);
            reset_icons();
            clear_shots();
            g_own_ready = 0;
            g_opening_ready = 0;
            analyze_now();
            InvalidateRect(hwnd, NULL, FALSE);
        } else if (id == ID_HELP) {
            show_help(hwnd);
        } else if (id == ID_APPLY_FLEET || id == ID_TOUCH || id == ID_ANNOUNCE) {
            apply_fleet_from_ui(hwnd);
        } else if (id == ID_RECALC) {
            analyze_now();
            InvalidateRect(hwnd, NULL, FALSE);
        } else if (id == ID_OPENING) {
            show_layout_window(hwnd);
        } else if (id == ID_SAVE) {
            save_finished_game(hwnd);
        }
        return 0;
    }
    case WM_KEYDOWN: {
        if (wParam == VK_NEXT || wParam == VK_PRIOR || wParam == VK_HOME || wParam == VK_END) {
            int view_h = view_bottom_px();
            int max_y = g_layout.content_h - view_h;
            if (max_y < 0) {
                max_y = 0;
            }
            int pos = g_scroll_y;
            if (wParam == VK_NEXT) {
                pos += view_h > 48 ? view_h - 48 : 48;
            } else if (wParam == VK_PRIOR) {
                pos -= view_h > 48 ? view_h - 48 : 48;
            } else if (wParam == VK_HOME) {
                pos = 0;
            } else {
                pos = max_y;
            }
            scroll_to(hwnd, SB_VERT, pos);
            return 0;
        }
        int r = g_sel / 10, c = g_sel % 10;
        if (wParam == VK_LEFT && c > 0) {
            g_sel--;
        } else if (wParam == VK_RIGHT && c < 9) {
            g_sel++;
        } else if (wParam == VK_UP && r > 0) {
            g_sel -= 10;
        } else if (wParam == VK_DOWN && r < 9) {
            g_sel += 10;
        } else if (wParam == 'M' || wParam == '1') {
            paint_cell(hwnd, g_sel, BS_MISS);
        } else if (wParam == 'H' || wParam == '2') {
            paint_cell(hwnd, g_sel, BS_HIT);
        } else if (wParam == VK_DELETE || wParam == '0' || wParam == VK_BACK) {
            paint_cell(hwnd, g_sel, BS_UNKNOWN);
        } else if (wParam == 'Z' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            SendMessageW(hwnd, WM_COMMAND, ID_UNDO, 0);
        } else if (wParam == VK_APPS || (wParam == VK_F10 && (GetKeyState(VK_SHIFT) & 0x8000))) {
            RECT box;
            GetClientRect(hwnd, &box);
            POINT pt = {40, 40};
            ClientToScreen(hwnd, &pt);
            show_cell_menu(hwnd, g_sel, pt.x, pt.y);
        } else if (wParam == VK_RETURN) {
            if (g_result.best_cell >= 0) {
                g_sel = g_result.best_cell;
            }
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
#ifdef ADVISOR_HOLD_OPEN
    case WM_CLOSE:
        return 0;
#endif
    case WM_DESTROY:
        if (g_layout_hwnd) {
            DestroyWindow(g_layout_hwnd);
            g_layout_hwnd = NULL;
        }
        close_popup();
        if (g_font_cell) {
            DeleteObject(g_font_cell);
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static int lay_px(int v) {
    int n = (v * (g_lay_font_scale > 0 ? g_lay_font_scale : 100) + 50) / 100;
    return n < 1 ? 1 : n;
}

static void ensure_layout_fonts(int scale) {
    if (scale == g_lay_font_scale && g_lay_font && g_lay_title_font && g_lay_label_font) {
        g_lay_text_font = g_lay_font;
        return;
    }
    int font_px = (16 * scale + 50) / 100;
    int title_px = (22 * scale + 50) / 100;
    int label_px = (15 * scale + 50) / 100;
    if (font_px < 14) {
        font_px = 14;
    }
    if (title_px < 18) {
        title_px = 18;
    }
    if (label_px < 13) {
        label_px = 13;
    }
    HFONT font = CreateFontW(-font_px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                             L"Microsoft YaHei");
    HFONT title = CreateFontW(-title_px, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                              L"Microsoft YaHei");
    HFONT label = CreateFontW(-label_px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                              L"Microsoft YaHei");
    if (!font || !title || !label) {
        if (font) {
            DeleteObject(font);
        }
        if (title) {
            DeleteObject(title);
        }
        if (label) {
            DeleteObject(label);
        }
        return;
    }
    if (g_lay_font) {
        DeleteObject(g_lay_font);
    }
    if (g_lay_title_font) {
        DeleteObject(g_lay_title_font);
    }
    if (g_lay_label_font) {
        DeleteObject(g_lay_label_font);
    }
    g_lay_font = font;
    g_lay_title_font = title;
    g_lay_label_font = label;
    g_lay_text_font = font;
    g_lay_font_px = font_px;
    g_lay_title_px = title_px;
    g_lay_label_px = label_px;
    g_lay_font_scale = scale;
}

static void layout_apply_scrollbars(HWND hwnd, int client_w, int client_h) {
    SCROLLINFO si;
    memset(&si, 0, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = g_lay_content_h > 0 ? g_lay_content_h - 1 : 0;
    si.nPage = client_h > 0 ? (UINT)client_h : 1;
    if (g_lay_scroll_y > g_lay_content_h - client_h) {
        g_lay_scroll_y = g_lay_content_h - client_h;
    }
    if (g_lay_scroll_y < 0) {
        g_lay_scroll_y = 0;
    }
    si.nPos = g_lay_scroll_y;
    SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
    si.nMax = g_lay_content_w > 0 ? g_lay_content_w - 1 : 0;
    si.nPage = client_w > 0 ? (UINT)client_w : 1;
    if (g_lay_scroll_x > g_lay_content_w - client_w) {
        g_lay_scroll_x = g_lay_content_w - client_w;
    }
    if (g_lay_scroll_x < 0) {
        g_lay_scroll_x = 0;
    }
    si.nPos = g_lay_scroll_x;
    SetScrollInfo(hwnd, SB_HORZ, &si, TRUE);
    ShowScrollBar(hwnd, SB_VERT, g_lay_content_h > client_h);
    ShowScrollBar(hwnd, SB_HORZ, g_lay_content_w > client_w);
}

static int layout_hit_cell(int x, int y) {
    int c = (x - (g_lay_board_x + g_lay_label_w)) / g_lay_cell;
    int r = (y - (g_lay_board_y + g_lay_label_h)) / g_lay_cell;
    if (x < g_lay_board_x + g_lay_label_w || y < g_lay_board_y + g_lay_label_h || c < 0 || c > 9 || r < 0 || r > 9) {
        return -1;
    }
    return r * 10 + c;
}

static int layout_tray_hit(int x, int y) {
    for (int s = 0; s < g_cfg.n_ships; s++) {
        if (!g_lay_icon[s].placed && x >= g_lay_tray[s].left && x < g_lay_tray[s].right + 140 && y >= g_lay_tray[s].top &&
            y < g_lay_tray[s].bottom) {
            return s;
        }
    }
    return -1;
}

static void layout_place_buttons(void) {
    int gap = lay_px(12);
    int x = g_lay_board_x > 0 ? g_lay_board_x : g_lay_pad;
    int y = g_lay_btn_y - g_lay_scroll_y;
    MoveWindow(g_lay_reset, x - g_lay_scroll_x, y, g_lay_btn_w, g_lay_btn_h, TRUE);
    MoveWindow(g_lay_adopt, x + g_lay_btn_w + gap - g_lay_scroll_x, y, g_lay_btn_w, g_lay_btn_h, TRUE);
    MoveWindow(g_lay_close, x + (g_lay_btn_w + gap) * 2 - g_lay_scroll_x, y, g_lay_btn_w, g_lay_btn_h, TRUE);
    apply_font(g_lay_reset, g_lay_font ? g_lay_font : g_font);
    apply_font(g_lay_adopt, g_lay_font ? g_lay_font : g_font);
    apply_font(g_lay_close, g_lay_font ? g_lay_font : g_font);
}

static void layout_apply_scale_metrics(HWND hwnd, int client_w, int scale) {
    ensure_layout_fonts(scale);
    g_lay_pad = lay_px(18);
    g_lay_title_h = g_lay_title_px + lay_px(8);
    g_lay_label_w = g_lay_label_px + lay_px(14);
    g_lay_label_h = g_lay_label_px + lay_px(10);
    int text_w = client_w - g_lay_pad * 2 - lay_px(28);
    if (text_w < 80) {
        text_w = client_w > 36 ? client_w - 36 : 80;
    }
    g_lay_text_x = g_lay_pad;
    g_lay_text_w = text_w;
    g_lay_text_h = wrapped_text_height(hwnd, g_lay_font ? g_lay_font : g_font, g_layout_text, text_w);
    if (g_lay_text_h < g_lay_font_px + lay_px(8)) {
        g_lay_text_h = g_lay_font_px + lay_px(8);
    }
}

static int layout_button_height(void) {
    int btn_h = g_lay_font_px + lay_px(16);
    if (btn_h < lay_px(32)) {
        btn_h = lay_px(32);
    }
    return btn_h;
}

static void layout_measure(HWND hwnd, int client_w, int client_h, int scale) {
    int longest = longest_ship_len();
    layout_apply_scale_metrics(hwnd, client_w, scale);
    int name_w = measure_text_w(hwnd, g_lay_font ? g_lay_font : g_font, L"航空母舰(5)") + lay_px(12);
    int tray_gap = lay_px(10);
    int btn_h = layout_button_height();
    int reserved_h = g_lay_pad + g_lay_title_h + lay_px(6) + g_lay_text_h + lay_px(14) + g_lay_label_h + lay_px(16) +
                     btn_h + g_lay_pad;
    int avail_h = client_h - reserved_h;
    int avail_w = client_w - g_lay_pad * 2 - g_lay_label_w - lay_px(22) - name_w;
    int fit_h = avail_h > 0 ? avail_h / BS_SIZE : 22;
    int fit_w = avail_w > 0 ? avail_w / (BS_SIZE + longest) : 22;
    int cell = fit_h < fit_w ? fit_h : fit_w;
    if (cell > 96) {
        cell = 96;
    }
    if (cell < 18) {
        cell = 18;
    }
    if (cell < 22 && fit_h >= 22 && fit_w >= 22) {
        cell = 22;
    }
    int need_w = g_lay_pad + g_lay_label_w + BS_SIZE * cell + lay_px(22) + longest * cell + name_w + g_lay_pad;
    while (cell > 18 && need_w > client_w) {
        cell--;
        need_w = g_lay_pad + g_lay_label_w + BS_SIZE * cell + lay_px(22) + longest * cell + name_w + g_lay_pad;
    }
    g_lay_cell = cell;
    int btn_label = measure_text_w(hwnd, g_lay_font ? g_lay_font : g_font, L"采用此布阵");
    int reset_w = measure_text_w(hwnd, g_lay_font ? g_lay_font : g_font, L"重置");
    int close_w = measure_text_w(hwnd, g_lay_font ? g_lay_font : g_font, L"关闭");
    if (reset_w > btn_label) {
        btn_label = reset_w;
    }
    if (close_w > btn_label) {
        btn_label = close_w;
    }
    g_lay_btn_h = layout_button_height();
    int btn_gap = lay_px(12);
    int board_span = g_lay_label_w + BS_SIZE * g_lay_cell;
    g_lay_btn_w = (board_span - btn_gap * 2) / 3;
    if (g_lay_btn_w < btn_label + lay_px(24)) {
        g_lay_btn_w = btn_label + lay_px(24);
    }
    int btn_row = g_lay_btn_w * 3 + btn_gap * 2;
    if (btn_row > client_w - g_lay_pad * 2 && client_w > g_lay_pad * 2 + 36) {
        int fitted = (client_w - g_lay_pad * 2 - btn_gap * 2) / 3;
        if (fitted >= btn_label + lay_px(16)) {
            g_lay_btn_w = fitted;
            btn_row = g_lay_btn_w * 3 + btn_gap * 2;
        }
    }
    g_lay_title_y = g_lay_pad;
    g_lay_text_y = g_lay_title_y + g_lay_title_h + lay_px(6);
    g_lay_board_x = g_lay_pad;
    {
        int body_w = g_lay_label_w + BS_SIZE * g_lay_cell + lay_px(22) + longest * g_lay_cell + name_w;
        if (client_w > body_w + g_lay_pad * 2) {
            g_lay_board_x = (client_w - body_w) / 2;
            if (g_lay_board_x < g_lay_pad) {
                g_lay_board_x = g_lay_pad;
            }
        }
    }
    g_lay_board_y = g_lay_text_y + g_lay_text_h + lay_px(14);
    int board_h = g_lay_label_h + BS_SIZE * g_lay_cell;
    int tray_h = g_cfg.n_ships * g_lay_cell + (g_cfg.n_ships - 1) * tray_gap;
    int body_h = board_h > tray_h ? board_h : tray_h;
    int tray_x = g_lay_board_x + g_lay_label_w + BS_SIZE * g_lay_cell + lay_px(22);
    int tray_y = g_lay_board_y + g_lay_label_h + (body_h - tray_h) / 2;
    if (tray_y < g_lay_board_y + g_lay_label_h) {
        tray_y = g_lay_board_y + g_lay_label_h;
    }
    for (int s = 0; s < g_cfg.n_ships; s++) {
        int len = g_cfg.lengths[s];
        g_lay_tray[s].left = tray_x;
        g_lay_tray[s].top = tray_y + s * (g_lay_cell + tray_gap);
        g_lay_tray[s].right = tray_x + len * g_lay_cell;
        g_lay_tray[s].bottom = g_lay_tray[s].top + g_lay_cell;
    }
    g_lay_btn_y = g_lay_board_y + body_h + lay_px(16);
    int content_w = tray_x + longest * g_lay_cell + name_w + g_lay_pad;
    int board_right = g_lay_board_x + board_span + g_lay_pad;
    if (board_right > content_w) {
        content_w = board_right;
    }
    if (g_lay_board_x + btn_row + g_lay_pad > content_w) {
        content_w = g_lay_board_x + btn_row + g_lay_pad;
    }
    if (g_lay_text_x + g_lay_text_w + g_lay_pad > content_w) {
        content_w = g_lay_text_x + g_lay_text_w + g_lay_pad;
    }
    g_lay_content_w = content_w;
    g_lay_content_h = g_lay_btn_y + g_lay_btn_h + g_lay_pad;
}

static void layout_window_refresh(void) {
    if (!g_layout_hwnd || g_lay_fitting) {
        return;
    }
    g_lay_fitting = 1;
    RECT rc;
    GetClientRect(g_layout_hwnd, &rc);
    int client_w = rc.right;
    int client_h = rc.bottom;
    int scale_w = client_w * 100 / 860;
    int scale_h = client_h * 100 / 860;
    int scale = scale_w < scale_h ? scale_w : scale_h;
    if (scale < 88) {
        scale = 88;
    }
    if (scale > 210) {
        scale = 210;
    }
    layout_measure(g_layout_hwnd, client_w, client_h, scale);
    layout_apply_scrollbars(g_layout_hwnd, client_w, client_h);
    GetClientRect(g_layout_hwnd, &rc);
    if (rc.right != client_w || rc.bottom != client_h) {
        client_w = rc.right;
        client_h = rc.bottom;
        layout_measure(g_layout_hwnd, client_w, client_h, scale);
        layout_apply_scrollbars(g_layout_hwnd, client_w, client_h);
    }
    layout_place_buttons();
    g_lay_fitting = 0;
    InvalidateRect(g_layout_hwnd, NULL, FALSE);
}

static void layout_draw_ship(HDC hdc, int x, int y, int len, int vertical, COLORREF fill) {
    int w = vertical ? g_lay_cell - 2 : len * g_lay_cell - 2;
    int h = vertical ? len * g_lay_cell - 2 : g_lay_cell - 2;
    RECT box = {x, y, x + w, y + h};
    HBRUSH br = CreateSolidBrush(fill);
    FillRect(hdc, &box, br);
    DeleteObject(br);
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(18, 42, 70));
    HPEN old = SelectObject(hdc, pen);
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, box.left, box.top, box.right, box.bottom);
    SelectObject(hdc, old);
    DeleteObject(pen);
}

static LRESULT CALLBACK LayoutProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_lay_reset = CreateWindowW(L"BUTTON", L"重置", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, hwnd,
                                    (HMENU)(INT_PTR)ID_LAY_RESET, GetModuleHandleW(NULL), NULL);
        g_lay_adopt = CreateWindowW(L"BUTTON", L"采用此布阵", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, hwnd,
                                    (HMENU)(INT_PTR)ID_LAY_ADOPT, GetModuleHandleW(NULL), NULL);
        g_lay_close = CreateWindowW(L"BUTTON", L"关闭", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, hwnd,
                                    (HMENU)(INT_PTR)ID_LAY_CLOSE, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_lay_reset, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(g_lay_adopt, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(g_lay_close, WM_SETFONT, (WPARAM)g_font, TRUE);
        return 0;
    }
    case WM_SIZE:
        layout_window_refresh();
        return 0;
    case WM_VSCROLL:
    case WM_HSCROLL: {
        int bar = msg == WM_VSCROLL ? SB_VERT : SB_HORZ;
        int *pos = msg == WM_VSCROLL ? &g_lay_scroll_y : &g_lay_scroll_x;
        SCROLLINFO si;
        memset(&si, 0, sizeof(si));
        si.cbSize = sizeof(si);
        si.fMask = SIF_ALL;
        GetScrollInfo(hwnd, bar, &si);
        int next = *pos;
        switch (LOWORD(wParam)) {
        case SB_LINEUP:
            next -= 24;
            break;
        case SB_LINEDOWN:
            next += 24;
            break;
        case SB_PAGEUP:
            next -= (int)si.nPage;
            break;
        case SB_PAGEDOWN:
            next += (int)si.nPage;
            break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION:
            next = si.nTrackPos;
            break;
        default:
            break;
        }
        int limit = si.nMax - (int)si.nPage + 1;
        if (limit < 0) {
            limit = 0;
        }
        if (next < 0) {
            next = 0;
        }
        if (next > limit) {
            next = limit;
        }
        *pos = next;
        RECT rc;
        GetClientRect(hwnd, &rc);
        layout_apply_scrollbars(hwnd, rc.right, rc.bottom);
        layout_place_buttons();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        g_lay_scroll_y -= (delta / WHEEL_DELTA) * 48;
        RECT rc;
        GetClientRect(hwnd, &rc);
        layout_apply_scrollbars(hwnd, rc.right, rc.bottom);
        layout_place_buttons();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mmi = (MINMAXINFO *)lParam;
        mmi->ptMinTrackSize.x = 560;
        mmi->ptMinTrackSize.y = 460;
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        int width = rc.right - rc.left;
        int height = rc.bottom - rc.top;
        if (width < 1) {
            width = 1;
        }
        if (height < 1) {
            height = 1;
        }
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, width, height);
        HGDIOBJ old_bmp = SelectObject(mem, bmp);
        HBRUSH bg = CreateSolidBrush(RGB(252, 250, 246));
        FillRect(mem, &rc, bg);
        DeleteObject(bg);
        SetBkMode(mem, TRANSPARENT);
        SetViewportOrgEx(mem, -g_lay_scroll_x, -g_lay_scroll_y, NULL);
        SetTextColor(mem, RGB(30, 30, 30));
        SelectObject(mem, g_lay_title_font ? g_lay_title_font : g_font_title);
        TextOutW(mem, g_lay_pad, g_lay_title_y, L"开局布阵", 4);
        SelectObject(mem, g_lay_font ? g_lay_font : g_font);
        g_wrap_unclipped = 1;
        wrap_text(mem, g_layout_text, g_lay_text_w > 40 ? g_lay_text_w : 40, g_lay_text_x, g_lay_text_y,
                  text_line_height(mem), 1);
        g_wrap_unclipped = 0;

        int board_x = g_lay_board_x + g_lay_label_w;
        int board_y = g_lay_board_y + g_lay_label_h;
        SelectObject(mem, g_lay_label_font ? g_lay_label_font : g_font_small);
        for (int c = 0; c < BS_SIZE; c++) {
            wchar_t lab[4];
            swprintf(lab, 4, L"%d", c + 1);
            RECT box = {board_x + c * g_lay_cell, g_lay_board_y, board_x + (c + 1) * g_lay_cell, board_y};
            DrawTextW(mem, lab, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        for (int r = 0; r < BS_SIZE; r++) {
            wchar_t lab[2] = {(wchar_t)(L'A' + r), 0};
            RECT box = {g_lay_board_x, board_y + r * g_lay_cell, board_x - 2, board_y + (r + 1) * g_lay_cell};
            DrawTextW(mem, lab, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        for (int r = 0; r < BS_SIZE; r++) {
            for (int c = 0; c < BS_SIZE; c++) {
                RECT box = {board_x + c * g_lay_cell, board_y + r * g_lay_cell, board_x + (c + 1) * g_lay_cell - 1,
                            board_y + (r + 1) * g_lay_cell - 1};
                int owner = g_lay_cover[r * 10 + c];
                if (g_lay_drag >= 0 && g_lay_from_board && owner == g_lay_drag) {
                    owner = -1;
                }
                COLORREF fill = owner >= 0 ? opening_ship_color(owner) : RGB(248, 244, 238);
                HBRUSH br = CreateSolidBrush(fill);
                FillRect(mem, &box, br);
                DeleteObject(br);
                HPEN pen = CreatePen(PS_SOLID, 1, RGB(120, 120, 120));
                HPEN old = SelectObject(mem, pen);
                SelectObject(mem, GetStockObject(NULL_BRUSH));
                Rectangle(mem, box.left, box.top, box.right + 1, box.bottom + 1);
                SelectObject(mem, old);
                DeleteObject(pen);
            }
        }
        SelectObject(mem, g_lay_font ? g_lay_font : g_font);
        for (int s = 0; s < g_cfg.n_ships; s++) {
            int placed = g_lay_icon[s].placed && !(g_lay_drag == s && g_lay_from_board);
            COLORREF fill = placed || (g_lay_drag == s && !g_lay_icon[s].placed) ? RGB(176, 176, 176) : RGB(46, 92, 138);
            if (!placed) {
                fill = (g_lay_drag == s) ? RGB(176, 176, 176) : RGB(46, 92, 138);
            }
            layout_draw_ship(mem, g_lay_tray[s].left, g_lay_tray[s].top, g_cfg.lengths[s], 0, fill);
            const wchar_t *name = s < 5 ? SHIP_NAMES[s] : L"自定义舰";
            SetTextColor(mem, placed ? RGB(120, 120, 120) : RGB(30, 30, 30));
            int name_y = g_lay_tray[s].top + (g_lay_cell - g_lay_font_px) / 2;
            if (name_y < g_lay_tray[s].top) {
                name_y = g_lay_tray[s].top;
            }
            TextOutW(mem, g_lay_tray[s].right + lay_px(8), name_y, name, (int)wcslen(name));
        }
        if (g_lay_drag >= 0) {
            int len = g_cfg.lengths[g_lay_drag];
            int w = g_lay_vertical ? g_lay_cell - 2 : len * g_lay_cell - 2;
            int h = g_lay_vertical ? len * g_lay_cell - 2 : g_lay_cell - 2;
            int cell = layout_hit_cell(g_lay_x, g_lay_y);
            COLORREF fill = RGB(46, 92, 138);
            int gx = g_lay_x - w / 2;
            int gy = g_lay_y - h / 2;
            if (cell >= 0) {
                int row = cell / 10;
                int col = cell % 10;
                if (!g_lay_vertical && col + len > 10) {
                    col = 10 - len;
                }
                if (g_lay_vertical && row + len > 10) {
                    row = 10 - len;
                }
                gx = board_x + col * g_lay_cell;
                gy = board_y + row * g_lay_cell;
                int cells[6];
                int n = bs_ship_cells(row, col, len, g_lay_vertical, cells);
                int bad = n != len;
                for (int k = 0; k < n && !bad; k++) {
                    if (g_lay_cover[cells[k]] >= 0 && g_lay_cover[cells[k]] != g_lay_drag) {
                        bad = 1;
                    }
                }
                if (bad) {
                    fill = RGB(176, 64, 64);
                }
            }
            layout_draw_ship(mem, gx, gy, len, g_lay_vertical, fill);
        }
        SetViewportOrgEx(mem, 0, 0, NULL);
        BitBlt(hdc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left,
               ps.rcPaint.bottom - ps.rcPaint.top, mem, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
        SelectObject(mem, old_bmp);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lParam) + g_lay_scroll_x;
        int y = GET_Y_LPARAM(lParam) + g_lay_scroll_y;
        int tray = layout_tray_hit(x, y);
        int cell = layout_hit_cell(x, y);
        if (tray >= 0) {
            g_lay_drag = tray;
            g_lay_from_board = 0;
            g_lay_vertical = 0;
            g_lay_x = x;
            g_lay_y = y;
            SetCapture(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
            UpdateWindow(hwnd);
            return 0;
        }
        if (cell >= 0 && g_lay_cover[cell] >= 0) {
            g_lay_drag = g_lay_cover[cell];
            g_lay_from_board = 1;
            g_lay_vertical = g_lay_icon[g_lay_drag].vertical;
            g_lay_x = x;
            g_lay_y = y;
            SetCapture(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
            UpdateWindow(hwnd);
            return 0;
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (g_lay_drag >= 0) {
            g_lay_x = GET_X_LPARAM(lParam) + g_lay_scroll_x;
            g_lay_y = GET_Y_LPARAM(lParam) + g_lay_scroll_y;
            InvalidateRect(hwnd, NULL, FALSE);
            UpdateWindow(hwnd);
        }
        return 0;
    case WM_RBUTTONDOWN:
        if (g_lay_drag >= 0) {
            g_lay_vertical = !g_lay_vertical;
            InvalidateRect(hwnd, NULL, FALSE);
            UpdateWindow(hwnd);
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        if (g_lay_drag >= 0) {
            int ship = g_lay_drag;
            int from_board = g_lay_from_board;
            int vertical = g_lay_vertical;
            g_lay_drag = -1;
            ReleaseCapture();
            int x = GET_X_LPARAM(lParam) + g_lay_scroll_x;
            int y = GET_Y_LPARAM(lParam) + g_lay_scroll_y;
            int cell = layout_hit_cell(x, y);
            if (from_board) {
                if (cell < 0) {
                    g_lay_icon[ship].placed = 0;
                    layout_rebuild_cover();
                    g_own_ready = 0;
                } else {
                    int row = cell / 10;
                    int col = cell % 10;
                    int len = g_cfg.lengths[ship];
                    if (!vertical && col + len > 10) {
                        col = 10 - len;
                    }
                    if (vertical && row + len > 10) {
                        row = 10 - len;
                    }
                    int cells[6];
                    int n = bs_ship_cells(row, col, len, vertical, cells);
                    int bad = n != len;
                    for (int k = 0; k < n && !bad; k++) {
                        if (g_lay_cover[cells[k]] >= 0 && g_lay_cover[cells[k]] != ship) {
                            bad = 1;
                        }
                    }
                    if (!bad) {
                        g_lay_icon[ship].row = row;
                        g_lay_icon[ship].col = col;
                        g_lay_icon[ship].vertical = vertical;
                        layout_rebuild_cover();
                        g_own_ready = 0;
                    }
                }
            } else if (cell >= 0) {
                int row = cell / 10;
                int col = cell % 10;
                int len = g_cfg.lengths[ship];
                if (!vertical && col + len > 10) {
                    col = 10 - len;
                }
                if (vertical && row + len > 10) {
                    row = 10 - len;
                }
                int cells[6];
                int n = bs_ship_cells(row, col, len, vertical, cells);
                int bad = n != len;
                for (int k = 0; k < n && !bad; k++) {
                    if (g_lay_cover[cells[k]] >= 0) {
                        bad = 1;
                    }
                }
                if (n != len) {
                    show_app_dialog(hwnd, L"无法放下舰标", L"这艘舰会超出棋盘。请换一个格子，或先右键旋转。", 0);
                } else if (bad) {
                    show_app_dialog(hwnd, L"无法放下舰标", L"这里会和另一艘已放下的舰标重叠。请换位置，或先把那艘舰标拖回右侧。", 0);
                } else {
                    g_lay_icon[ship].placed = 1;
                    g_lay_icon[ship].row = row;
                    g_lay_icon[ship].col = col;
                    g_lay_icon[ship].vertical = vertical;
                    layout_rebuild_cover();
                    g_own_ready = 0;
                }
            }
            InvalidateRect(hwnd, NULL, FALSE);
            UpdateWindow(hwnd);
            return 0;
        }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == ID_LAY_RESET) {
            recommend_opening(hwnd);
            layout_window_refresh();
        } else if (id == ID_LAY_ADOPT) {
            adopt_opening(hwnd);
        } else if (id == ID_LAY_CLOSE) {
            DestroyWindow(hwnd);
        }
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (g_layout_hwnd == hwnd) {
            g_layout_hwnd = NULL;
        }
        g_lay_drag = -1;
        g_lay_scroll_x = 0;
        g_lay_scroll_y = 0;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void show_layout_window(HWND owner) {
    static int registered = 0;
    if (!registered) {
        WNDCLASSW wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = LayoutProc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.lpszClassName = L"BattleshipLayout";
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        RegisterClassW(&wc);
        registered = 1;
    }
    if (g_layout_hwnd) {
        ShowWindow(g_layout_hwnd, SW_SHOW);
        SetForegroundWindow(g_layout_hwnd);
        return;
    }
    recommend_opening(owner);
    if (!g_opening_ready) {
        return;
    }
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int width = 900;
    int height = 960;
    int x = work.right - width - 16;
    int y = work.top + 24;
    if (owner && !IsZoomed(owner)) {
        RECT owner_rc;
        GetWindowRect(owner, &owner_rc);
        int owner_w = owner_rc.right - owner_rc.left;
        int owner_h = owner_rc.bottom - owner_rc.top;
        int gap = 12;
        int margin = 8;
        int work_w = work.right - work.left;
        int work_h = work.bottom - work.top;
        if (owner_w + gap + width + margin * 2 > work_w) {
            int room = work_w - margin * 2 - gap - 900;
            if (room >= 700 && room < width) {
                width = room;
            } else if (work_w - margin * 2 - gap - width >= 900) {
                owner_w = work_w - margin * 2 - gap - width;
            } else {
                width = 780;
                owner_w = work_w - margin * 2 - gap - width;
                if (owner_w < 1000 && work_w - margin * 2 - gap - 700 >= 1000) {
                    owner_w = 1000;
                    width = work_w - margin * 2 - gap - owner_w;
                }
                if (owner_w < 640) {
                    owner_w = 640;
                }
            }
        }
        if (height > work_h - margin * 2) {
            height = work_h - margin * 2;
        }
        if (owner_h > work_h - margin * 2) {
            owner_h = work_h - margin * 2;
        }
        int owner_x = work.left + margin;
        int owner_y = owner_rc.top;
        if (owner_y < work.top + margin) {
            owner_y = work.top + margin;
        }
        if (owner_y + owner_h > work.bottom - margin) {
            owner_y = work.bottom - margin - owner_h;
        }
        SetWindowPos(owner, NULL, owner_x, owner_y, owner_w, owner_h, SWP_NOZORDER | SWP_NOACTIVATE);
        x = owner_x + owner_w + gap;
        y = owner_y;
        if (x + width > work.right - margin) {
            x = work.right - margin - width;
        }
    } else if (owner) {
        RECT owner_rc;
        GetWindowRect(owner, &owner_rc);
        if (owner_rc.right + 12 + width <= work.right) {
            x = owner_rc.right + 12;
            y = owner_rc.top;
        }
    }
    if (x < work.left + 8) {
        x = work.left + 8;
    }
    if (y + height > work.bottom - 8) {
        y = work.bottom - height - 8;
    }
    if (y < work.top + 8) {
        y = work.top + 8;
    }
    g_layout_hwnd = CreateWindowW(L"BattleshipLayout", L"开局布阵",
                                  WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_VSCROLL | WS_HSCROLL, x, y, width, height,
                                  NULL, NULL, GetModuleHandleW(NULL), NULL);
    ShowWindow(g_layout_hwnd, SW_SHOW);
    UpdateWindow(g_layout_hwnd);
    layout_window_refresh();
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev;
    (void)cmd;
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    resolve_db_path();
    if (!hba_bind_algorithm(g_algo_path)) {
        MessageBoxW(NULL, L"找不到可用的算法文件 hba_algorithm.dll。请用安装程序把程序、算法文件和对局目录放在一起。",
                    L"Hasbro Battleship 战术辅助", MB_OK | MB_ICONERROR);
        return 1;
    }
    bs_default_config(&g_cfg);
    g_cfg.time_budget_ms = 350;
    g_cfg.sample_count = 28000;
    bs_clear_board(&g_board);
    reset_icons();
    load_database();

    g_font = CreateFontW(-18, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                         L"Microsoft YaHei");
    g_font_small = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                               L"Microsoft YaHei");
    g_font_title = CreateFontW(-24, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                               L"Microsoft YaHei");

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"HasbroBattleshipAdvisor";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    RegisterClassW(&wc);

    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int work_w = work.right - work.left;
    int work_h = work.bottom - work.top;
    int win_w = work_w * 4 / 5;
    int win_h = work_h * 4 / 5;
    if (win_w > 1280) {
        win_w = 1280;
    }
    if (win_h > 980) {
        win_h = 980;
    }
    if (win_w < 900) {
        win_w = work_w > 40 ? work_w - 20 : 900;
    }
    if (win_h < 640) {
        win_h = work_h > 40 ? work_h - 20 : 640;
    }
    int win_x = work.left + (work_w - win_w) / 2;
    int win_y = work.top + (work_h - win_h) / 2;

    g_hwnd = CreateWindowW(L"HasbroBattleshipAdvisor", L"Hasbro Battleship 战术辅助（离线）",
                           WS_OVERLAPPEDWINDOW | WS_VSCROLL | WS_HSCROLL | WS_CLIPCHILDREN,
                           win_x, win_y, win_w, win_h, NULL, NULL, inst, NULL);
    ShowWindow(g_hwnd, show);
    UpdateWindow(g_hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
