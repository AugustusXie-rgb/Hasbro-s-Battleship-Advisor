#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <shlobj.h>
#include <objbase.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#define ID_PATH 101
#define ID_INSTALL 102
#define ID_LAUNCH 103
#define ID_STATUS 104
#define ID_SHORTCUT 105

#define RES_EXE 201
#define RES_DLL 202

static HWND g_path;
static HWND g_status;
static HWND g_launch;
static HWND g_shortcut;
static HWND g_intro;
static HWND g_label;
static HWND g_install;
static HFONT g_font;
static int g_silent;

static void apply_font(HWND hwnd) {
    if (hwnd && g_font) {
        SendMessageW(hwnd, WM_SETFONT, (WPARAM)g_font, TRUE);
    }
}

static void set_status(const wchar_t *text) {
    if (g_status) {
        SetWindowTextW(g_status, text);
    }
}

static int write_resource(int id, const wchar_t *path) {
    HRSRC res = FindResourceW(NULL, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    if (!res) {
        return 0;
    }
    HGLOBAL mem = LoadResource(NULL, res);
    DWORD size = SizeofResource(NULL, res);
    const void *data = LockResource(mem);
    if (!data || size == 0) {
        return 0;
    }
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return 0;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(file, data, size, &written, NULL);
    CloseHandle(file);
    return ok && written == size;
}

static int ensure_dir(const wchar_t *path) {
    if (CreateDirectoryW(path, NULL)) {
        return 1;
    }
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

static int desktop_shortcut_path(wchar_t *path, int len) {
    wchar_t desktop[MAX_PATH];
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, SHGFP_TYPE_CURRENT, desktop))) {
        return 0;
    }
    swprintf(path, (size_t)len, L"%ls\\Hasbro Battleship 战术辅助.lnk", desktop);
    return 1;
}

static int write_desktop_shortcut(const wchar_t *dir) {
    wchar_t link[MAX_PATH];
    wchar_t exe[MAX_PATH];
    if (!desktop_shortcut_path(link, MAX_PATH)) {
        return 0;
    }
    swprintf(exe, MAX_PATH, L"%ls\\HasbroBattleshipAdvisor.exe", dir);
    HRESULT init = CoInitialize(NULL);
    IShellLinkW *shell_link = NULL;
    HRESULT hr = CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&shell_link);
    if (FAILED(hr) || !shell_link) {
        if (SUCCEEDED(init)) {
            CoUninitialize();
        }
        return 0;
    }
    shell_link->lpVtbl->SetPath(shell_link, exe);
    shell_link->lpVtbl->SetWorkingDirectory(shell_link, dir);
    shell_link->lpVtbl->SetDescription(shell_link, L"Hasbro Battleship 战术辅助");
    IPersistFile *file = NULL;
    hr = shell_link->lpVtbl->QueryInterface(shell_link, &IID_IPersistFile, (void **)&file);
    if (SUCCEEDED(hr) && file) {
        hr = file->lpVtbl->Save(file, link, TRUE);
        file->lpVtbl->Release(file);
    }
    shell_link->lpVtbl->Release(shell_link);
    if (SUCCEEDED(init)) {
        CoUninitialize();
    }
    return SUCCEEDED(hr);
}

static void remove_desktop_shortcut(void) {
    wchar_t link[MAX_PATH];
    if (desktop_shortcut_path(link, MAX_PATH)) {
        DeleteFileW(link);
    }
}

static int install_to(const wchar_t *dir) {
    wchar_t data[MAX_PATH];
    wchar_t games[MAX_PATH];
    wchar_t exe[MAX_PATH];
    wchar_t dll[MAX_PATH];
    if (!dir || !dir[0]) {
        return 0;
    }
    if (!ensure_dir(dir)) {
        return 0;
    }
    swprintf(data, MAX_PATH, L"%ls\\data", dir);
    swprintf(games, MAX_PATH, L"%ls\\data\\games", dir);
    swprintf(exe, MAX_PATH, L"%ls\\HasbroBattleshipAdvisor.exe", dir);
    swprintf(dll, MAX_PATH, L"%ls\\hba_algorithm.dll", dir);
    if (!ensure_dir(data) || !ensure_dir(games)) {
        return 0;
    }
    if (!write_resource(RES_EXE, exe) || !write_resource(RES_DLL, dll)) {
        return 0;
    }
    return 1;
}

static void default_dir(wchar_t *dir, int len) {
    wchar_t base[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        GetModuleFileNameW(NULL, base, MAX_PATH);
        wchar_t *slash = wcsrchr(base, L'\\');
        if (slash) {
            *slash = 0;
        }
    }
    swprintf(dir, (size_t)len, L"%ls\\HasbroBattleshipAdvisor", base);
}

