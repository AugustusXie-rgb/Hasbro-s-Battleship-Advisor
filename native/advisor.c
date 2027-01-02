#define _POSIX_C_SOURCE 200809L

#include "advisor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

static unsigned adv_rng = 1;
static unsigned char g_cold_cell[BS_CELLS];

static unsigned adv_next(void) {
    /* The low bit of this LCG alternates, and 10 is even, so row = next % 10
       kept the same parity as that bit. Mixing before % and & 1 lets ships
       land on every cell, including the ones a recorded hit can sit on. */
    adv_rng = adv_rng * 1664525u + 1013904223u;
    unsigned x = adv_rng;
    x ^= x >> 16;
    x *= 2246822519u;
    x ^= x >> 13;
    return x;
}

int hba_algorithm_api(void) {
    return HBA_ALGORITHM_API;
}

void bs_db_clear(BsDatabase *db) {
    memset(db, 0, sizeof(*db));
}

static int parse_occ(const char *text, unsigned char *occ) {
    if (!text || (int)strlen(text) < BS_CELLS) {
        return 0;
    }
    for (int i = 0; i < BS_CELLS; i++) {
        if (text[i] != '0' && text[i] != '1') {
            return 0;
        }
        occ[i] = (unsigned char)(text[i] - '0');
    }
    return 1;
}

static void normalize_record(BsGameRecord *rec) {
    if (rec->outcome != BS_OUTCOME_WIN && rec->outcome != BS_OUTCOME_UNFINISHED) {
        rec->outcome = rec->win ? BS_OUTCOME_WIN : BS_OUTCOME_LOSS;
    }
    rec->win = rec->outcome == BS_OUTCOME_WIN ? 1 : 0;
    rec->has_own = rec->has_own ? 1 : 0;
    rec->enemy_complete = rec->enemy_complete ? 1 : 0;
    if (rec->n_ships <= 0 || rec->n_ships > BS_MAX_SHIPS) {
        rec->n_ships = 5;
        rec->lengths[0] = 5;
        rec->lengths[1] = 4;
        rec->lengths[2] = 3;
        rec->lengths[3] = 3;
        rec->lengths[4] = 2;
    }
    int known = 0;
    for (int i = 0; i < BS_CELLS; i++) {
        unsigned char mark = rec->enemy_mark[i];
        if (mark != BS_MARK_MISS && mark != BS_MARK_HIT && mark != BS_MARK_SUNK) {
            mark = BS_MARK_UNKNOWN;
        }
        if (rec->enemy_complete && mark == BS_MARK_UNKNOWN) {
            mark = rec->enemy_occ[i] ? BS_MARK_HIT : BS_MARK_MISS;
        }
        rec->enemy_mark[i] = mark;
        rec->enemy_occ[i] = (mark == BS_MARK_HIT || mark == BS_MARK_SUNK) ? 1 : 0;
        if (mark != BS_MARK_UNKNOWN) {
            known = 1;
        }
        rec->own_occ[i] = rec->has_own && rec->own_occ[i] ? 1 : 0;
    }
    rec->enemy_known = known || rec->enemy_known ? 1 : 0;
    if (rec->sunk_n < 0) {
        rec->sunk_n = 0;
    }
    if (rec->sunk_n > BS_MAX_SHIPS) {
        rec->sunk_n = BS_MAX_SHIPS;
    }
    if (rec->shot_n < 0) {
        rec->shot_n = 0;
    }
    if (rec->shot_n > BS_CELLS) {
        rec->shot_n = BS_CELLS;
    }
    for (int i = 0; i < rec->shot_n; i++) {
        if (rec->shot_cell[i] < 0 || rec->shot_cell[i] >= BS_CELLS) {
            rec->shot_cell[i] = 0;
            rec->shot_hit[i] = 0;
        }
        rec->shot_hit[i] = rec->shot_hit[i] ? 1 : 0;
    }
}

static int parse_hba1_line(const char *line, BsGameRecord *rec) {
    memset(rec, 0, sizeof(*rec));
    char own[128];
    char enemy[128];
    int got = sscanf(line, "game win=%d shots=%d own=%d enemy=%d %127s %127s", &rec->win, &rec->shots, &rec->has_own,
                     &rec->enemy_complete, own, enemy);
    if (got != 6) {
        return 0;
    }
    rec->outcome = rec->win == BS_OUTCOME_UNFINISHED ? BS_OUTCOME_UNFINISHED
                   : rec->win                         ? BS_OUTCOME_WIN
                                                      : BS_OUTCOME_LOSS;
    if (rec->has_own && !parse_occ(own, rec->own_occ)) {
        return 0;
    }
    if (rec->enemy_complete && !parse_occ(enemy, rec->enemy_occ)) {
        return 0;
    }
    rec->enemy_known = rec->enemy_complete;
    normalize_record(rec);
    return 1;
}

static int read_game_fp(FILE *fp, BsGameRecord *rec) {
    memset(rec, 0, sizeof(*rec));
    char line[256];
    if (!fgets(line, sizeof(line), fp) || strncmp(line, "HBA-GAME 1", 10) != 0) {
        return 0;
    }
    int saw_board = 0;
    int shot_read = 0;
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "result ", 7) == 0) {
            if (strstr(line, "unfinished") != NULL) {
                rec->outcome = BS_OUTCOME_UNFINISHED;
                rec->win = 0;
            } else if (strstr(line, "win") != NULL) {
                rec->outcome = BS_OUTCOME_WIN;
                rec->win = 1;
            } else {
                rec->outcome = BS_OUTCOME_LOSS;
                rec->win = 0;
            }
        } else if (strncmp(line, "shots ", 6) == 0) {
            rec->shots = atoi(line + 6);
        } else if (strncmp(line, "fleet ", 6) == 0) {
            char *p = line + 6;
            rec->n_ships = atoi(p);
            if (rec->n_ships < 0) {
                rec->n_ships = 0;
            }
            if (rec->n_ships > BS_MAX_SHIPS) {
                rec->n_ships = BS_MAX_SHIPS;
            }
            for (int s = 0; s < rec->n_ships; s++) {
                while (*p && *p != ' ') {
                    p++;
                }
                while (*p == ' ') {
                    p++;
                }
                rec->lengths[s] = atoi(p);
            }
        } else if (strncmp(line, "own ", 4) == 0) {
            rec->has_own = atoi(line + 4) ? 1 : 0;
        } else if (strncmp(line, "own-occ ", 8) == 0) {
            if (rec->has_own && !parse_occ(line + 8, rec->own_occ)) {
                return 0;
            }
        } else if (strncmp(line, "enemy-known ", 12) == 0) {
            rec->enemy_known = atoi(line + 12) ? 1 : 0;
        } else if (strncmp(line, "enemy-complete ", 15) == 0) {
            rec->enemy_complete = atoi(line + 15) ? 1 : 0;
        } else if (strncmp(line, "enemy-board ", 12) == 0) {
            const char *board = line + 12;
            if ((int)strlen(board) < BS_CELLS) {
                return 0;
            }
            for (int i = 0; i < BS_CELLS; i++) {
                char ch = board[i];
                if (ch == 'm') {
                    rec->enemy_mark[i] = BS_MARK_MISS;
                } else if (ch == 'h') {
                    rec->enemy_mark[i] = BS_MARK_HIT;
                } else if (ch == 's') {
                    rec->enemy_mark[i] = BS_MARK_SUNK;
                } else if (ch == '.') {
                    rec->enemy_mark[i] = BS_MARK_UNKNOWN;
                } else {
                    return 0;
                }
            }
            saw_board = 1;
        } else if (strncmp(line, "sunk ", 5) == 0) {
            rec->sunk_n = atoi(line + 5);
        } else if (strncmp(line, "sunk-ship ", 10) == 0) {
            int index = 0;
            int len = 0;
            int row = 0;
            int col = 0;
            int vertical = 0;
            if (sscanf(line, "sunk-ship %d %d %d %d %d", &index, &len, &row, &col, &vertical) == 5 && index >= 0 &&
                index < BS_MAX_SHIPS) {
                rec->sunk_len[index] = len;
                rec->sunk_row[index] = row;
                rec->sunk_col[index] = col;
                rec->sunk_vertical[index] = vertical ? 1 : 0;
                if (index + 1 > rec->sunk_n) {
                    rec->sunk_n = index + 1;
                }
            }
        } else if (strncmp(line, "steps ", 6) == 0) {
            rec->shot_n = atoi(line + 6);
        } else if (strncmp(line, "step ", 5) == 0) {
            int row = 0;
            int col = 0;
            int hit = 0;
            if (sscanf(line, "step %d %d %d", &row, &col, &hit) == 3 && shot_read < BS_CELLS && row >= 0 &&
                row < BS_SIZE && col >= 0 && col < BS_SIZE) {
                rec->shot_cell[shot_read] = row * BS_SIZE + col;
                rec->shot_hit[shot_read] = hit ? 1 : 0;
                shot_read++;
            }
        }
    }
    rec->shot_n = shot_read;
    if (!saw_board && rec->enemy_known) {
        return 0;
    }
    normalize_record(rec);
    return 1;
}

