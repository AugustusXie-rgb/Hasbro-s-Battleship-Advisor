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

#define MAX_UNDO 256
#define CELL_PX 46
#define BOARD_X 56
#define BOARD_Y 72

static const wchar_t *SHIP_NAMES[5] = {
    L"航空母舰(5)", L"战列舰(4)", L"驱逐舰(3)", L"潜艇(3)", L"巡逻艇(2)"};

typedef struct {
    BsBoard board;
} Snapshot;

static HWND g_hwnd;
static HWND g_status;
static HWND g_help;
static HWND g_fleet_edit[5];
static HWND g_touch;
static HWND g_announce;
static HFONT g_font;
static HFONT g_font_small;
static HFONT g_font_title;
static BsConfig g_cfg;
static BsBoard g_board;
static BsResult g_result;
static Snapshot g_undo[MAX_UNDO];
static int g_undo_n;
static int g_sel = 0;
static int g_paint = BS_UNKNOWN;
static wchar_t g_banner[256];

static int cell_at(int row, int col) { return row * BS_SIZE + col; }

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
    swprintf(buf, 512,
             L"推荐下一步：%ls    当前最高命中率格：%ls    模式：%ls    计算：%ls    有效布局：%llu",
             best, greedy, mode, how, (unsigned long long)g_result.configurations);
    set_status(buf);
    wcscpy(g_banner, buf);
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

