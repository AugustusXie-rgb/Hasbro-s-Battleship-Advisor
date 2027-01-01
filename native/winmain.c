#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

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

#define IDM_HIT 201
#define IDM_MISS 202
#define IDM_UNKNOWN 203
#define IDM_SUNK 204

#define MAX_UNDO 256
#define SIDE_W 368
#define MIN_CELL 26
#define MAX_CELL 140

static const wchar_t *SHIP_NAMES[5] = {
    L"航空母舰(5)", L"战列舰(4)", L"驱逐舰(3)", L"潜艇(3)", L"巡逻艇(2)"};

typedef struct {
    BsBoard board;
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
static HWND g_status;
static HWND g_help;
static HWND g_note;
static HWND g_fleet_label;
static HWND g_fleet_edit[5];
static HWND g_touch;
static HWND g_announce;
static HWND g_btn_miss;
static HWND g_btn_hit;
static HWND g_btn_sunk;
static HWND g_btn_clear;
static HWND g_btn_undo;
static HWND g_btn_new;
static HWND g_btn_help;
static HWND g_btn_recalc;
static HWND g_btn_apply;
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

static void layout_controls(HWND hwnd);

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
    apply_font(g_btn_sunk, g_font);
    apply_font(g_btn_clear, g_font);
    apply_font(g_btn_undo, g_font);
    apply_font(g_btn_new, g_font);
    apply_font(g_btn_help, g_font);
    apply_font(g_btn_recalc, g_font);
    apply_font(g_btn_apply, g_font);
    apply_font(g_fleet_label, g_font);
    for (int i = 0; i < 5; i++) {
        apply_font(g_fleet_edit[i], g_font);
    }
    apply_font(g_touch, g_font);
    apply_font(g_announce, g_font);
    apply_font(g_status, g_font);
    apply_font(g_note, g_font_small);
    apply_font(g_help, g_font_small);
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
    g_head_h = scale_px(220);
    int head_need = scale_px(26) + 5 * scale_px(22) + scale_px(8) + 3 * scale_px(22) + scale_px(12);
    if (g_head_h < head_need) {
        g_head_h = head_need;
    }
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

static void push_undo(void) {
    if (g_undo_n < MAX_UNDO) {
        g_undo[g_undo_n].board = g_board;
        g_undo_n++;
    } else {
        memmove(&g_undo[0], &g_undo[1], sizeof(Snapshot) * (MAX_UNDO - 1));
        g_undo[MAX_UNDO - 1].board = g_board;
    }
}

static void analyze_now(void) {
    bs_analyze(&g_cfg, &g_board, &g_result);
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
    swprintf(buf, 512, L"推荐下一步：%ls    最高命中率格：%ls\n模式：%ls    计算：%ls    布局数：%llu", best, greedy,
             mode, how, (unsigned long long)g_result.configurations);
    set_status(buf);
    if (g_hwnd) {
        layout_controls(g_hwnd);
    }
}

static int connected_hits(int start, int *out, int maxn) {
    int seen[BS_CELLS] = {0};
    int stack[BS_CELLS];
    int sp = 0;
    int n = 0;
    if (g_board.cells[start] != BS_HIT && g_board.cells[start] != BS_SUNK) {
        return 0;
    }
    stack[sp++] = start;
    seen[start] = 1;
    while (sp > 0) {
        int cur = stack[--sp];
        if (n < maxn) {
            out[n++] = cur;
        }
        int r = cur / 10, c = cur % 10;
        const int dr[4] = {-1, 1, 0, 0};
        const int dc[4] = {0, 0, -1, 1};
        for (int k = 0; k < 4; k++) {
            int rr = r + dr[k], cc = c + dc[k];
            if (rr < 0 || rr > 9 || cc < 0 || cc > 9) {
                continue;
            }
            int nb = cell_at(rr, cc);
            if (!seen[nb] && (g_board.cells[nb] == BS_HIT || g_board.cells[nb] == BS_SUNK)) {
                seen[nb] = 1;
                stack[sp++] = nb;
            }
        }
    }
    return n;
}

static int wrapped_text_height(HWND hwnd, HFONT font, const wchar_t *text, int width);
static int show_app_dialog(HWND owner, const wchar_t *title, const wchar_t *text, int kind);

static int choose_sunk_ship(HWND hwnd, int length) {
    int candidates[BS_MAX_SHIPS];
    int n = 0;
    for (int i = 0; i < g_cfg.n_ships; i++) {
        if (((g_board.sunk_mask >> i) & 1) == 0 && g_cfg.lengths[i] == length) {
            candidates[n++] = i;
        }
    }
    if (n == 0) {
        show_app_dialog(hwnd, L"无法确认击沉", L"没有剩余的该长度舰只可标记为击沉。请检查标注或舰队设置。", 0);
        return -1;
    }
    if (n == 1) {
        return candidates[0];
    }
    wchar_t msg[256];
    swprintf(msg, 256, L"有 %d 艘长度为 %d 的舰尚未击沉。\n选择“是”记为第一艘匹配舰，选择“否”记为第二艘。", n,
             length);
    int ans = show_app_dialog(hwnd, L"确认被击沉的舰", msg, 1);
    if (ans == IDYES) {
        return candidates[0];
    }
    if (ans == IDNO) {
        return candidates[1];
    }
    return -1;
}

static void apply_sunk_at(HWND hwnd, int cell) {
    int group[BS_CELLS];
    int n = connected_hits(cell, group, BS_CELLS);
    if (n <= 0) {
        show_app_dialog(hwnd, L"击沉", L"请先把该舰的命中格标出来，再确认击沉。", 0);
        return;
    }
    int ship = choose_sunk_ship(hwnd, n);
    if (ship < 0) {
        return;
    }
    push_undo();
    for (int i = 0; i < n; i++) {
        g_board.cells[group[i]] = BS_SUNK;
        g_board.sunk_owner[group[i]] = ship;
        g_board.hit_ship[group[i]] = ship;
    }
    g_board.sunk_mask |= 1 << ship;
    analyze_now();
    InvalidateRect(hwnd, NULL, FALSE);
}

static void paint_cell(HWND hwnd, int cell, int state) {
    if (cell < 0 || cell >= BS_CELLS) {
        return;
    }
    if (state == BS_SUNK) {
        apply_sunk_at(hwnd, cell);
        return;
    }
    push_undo();
    if (g_board.cells[cell] == BS_SUNK) {
        int owner = g_board.sunk_owner[cell];
        for (int i = 0; i < BS_CELLS; i++) {
            if (g_board.sunk_owner[i] == owner) {
                g_board.cells[i] = BS_HIT;
                g_board.sunk_owner[i] = -1;
            }
        }
        if (owner >= 0) {
            g_board.sunk_mask &= ~(1 << owner);
        }
    }
    g_board.cells[cell] = state;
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

static int view_bottom_px(void) {
    RECT rc;
    if (!g_hwnd) {
        return 0;
    }
    GetClientRect(g_hwnd, &rc);
    int bottom = rc.bottom - g_footer_h;
    return bottom > 0 ? bottom : 0;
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
                if (fit < remain) {
                    int br = fit;
                    int limit = fit > 8 ? fit - 8 : 1;
                    for (int i = fit; i >= limit; i--) {
                        wchar_t ch = p[offset + i - 1];
                        if (ch == L' ' || ch == L'，' || ch == L'。' || ch == L'、' || ch == L'；' || ch == L'：' ||
                            ch == L'”' || ch == L'）') {
                            br = i;
                            break;
                        }
                    }
                    fit = br;
                }
                if (draw) {
                    int line_y = y + lines * line_h;
                    if (fully_in_view(x, line_y, width, line_h)) {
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

static int wrapped_text_height(HWND hwnd, HFONT font, const wchar_t *text, int width) {
    if (!text || !text[0]) {
        return 24;
    }
    HDC hdc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(hdc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    int line_h = text_line_height(hdc);
    int lines = wrap_text(hdc, text, width > 40 ? width : 40, 0, 0, line_h, 0);
    SelectObject(hdc, old);
    ReleaseDC(hwnd, hdc);
    int h = lines * line_h + 8;
    return h < 24 ? 24 : h;
}

static int side_controls_height(int note_h) {
    int btn_h = scale_px(28);
    int check_h = g_font_px + scale_px(8);
    int row = btn_h + scale_px(6);
    int label_h = g_font_px + scale_px(6);
    int controls = row + row + btn_h + scale_px(12) + label_h + scale_px(6) + btn_h + scale_px(8) + check_h +
                   scale_px(4) + check_h + scale_px(8) + note_h;
    int minimum = scale_px(216) + note_h;
    return controls > minimum ? controls : minimum;
}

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

    g_ui_scale = choose_ui_scale(client_w, client_h);
    ensure_ui_fonts(g_ui_scale);
    update_scale_metrics();

    int margin = g_margin;
    int text_w = client_w - margin * 2;
    if (text_w < 180) {
        text_w = 180;
    }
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
    int status_h = wrapped_text_height(hwnd, g_font, status_text, text_w);
    int help_h = wrapped_text_height(hwnd, g_font_small, help_text, text_w);
    int min_side = scale_px(SIDE_W);
    int note_w = min_side - scale_px(18);
    int note_h = wrapped_text_height(hwnd, g_font_small, note_text, note_w);
    int side_needed = g_head_h + side_controls_height(note_h) + scale_px(8);
    g_layout.status_h = status_h;
    g_layout.help_h = help_h;
    g_layout.text_w = text_w;

    int board_y = margin + g_title_h + g_label_h;
    int reserved_below = scale_px(14) + status_h + scale_px(4) + help_h + margin;
    int min_two_col = margin * 2 + g_label_w + MIN_CELL * 10 + g_gap + min_side;
    int stacked = client_w < min_two_col;
    int cell_by_w = stacked ? (client_w - margin * 2 - g_label_w) / 10
                            : (client_w - margin * 2 - g_label_w - g_gap - min_side) / 10;
    int cell_by_h = (client_h - board_y - reserved_below) / 10;
    int cell = cell_by_w < cell_by_h ? cell_by_w : cell_by_h;
    cell = clamp_int(cell, MIN_CELL, MAX_CELL);

    int board_px = 0;
    int board_x = 0;
    int side_x = 0;
    int side_y = board_y;
    int used_w = 0;
    int block_bottom = 0;
    for (;;) {
        board_px = cell * 10;
        board_x = margin + g_label_w;
        if (stacked) {
            side_x = margin;
            side_y = board_y + board_px + scale_px(16);
            g_side_w = client_w - margin * 2;
            if (g_side_w < min_side) {
                g_side_w = min_side;
            }
            used_w = client_w;
            if (board_x + board_px + margin > used_w) {
                used_w = board_x + board_px + margin;
            }
            if (side_x + g_side_w + margin > used_w) {
                used_w = side_x + g_side_w + margin;
            }
            block_bottom = side_y + side_needed;
        } else {
            side_x = board_x + board_px + g_gap;
            side_y = board_y;
            g_side_w = client_w - margin - side_x;
            if (g_side_w < min_side) {
                g_side_w = min_side;
            }
            used_w = side_x + g_side_w + margin;
            int board_bottom = board_y + board_px;
            int side_bottom = side_y + side_needed;
            block_bottom = board_bottom > side_bottom ? board_bottom : side_bottom;
        }
        int content_h = block_bottom + reserved_below;
        if (stacked || content_h <= client_h || cell <= MIN_CELL) {
            break;
        }
        cell--;
    }
    note_w = g_side_w - scale_px(18);
    if (note_w < 80) {
        note_w = 80;
    }
    note_h = wrapped_text_height(hwnd, g_font_small, note_text, note_w);
    side_needed = g_head_h + side_controls_height(note_h) + scale_px(8);
    if (stacked) {
        block_bottom = side_y + side_needed;
    } else {
        int board_bottom = board_y + board_px;
        int side_bottom = side_y + side_needed;
        block_bottom = board_bottom > side_bottom ? board_bottom : side_bottom;
    }
    g_side_stretch = 0;
    if (!stacked) {
        int natural = g_head_h + side_controls_height(note_h) + scale_px(8);
        if (board_px > natural) {
            g_side_stretch = board_px - natural;
        }
    }
    if (stacked && client_w > board_px + g_label_w + margin * 2) {
        board_x = margin + g_label_w + (client_w - (margin * 2 + g_label_w + board_px)) / 2;
        side_x = margin;
        g_side_w = client_w - margin * 2;
        if (g_side_w < min_side) {
            g_side_w = min_side;
        }
    }

    g_layout.cell = cell;
    g_layout.board_x = board_x;
    g_layout.board_y = board_y;
    g_layout.side_x = side_x;
    g_layout.side_y = side_y;
    g_layout.note_y = side_y + g_head_h + side_controls_height(note_h) - note_h;
    g_layout.status_y = block_bottom + scale_px(14);
    g_layout.help_y = g_layout.status_y + status_h + scale_px(4);
    g_layout.content_w = used_w > client_w ? used_w : client_w;
    g_layout.content_h = g_layout.help_y + help_h + margin;
    g_footer_h = 0;

    if (g_layout.content_w < client_w) {
        g_layout.content_w = client_w;
    }
    if (g_layout.content_h <= client_h) {
        /* Keep status near the bottom when the window is tall enough. */
        int extra = client_h - g_layout.content_h;
        g_layout.status_y += extra;
        g_layout.help_y += extra;
        g_layout.content_h = client_h;
    } else {
        int footer = scale_px(8) + status_h + scale_px(4) + help_h + scale_px(10);
        if (footer < client_h - scale_px(72)) {
            /* Keep the recommendation fully visible; scroll the board and controls above it. */
            g_footer_h = footer;
            g_layout.status_y = client_h - footer + scale_px(8);
            g_layout.help_y = g_layout.status_y + status_h + scale_px(4);
            g_layout.content_h = block_bottom + scale_px(12);
        }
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
    g_scroll_x = clamp_int(g_scroll_x, 0, max_x);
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

    ShowScrollBar(hwnd, SB_HORZ, max_x > 0);
    ShowScrollBar(hwnd, SB_VERT, max_y > 0);
}

static void layout_controls(HWND hwnd) {
    if (!hwnd || g_laying_out) {
        return;
    }
    g_laying_out = 1;
    compute_layout(hwnd);
    update_scrollbars(hwnd);
    /* Scrollbars can change the client size; measure again with the final client. */
    compute_layout(hwnd);
    update_scrollbars(hwnd);

    int x = g_layout.side_x;
    int stretch = g_side_stretch > 0 ? g_side_stretch : 0;
    int gap_extra = stretch / 6;
    int stretch_left = stretch - gap_extra * 5;
    int y = g_layout.side_y + g_head_h + gap_extra;
    int gap_b = scale_px(8);
    int bh = scale_px(28);
    int row = bh + scale_px(6) + gap_extra;
    int bw = (g_side_w - gap_b * 2) / 3;
    if (bw < scale_px(96)) {
        bw = scale_px(96);
    }
    place(g_btn_miss, x, y, bw, bh);
    place(g_btn_hit, x + bw + gap_b, y, bw, bh);
    place(g_btn_sunk, x + (bw + gap_b) * 2, y, g_side_w - (bw + gap_b) * 2, bh);
    int bw2 = (g_side_w - gap_b * 3) / 4;
    if (bw2 < scale_px(72)) {
        bw2 = scale_px(72);
    }
    place(g_btn_clear, x, y + row, bw2, bh);
    place(g_btn_undo, x + bw2 + gap_b, y + row, bw2, bh);
    place(g_btn_new, x + (bw2 + gap_b) * 2, y + row, bw2, bh);
    place(g_btn_help, x + (bw2 + gap_b) * 3, y + row, g_side_w - (bw2 + gap_b) * 3, bh);
    place(g_btn_recalc, x, y + row * 2, bw2, bh);

    int fleet_y = y + row * 2 + bh + scale_px(12) + gap_extra;
    int edit_w = scale_px(32);
    int edit_h = bh;
    int edit_step = scale_px(36);
    int label_h = g_font_px + scale_px(6);
    place(g_fleet_label, x, fleet_y, scale_px(120), label_h);
    int edit_y = fleet_y + label_h + scale_px(6);
    for (int i = 0; i < 5; i++) {
        place(g_fleet_edit[i], x + i * edit_step, edit_y, edit_w, edit_h);
    }
    int apply_x = x + 5 * edit_step + scale_px(10);
    int apply_w = scale_px(96);
    if (apply_x + apply_w > x + g_side_w) {
        apply_w = x + g_side_w - apply_x;
    }
    if (apply_w < scale_px(72)) {
        apply_w = scale_px(72);
    }
    place(g_btn_apply, apply_x, edit_y, apply_w, edit_h);
    int check_h = g_font_px + scale_px(8);
    int check_w = g_side_w - scale_px(4);
    int check_y = edit_y + edit_h + scale_px(8) + gap_extra;
    place(g_touch, x, check_y, check_w, check_h);
    place(g_announce, x, check_y + check_h + scale_px(4), check_w, check_h);
    wchar_t note_text[256] = L"";
    if (g_note) {
        GetWindowTextW(g_note, note_text, 256);
    }
    int note_w = g_side_w - scale_px(8);
    if (note_w < 80) {
        note_w = 80;
    }
    int note_h = wrapped_text_height(hwnd, g_font_small, note_text, note_w);
    g_layout.note_y = check_y + check_h + scale_px(4) + check_h + scale_px(8) + stretch_left;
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
    int note_w = g_side_w - scale_px(8);
    if (note_w < 80) {
        note_w = 80;
    }
    int note_y = g_layout.note_y > 0 ? g_layout.note_y : g_layout.side_y + g_head_h + scale_px(216);
    paint_wrapped_control(hdc, g_note, g_font_small, g_layout.side_x, note_y, note_w, RGB(40, 40, 40));
}

static void draw_status_block(HDC hdc, int client_w) {
    int text_w = g_layout.text_w > 0 ? g_layout.text_w : 180;
    if (g_footer_h > 0) {
        text_w = client_w - g_margin * 2;
        if (text_w < 180) {
            text_w = 180;
        }
        g_paint_footer = 1;
    }
    paint_wrapped_control(hdc, g_status, g_font, g_margin, g_layout.status_y, text_w, RGB(20, 20, 20));
    paint_wrapped_control(hdc, g_help, g_font_small, g_margin, g_layout.help_y, text_w, RGB(40, 40, 40));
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
        if (fully_in_view(box.left, box.top, box.right - box.left, box.bottom - box.top)) {
            DrawTextW(hdc, lab, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }
    for (int r = 0; r < 10; r++) {
        wchar_t lab[2] = {(wchar_t)(L'A' + r), 0};
        RECT box = {g_layout.board_x - g_label_w, g_layout.board_y + r * cell, g_layout.board_x - scale_px(2),
                    g_layout.board_y + (r + 1) * cell};
        if (fully_in_view(box.left, box.top, box.right - box.left, box.bottom - box.top)) {
            DrawTextW(hdc, lab, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    for (int r = 0; r < 10; r++) {
        for (int c = 0; c < 10; c++) {
            int i = cell_at(r, c);
            RECT box = {g_layout.board_x + c * cell, g_layout.board_y + r * cell,
                        g_layout.board_x + (c + 1) * cell - 2, g_layout.board_y + (r + 1) * cell - 2};
            if (!fully_in_view(box.left, box.top, box.right - box.left + 2, box.bottom - box.top + 2)) {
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
                HPEN rec = CreatePen(PS_SOLID, 3, RGB(160, 0, 0));
                HPEN oldp = SelectObject(hdc, rec);
                SelectObject(hdc, GetStockObject(NULL_BRUSH));
                Rectangle(hdc, box.left + 2, box.top + 2, box.right - 2, box.bottom - 2);
                SelectObject(hdc, oldp);
                DeleteObject(rec);
            }
        }
    }
}

static void draw_side(HDC hdc) {
    SelectObject(hdc, g_font);
    SetTextColor(hdc, RGB(30, 30, 30));
    int x = g_layout.side_x;
    int y = g_layout.side_y;
    int line_h = scale_px(22);
    int text_w = g_side_w - scale_px(8);
    if (text_w < 80) {
        text_w = 80;
    }
    if (fully_in_view(x, y, text_w, line_h)) {
        TextOutW(hdc, x, y, L"剩余舰队", 4);
    }
    y += scale_px(26);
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
    y += scale_px(8);
    if (fully_in_view(x, y, text_w, line_h)) {
        TextOutW(hdc, x, y, L"格子数字 = 命中概率(%)", 14);
    }
    y += line_h;
    if (fully_in_view(x, y, text_w, line_h)) {
        TextOutW(hdc, x, y, L"红色越深 = 越推荐下一步", 14);
    }
    y += line_h;
    if (fully_in_view(x, y, text_w, line_h)) {
        TextOutW(hdc, x, y, L"推荐看整盘期望，不只看当前最高概率", 18);
    }
}

#define DLG_OK 1
#define DLG_YES 2
#define DLG_NO 3
#define DLG_CANCEL 4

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
        wrap_text(hdc, g_dialog_text, rc.right - scale_px(32), scale_px(16), scale_px(48), text_line_height(hdc), 1);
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

    int client_w = scale_px(560);
    int text_w = client_w - 36;
    int text_h = wrapped_text_height(owner, g_font, text, text_w) + 8;
    if (text_h < 48) {
        text_h = 48;
    }
    wcsncpy(g_dialog_title, title ? title : L"", 159);
    g_dialog_title[159] = 0;
    wcsncpy(g_dialog_text, text ? text : L"", 2047);
    g_dialog_text[2047] = 0;
    g_dialog_text_h = text_h;
    int client_h = scale_px(16) + scale_px(32) + text_h + scale_px(16) + scale_px(36) + scale_px(16);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int max_client_h = (work.bottom - work.top) - 40;
    if (max_client_h < 220) {
        max_client_h = 220;
    }
    if (client_h > max_client_h) {
        text_h -= client_h - max_client_h;
        if (text_h < 80) {
            text_h = 80;
        }
        client_h = scale_px(16) + scale_px(32) + text_h + scale_px(16) + scale_px(36) + scale_px(16);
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
        int btn_w = scale_px(80);
        HWND yes = CreateWindowW(L"BUTTON", L"是", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, client_w - scale_px(280),
                                 btn_y, btn_w, btn_h, g_dialog, (HMENU)(INT_PTR)DLG_YES, GetModuleHandleW(NULL), NULL);
        HWND no = CreateWindowW(L"BUTTON", L"否", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, client_w - scale_px(190), btn_y,
                                btn_w, btn_h, g_dialog, (HMENU)(INT_PTR)DLG_NO, GetModuleHandleW(NULL), NULL);
        HWND cancel = CreateWindowW(L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, client_w - scale_px(100),
                                    btn_y, btn_w, btn_h, g_dialog, (HMENU)(INT_PTR)DLG_CANCEL, GetModuleHandleW(NULL),
                                    NULL);
        SendMessageW(yes, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(no, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(cancel, WM_SETFONT, (WPARAM)g_font, TRUE);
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
    show_app_dialog(
        hwnd, L"说明：概率与推荐",
        L"概率怎么算\n"
        L"对每一个尚未射击的格子，工具会寻找与当前标注一致的合法舰队布局：舰只横竖放置、不重叠、不越界，"
        L"并且覆盖所有尚未击沉的命中格。默认按 Hasbro 经典规则，允许舰只相邻。\n"
        L"某格命中概率 = 覆盖该格的一致布局数 / 全部一致布局数。这不是“剩余舰格÷剩余空格”的均匀估计。\n"
        L"开局空棋盘使用完整枚举得到的精确占用率。之后若一致布局太多、无法在短时间内穷尽，则对一致布局抽样，状态栏会写明“精确枚举”或“一致布局抽样”。\n\n"
        L"为什么不采用纯贪心\n"
        L"每一步命中概率最高的格子，并不一定让整盘期望射击次数最少。推荐分数综合考虑当前命中概率、信息量、"
        L"命中后的追击与击沉确认，以及这一枪之后的估计剩余射击。红色越饱和，越建议作为下一步。\n\n"
        L"标注方法\n"
        L"右键格子打开菜单：命中、未命中、未确认、击沉。每次标注后会自动重算概率和推荐射击。"
        L"菜单里保留“击沉”，是因为概率引擎需要知道哪一艘舰已被宣布击沉，才能从剩余舰队中去掉它。",
        0);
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
    for (int i = 0; i < 5; i++) {
        g_cfg.lengths[i] = lengths[i];
    }
    g_cfg.n_ships = 5;
    g_cfg.ships_may_touch = SendMessageW(g_touch, BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_cfg.announce_hit_ship = SendMessageW(g_announce, BM_GETCHECK, 0, 0) == BST_CHECKED;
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
    g_btn_sunk = make_button(hwnd, ID_SUNK, L"击沉 (S)");
    g_btn_clear = make_button(hwnd, ID_CLEAR, L"未确认");
    g_btn_undo = make_button(hwnd, ID_UNDO, L"撤销");
    g_btn_new = make_button(hwnd, ID_NEW, L"新对局");
    g_btn_help = make_button(hwnd, ID_HELP, L"说明");
    g_btn_recalc = make_button(hwnd, ID_RECALC, L"重算");
    g_btn_apply = make_button(hwnd, ID_APPLY_FLEET, L"应用舰队");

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
                           L"右键格子可标注。菜单保留“击沉”，因为概率计算需要击沉宣布。",
                           WS_CHILD, 0, 0, 10, 10, hwnd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_note, WM_SETFONT, (WPARAM)g_font_small, TRUE);

    g_status = CreateWindowW(L"STATIC", L"", WS_CHILD, 0, 0, 10, 10, hwnd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_status, WM_SETFONT, (WPARAM)g_font, TRUE);
    g_help = CreateWindowW(
        L"STATIC",
        L"右键格子打开菜单：命中、未命中、未确认、击沉。每次标注后自动重算概率和推荐。"
        L"格子数字是命中概率。红色越饱和越建议下一步。窗口可缩放或最大化；放不下时会出现滚动条。",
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

    const wchar_t *labels[] = {L"命中", L"未命中", L"未确认", L"击沉（概率计算需要击沉宣布）"};
    const int ids[] = {IDM_HIT, IDM_MISS, IDM_UNKNOWN, IDM_SUNK};
    int width = 240;
    HDC measure = GetDC(hwnd);
    HGDIOBJ old_font = SelectObject(measure, g_font ? g_font : GetStockObject(DEFAULT_GUI_FONT));
    for (int i = 0; i < 4; i++) {
        SIZE sz;
        if (GetTextExtentPoint32W(measure, labels[i], (int)wcslen(labels[i]), &sz) && sz.cx + 48 > width) {
            width = sz.cx + 48;
        }
    }
    SelectObject(measure, old_font);
    ReleaseDC(hwnd, measure);
    int row_h = scale_px(34);
    int height = scale_px(12) + row_h * 4;
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    if (screen_x + width > work.right - 4) {
        screen_x = work.right - 4 - width;
    }
    if (screen_y + height > work.bottom - 4) {
        screen_y = work.bottom - 4 - height;
    }
    if (screen_x < work.left + 4) {
        screen_x = work.left + 4;
    }
    if (screen_y < work.top + 4) {
        screen_y = work.top + 4;
    }
    g_popup = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"BattleshipMarkPopup", L"",
                              WS_POPUP | WS_BORDER, screen_x, screen_y, width, height, hwnd, NULL,
                              GetModuleHandleW(NULL), NULL);
    for (int i = 0; i < 4; i++) {
        HWND btn = CreateWindowW(L"BUTTON", labels[i], WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | BS_LEFT, scale_px(6),
                                 scale_px(6) + i * row_h, width - scale_px(14), scale_px(30), g_popup,
                                 (HMENU)(INT_PTR)ids[i], GetModuleHandleW(NULL), NULL);
        SendMessageW(btn, WM_SETFONT, (WPARAM)g_font, TRUE);
    }
    ShowWindow(g_popup, SW_SHOW);
    SetForegroundWindow(g_popup);
}

static void scroll_to(HWND hwnd, int bar, int pos) {
    if (bar == SB_HORZ) {
        g_scroll_x = pos;
    } else {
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
        layout_controls(hwnd);
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mmi = (MINMAXINFO *)lParam;
        mmi->ptMinTrackSize.x = 640;
        mmi->ptMinTrackSize.y = 480;
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(252, 250, 246));
        FillRect(hdc, &rc, bg);
        DeleteObject(bg);
        int view_bottom = rc.bottom - g_footer_h;
        if (view_bottom < 1) {
            view_bottom = 1;
        }
        HRGN clip = CreateRectRgn(0, 0, rc.right, view_bottom);
        SelectClipRgn(hdc, clip);
        SetViewportOrgEx(hdc, -g_scroll_x, -g_scroll_y, NULL);
        draw_board(hdc);
        draw_side(hdc);
        draw_note(hdc);
        if (g_footer_h <= 0) {
            draw_status_block(hdc, rc.right);
        }
        SelectClipRgn(hdc, NULL);
        DeleteObject(clip);
        SetViewportOrgEx(hdc, 0, 0, NULL);
        if (g_footer_h > 0) {
            RECT band = {0, view_bottom, rc.right, rc.bottom};
            HBRUSH band_br = CreateSolidBrush(RGB(252, 250, 246));
            FillRect(hdc, &band, band_br);
            DeleteObject(band_br);
            HPEN pen = CreatePen(PS_SOLID, 1, RGB(210, 206, 198));
            HPEN old = SelectObject(hdc, pen);
            MoveToEx(hdc, 0, view_bottom, NULL);
            LineTo(hdc, rc.right, view_bottom);
            SelectObject(hdc, old);
            DeleteObject(pen);
            draw_status_block(hdc, rc.right);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int click_y = GET_Y_LPARAM(lParam);
        RECT client_rc;
        GetClientRect(hwnd, &client_rc);
        if (g_footer_h > 0 && click_y >= client_rc.bottom - g_footer_h) {
            return 0;
        }
        int cell = hit_test_cell(GET_X_LPARAM(lParam), click_y);
        if (cell >= 0) {
            g_sel = cell;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }
    case WM_CONTEXTMENU: {
        if ((HWND)wParam == hwnd) {
            POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            POINT client = pt;
            ScreenToClient(hwnd, &client);
            RECT client_rc;
            GetClientRect(hwnd, &client_rc);
            if (g_footer_h > 0 && client.y >= client_rc.bottom - g_footer_h) {
                return 0;
            }
            int cell = hit_test_cell(client.x, client.y);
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
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        g_scroll_y -= (delta / WHEEL_DELTA) * 48;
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
        } else if (id == IDM_SUNK) {
            paint_cell(hwnd, g_menu_cell >= 0 ? g_menu_cell : g_sel, BS_SUNK);
        } else if (id == ID_MISS) {
            paint_cell(hwnd, g_sel, BS_MISS);
        } else if (id == ID_HIT) {
            paint_cell(hwnd, g_sel, BS_HIT);
        } else if (id == ID_SUNK) {
            paint_cell(hwnd, g_sel, BS_SUNK);
        } else if (id == ID_CLEAR) {
            paint_cell(hwnd, g_sel, BS_UNKNOWN);
        } else if (id == ID_UNDO) {
            if (g_undo_n > 0) {
                g_board = g_undo[--g_undo_n].board;
                analyze_now();
                InvalidateRect(hwnd, NULL, FALSE);
            }
        } else if (id == ID_NEW) {
            push_undo();
            bs_clear_board(&g_board);
            analyze_now();
            InvalidateRect(hwnd, NULL, FALSE);
        } else if (id == ID_HELP) {
            show_help(hwnd);
        } else if (id == ID_APPLY_FLEET || id == ID_TOUCH || id == ID_ANNOUNCE) {
            apply_fleet_from_ui(hwnd);
        } else if (id == ID_RECALC) {
            analyze_now();
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }
    case WM_KEYDOWN: {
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
        } else if (wParam == 'S' || wParam == '3') {
            paint_cell(hwnd, g_sel, BS_SUNK);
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
    case WM_DESTROY:
        close_popup();
        if (g_font_cell) {
            DeleteObject(g_font_cell);
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev;
    (void)cmd;
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    bs_default_config(&g_cfg);
    g_cfg.time_budget_ms = 350;
    g_cfg.sample_count = 28000;
    bs_clear_board(&g_board);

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
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.style = CS_HREDRAW | CS_VREDRAW;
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
    if (win_h > 860) {
        win_h = 860;
    }
    if (win_w < 900) {
        win_w = work_w > 40 ? work_w - 20 : 900;
    }
    if (win_h < 640) {
        win_h = work_h > 40 ? work_h - 20 : 640;
    }
    int win_x = work.left + (work_w - win_w) / 2;
    int win_y = work.top + (work_h - win_h) / 2;

    g_hwnd = CreateWindowW(L"HasbroBattleshipAdvisor", L"Hasbro Battleship 战术辅助（离线）", WS_OVERLAPPEDWINDOW,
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