static int write_game_fp(FILE *fp, const BsGameRecord *src) {
    BsGameRecord rec = *src;
    normalize_record(&rec);
    fprintf(fp, "HBA-GAME 1\n");
    fprintf(fp, "result %s\n", rec.outcome == BS_OUTCOME_WIN         ? "win"
                               : rec.outcome == BS_OUTCOME_UNFINISHED ? "unfinished"
                                                                      : "loss");
    fprintf(fp, "shots %d\n", rec.shots);
    fprintf(fp, "fleet %d", rec.n_ships);
    for (int s = 0; s < rec.n_ships; s++) {
        fprintf(fp, " %d", rec.lengths[s]);
    }
    fprintf(fp, "\n");
    fprintf(fp, "own %d\n", rec.has_own);
    fprintf(fp, "own-occ ");
    if (rec.has_own) {
        for (int i = 0; i < BS_CELLS; i++) {
            fputc(rec.own_occ[i] ? '1' : '0', fp);
        }
    } else {
        fputc('-', fp);
    }
    fprintf(fp, "\n");
    fprintf(fp, "enemy-known %d\n", rec.enemy_known);
    fprintf(fp, "enemy-complete %d\n", rec.enemy_complete);
    fprintf(fp, "enemy-board ");
    for (int i = 0; i < BS_CELLS; i++) {
        char ch = '.';
        if (rec.enemy_mark[i] == BS_MARK_MISS) {
            ch = 'm';
        } else if (rec.enemy_mark[i] == BS_MARK_HIT) {
            ch = 'h';
        } else if (rec.enemy_mark[i] == BS_MARK_SUNK) {
            ch = 's';
        }
        fputc(ch, fp);
    }
    fprintf(fp, "\n");
    fprintf(fp, "sunk %d\n", rec.sunk_n);
    for (int s = 0; s < rec.sunk_n; s++) {
        fprintf(fp, "sunk-ship %d %d %d %d %d\n", s, rec.sunk_len[s], rec.sunk_row[s], rec.sunk_col[s],
                rec.sunk_vertical[s]);
    }
    fprintf(fp, "steps %d\n", rec.shot_n);
    for (int s = 0; s < rec.shot_n; s++) {
        int cell = rec.shot_cell[s];
        fprintf(fp, "step %d %d %d\n", cell / BS_SIZE, cell % BS_SIZE, rec.shot_hit[s] ? 1 : 0);
    }
    return 1;
}

static FILE *open_path(const char *path, const char *mode) {
    return (path && path[0]) ? fopen(path, mode) : NULL;
}

#ifdef _WIN32
static FILE *open_wide(const wchar_t *path, const wchar_t *mode) {
    return (path && path[0]) ? _wfopen(path, mode) : NULL;
}

#endif

int bs_game_read(BsGameRecord *rec, const char *path) {
    if (!rec) {
        return 0;
    }
    FILE *fp = open_path(path, "r");
    if (!fp) {
        return 0;
    }
    int ok = read_game_fp(fp, rec);
    fclose(fp);
    return ok;
}

int bs_game_write(const BsGameRecord *rec, const char *path) {
    if (!rec) {
        return 0;
    }
    FILE *fp = open_path(path, "w");
    if (!fp) {
        return 0;
    }
    int ok = write_game_fp(fp, rec);
    fclose(fp);
    return ok;
}

#ifndef _WIN32
static int ends_with_hbg(const char *name) {
    size_t n = strlen(name);
    return n > 4 && strcmp(name + n - 4, ".hbg") == 0;
}
#endif

int bs_games_load_dir(BsDatabase *db, const char *dir) {
    bs_db_clear(db);
    if (!dir || !dir[0]) {
        return 0;
    }
#ifdef _WIN32
    wchar_t wdir[MAX_PATH];
    if (!MultiByteToWideChar(CP_UTF8, 0, dir, -1, wdir, MAX_PATH)) {
        return 0;
    }
    return bs_games_load_dir_w(db, wdir);
#else
    DIR *dp = opendir(dir);
    if (!dp) {
        return 0;
    }
    char names[BS_DB_MAX][256];
    int count = 0;
    struct dirent *ent;
    while ((ent = readdir(dp)) != NULL && count < BS_DB_MAX) {
        if (!ends_with_hbg(ent->d_name)) {
            continue;
        }
        snprintf(names[count], sizeof(names[count]), "%s", ent->d_name);
        count++;
    }
    closedir(dp);
    for (int i = 0; i < count; i++) {
        for (int j = i + 1; j < count; j++) {
            if (strcmp(names[j], names[i]) < 0) {
                char tmp[256];
                memcpy(tmp, names[i], sizeof(tmp));
                memcpy(names[i], names[j], sizeof(tmp));
                memcpy(names[j], tmp, sizeof(tmp));
            }
        }
    }
    for (int i = 0; i < count && db->n < BS_DB_MAX; i++) {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
        BsGameRecord rec;
        if (bs_game_read(&rec, path)) {
            db->games[db->n++] = rec;
        }
    }
    return 1;
#endif
}