static int choose_sunk_ship(HWND hwnd, int length) {
    int candidates[BS_MAX_SHIPS];
    int n = 0;
    for (int i = 0; i < g_cfg.n_ships; i++) {
        if (((g_board.sunk_mask >> i) & 1) == 0 && g_cfg.lengths[i] == length) {
            candidates[n++] = i;
        }
    }
    if (n == 0) {
        MessageBoxW(hwnd, L"没有剩余的该长度舰只可标记为击沉。请检查标注或舰队设置。", L"无法确认击沉",
                    MB_OK | MB_ICONWARNING);
        return -1;
    }
    if (n == 1) {
        return candidates[0];
    }
    wchar_t msg[256];
    swprintf(msg, 256, L"有 %d 艘长度为 %d 的舰尚未击沉。\n选择“是”记为第一艘匹配舰，选择“否”记为第二艘。", n,
             length);
    int ans = MessageBoxW(hwnd, msg, L"确认被击沉的舰", MB_YESNOCANCEL | MB_ICONQUESTION);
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
        if (g_board.cells[cell] == BS_UNKNOWN) {
            MessageBoxW(hwnd, L"请先把该舰的命中格标出来，再确认击沉。", L"击沉", MB_OK | MB_ICONINFORMATION);
        }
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
    if (state != BS_SUNK) {
        g_board.sunk_owner[cell] = -1;
    }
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
    /* Pale rose to saturated crimson: darker/more saturated = stronger recommendation. */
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

static void draw_board(HDC hdc, RECT *rc) {
    (void)rc;
    SetBkMode(hdc, TRANSPARENT);
    SelectObject(hdc, g_font_title);
    SetTextColor(hdc, RGB(40, 40, 40));
    TextOutW(hdc, 20, 16, L"Hasbro Battleship 战术辅助  ·  敌方棋盘",
             (int)wcslen(L"Hasbro Battleship 战术辅助  ·  敌方棋盘"));

    SelectObject(hdc, g_font);
    for (int c = 0; c < 10; c++) {
        wchar_t lab[4];
        swprintf(lab, 4, L"%d", c + 1);
        TextOutW(hdc, BOARD_X + c * CELL_PX + 16, BOARD_Y - 22, lab, (int)wcslen(lab));
    }
    for (int r = 0; r < 10; r++) {
        wchar_t lab[2] = {(wchar_t)(L'A' + r), 0};
        TextOutW(hdc, BOARD_X - 24, BOARD_Y + r * CELL_PX + 12, lab, 1);
    }

    for (int r = 0; r < 10; r++) {
        for (int c = 0; c < 10; c++) {
            int i = cell_at(r, c);
            RECT cell = {BOARD_X + c * CELL_PX, BOARD_Y + r * CELL_PX, BOARD_X + (c + 1) * CELL_PX - 2,
                         BOARD_Y + (r + 1) * CELL_PX - 2};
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
            FillRect(hdc, &cell, br);
            DeleteObject(br);
            HPEN pen = CreatePen(PS_SOLID, i == g_sel ? 3 : 1, i == g_sel ? RGB(20, 70, 140) : RGB(120, 120, 120));
            HPEN old = SelectObject(hdc, pen);
            HBRUSH oldb = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, cell.left, cell.top, cell.right, cell.bottom);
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
            SelectObject(hdc, g_font);
            DrawTextW(hdc, text, -1, &cell, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            if (g_result.rec_rank[i] == 1 && g_board.cells[i] == BS_UNKNOWN) {
                HPEN gold = CreatePen(PS_SOLID, 3, RGB(160, 0, 0));
                HPEN oldp = SelectObject(hdc, gold);
                SelectObject(hdc, GetStockObject(NULL_BRUSH));
                Rectangle(hdc, cell.left + 2, cell.top + 2, cell.right - 2, cell.bottom - 2);
                SelectObject(hdc, oldp);
                DeleteObject(gold);
            }
        }
    }
}

static void draw_side(HDC hdc) {
    SelectObject(hdc, g_font);
    SetTextColor(hdc, RGB(30, 30, 30));
    int x = BOARD_X + 10 * CELL_PX + 28;
    TextOutW(hdc, x, 72, L"剩余舰队", 4);
    int y = 98;
    for (int i = 0; i < g_cfg.n_ships; i++) {
        wchar_t line[64];
        int sunk = (g_board.sunk_mask >> i) & 1;
        const wchar_t *name = i < 5 ? SHIP_NAMES[i] : L"自定义舰";
        swprintf(line, 64, L"%ls  长%d  %ls", name, g_cfg.lengths[i], sunk ? L"已击沉" : L"仍在");
        SetTextColor(hdc, sunk ? RGB(140, 140, 140) : RGB(30, 30, 30));
        TextOutW(hdc, x, y, line, (int)wcslen(line));
        y += 22;
    }
    SetTextColor(hdc, RGB(30, 30, 30));
    y += 8;
    TextOutW(hdc, x, y, L"格子数字 = 命中概率(%)", 14);
    y += 22;
    TextOutW(hdc, x, y, L"红色越深 = 越推荐下一步", 14);
    y += 22;
    TextOutW(hdc, x, y, L"推荐看整盘期望，不只看当前最高概率", 18);
    y += 36;
    TextOutW(hdc, x, y, L"操作", 2);
    y += 24;
    const wchar_t *ops[] = {L"鼠标点选格子，再用右侧按钮标注", L"也可先选标注模式，再连续点击",
                            L"方向键移动，M未命中 H命中 S击沉", L"Delete/0 清除，Ctrl+Z 撤销",
                            L"右键清除当前格", L"标错了可直接改，不必重开一局"};
    for (int i = 0; i < 6; i++) {
        TextOutW(hdc, x, y, ops[i], (int)wcslen(ops[i]));
        y += 20;
    }
}

static void show_help(HWND hwnd) {
    MessageBoxW(
        hwnd,
        L"概率怎么算\n"
        L"对每一个尚未射击的格子，工具会寻找与当前标注一致的合法舰队布局：舰只横竖放置、不重叠、不越界，"
        L"并且覆盖所有尚未击沉的命中格。默认按 Hasbro 经典规则，允许舰只相邻。\n"
        L"某格命中概率 = 覆盖该格的一致布局数 / 全部一致布局数。这不是“剩余舰格÷剩余空格”的均匀估计。\n"
        L"开局空棋盘使用完整枚举得到的精确占用率。之后若一致布局太多、无法在短时间内穷尽，则对一致布局抽样，状态栏会写明“精确枚举”或“一致布局抽样”。\n\n"
        L"为什么不采用纯贪心\n"
        L"每一步命中概率最高的格子，并不一定让整盘期望射击次数最少。例如：刚打中一艘舰时，远处某格的命中率可能仍然不低，"
        L"但先追击伤口通常能更快确认朝向并击沉；有的格子命中率略低，却更能区分舰是横放还是竖放，从而减少后续搜索。\n"
        L"因此推荐分数综合考虑：当前命中概率、这一枪对剩余布局的信息量（命中/未命中都能排除多少可能）、"
        L"命中后的追击与击沉确认，以及“若命中 / 若未命中”之后的估计剩余射击。红色饱和度表示推荐强度，最深的一格是当前建议。\n\n"
        L"官方规则还要求命中和击沉时通报舰种。击沉后请用“击沉”确认，工具会从剩余舰队中去掉对应长度的舰。",
        L"说明：概率与推荐", MB_OK | MB_ICONINFORMATION);
}

static void apply_fleet_from_ui(HWND hwnd) {
    int lengths[5];
    for (int i = 0; i < 5; i++) {
        wchar_t buf[16];
        GetWindowTextW(g_fleet_edit[i], buf, 16);
        lengths[i] = _wtoi(buf);
        if (lengths[i] < 1 || lengths[i] > 6) {
            MessageBoxW(hwnd, L"舰长必须是 1 到 6 的整数。", L"舰队设置", MB_OK | MB_ICONWARNING);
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

static HWND make_button(HWND parent, int id, const wchar_t *text, int x, int y, int w) {
    HWND h = CreateWindowW(L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, x, y, w, 28, parent,
                           (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)g_font, TRUE);
    return h;
}

static void layout_controls(HWND hwnd) {
    int x = BOARD_X + 10 * CELL_PX + 28;
    int y = 500;
    make_button(hwnd, ID_MISS, L"未命中 (M)", x, y, 120);
    make_button(hwnd, ID_HIT, L"命中 (H)", x + 128, y, 110);
    make_button(hwnd, ID_SUNK, L"击沉 (S)", x + 246, y, 110);
    make_button(hwnd, ID_CLEAR, L"清除", x, y + 36, 80);
    make_button(hwnd, ID_UNDO, L"撤销", x + 88, y + 36, 80);
    make_button(hwnd, ID_NEW, L"新对局", x + 176, y + 36, 80);
    make_button(hwnd, ID_HELP, L"说明", x + 264, y + 36, 80);
    make_button(hwnd, ID_RECALC, L"重算", x + 352, y + 36, 70);

    CreateWindowW(L"STATIC", L"舰队长度", WS_CHILD | WS_VISIBLE, x, y + 78, 80, 20, hwnd, NULL,
                  GetModuleHandleW(NULL), NULL);
    for (int i = 0; i < 5; i++) {
        g_fleet_edit[i] = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_NUMBER, x + i * 36,
                                        y + 100, 32, 24, hwnd, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_fleet_edit[i], WM_SETFONT, (WPARAM)g_font, TRUE);
        wchar_t buf[8];
        swprintf(buf, 8, L"%d", g_cfg.lengths[i]);
        SetWindowTextW(g_fleet_edit[i], buf);
    }
    make_button(hwnd, ID_APPLY_FLEET, L"应用舰队", x + 190, y + 98, 90);
    g_touch = CreateWindowW(L"BUTTON", L"允许舰只相邻（官方规则）", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, x,
                            y + 132, 240, 22, hwnd, (HMENU)ID_TOUCH, GetModuleHandleW(NULL), NULL);
    g_announce = CreateWindowW(L"BUTTON", L"对局通报命中/击沉舰种", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, x,
                               y + 156, 240, 22, hwnd, (HMENU)ID_ANNOUNCE, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_touch, WM_SETFONT, (WPARAM)g_font, TRUE);
    SendMessageW(g_announce, WM_SETFONT, (WPARAM)g_font, TRUE);
    SendMessageW(g_touch, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(g_announce, BM_SETCHECK, BST_CHECKED, 0);

    g_status = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 20, 620, 1120, 24, hwnd, NULL,
                             GetModuleHandleW(NULL), NULL);
    SendMessageW(g_status, WM_SETFONT, (WPARAM)g_font, TRUE);
    g_help = CreateWindowW(L"STATIC",
                           L"默认经典舰队 5/4/3/3/2。格子上的数字是该格仍有舰的概率。红色越饱和，越建议作为下一步。"
                           L"推荐目标是减少击沉全部剩余舰的期望射击次数，而不是每一步都打当前概率最高的格子。先点选格子，再按未命中/命中/击沉；也可先选模式再连续标注。",
                           WS_CHILD | WS_VISIBLE, 20, 648, 1120, 48, hwnd, NULL, GetModuleHandleW(NULL), NULL);
    SendMessageW(g_help, WM_SETFONT, (WPARAM)g_font_small, TRUE);
}

static int hit_test_cell(int x, int y) {
    int c = (x - BOARD_X) / CELL_PX;
    int r = (y - BOARD_Y) / CELL_PX;
    if (x < BOARD_X || y < BOARD_Y || c < 0 || c > 9 || r < 0 || r > 9) {
        return -1;
    }
    return cell_at(r, c);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        layout_controls(hwnd);
        analyze_now();
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(252, 250, 246));
        FillRect(hdc, &rc, bg);
        DeleteObject(bg);
        draw_board(hdc, &rc);
        draw_side(hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int cell = hit_test_cell(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        if (cell >= 0) {
            g_sel = cell;
            if (g_paint != BS_UNKNOWN) {
                paint_cell(hwnd, cell, g_paint);
            } else {
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    }
    case WM_RBUTTONDOWN: {
        int cell = hit_test_cell(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        if (cell >= 0) {
            g_sel = cell;
            paint_cell(hwnd, cell, BS_UNKNOWN);
        }
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == ID_MISS) {
            g_paint = BS_MISS;
        } else if (id == ID_HIT) {
            g_paint = BS_HIT;
        } else if (id == ID_SUNK) {
            g_paint = BS_SUNK;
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
            g_paint = BS_MISS;
            paint_cell(hwnd, g_sel, BS_MISS);
        } else if (wParam == 'H' || wParam == '2') {
            g_paint = BS_HIT;
            paint_cell(hwnd, g_sel, BS_HIT);
        } else if (wParam == 'S' || wParam == '3') {
            g_paint = BS_SUNK;
            paint_cell(hwnd, g_sel, BS_SUNK);
        } else if (wParam == VK_DELETE || wParam == '0' || wParam == VK_BACK) {
            paint_cell(hwnd, g_sel, BS_UNKNOWN);
        } else if (wParam == 'Z' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            SendMessageW(hwnd, WM_COMMAND, ID_UNDO, 0);
        } else if (wParam == VK_RETURN) {
            if (g_result.best_cell >= 0) {
                g_sel = g_result.best_cell;
            }
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev;
    (void)cmd;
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
    RegisterClassW(&wc);

    g_hwnd = CreateWindowW(L"HasbroBattleshipAdvisor", L"Hasbro Battleship 战术辅助（离线）",
                           WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT,
                           1240, 760, NULL, NULL, inst, NULL);
    ShowWindow(g_hwnd, show);
    UpdateWindow(g_hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
