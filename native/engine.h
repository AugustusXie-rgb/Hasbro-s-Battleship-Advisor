#ifndef BATTLESHIP_ENGINE_H
#define BATTLESHIP_ENGINE_H

#if defined(_WIN32) && defined(HBA_BUILD)
#define BS_API __declspec(dllexport)
#elif defined(_WIN32) && !defined(HBA_STATIC)
#define BS_API __declspec(dllimport)
#else
#define BS_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define BS_SIZE 10
#define BS_CELLS 100
#define BS_MAX_SHIPS 8

enum {
    BS_UNKNOWN = 0,
    BS_MISS = 1,
    BS_HIT = 2,
    BS_SUNK = 3
};

typedef struct {
    int n_ships;
    int lengths[BS_MAX_SHIPS];
    int ships_may_touch;     /* 1 = official Hasbro, 0 = no-touch house rule */
    int announce_hit_ship;   /* reserved; hits may carry optional ship ids */
    int time_budget_ms;      /* exact enumeration budget; 0 = default */
    int sample_count;        /* fallback samples; 0 = default */
} BsConfig;

typedef struct {
    int cells[BS_CELLS];          /* BS_UNKNOWN / MISS / HIT / SUNK */
    int hit_ship[BS_CELLS];       /* ship index or -1 if unknown */
    int sunk_owner[BS_CELLS];     /* ship index for sunk cells, or -1 */
    int sunk_mask;                /* bit i set if ship i is sunk */
} BsBoard;

typedef struct {
    double hit_prob[BS_CELLS];    /* <0 if already shot */
    double rec_score[BS_CELLS];   /* 0..1 recommendation strength */
    int rec_rank[BS_CELLS];       /* 1 = strongest recommendation */
    int best_cell;
    int greedy_cell;              /* current max hit-probability cell */
    int exact;                    /* 1 exact enumeration, 0 sampled / prior */
    int ok;
    unsigned long long configurations;
    unsigned long long samples_used;
    char mode[32];                /* hunt / target / done */
    char message[256];
} BsResult;

BS_API void bs_default_config(BsConfig *cfg);
BS_API void bs_clear_board(BsBoard *board);
BS_API int bs_analyze(const BsConfig *cfg, const BsBoard *board, BsResult *out);
BS_API const char *bs_coord_name(int cell, char *buf, int buflen);

/* Straight ship cells. Returns length, or 0 if the ship would leave the board. */
BS_API int bs_ship_cells(int row, int col, int len, int vertical, int *cells);
BS_API int bs_cells_overlap(const int *a, int na, const int *b, int nb);

#ifdef __cplusplus
}
#endif

#endif