int bs_game_save_dir(const BsGameRecord *rec, const char *dir, char *written, int written_len) {
    if (!rec || !dir || !dir[0]) {
        return 0;
    }
#ifdef _WIN32
    (void)written;
    (void)written_len;
    return 0;
#else
    mkdir(dir, 0755);
    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    for (int seq = 1; seq < 1000; seq++) {
        char path[512];
        snprintf(path, sizeof(path), "%s/game-%04d%02d%02d-%02d%02d%02d-%03d.hbg", dir, tm_now.tm_year + 1900,
                 tm_now.tm_mon + 1, tm_now.tm_mday, tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec, seq);
        FILE *probe = fopen(path, "r");
        if (probe) {
            fclose(probe);
            continue;
        }
        if (!bs_game_write(rec, path)) {
            return 0;
        }
        if (written && written_len > 0) {
            snprintf(written, (size_t)written_len, "%s", path);
        }
        return 1;
    }
    return 0;
#endif
}

int bs_db_load(BsDatabase *db, const char *path) {
    bs_db_clear(db);
    FILE *fp = open_path(path, "r");
    if (!fp) {
        return 0;
    }
    char line[512];
    if (!fgets(line, sizeof(line), fp)) {
        fclose(fp);
        return 0;
    }
    if (strncmp(line, "HBA-GAME 1", 10) == 0) {
        fclose(fp);
        BsGameRecord rec;
        if (!bs_game_read(&rec, path)) {
            return 0;
        }
        db->games[db->n++] = rec;
        return 1;
    }
    if (strncmp(line, "HBA1", 4) != 0) {
        fclose(fp);
        return 0;
    }
    while (db->n < BS_DB_MAX && fgets(line, sizeof(line), fp)) {
        BsGameRecord rec;
        if (parse_hba1_line(line, &rec)) {
            db->games[db->n++] = rec;
        }
    }
    fclose(fp);
    return 1;
}

int bs_db_store(const BsDatabase *db, const char *path) {
    if (!db || !path || !path[0]) {
        return 0;
    }
    FILE *fp = fopen(path, "w");
    if (!fp) {
        return 0;
    }
    fprintf(fp, "HBA1\n");
    for (int i = 0; i < db->n; i++) {
        const BsGameRecord *rec = &db->games[i];
        char own[BS_CELLS + 1];
        char enemy[BS_CELLS + 1];
        for (int c = 0; c < BS_CELLS; c++) {
            own[c] = rec->has_own && rec->own_occ[c] ? '1' : '0';
            enemy[c] = rec->enemy_complete && rec->enemy_occ[c] ? '1' : '0';
        }
        own[BS_CELLS] = 0;
        enemy[BS_CELLS] = 0;
        fprintf(fp, "game win=%d shots=%d own=%d enemy=%d %s %s\n",
                rec->outcome == BS_OUTCOME_UNFINISHED ? BS_OUTCOME_UNFINISHED : rec->win, rec->shots, rec->has_own,
                rec->enemy_complete, own, enemy);
    }
    fclose(fp);
    return 1;
}

int bs_games_import_hba1(BsDatabase *db, const char *path, const char *dir) {
    BsDatabase old;
    if (!bs_db_load(&old, path) || old.n <= 0) {
        return 0;
    }
    int imported = 0;
    for (int i = 0; i < old.n; i++) {
        if (bs_game_save_dir(&old.games[i], dir, NULL, 0)) {
            imported++;
        }
    }
    if (db) {
        bs_games_load_dir(db, dir);
    }
    return imported;
}

#ifdef _WIN32
int bs_db_load_w(BsDatabase *db, const wchar_t *path) {
    bs_db_clear(db);
    FILE *fp = open_wide(path, L"r");
    if (!fp) {
        return 0;
    }
    char line[512];
    if (!fgets(line, sizeof(line), fp)) {
        fclose(fp);
        return 0;
    }
    if (strncmp(line, "HBA-GAME 1", 10) == 0) {
        fclose(fp);
        BsGameRecord rec;
        FILE *again = open_wide(path, L"r");
        if (!again) {
            return 0;
        }
        int ok = read_game_fp(again, &rec);
        fclose(again);
        if (!ok) {
            return 0;
        }
        db->games[db->n++] = rec;
        return 1;
    }
    if (strncmp(line, "HBA1", 4) != 0) {
        fclose(fp);
        return 0;
    }
    while (db->n < BS_DB_MAX && fgets(line, sizeof(line), fp)) {
        BsGameRecord rec;
        if (parse_hba1_line(line, &rec)) {
            db->games[db->n++] = rec;
        }
    }
    fclose(fp);
    return 1;
}

int bs_db_store_w(const BsDatabase *db, const wchar_t *path) {
    FILE *fp = open_wide(path, L"w");
    if (!db || !fp) {
        if (fp) {
            fclose(fp);
        }
        return 0;
    }
    fprintf(fp, "HBA1\n");
    for (int i = 0; i < db->n; i++) {
        const BsGameRecord *rec = &db->games[i];
        char own[BS_CELLS + 1];
        char enemy[BS_CELLS + 1];
        for (int c = 0; c < BS_CELLS; c++) {
            own[c] = rec->has_own && rec->own_occ[c] ? '1' : '0';
            enemy[c] = rec->enemy_complete && rec->enemy_occ[c] ? '1' : '0';
        }
        own[BS_CELLS] = 0;
        enemy[BS_CELLS] = 0;
        fprintf(fp, "game win=%d shots=%d own=%d enemy=%d %s %s\n",
                rec->outcome == BS_OUTCOME_UNFINISHED ? BS_OUTCOME_UNFINISHED : rec->win, rec->shots, rec->has_own,
                rec->enemy_complete, own, enemy);
    }
    fclose(fp);
    return 1;
}

int bs_games_load_dir_w(BsDatabase *db, const wchar_t *dir) {
    bs_db_clear(db);
    if (!dir || !dir[0]) {
        return 0;
    }
    wchar_t pattern[MAX_PATH];
    swprintf(pattern, MAX_PATH, L"%ls\\*.hbg", dir);
    WIN32_FIND_DATAW fd;
    HANDLE find = FindFirstFileW(pattern, &fd);
    if (find == INVALID_HANDLE_VALUE) {
        return 1;
    }
    wchar_t names[BS_DB_MAX][MAX_PATH];
    int count = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            continue;
        }
        if (count < BS_DB_MAX) {
            wcsncpy(names[count], fd.cFileName, MAX_PATH - 1);
            names[count][MAX_PATH - 1] = 0;
            count++;
        }
    } while (FindNextFileW(find, &fd));
    FindClose(find);
    for (int i = 0; i < count; i++) {
        for (int j = i + 1; j < count; j++) {
            if (wcscmp(names[j], names[i]) < 0) {
                wchar_t tmp[MAX_PATH];
                wcsncpy(tmp, names[i], MAX_PATH);
                wcsncpy(names[i], names[j], MAX_PATH);
                wcsncpy(names[j], tmp, MAX_PATH);
            }
        }
    }
    for (int i = 0; i < count && db->n < BS_DB_MAX; i++) {
        wchar_t path[MAX_PATH];
        swprintf(path, MAX_PATH, L"%ls\\%ls", dir, names[i]);
        FILE *fp = open_wide(path, L"r");
        if (!fp) {
            continue;
        }
        BsGameRecord rec;
        int ok = read_game_fp(fp, &rec);
        fclose(fp);
        if (ok) {
            db->games[db->n++] = rec;
        }
    }
    return 1;
}

