#define HBA_STATIC

#include "advisor.h"
#include "engine.h"

#include <windows.h>

static HMODULE g_algo;

static FARPROC need_proc(const char *name) {
    return g_algo ? GetProcAddress(g_algo, name) : NULL;
}

int hba_bind_algorithm(const wchar_t *dll_path) {
    if (g_algo) {
        return 1;
    }
    g_algo = LoadLibraryW(dll_path);
    if (!g_algo) {
        return 0;
    }
    int (*api)(void) = (int (*)(void))need_proc("hba_algorithm_api");
    if (!api || api() < 3) {
        FreeLibrary(g_algo);
        g_algo = NULL;
        return 0;
    }
    return 1;
}

void bs_default_config(BsConfig *cfg) {
    void (*fn)(BsConfig *) = (void (*)(BsConfig *))need_proc("bs_default_config");
    if (fn) {
        fn(cfg);
    }
}

void bs_clear_board(BsBoard *board) {
    void (*fn)(BsBoard *) = (void (*)(BsBoard *))need_proc("bs_clear_board");
    if (fn) {
        fn(board);
    }
}

int bs_analyze(const BsConfig *cfg, const BsBoard *board, BsResult *out) {
    int (*fn)(const BsConfig *, const BsBoard *, BsResult *) =
        (int (*)(const BsConfig *, const BsBoard *, BsResult *))need_proc("bs_analyze");
    return fn ? fn(cfg, board, out) : 0;
}

int bs_ship_cells(int row, int col, int len, int vertical, int *cells) {
    int (*fn)(int, int, int, int, int *) = (int (*)(int, int, int, int, int *))need_proc("bs_ship_cells");
    return fn ? fn(row, col, len, vertical, cells) : 0;
}

int bs_cells_overlap(const int *a, int na, const int *b, int nb) {
    int (*fn)(const int *, int, const int *, int) =
        (int (*)(const int *, int, const int *, int))need_proc("bs_cells_overlap");
    return fn ? fn(a, na, b, nb) : 0;
}

int bs_layout_legal(const BsConfig *cfg, const BsLayout *layout) {
    int (*fn)(const BsConfig *, const BsLayout *) =
        (int (*)(const BsConfig *, const BsLayout *))need_proc("bs_layout_legal");
    return fn ? fn(cfg, layout) : 0;
}

void bs_layout_occupancy(const BsLayout *layout, unsigned char *occ) {
    void (*fn)(const BsLayout *, unsigned char *) =
        (void (*)(const BsLayout *, unsigned char *))need_proc("bs_layout_occupancy");
    if (fn) {
        fn(layout, occ);
    }
}

int bs_enemy_history(const BsDatabase *db, double *prior, int *games_used) {
    int (*fn)(const BsDatabase *, double *, int *) =
        (int (*)(const BsDatabase *, double *, int *))need_proc("bs_enemy_history");
    return fn ? fn(db, prior, games_used) : 0;
}

int bs_history_detail(const BsDatabase *db, double *prior, int *samples, int *games_used) {
    int (*fn)(const BsDatabase *, double *, int *, int *) =
        (int (*)(const BsDatabase *, double *, int *, int *))need_proc("bs_history_detail");
    return fn ? fn(db, prior, samples, games_used) : 0;
}

void bs_apply_history(const BsDatabase *db, const BsBoard *board, BsResult *result) {
    void (*fn)(const BsDatabase *, const BsBoard *, BsResult *) =
        (void (*)(const BsDatabase *, const BsBoard *, BsResult *))need_proc("bs_apply_history");
    if (fn) {
        fn(db, board, result);
    }
}

int bs_recommend_opening(const BsConfig *cfg, const BsDatabase *db, unsigned seed, BsOpeningPick *out) {
    int (*fn)(const BsConfig *, const BsDatabase *, unsigned, BsOpeningPick *) =
        (int (*)(const BsConfig *, const BsDatabase *, unsigned, BsOpeningPick *))need_proc("bs_recommend_opening");
    return fn ? fn(cfg, db, seed, out) : 0;
}

int bs_games_load_dir_w(BsDatabase *db, const wchar_t *dir) {
    int (*fn)(BsDatabase *, const wchar_t *) = (int (*)(BsDatabase *, const wchar_t *))need_proc("bs_games_load_dir_w");
    return fn ? fn(db, dir) : 0;
}

int bs_game_save_dir_w(const BsGameRecord *rec, const wchar_t *dir, wchar_t *written, int written_len) {
    int (*fn)(const BsGameRecord *, const wchar_t *, wchar_t *, int) =
        (int (*)(const BsGameRecord *, const wchar_t *, wchar_t *, int))need_proc("bs_game_save_dir_w");
    return fn ? fn(rec, dir, written, written_len) : 0;
}

int bs_games_import_hba1_w(const wchar_t *path, const wchar_t *dir) {
    int (*fn)(const wchar_t *, const wchar_t *) =
        (int (*)(const wchar_t *, const wchar_t *))need_proc("bs_games_import_hba1_w");
    return fn ? fn(path, dir) : 0;
}

int bs_db_load_w(BsDatabase *db, const wchar_t *path) {
    int (*fn)(BsDatabase *, const wchar_t *) = (int (*)(BsDatabase *, const wchar_t *))need_proc("bs_db_load_w");
    return fn ? fn(db, path) : 0;
}
