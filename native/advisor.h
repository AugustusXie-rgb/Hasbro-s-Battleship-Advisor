#ifndef BATTLESHIP_ADVISOR_H
#define BATTLESHIP_ADVISOR_H

#include "engine.h"

#ifdef _WIN32
#include <wchar.h>
#endif
#if defined(_WIN32) && defined(HBA_BUILD)
#define BS_API __declspec(dllexport)
#elif defined(_WIN32) && !defined(HBA_STATIC)
#define BS_API __declspec(dllimport)
#else
#define BS_API
#endif

#define BS_DB_MAX 400
#define HBA_ALGORITHM_API 3

/* Enemy cell marks stored in a game file. Same values as BsBoard cells. */
#define BS_MARK_UNKNOWN 0
#define BS_MARK_MISS 1
#define BS_MARK_HIT 2
#define BS_MARK_SUNK 3

typedef struct {
    int n_ships;
    int lengths[BS_MAX_SHIPS];
    int row[BS_MAX_SHIPS];
    int col[BS_MAX_SHIPS];
    int vertical[BS_MAX_SHIPS];
} BsLayout;

#define BS_OUTCOME_LOSS 0
#define BS_OUTCOME_WIN 1
#define BS_OUTCOME_UNFINISHED 2

typedef struct {
    int win;
    int shots;
    int has_own;
    int enemy_complete;
    int enemy_known; /* 1 if any hit, miss, or sunk cell was recorded */
    int n_ships;
    int lengths[BS_MAX_SHIPS];
    unsigned char own_occ[BS_CELLS];
    unsigned char enemy_occ[BS_CELLS];
    unsigned char enemy_mark[BS_CELLS];
    int sunk_n;
    int sunk_len[BS_MAX_SHIPS];
    int sunk_row[BS_MAX_SHIPS];
    int sunk_col[BS_MAX_SHIPS];
    int sunk_vertical[BS_MAX_SHIPS];
    int shot_n;
    int shot_cell[BS_CELLS];
    unsigned char shot_hit[BS_CELLS];
    int outcome; /* BS_OUTCOME_LOSS / WIN / UNFINISHED. Older files only have win. */
} BsGameRecord;

typedef struct {
    int n;
    BsGameRecord games[BS_DB_MAX];
} BsDatabase;

typedef struct {
    BsLayout layout;
    double win_rate;
    double prior_rate;
    int db_games;
    int prior_sims;
    int prior_played;
    int prior_wins;
    int candidates;
    int similar_n;
    int similar_wins;
    int used_history;
    int enemy_records;
} BsOpeningPick;

BS_API int hba_algorithm_api(void);
BS_API void bs_db_clear(BsDatabase *db);
BS_API int bs_db_load(BsDatabase *db, const char *path);
BS_API int bs_db_store(const BsDatabase *db, const char *path);
BS_API int bs_game_read(BsGameRecord *rec, const char *path);
BS_API int bs_game_write(const BsGameRecord *rec, const char *path);
BS_API int bs_games_load_dir(BsDatabase *db, const char *dir);
BS_API int bs_game_save_dir(const BsGameRecord *rec, const char *dir, char *written, int written_len);
BS_API int bs_games_import_hba1(BsDatabase *db, const char *path, const char *dir);
#ifdef _WIN32
BS_API int bs_db_load_w(BsDatabase *db, const wchar_t *path);
BS_API int bs_db_store_w(const BsDatabase *db, const wchar_t *path);
BS_API int bs_games_load_dir_w(BsDatabase *db, const wchar_t *dir);
BS_API int bs_game_save_dir_w(const BsGameRecord *rec, const wchar_t *dir, wchar_t *written, int written_len);
BS_API int bs_games_import_hba1_w(const wchar_t *path, const wchar_t *dir);
#endif
BS_API int bs_db_add(BsDatabase *db, const BsGameRecord *rec);
BS_API int bs_layout_legal(const BsConfig *cfg, const BsLayout *layout);
BS_API void bs_layout_occupancy(const BsLayout *layout, unsigned char *occ);
BS_API int bs_recommend_opening(const BsConfig *cfg, const BsDatabase *db, unsigned seed, BsOpeningPick *out);
BS_API int bs_enemy_history(const BsDatabase *db, double *prior, int *games_used);
BS_API int bs_history_detail(const BsDatabase *db, double *prior, int *samples, int *games_used);
BS_API void bs_apply_history(const BsDatabase *db, const BsBoard *board, BsResult *result);

#endif