int bs_game_save_dir_w(const BsGameRecord *rec, const wchar_t *dir, wchar_t *written, int written_len) {
    if (!rec || !dir || !dir[0]) {
        return 0;
    }
    CreateDirectoryW(dir, NULL);
    SYSTEMTIME st;
    GetLocalTime(&st);
    for (int seq = 1; seq < 1000; seq++) {
        wchar_t path[MAX_PATH];
        swprintf(path, MAX_PATH, L"%ls\\game-%04d%02d%02d-%02d%02d%02d-%03d.hbg", dir, st.wYear, st.wMonth, st.wDay,
                 st.wHour, st.wMinute, st.wSecond, seq);
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
            continue;
        }
        FILE *fp = open_wide(path, L"w");
        if (!fp) {
            return 0;
        }
        int ok = write_game_fp(fp, rec);
        fclose(fp);
        if (!ok) {
            return 0;
        }
        if (written && written_len > 0) {
            wcsncpy(written, path, (size_t)written_len - 1);
            written[written_len - 1] = 0;
        }
        return 1;
    }
    return 0;
}

int bs_games_import_hba1_w(const wchar_t *path, const wchar_t *dir) {
    BsDatabase old;
    if (!bs_db_load_w(&old, path) || old.n <= 0) {
        return 0;
    }
    int imported = 0;
    for (int i = 0; i < old.n; i++) {
        if (bs_game_save_dir_w(&old.games[i], dir, NULL, 0)) {
            imported++;
        }
    }
    return imported;
}
#endif

int bs_db_add(BsDatabase *db, const BsGameRecord *rec) {
    if (!db || !rec) {
        return 0;
    }
    if (db->n >= BS_DB_MAX) {
        memmove(&db->games[0], &db->games[1], sizeof(BsGameRecord) * (BS_DB_MAX - 1));
        db->n = BS_DB_MAX - 1;
    }
    db->games[db->n] = *rec;
    normalize_record(&db->games[db->n]);
    db->n++;
    return 1;
}

void bs_layout_occupancy(const BsLayout *layout, unsigned char *occ) {
    memset(occ, 0, BS_CELLS);
    if (!layout) {
        return;
    }
    for (int s = 0; s < layout->n_ships; s++) {
        int cells[6];
        int n = bs_ship_cells(layout->row[s], layout->col[s], layout->lengths[s], layout->vertical[s], cells);
        for (int k = 0; k < n; k++) {
            occ[cells[k]] = 1;
        }
    }
}

int bs_layout_legal(const BsConfig *cfg, const BsLayout *layout) {
    if (!cfg || !layout || layout->n_ships != cfg->n_ships) {
        return 0;
    }
    unsigned char occ[BS_CELLS];
    memset(occ, 0, sizeof(occ));
    for (int s = 0; s < layout->n_ships; s++) {
        if (layout->lengths[s] != cfg->lengths[s]) {
            return 0;
        }
        int cells[6];
        int n = bs_ship_cells(layout->row[s], layout->col[s], layout->lengths[s], layout->vertical[s], cells);
        if (n != layout->lengths[s]) {
            return 0;
        }
        for (int k = 0; k < n; k++) {
            if (occ[cells[k]]) {
                return 0;
            }
            occ[cells[k]] = 1;
        }
        if (!cfg->ships_may_touch) {
            for (int k = 0; k < n; k++) {
                int r = cells[k] / BS_SIZE;
                int c = cells[k] % BS_SIZE;
                for (int dr = -1; dr <= 1; dr++) {
                    for (int dc = -1; dc <= 1; dc++) {
                        int rr = r + dr;
                        int cc = c + dc;
                        if (rr < 0 || rr >= BS_SIZE || cc < 0 || cc >= BS_SIZE) {
                            continue;
                        }
                        int nb = rr * BS_SIZE + cc;
                        int mine = 0;
                        for (int t = 0; t < n; t++) {
                            if (cells[t] == nb) {
                                mine = 1;
                            }
                        }
                        if (!mine && occ[nb]) {
                            return 0;
                        }
                    }
                }
            }
        }
    }
    return 1;
}

static int ship_fits_marks(const BsGameRecord *rec, const unsigned char *occ, int row, int col, int len, int vertical) {
    int cells[6];
    int n = bs_ship_cells(row, col, len, vertical, cells);
    if (n != len) {
        return 0;
    }
    for (int k = 0; k < n; k++) {
        if (occ[cells[k]] || rec->enemy_mark[cells[k]] == BS_MARK_MISS) {
            return 0;
        }
    }
    return 1;
}

static int random_layout(const BsConfig *cfg, BsLayout *layout) {
    memset(layout, 0, sizeof(*layout));
    layout->n_ships = cfg->n_ships;
    for (int s = 0; s < cfg->n_ships; s++) {
        layout->lengths[s] = cfg->lengths[s];
        int placed = 0;
        for (int attempt = 0; attempt < 400 && !placed; attempt++) {
            layout->vertical[s] = (int)(adv_next() & 1u);
            layout->row[s] = (int)(adv_next() % BS_SIZE);
            layout->col[s] = (int)(adv_next() % BS_SIZE);
            int cells[6];
            int n = bs_ship_cells(layout->row[s], layout->col[s], layout->lengths[s], layout->vertical[s], cells);
            if (n != layout->lengths[s]) {
                continue;
            }
            int overlap = 0;
            unsigned char occ[BS_CELLS];
            memset(occ, 0, sizeof(occ));
            for (int p = 0; p < s; p++) {
                int prev[6];
                int pn = bs_ship_cells(layout->row[p], layout->col[p], layout->lengths[p], layout->vertical[p], prev);
                for (int k = 0; k < pn; k++) {
                    occ[prev[k]] = 1;
                }
            }
            for (int k = 0; k < n; k++) {
                if (occ[cells[k]]) {
                    overlap = 1;
                }
            }
            if (overlap) {
                continue;
            }
            if (!cfg->ships_may_touch) {
                int touches = 0;
                for (int k = 0; k < n && !touches; k++) {
                    int r = cells[k] / BS_SIZE;
                    int c = cells[k] % BS_SIZE;
                    for (int dr = -1; dr <= 1 && !touches; dr++) {
                        for (int dc = -1; dc <= 1; dc++) {
                            int rr = r + dr;
                            int cc = c + dc;
                            if (rr < 0 || rr >= BS_SIZE || cc < 0 || cc >= BS_SIZE) {
                                continue;
                            }
                            if (occ[rr * BS_SIZE + cc]) {
                                touches = 1;
                                break;
                            }
                        }
                    }
                }
                if (touches) {
                    continue;
                }
            }
            placed = 1;
        }
        if (!placed) {
            return 0;
        }
    }
    return bs_layout_legal(cfg, layout);
}

