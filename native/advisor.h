#ifndef BATTLESHIP_ADVISOR_H
#define BATTLESHIP_ADVISOR_H

#include "engine.h"

#ifdef _WIN32
#include <wchar.h>
#define BS_API __declspec(dllexport)
#else
#define BS_API
#endif

#define BS_DB_MAX 400

typedef struct {
    int n_ships;
    int lengths[BS_MAX_SHIPS];
    int row[BS_MAX_SHIPS];
    int col[BS_MAX_SHIPS];
    int vertical[BS_MAX_SHIPS];
} BsLayout;

typedef struct {
    int win;
    int shots;
    int has_own;
    int enemy_complete;
    unsigned char own_occ[BS_CELLS];
    unsigned char enemy_occ[BS_CELLS];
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
} BsOpeningPick;

BS_API void bs_db_clear(BsDatabase *db);
BS_API int bs_db_load(BsDatabase *db, const char *path);
BS_API int bs_db_store(const BsDatabase *db, const char *path);
#ifdef _WIN32
BS_API int bs_db_load_w(BsDatabase *db, const wchar_t *path);
BS_API int bs_db_store_w(const BsDatabase *db, const wchar_t *path);
#endif
BS_API int bs_db_add(BsDatabase *db, const BsGameRecord *rec);
BS_API int bs_layout_legal(const BsConfig *cfg, const BsLayout *layout);
BS_API void bs_layout_occupancy(const BsLayout *layout, unsigned char *occ);
BS_API int bs_recommend_opening(const BsConfig *cfg, const BsDatabase *db, unsigned seed, BsOpeningPick *out);
BS_API int bs_enemy_history(const BsDatabase *db, double *prior, int *games_used);

#endif