static void launch_installed(const wchar_t *dir) {
    wchar_t exe[MAX_PATH];
    swprintf(exe, MAX_PATH, L"%ls\\HasbroBattleshipAdvisor.exe", dir);
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    if (CreateProcessW(exe, NULL, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_font = CreateFontW(-18, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                             L"Microsoft YaHei");
        g_intro = CreateWindowW(L"STATIC", L"把程序、算法文件和对局目录安装到同一位置。安装后仍可离线使用。",
                                WS_CHILD | WS_VISIBLE, 16, 16, 560, 44, hwnd, NULL, NULL, NULL);
        g_label = CreateWindowW(L"STATIC", L"安装位置", WS_CHILD | WS_VISIBLE, 16, 68, 160, 24, hwnd, NULL, NULL, NULL);
        g_path = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 16, 96, 560, 28, hwnd,
                               (HMENU)(INT_PTR)ID_PATH, NULL, NULL);
        wchar_t dir[MAX_PATH];
        default_dir(dir, MAX_PATH);
        SetWindowTextW(g_path, dir);
        g_launch = CreateWindowW(L"BUTTON", L"安装后启动", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 16, 136, 180, 26, hwnd,
                                 (HMENU)(INT_PTR)ID_LAUNCH, NULL, NULL);
        SendMessageW(g_launch, BM_SETCHECK, BST_CHECKED, 0);
        g_shortcut = CreateWindowW(L"BUTTON", L"创建桌面快捷方式", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 16, 166, 240, 26,
                                   hwnd, (HMENU)(INT_PTR)ID_SHORTCUT, NULL, NULL);
        SendMessageW(g_shortcut, BM_SETCHECK, BST_CHECKED, 0);
        g_install = CreateWindowW(L"BUTTON", L"安装", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 456, 160, 120, 34, hwnd,
                                  (HMENU)(INT_PTR)ID_INSTALL, NULL, NULL);
        g_status = CreateWindowW(L"STATIC", L"尚未安装。", WS_CHILD | WS_VISIBLE, 16, 206, 560, 64, hwnd,
                                 (HMENU)(INT_PTR)ID_STATUS, NULL, NULL);
        apply_font(g_intro);
        apply_font(g_label);
        apply_font(g_path);
        apply_font(g_launch);
        apply_font(g_shortcut);
        apply_font(g_install);
        apply_font(g_status);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == ID_INSTALL) {
            wchar_t dir[MAX_PATH];
            GetWindowTextW(g_path, dir, MAX_PATH);
            if (!install_to(dir)) {
                set_status(L"安装失败。请确认该目录可写，并且安装包完整。");
                return 0;
            }
            if (SendMessageW(g_shortcut, BM_GETCHECK, 0, 0) == BST_CHECKED) {
                if (!write_desktop_shortcut(dir)) {
                    set_status(L"程序已安装，但桌面快捷方式没有创建成功。");
                    return 0;
                }
                set_status(L"安装完成。程序、算法文件、对局目录和桌面快捷方式已就绪。");
            } else {
                remove_desktop_shortcut();
                set_status(L"安装完成。程序、算法文件和对局目录已放在同一位置。");
            }
            if (SendMessageW(g_launch, BM_GETCHECK, 0, 0) == BST_CHECKED) {
                launch_installed(dir);
            }
        }
        return 0;
    case WM_DESTROY:
        if (g_font) {
            DeleteObject(g_font);
            g_font = NULL;
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static int parse_silent(PWSTR cmd, wchar_t *dir, int dir_len) {
    if (!cmd || !wcsstr(cmd, L"/S")) {
        return 0;
    }
    wchar_t *d = wcsstr(cmd, L"/D=");
    if (d) {
        wcsncpy(dir, d + 3, (size_t)dir_len - 1);
        dir[dir_len - 1] = 0;
        /* drop optional quotes */
        if (dir[0] == L'"') {
            memmove(dir, dir + 1, wcslen(dir) * sizeof(wchar_t));
            size_t n = wcslen(dir);
            if (n > 0 && dir[n - 1] == L'"') {
                dir[n - 1] = 0;
            }
        }
    } else {
        default_dir(dir, dir_len);
    }
    return 1;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev;
    wchar_t dir[MAX_PATH];
    if (parse_silent(cmd, dir, MAX_PATH)) {
        g_silent = 1;
        if (!install_to(dir)) {
            return 1;
        }
        return write_desktop_shortcut(dir) ? 0 : 1;
    }
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"HasbroBattleshipSetup";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowW(L"HasbroBattleshipSetup", L"安装 Hasbro Battleship 战术辅助",
                              WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT, 620,
                              360, NULL, NULL, inst, NULL);
    ShowWindow(hwnd, show);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