static int placement_touches(const unsigned char *occ, const int *cells, int n) {
    for (int k = 0; k < n; k++) {
        int r = cells[k] / BS_SIZE;
        int c = cells[k] % BS_SIZE;
        for (int dr = -1; dr <= 1; dr++) {
            for (int dc = -1; dc <= 1; dc++) {
                int rr = r + dr;
                int cc = c + dc;
                if (rr < 0 || rr >= BS_SIZE || cc < 0 || cc >= BS_SIZE) {
                    continue;
                }
                int nb = rr * BS_SIZE + cc;
                int mine = 0;
                for (int t = 0; t < n; t++) {
                    if (cells[t] == nb) {
                        mine = 1;
                    }
                }
                if (!mine && occ[nb]) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

static int layout_touch_edges(const BsLayout *layout);

/* Prefer separated ships. Touching stays legal and is used only if spacing fails. */
static int place_spaced_once(const BsConfig *cfg, BsLayout *layout, int allow_touch) {
    memset(layout, 0, sizeof(*layout));
    layout->n_ships = cfg->n_ships;
    for (int s = 0; s < cfg->n_ships; s++) {
        layout->lengths[s] = cfg->lengths[s];
        int placed = 0;
        for (int attempt = 0; attempt < 500 && !placed; attempt++) {
            layout->vertical[s] = (int)(adv_next() & 1u);
            layout->row[s] = (int)(adv_next() % BS_SIZE);
            layout->col[s] = (int)(adv_next() % BS_SIZE);
            int cells[6];
            int n = bs_ship_cells(layout->row[s], layout->col[s], layout->lengths[s], layout->vertical[s], cells);
            if (n != layout->lengths[s]) {
                continue;
            }
            unsigned char occ[BS_CELLS];
            memset(occ, 0, sizeof(occ));
            int overlap = 0;
            for (int p = 0; p < s; p++) {
                int prev[6];
                int pn = bs_ship_cells(layout->row[p], layout->col[p], layout->lengths[p], layout->vertical[p], prev);
                for (int k = 0; k < pn; k++) {
                    occ[prev[k]] = 1;
                }
            }
            for (int k = 0; k < n; k++) {
                if (occ[cells[k]]) {
                    overlap = 1;
                }
            }
            if (overlap) {
                continue;
            }
            if (placement_touches(occ, cells, n) && (!allow_touch || attempt < 420)) {
                continue;
            }
            placed = 1;
        }
        if (!placed) {
            return 0;
        }
    }
    return bs_layout_legal(cfg, layout);
}

static int cold_layout(const BsConfig *cfg, BsLayout *layout) {
    int cold[BS_CELLS];
    int cold_n = 0;
    for (int i = 0; i < BS_CELLS; i++) {
        if (g_cold_cell[i]) {
            cold[cold_n++] = i;
        }
    }
    if (cold_n <= 0) {
        return 0;
    }
    memset(layout, 0, sizeof(*layout));
    layout->n_ships = cfg->n_ships;
    unsigned char occ[BS_CELLS];
    memset(occ, 0, sizeof(occ));
    for (int s = 0; s < cfg->n_ships; s++) {
        layout->lengths[s] = cfg->lengths[s];
        int placed = 0;
        for (int attempt = 0; attempt < 500 && !placed; attempt++) {
            int target = cold[adv_next() % (unsigned)cold_n];
            int vertical = (int)(adv_next() & 1u);
            int len = cfg->lengths[s];
            int row = target / BS_SIZE;
            int col = target % BS_SIZE;
            if (!vertical) {
                col -= (int)(adv_next() % (unsigned)len);
                if (col < 0) {
                    col = 0;
                }
                if (col + len > BS_SIZE) {
                    col = BS_SIZE - len;
                }
            } else {
                row -= (int)(adv_next() % (unsigned)len);
                if (row < 0) {
                    row = 0;
                }
                if (row + len > BS_SIZE) {
                    row = BS_SIZE - len;
                }
            }
            int cells[6];
            int n = bs_ship_cells(row, col, len, vertical, cells);
            if (n != len) {
                continue;
            }
            int overlap = 0;
            int covers = 0;
            for (int k = 0; k < n; k++) {
                if (occ[cells[k]]) {
                    overlap = 1;
                }
                if (cells[k] == target) {
                    covers = 1;
                }
            }
            if (overlap || !covers) {
                continue;
            }
            if (placement_touches(occ, cells, n) && attempt < 420) {
                continue;
            }
            layout->row[s] = row;
            layout->col[s] = col;
            layout->vertical[s] = vertical;
            for (int k = 0; k < n; k++) {
                occ[cells[k]] = 1;
            }
            placed = 1;
        }
        if (!placed) {
            return 0;
        }
    }
    return bs_layout_legal(cfg, layout);
}

static int spaced_layout(const BsConfig *cfg, BsLayout *layout) {
    for (int round = 0; round < 10; round++) {
        if (place_spaced_once(cfg, layout, 0) && layout_touch_edges(layout) == 0) {
            return 1;
        }
    }
    if (!cfg->ships_may_touch) {
        return 0;
    }
    return place_spaced_once(cfg, layout, 1);
}

static int place_marked_ship(const BsGameRecord *rec, unsigned char *trial, int len, int cover) {
    for (int spin = 0; spin < 240; spin++) {
        int vertical = (int)(adv_next() & 1u);
        int row = (int)(adv_next() % BS_SIZE);
        int col = (int)(adv_next() % BS_SIZE);
        if (cover >= 0 && spin < 160) {
            int hr = cover / BS_SIZE;
            int hc = cover % BS_SIZE;
            vertical = spin & 1;
            if (!vertical) {
                int slack = len > 1 ? (int)(adv_next() % (unsigned)len) : 0;
                row = hr;
                col = hc - slack;
                if (col < 0) {
                    col = 0;
                }
                if (col + len > BS_SIZE) {
                    col = BS_SIZE - len;
                }
            } else {
                int slack = len > 1 ? (int)(adv_next() % (unsigned)len) : 0;
                col = hc;
                row = hr - slack;
                if (row < 0) {
                    row = 0;
                }
                if (row + len > BS_SIZE) {
                    row = BS_SIZE - len;
                }
            }
        }
        if (!ship_fits_marks(rec, trial, row, col, len, vertical)) {
            continue;
        }
        int cells[6];
        int n = bs_ship_cells(row, col, len, vertical, cells);
        if (cover >= 0) {
            int hit = 0;
            for (int k = 0; k < n; k++) {
                if (cells[k] == cover) {
                    hit = 1;
                }
            }
            if (!hit) {
                continue;
            }
        }
        for (int k = 0; k < n; k++) {
            trial[cells[k]] = 1;
        }
        return 1;
    }
    return 0;
}

static int complete_partial_enemy(const BsConfig *cfg, const BsGameRecord *rec, unsigned char *occ_out) {
    BsConfig local = *cfg;
    if (rec->n_ships > 0) {
        local.n_ships = rec->n_ships;
        for (int s = 0; s < rec->n_ships; s++) {
            local.lengths[s] = rec->lengths[s] > 0 ? rec->lengths[s] : cfg->lengths[s];
        }
    }
    unsigned char occ[BS_CELLS];
    memset(occ, 0, sizeof(occ));
    int used_len[BS_MAX_SHIPS];
    memset(used_len, 0, sizeof(used_len));
    for (int s = 0; s < rec->sunk_n; s++) {
        int cells[6];
        int n = bs_ship_cells(rec->sunk_row[s], rec->sunk_col[s], rec->sunk_len[s], rec->sunk_vertical[s], cells);
        if (n != rec->sunk_len[s]) {
            return 0;
        }
        for (int k = 0; k < n; k++) {
            if (occ[cells[k]] || rec->enemy_mark[cells[k]] == BS_MARK_MISS) {
                return 0;
            }
            occ[cells[k]] = 1;
        }
        int matched = 0;
        for (int t = 0; t < local.n_ships; t++) {
            if (!used_len[t] && local.lengths[t] == rec->sunk_len[s]) {
                used_len[t] = 1;
                matched = 1;
                break;
            }
        }
        if (!matched) {
            return 0;
        }
    }
    for (int attempt = 0; attempt < 80; attempt++) {
        unsigned char trial[BS_CELLS];
        int taken[BS_MAX_SHIPS];
        memcpy(trial, occ, sizeof(trial));
        memcpy(taken, used_len, sizeof(taken));
        int ok = 1;
        for (int i = 0; i < BS_CELLS && ok; i++) {
            if (trial[i] || (rec->enemy_mark[i] != BS_MARK_HIT && rec->enemy_mark[i] != BS_MARK_SUNK)) {
                continue;
            }
            int placed = 0;
            for (int s = 0; s < local.n_ships && !placed; s++) {
                if (taken[s]) {
                    continue;
                }
                unsigned char next[BS_CELLS];
                memcpy(next, trial, sizeof(next));
                if (place_marked_ship(rec, next, local.lengths[s], i)) {
                    memcpy(trial, next, sizeof(trial));
                    taken[s] = 1;
                    placed = 1;
                }
            }
            if (!placed || !trial[i]) {
                ok = 0;
            }
        }
        for (int s = 0; s < local.n_ships && ok; s++) {
            if (taken[s]) {
                continue;
            }
            if (!place_marked_ship(rec, trial, local.lengths[s], -1)) {
                ok = 0;
            }
        }
        if (!ok) {
            continue;
        }
        int covers = 1;
        for (int i = 0; i < BS_CELLS; i++) {
            if ((rec->enemy_mark[i] == BS_MARK_HIT || rec->enemy_mark[i] == BS_MARK_SUNK) && !trial[i]) {
                covers = 0;
            }
            if (rec->enemy_mark[i] == BS_MARK_MISS && trial[i]) {
                covers = 0;
            }
        }
        if (covers) {
            memcpy(occ_out, trial, BS_CELLS);
            return 1;
        }
    }
    return 0;
}

static double g_hunt_prior[BS_CELLS];
static int g_hunt_prior_ready;
static const double OPEN_PRIOR[BS_CELLS] = {
    0.080, 0.115, 0.143, 0.159, 0.167, 0.167, 0.159, 0.143, 0.115, 0.080, 0.115, 0.143, 0.166, 0.178,
    0.184, 0.184, 0.178, 0.166, 0.143, 0.115, 0.143, 0.166, 0.184, 0.194, 0.199, 0.199, 0.194, 0.184,
    0.166, 0.143, 0.159, 0.178, 0.194, 0.203, 0.208, 0.208, 0.203, 0.194, 0.178, 0.159, 0.167, 0.184,
    0.199, 0.208, 0.214, 0.214, 0.208, 0.199, 0.184, 0.167, 0.167, 0.184, 0.199, 0.208, 0.214, 0.214,
    0.208, 0.199, 0.184, 0.167, 0.159, 0.178, 0.194, 0.203, 0.208, 0.208, 0.203, 0.194, 0.178, 0.159,
    0.143, 0.166, 0.184, 0.194, 0.199, 0.199, 0.194, 0.184, 0.166, 0.143, 0.115, 0.143, 0.166, 0.178,
    0.184, 0.184, 0.178, 0.166, 0.143, 0.115, 0.080, 0.115, 0.143, 0.159, 0.167, 0.167, 0.159, 0.143,
    0.115, 0.080};

/* Turns needed to clear a board when a hit lets the same player shoot again. */
static int turns_to_clear(const unsigned char *occ) {
    unsigned char shot[BS_CELLS];
    unsigned char hit[BS_CELLS];
    memset(shot, 0, sizeof(shot));
    memset(hit, 0, sizeof(hit));
    int left = 0;
    for (int i = 0; i < BS_CELLS; i++) {
        left += occ[i] ? 1 : 0;
    }
    int shots = 0;
    int turns = 0;
    int in_turn = 0;
    while (left > 0 && shots < BS_CELLS) {
        if (!in_turn) {
            turns++;
            in_turn = 1;
        }
        int pick = -1;
        for (int i = 0; i < BS_CELLS && pick < 0; i++) {
            if (!hit[i]) {
                continue;
            }
            int r = i / BS_SIZE;
            int c = i % BS_SIZE;
            const int dr[4] = {-1, 1, 0, 0};
            const int dc[4] = {0, 0, -1, 1};
            for (int k = 0; k < 4; k++) {
                int rr = r + dr[k];
                int cc = c + dc[k];
                if (rr < 0 || rr >= BS_SIZE || cc < 0 || cc >= BS_SIZE) {
                    continue;
                }
                int nb = rr * BS_SIZE + cc;
                if (!shot[nb]) {
                    pick = nb;
                    break;
                }
            }
        }
        if (pick < 0) {
            double best = -1.0;
            const double *prior = g_hunt_prior_ready ? g_hunt_prior : OPEN_PRIOR;
            for (int i = 0; i < BS_CELLS; i++) {
                if (!shot[i] && prior[i] > best) {
                    best = prior[i];
                    pick = i;
                }
            }
        }
        if (pick < 0) {
            break;
        }
        shot[pick] = 1;
        shots++;
        if (occ[pick]) {
            hit[pick] = 1;
            left--;
        } else {
            in_turn = 0;
        }
    }
    return turns;
}

static int layout_touch_edges(const BsLayout *layout) {
    int owner[BS_CELLS];
    for (int i = 0; i < BS_CELLS; i++) {
        owner[i] = -1;
    }
    for (int s = 0; s < layout->n_ships; s++) {
        int cells[6];
        int n = bs_ship_cells(layout->row[s], layout->col[s], layout->lengths[s], layout->vertical[s], cells);
        for (int k = 0; k < n; k++) {
            owner[cells[k]] = s;
        }
    }
    int edges = 0;
    for (int r = 0; r < BS_SIZE; r++) {
        for (int c = 0; c < BS_SIZE; c++) {
            int i = r * BS_SIZE + c;
            if (owner[i] < 0) {
                continue;
            }
            if (c + 1 < BS_SIZE && owner[i + 1] >= 0 && owner[i + 1] != owner[i]) {
                edges++;
            }
            if (r + 1 < BS_SIZE && owner[i + BS_SIZE] >= 0 && owner[i + BS_SIZE] != owner[i]) {
                edges++;
            }
        }
    }
    return edges;
}

static double simulate_prior(const BsConfig *cfg, const BsLayout *own, int sims, int *wins_out, int *played_out) {
    unsigned char own_occ[BS_CELLS];
    bs_layout_occupancy(own, own_occ);
    int own_turns_needed = turns_to_clear(own_occ);
    int wins = 0;
    int played = 0;
    for (int i = 0; i < sims; i++) {
        BsLayout enemy;
        if (!random_layout(cfg, &enemy)) {
            continue;
        }
        unsigned char enemy_occ[BS_CELLS];
        bs_layout_occupancy(&enemy, enemy_occ);
        int enemy_turns_needed = turns_to_clear(enemy_occ);
        if (own_turns_needed >= enemy_turns_needed) {
            wins++;
        }
        played++;
    }
    if (wins_out) {
        *wins_out = wins;
    }
    if (played_out) {
        *played_out = played;
    }
    return played > 0 ? (double)wins / (double)played : 0.5;
}

static int history_enemy_games(const BsDatabase *db) {
    int n = 0;
    if (!db) {
        return 0;
    }
    for (int i = 0; i < db->n; i++) {
        if (db->games[i].enemy_known || db->games[i].enemy_complete) {
            n++;
        }
    }
    return n;
}

static double simulate_history(const BsConfig *cfg, const BsDatabase *db, const BsLayout *own, int sims, int *played_out) {
    unsigned char own_occ[BS_CELLS];
    bs_layout_occupancy(own, own_occ);
    int own_turns_needed = turns_to_clear(own_occ);
    int wins = 0;
    int played = 0;
    int pool[BS_DB_MAX];
    int pool_n = 0;
    for (int i = 0; i < db->n; i++) {
        if (db->games[i].enemy_known || db->games[i].enemy_complete) {
            pool[pool_n++] = i;
        }
    }
    for (int i = 0; i < sims && pool_n > 0; i++) {
        const BsGameRecord *rec = &db->games[pool[adv_next() % (unsigned)pool_n]];
        unsigned char enemy_occ[BS_CELLS];
        if (!complete_partial_enemy(cfg, rec, enemy_occ)) {
            continue;
        }
        int enemy_turns_needed = turns_to_clear(enemy_occ);
        if (own_turns_needed >= enemy_turns_needed) {
            wins++;
        }
        played++;
    }
    if (played_out) {
        *played_out = played;
    }
    return played > 0 ? (double)wins / (double)played : 0.5;
}

static int occ_overlap(const unsigned char *a, const unsigned char *b) {
    int n = 0;
    for (int i = 0; i < BS_CELLS; i++) {
        if (a[i] && b[i]) {
            n++;
        }
    }
    return n;
}

static void count_history(const BsDatabase *db, int *observed, int *occupied, int *used_out) {
    int used = 0;
    memset(observed, 0, sizeof(int) * BS_CELLS);
    memset(occupied, 0, sizeof(int) * BS_CELLS);
    if (!db) {
        if (used_out) {
            *used_out = 0;
        }
        return;
    }
    for (int g = 0; g < db->n; g++) {
        const BsGameRecord *rec = &db->games[g];
        unsigned char seen[BS_CELLS];
        memset(seen, 0, sizeof(seen));
        int any = 0;
        for (int s = 0; s < rec->shot_n && s < BS_CELLS; s++) {
            int cell = rec->shot_cell[s];
            if (cell < 0 || cell >= BS_CELLS || seen[cell]) {
                continue;
            }
            seen[cell] = 1;
            observed[cell]++;
            if (rec->shot_hit[s]) {
                occupied[cell]++;
            }
            any = 1;
        }
        for (int i = 0; i < BS_CELLS; i++) {
            if (seen[i]) {
                continue;
            }
            unsigned char mark = rec->enemy_mark[i];
            if (mark == BS_MARK_UNKNOWN && rec->enemy_complete) {
                mark = rec->enemy_occ[i] ? BS_MARK_HIT : BS_MARK_MISS;
            }
            if (mark == BS_MARK_MISS) {
                observed[i]++;
                any = 1;
            } else if (mark == BS_MARK_HIT || mark == BS_MARK_SUNK) {
                observed[i]++;
                occupied[i]++;
                any = 1;
            }
        }
        if (any || rec->enemy_known || rec->enemy_complete) {
            used++;
        }
    }
    if (used_out) {
        *used_out = used;
    }
}

static void fill_rates(const int *observed, const int *occupied, double *prior) {
    double sum = 0.0;
    int seen = 0;
    for (int i = 0; i < BS_CELLS; i++) {
        if (observed[i] > 0) {
            prior[i] = (double)occupied[i] / (double)observed[i];
            sum += prior[i];
            seen++;
        }
    }
    double fallback = seen > 0 ? sum / (double)seen : 0.17;
    for (int i = 0; i < BS_CELLS; i++) {
        if (observed[i] <= 0) {
            prior[i] = fallback;
        }
    }
}

static double observed_average(const double *prior, const int *samples) {
    double sum = 0.0;
    int seen = 0;
    for (int i = 0; i < BS_CELLS; i++) {
        if (samples[i] > 0) {
            sum += prior[i];
            seen++;
        }
    }
    return seen > 0 ? sum / (double)seen : 0.17;
}

static int cell_clearly_low(double rate, int samples, double average) {
    if (samples < 2 || average <= 0.0) {
        return 0;
    }
    return rate + 0.12 <= average || rate * 2.0 < average;
}

static void prepare_opening_history(const BsDatabase *db) {
    int observed[BS_CELLS];
    int occupied[BS_CELLS];
    double rate[BS_CELLS];
    int used = 0;
    count_history(db, observed, occupied, &used);
    memset(g_cold_cell, 0, sizeof(g_cold_cell));
    memcpy(g_hunt_prior, OPEN_PRIOR, sizeof(g_hunt_prior));
    g_hunt_prior_ready = 0;
    if (used <= 0) {
        return;
    }
    fill_rates(observed, occupied, rate);
    double average = observed_average(rate, observed);
    for (int i = 0; i < BS_CELLS; i++) {
        if (observed[i] > 0) {
            g_hunt_prior[i] = 0.62 * OPEN_PRIOR[i] + 0.38 * rate[i];
        }
        if (cell_clearly_low(rate[i], observed[i], average)) {
            g_cold_cell[i] = 1;
            g_hunt_prior[i] *= 0.40;
        }
    }
    g_hunt_prior_ready = 1;
}

int bs_history_detail(const BsDatabase *db, double *prior, int *samples, int *games_used) {
    int observed[BS_CELLS];
    int occupied[BS_CELLS];
    int used = 0;
    count_history(db, observed, occupied, &used);
    if (samples) {
        memcpy(samples, observed, sizeof(observed));
    }
    if (prior) {
        memset(prior, 0, sizeof(double) * BS_CELLS);
        if (used > 0) {
            fill_rates(observed, occupied, prior);
        }
    }
    if (games_used) {
        *games_used = used;
    }
    return used;
}

int bs_enemy_history(const BsDatabase *db, double *prior, int *games_used) {
    return bs_history_detail(db, prior, NULL, games_used);
}

void bs_apply_history(const BsDatabase *db, const BsBoard *board, BsResult *result) {
    double prior[BS_CELLS];
    int samples[BS_CELLS];
    int games = 0;
    if (!board || !result || !result->ok) {
        return;
    }
    bs_history_detail(db, prior, samples, &games);
    if (games <= 0) {
        return;
    }
    double max_prior = 0.0;
    for (int i = 0; i < BS_CELLS; i++) {
        if (prior[i] > max_prior) {
            max_prior = prior[i];
        }
    }
    if (max_prior <= 0.0) {
        return;
    }
    double average = observed_average(prior, samples);
    int hunt = strcmp(result->mode, "hunt") == 0;
    int best = result->best_cell;
    double best_score = -1.0;
    for (int i = 0; i < BS_CELLS; i++) {
        if (board->cells[i] != BS_UNKNOWN) {
            continue;
        }
        double blended = result->rec_score[i];
        if (hunt) {
            blended = 0.78 * result->rec_score[i] + 0.22 * (prior[i] / max_prior);
        }
        if (cell_clearly_low(prior[i], samples[i], average)) {
            blended *= hunt ? 0.45 : 0.70;
        }
        result->rec_score[i] = blended;
        if (blended > best_score) {
            best_score = blended;
            best = i;
        }
    }
    if (best >= 0) {
        result->best_cell = best;
    }
}

int bs_recommend_opening(const BsConfig *cfg, const BsDatabase *db, unsigned seed, BsOpeningPick *out) {
    if (!cfg || !out) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    adv_rng = seed ? seed : 1u;
    out->db_games = db ? db->n : 0;
    out->prior_sims = 48;
    out->candidates = 24;
    out->enemy_records = history_enemy_games(db);
    prepare_opening_history(db);

    BsOpeningPick pool[24];
    int edges[24];
    int generated = 0;

    for (int cand = 0; cand < out->candidates; cand++) {
        BsLayout layout;
        int made = 0;
        if (g_hunt_prior_ready && (cand % 2) == 0) {
            made = cold_layout(cfg, &layout);
        }
        if (!made) {
            made = spaced_layout(cfg, &layout);
        }
        if (!made && !random_layout(cfg, &layout)) {
            continue;
        }
        int prior_wins = 0;
        int prior_played = 0;
        double prior = simulate_prior(cfg, &layout, out->prior_sims, &prior_wins, &prior_played);
        int similar_n = 0;
        int similar_wins = 0;
        unsigned char occ[BS_CELLS];
        bs_layout_occupancy(&layout, occ);
        int ship_cells = 0;
        for (int i = 0; i < BS_CELLS; i++) {
            ship_cells += occ[i] ? 1 : 0;
        }
        int need = ship_cells > 4 ? ship_cells - 5 : ship_cells;
        if (db) {
            for (int g = 0; g < db->n; g++) {
                if (!db->games[g].has_own || db->games[g].outcome == BS_OUTCOME_UNFINISHED) {
                    continue;
                }
                if (occ_overlap(occ, db->games[g].own_occ) >= need) {
                    similar_n++;
                    similar_wins += db->games[g].outcome == BS_OUTCOME_WIN ? 1 : 0;
                }
            }
        }
        double rate = prior;
        int used_history = 0;
        if (similar_n > 0) {
            double empirical = (double)similar_wins / (double)similar_n;
            rate = (empirical * (double)similar_n + prior * 8.0) / ((double)similar_n + 8.0);
            used_history = 1;
        }
        if (db && out->enemy_records > 0) {
            int hist_played = 0;
            double hist = simulate_history(cfg, db, &layout, 8, &hist_played);
            if (hist_played > 0) {
                rate = (rate * 8.0 + hist * (double)hist_played) / (8.0 + (double)hist_played);
                used_history = 1;
            }
        }
        if (g_hunt_prior_ready) {
            int cold_ships = 0;
            int ship_cells_n = 0;
            for (int i = 0; i < BS_CELLS; i++) {
                if (!occ[i]) {
                    continue;
                }
                ship_cells_n++;
                if (g_cold_cell[i]) {
                    cold_ships++;
                }
            }
            used_history = 1;
            if (ship_cells_n > 0 && cold_ships > 0) {
                rate += 0.12 * ((double)cold_ships / (double)ship_cells_n);
            }
        }
        BsOpeningPick pick;
        memset(&pick, 0, sizeof(pick));
        pick.layout = layout;
        pick.win_rate = rate;
        pick.prior_rate = prior;
        pick.db_games = out->db_games;
        pick.prior_sims = out->prior_sims;
        pick.prior_played = prior_played;
        pick.prior_wins = prior_wins;
        pick.candidates = out->candidates;
        pick.similar_n = similar_n;
        pick.similar_wins = similar_wins;
        pick.used_history = used_history;
        pick.enemy_records = out->enemy_records;
        pool[generated] = pick;
        edges[generated] = layout_touch_edges(&layout);
        generated++;
    }
    out->candidates = generated;
    if (generated <= 0) {
        return 0;
    }

    /* Keep high combo win-rate layouts, then prefer fewer shared edges.
       Adjacent ships stay legal; this only changes which layout is recommended. */
    double best_rate = pool[0].win_rate;
    for (int i = 1; i < generated; i++) {
        if (pool[i].win_rate > best_rate) {
            best_rate = pool[i].win_rate;
        }
    }
    double rate_floor = best_rate - (2.0 / (double)out->prior_sims);
    int cold_on[24];
    int best_cold = -1;
    for (int i = 0; i < generated; i++) {
        cold_on[i] = 0;
        if (!g_hunt_prior_ready || pool[i].win_rate + 1e-12 < rate_floor) {
            continue;
        }
        unsigned char occ[BS_CELLS];
        bs_layout_occupancy(&pool[i].layout, occ);
        for (int c = 0; c < BS_CELLS; c++) {
            if (occ[c] && g_cold_cell[c]) {
                cold_on[i]++;
            }
        }
        if (cold_on[i] > best_cold) {
            best_cold = cold_on[i];
        }
    }
    int best_edges = 1000;
    for (int i = 0; i < generated; i++) {
        if (pool[i].win_rate + 1e-12 < rate_floor) {
            continue;
        }
        if (g_hunt_prior_ready && cold_on[i] != best_cold) {
            continue;
        }
        if (edges[i] < best_edges) {
            best_edges = edges[i];
        }
    }
    BsOpeningPick best[24];
    int nbest = 0;
    for (int i = 0; i < generated; i++) {
        if (pool[i].win_rate + 1e-12 >= rate_floor && edges[i] == best_edges &&
            (!g_hunt_prior_ready || cold_on[i] == best_cold)) {
            best[nbest++] = pool[i];
        }
    }
    if (nbest <= 0) {
        return 0;
    }
    *out = best[adv_next() % (unsigned)nbest];
    out->candidates = generated;
    out->enemy_records = history_enemy_games(db);
    return 1;
}
