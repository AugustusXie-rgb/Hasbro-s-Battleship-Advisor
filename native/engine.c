#define _POSIX_C_SOURCE 200809L

#include "engine.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

#define MAX_PLACE 220
#define DEFAULT_BUDGET_MS 280
#define DEFAULT_SAMPLES 24000
#define EXACT_HARD_CAP 80000000ULL

typedef struct {
    unsigned long long lo;
    unsigned long long hi;
} Bits;

typedef struct {
    Bits mask;
    int cells[5];
    int len;
    int ship;
} Placement;

typedef struct {
    int n;
    Placement p[MAX_PLACE];
} PlaceList;

static Bits bits_zero(void) {
    Bits b;
    b.lo = 0;
    b.hi = 0;
    return b;
}

static void bits_set(Bits *b, int i) {
    if (i < 64) {
        b->lo |= 1ULL << i;
    } else {
        b->hi |= 1ULL << (i - 64);
    }
}

static int bits_test(Bits b, int i) {
    if (i < 64) {
        return (int)((b.lo >> i) & 1ULL);
    }
    return (int)((b.hi >> (i - 64)) & 1ULL);
}

static int bits_overlap(Bits a, Bits b) {
    return ((a.lo & b.lo) | (a.hi & b.hi)) != 0;
}

static Bits bits_or(Bits a, Bits b) {
    Bits r;
    r.lo = a.lo | b.lo;
    r.hi = a.hi | b.hi;
    return r;
}

static Bits bits_neighborhood(Bits mask) {
    Bits n = mask;
    for (int i = 0; i < BS_CELLS; i++) {
        if (!bits_test(mask, i)) {
            continue;
        }
        int r = i / BS_SIZE;
        int c = i % BS_SIZE;
        for (int dr = -1; dr <= 1; dr++) {
            for (int dc = -1; dc <= 1; dc++) {
                if (dr == 0 && dc == 0) {
                    continue;
                }
                int rr = r + dr;
                int cc = c + dc;
                if (rr >= 0 && rr < BS_SIZE && cc >= 0 && cc < BS_SIZE) {
                    bits_set(&n, rr * BS_SIZE + cc);
                }
            }
        }
    }
    return n;
}

static unsigned rng_state = 1;

static unsigned rng_next(void) {
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state;
}

static double now_ms(void) {
#ifdef _WIN32
    static LARGE_INTEGER freq = {0};
    LARGE_INTEGER now;
    if (freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
    }
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart * 1000.0 / (double)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
#endif
}

void bs_default_config(BsConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    cfg->n_ships = 5;
    cfg->lengths[0] = 5;
    cfg->lengths[1] = 4;
    cfg->lengths[2] = 3;
    cfg->lengths[3] = 3;
    cfg->lengths[4] = 2;
    cfg->ships_may_touch = 1;
    cfg->announce_hit_ship = 1;
    cfg->time_budget_ms = DEFAULT_BUDGET_MS;
    cfg->sample_count = DEFAULT_SAMPLES;
}

void bs_clear_board(BsBoard *board) {
    memset(board, 0, sizeof(*board));
    for (int i = 0; i < BS_CELLS; i++) {
        board->hit_ship[i] = -1;
        board->sunk_owner[i] = -1;
    }
}

int bs_ship_cells(int row, int col, int len, int vertical, int *cells) {
    if (!cells || len < 1 || len > 6 || row < 0 || col < 0 || row >= BS_SIZE || col >= BS_SIZE) {
        return 0;
    }
    for (int k = 0; k < len; k++) {
        int rr = vertical ? row + k : row;
        int cc = vertical ? col : col + k;
        if (rr < 0 || rr >= BS_SIZE || cc < 0 || cc >= BS_SIZE) {
            return 0;
        }
        cells[k] = rr * BS_SIZE + cc;
    }
    return len;
}

int bs_cells_overlap(const int *a, int na, const int *b, int nb) {
    if (!a || !b || na <= 0 || nb <= 0) {
        return 0;
    }
    for (int i = 0; i < na; i++) {
        for (int j = 0; j < nb; j++) {
            if (a[i] == b[j]) {
                return 1;
            }
        }
    }
    return 0;
}

const char *bs_coord_name(int cell, char *buf, int buflen) {
    if (cell < 0 || cell >= BS_CELLS || buflen < 4) {
        if (buflen > 0) {
            buf[0] = 0;
        }
        return buf;
    }
    snprintf(buf, (size_t)buflen, "%c%d", 'A' + cell / BS_SIZE, (cell % BS_SIZE) + 1);
    return buf;
}

static int ship_sunk(const BsBoard *board, int ship) {
    return (board->sunk_mask >> ship) & 1;
}

static int remaining_ship_count(const BsConfig *cfg, const BsBoard *board) {
    int n = 0;
    for (int i = 0; i < cfg->n_ships; i++) {
        if (!ship_sunk(board, i)) {
            n++;
        }
    }
    return n;
}

static int remaining_ship_cells(const BsConfig *cfg, const BsBoard *board) {
    int n = 0;
    for (int i = 0; i < cfg->n_ships; i++) {
        if (!ship_sunk(board, i)) {
            n += cfg->lengths[i];
        }
    }
    return n;
}

static int count_state(const BsBoard *board, int state) {
    int n = 0;
    for (int i = 0; i < BS_CELLS; i++) {
        if (board->cells[i] == state) {
            n++;
        }
    }
    return n;
}

static int placement_blocked(const BsConfig *cfg, const BsBoard *board, const Placement *pl) {
    for (int k = 0; k < pl->len; k++) {
        int cell = pl->cells[k];
        int st = board->cells[cell];
        if (st == BS_MISS || st == BS_SUNK) {
            return 1;
        }
        if (st == BS_HIT && board->hit_ship[cell] >= 0 && board->hit_ship[cell] != pl->ship) {
            return 1;
        }
        if (st == BS_UNKNOWN && board->hit_ship[cell] >= 0) {
            return 1;
        }
    }
    if (!cfg->ships_may_touch) {
        Bits halo = bits_neighborhood(pl->mask);
        for (int i = 0; i < BS_CELLS; i++) {
            if (board->cells[i] == BS_SUNK && bits_test(halo, i) && !bits_test(pl->mask, i)) {
                return 1;
            }
        }
    }
    return 0;
}

static void build_placements(const BsConfig *cfg, const BsBoard *board, int ship, PlaceList *out) {
    out->n = 0;
    int len = cfg->lengths[ship];
    for (int orient = 0; orient < 2; orient++) {
        int rmax = orient == 0 ? BS_SIZE : BS_SIZE - len + 1;
        int cmax = orient == 0 ? BS_SIZE - len + 1 : BS_SIZE;
        for (int r = 0; r < rmax; r++) {
            for (int c = 0; c < cmax; c++) {
                Placement pl;
                memset(&pl, 0, sizeof(pl));
                pl.mask = bits_zero();
                pl.len = len;
                pl.ship = ship;
                for (int k = 0; k < len; k++) {
                    int rr = orient == 0 ? r : r + k;
                    int cc = orient == 0 ? c + k : c;
                    int cell = rr * BS_SIZE + cc;
                    pl.cells[k] = cell;
                    bits_set(&pl.mask, cell);
                }
                if (!placement_blocked(cfg, board, &pl) && out->n < MAX_PLACE) {
                    out->p[out->n++] = pl;
                }
            }
        }
    }
}

static int hits_compatible_with_some_ship(const PlaceList *lists, const int *ships, int n_remain,
                                          const BsBoard *board) {
    for (int i = 0; i < BS_CELLS; i++) {
        if (board->cells[i] != BS_HIT) {
            continue;
        }
        int covered_possible = 0;
        for (int s = 0; s < n_remain; s++) {
            if (board->hit_ship[i] >= 0 && board->hit_ship[i] != ships[s]) {
                continue;
            }
            for (int p = 0; p < lists[s].n; p++) {
                if (bits_test(lists[s].p[p].mask, i)) {
                    covered_possible = 1;
                    break;
                }
            }
            if (covered_possible) {
                break;
            }
        }
        if (!covered_possible) {
            return 0;
        }
    }
    return 1;
}

typedef struct {
    const BsConfig *cfg;
    const BsBoard *board;
    PlaceList lists[BS_MAX_SHIPS];
    int ships[BS_MAX_SHIPS];
    int n_remain;
    Bits sunk_block;
    int hit_cells[BS_CELLS];
    int n_hits;
    double cell_weight[BS_CELLS];
    double total_weight;
    unsigned long long configs;
    unsigned long long nodes;
    double deadline_ms;
    int timed_out;
    int chosen[BS_MAX_SHIPS];
} Search;

static int all_hits_covered(const Search *s, Bits occupied) {
    for (int i = 0; i < s->n_hits; i++) {
        if (!bits_test(occupied, s->hit_cells[i])) {
            return 0;
        }
    }
    return 1;
}

static int placement_fits(const Search *s, const Placement *pl, Bits occupied) {
    if (bits_overlap(pl->mask, occupied) || bits_overlap(pl->mask, s->sunk_block)) {
        return 0;
    }
    if (!s->cfg->ships_may_touch) {
        Bits halo = bits_neighborhood(occupied);
        if (bits_overlap(pl->mask, halo)) {
            return 0;
        }
        for (int i = 0; i < BS_CELLS; i++) {
            if (s->board->cells[i] == BS_SUNK) {
                Bits one = bits_zero();
                bits_set(&one, i);
                if (bits_overlap(pl->mask, bits_neighborhood(one))) {
                    return 0;
                }
            }
        }
    }
    for (int k = 0; k < pl->len; k++) {
        int cell = pl->cells[k];
        if (s->board->cells[cell] == BS_HIT && s->board->hit_ship[cell] >= 0 &&
            s->board->hit_ship[cell] != pl->ship) {
            return 0;
        }
    }
    return 1;
}

static void add_configuration(Search *s) {
    s->configs++;
    s->total_weight += 1.0;
    Bits occ = bits_zero();
    for (int i = 0; i < s->n_remain; i++) {
        const Placement *pl = &s->lists[i].p[s->chosen[i]];
        occ = bits_or(occ, pl->mask);
    }
    for (int c = 0; c < BS_CELLS; c++) {
        if (s->board->cells[c] == BS_UNKNOWN && bits_test(occ, c)) {
            s->cell_weight[c] += 1.0;
        }
    }
}

static void dfs_exact(Search *s, int depth, Bits occupied) {
    if (s->timed_out) {
        return;
    }
    s->nodes++;
    if ((s->nodes & 4095ULL) == 0ULL) {
        if (now_ms() > s->deadline_ms || s->configs > EXACT_HARD_CAP) {
            s->timed_out = 1;
            return;
        }
    }
    if (depth == s->n_remain) {
        if (all_hits_covered(s, occupied)) {
            add_configuration(s);
        }
        return;
    }
    const PlaceList *list = &s->lists[depth];
    for (int i = 0; i < list->n; i++) {
        if (!placement_fits(s, &list->p[i], occupied)) {
            continue;
        }
        s->chosen[depth] = i;
        dfs_exact(s, depth + 1, bits_or(occupied, list->p[i].mask));
        if (s->timed_out) {
            return;
        }
    }
}

static int try_random_configuration(Search *s) {
    Bits occupied = bits_zero();
    int order[BS_MAX_SHIPS];
    for (int i = 0; i < s->n_remain; i++) {
        order[i] = i;
    }
    for (int i = s->n_remain - 1; i > 0; i--) {
        int j = (int)(rng_next() % (unsigned)(i + 1));
        int tmp = order[i];
        order[i] = order[j];
        order[j] = tmp;
    }

    /* Place ships, preferring those that can still cover remaining hits. */
    int placed_idx[BS_MAX_SHIPS];
    for (int step = 0; step < s->n_remain; step++) {
        int ship_slot = order[step];
        const PlaceList *list = &s->lists[ship_slot];
        int cand[MAX_PLACE];
        int nc = 0;
        int prefer[MAX_PLACE];
        int np = 0;
        for (int i = 0; i < list->n; i++) {
            if (!placement_fits(s, &list->p[i], occupied)) {
                continue;
            }
            cand[nc++] = i;
            int covers = 0;
            for (int h = 0; h < s->n_hits; h++) {
                int cell = s->hit_cells[h];
                if (!bits_test(occupied, cell) && bits_test(list->p[i].mask, cell)) {
                    if (s->board->hit_ship[cell] < 0 || s->board->hit_ship[cell] == list->p[i].ship) {
                        covers = 1;
                        break;
                    }
                }
            }
            if (covers) {
                prefer[np++] = i;
            }
        }
        if (nc == 0) {
            return 0;
        }
        int pick;
        if (np > 0 && (rng_next() % 100) < 80) {
            pick = prefer[rng_next() % (unsigned)np];
        } else {
            pick = cand[rng_next() % (unsigned)nc];
        }
        s->chosen[ship_slot] = pick;
        occupied = bits_or(occupied, list->p[pick].mask);
        placed_idx[step] = ship_slot;
        (void)placed_idx;
    }
    return all_hits_covered(s, occupied);
}

static void sample_configurations(Search *s, int samples) {
    int attempts = samples * 8;
    if (attempts < 2000) {
        attempts = 2000;
    }
    int accepted = 0;
    for (int i = 0; i < attempts && accepted < samples; i++) {
        if (try_random_configuration(s)) {
            add_configuration(s);
            accepted++;
        }
        if ((i & 255) == 0 && now_ms() > s->deadline_ms + 400.0) {
            break;
        }
    }
}

static void fill_empty_prior(const BsConfig *cfg, const BsBoard *board, BsResult *out) {
    /* Exact occupancy rates from complete enumeration of the classic fleet
       on an empty 10x10 board when ships may touch. Used only as the opening
       prior; any mark switches to placement search. */
    static const double classic[BS_CELLS] = {
        0.080, 0.115, 0.143, 0.159, 0.167, 0.167, 0.159, 0.143, 0.115, 0.080,
        0.115, 0.143, 0.166, 0.178, 0.184, 0.184, 0.178, 0.166, 0.143, 0.115,
        0.143, 0.166, 0.184, 0.194, 0.199, 0.199, 0.194, 0.184, 0.166, 0.143,
        0.159, 0.178, 0.194, 0.203, 0.208, 0.208, 0.203, 0.194, 0.178, 0.159,
        0.167, 0.184, 0.199, 0.208, 0.214, 0.214, 0.208, 0.199, 0.184, 0.167,
        0.167, 0.184, 0.199, 0.208, 0.214, 0.214, 0.208, 0.199, 0.184, 0.167,
        0.159, 0.178, 0.194, 0.203, 0.208, 0.208, 0.203, 0.194, 0.178, 0.159,
        0.143, 0.166, 0.184, 0.194, 0.199, 0.199, 0.194, 0.184, 0.166, 0.143,
        0.115, 0.143, 0.166, 0.178, 0.184, 0.184, 0.178, 0.166, 0.143, 0.115,
        0.080, 0.115, 0.143, 0.159, 0.167, 0.167, 0.159, 0.143, 0.115, 0.080};
    int classic_fleet = cfg->n_ships == 5 && cfg->lengths[0] == 5 && cfg->lengths[1] == 4 &&
                        cfg->lengths[2] == 3 && cfg->lengths[3] == 3 && cfg->lengths[4] == 2 &&
                        cfg->ships_may_touch;
    int unknown = 0;
    for (int i = 0; i < BS_CELLS; i++) {
        if (board->cells[i] == BS_UNKNOWN) {
            unknown++;
        }
    }
    if (classic_fleet && unknown == BS_CELLS) {
        for (int i = 0; i < BS_CELLS; i++) {
            out->hit_prob[i] = classic[i];
        }
        out->exact = 1;
        out->configurations = 30093975536ULL;
        snprintf(out->message, sizeof(out->message), "empty-classic-exact");
        return;
    }

    Search tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.cfg = cfg;
    tmp.board = board;
    tmp.n_remain = 0;
    for (int i = 0; i < cfg->n_ships; i++) {
        if (!ship_sunk(board, i)) {
            tmp.ships[tmp.n_remain] = i;
            build_placements(cfg, board, i, &tmp.lists[tmp.n_remain]);
            tmp.n_remain++;
        }
    }
    double cover[BS_CELLS];
    memset(cover, 0, sizeof(cover));
    double total_place = 0;
    for (int s = 0; s < tmp.n_remain; s++) {
        for (int p = 0; p < tmp.lists[s].n; p++) {
            total_place += 1.0;
            for (int k = 0; k < tmp.lists[s].p[p].len; k++) {
                cover[tmp.lists[s].p[p].cells[k]] += 1.0;
            }
        }
    }
    int remain_cells = remaining_ship_cells(cfg, board);
    for (int i = 0; i < BS_CELLS; i++) {
        if (board->cells[i] != BS_UNKNOWN) {
            out->hit_prob[i] = -1.0;
        } else if (total_place <= 0) {
            out->hit_prob[i] = 0.0;
        } else {
            double raw = cover[i] / (double)(tmp.n_remain > 0 ? tmp.n_remain : 1);
            /* Convert average covering placements into a bounded occupancy prior. */
            double p = raw / 12.0;
            if (p > 0.95) {
                p = 0.95;
            }
            out->hit_prob[i] = p;
        }
    }
    (void)remain_cells;
    out->exact = 0;
    snprintf(out->message, sizeof(out->message), "placement-prior");
}

static int unsunk_hit_count(const BsBoard *board) {
    return count_state(board, BS_HIT);
}

static int adjacent_to_hit(const BsBoard *board, int cell) {
    int r = cell / BS_SIZE;
    int c = cell % BS_SIZE;
    const int dr[4] = {-1, 1, 0, 0};
    const int dc[4] = {0, 0, -1, 1};
    for (int k = 0; k < 4; k++) {
        int rr = r + dr[k];
        int cc = c + dc[k];
        if (rr < 0 || rr >= BS_SIZE || cc < 0 || cc >= BS_SIZE) {
            continue;
        }
        if (board->cells[rr * BS_SIZE + cc] == BS_HIT) {
            return 1;
        }
    }
    return 0;
}

static int line_extension_score(const BsBoard *board, int cell) {
    int r = cell / BS_SIZE;
    int c = cell % BS_SIZE;
    int best = 0;
    const int dirs[2][2] = {{0, 1}, {1, 0}};
    for (int d = 0; d < 2; d++) {
        int run = 0;
        for (int s = -1; s <= 1; s += 2) {
            int rr = r + dirs[d][0] * s;
            int cc = c + dirs[d][1] * s;
            while (rr >= 0 && rr < BS_SIZE && cc >= 0 && cc < BS_SIZE &&
                   board->cells[rr * BS_SIZE + cc] == BS_HIT) {
                run++;
                rr += dirs[d][0] * s;
                cc += dirs[d][1] * s;
            }
        }
        if (run > best) {
            best = run;
        }
    }
    return best;
}

static double entropy_binary(double p) {
    if (p <= 1e-12 || p >= 1.0 - 1e-12) {
        return 0.0;
    }
    return -p * log(p) - (1.0 - p) * log(1.0 - p);
}

static void score_recommendations(const BsConfig *cfg, const BsBoard *board, BsResult *out) {
    int hits = unsunk_hit_count(board);
    int unknown = count_state(board, BS_UNKNOWN);
    if (unknown == 0 || remaining_ship_count(cfg, board) == 0) {
        snprintf(out->mode, sizeof(out->mode), "done");
        out->best_cell = -1;
        out->greedy_cell = -1;
        return;
    }

    snprintf(out->mode, sizeof(out->mode), hits > 0 ? "target" : "hunt");

    double max_p = -1.0;
    int greedy = -1;
    for (int i = 0; i < BS_CELLS; i++) {
        if (board->cells[i] != BS_UNKNOWN) {
            continue;
        }
        if (out->hit_prob[i] > max_p) {
            max_p = out->hit_prob[i];
            greedy = i;
        }
    }
    out->greedy_cell = greedy;

    double raw[BS_CELLS];
    double max_raw = 0.0;
    for (int i = 0; i < BS_CELLS; i++) {
        raw[i] = 0.0;
        out->rec_score[i] = 0.0;
        out->rec_rank[i] = 0;
        if (board->cells[i] != BS_UNKNOWN) {
            continue;
        }
        double p = out->hit_prob[i];
        if (p < 0) {
            p = 0;
        }
        double info = entropy_binary(p);
        double remain_cells = (double)remaining_ship_cells(cfg, board) - (double)hits;
        if (remain_cells < 1.0) {
            remain_cells = 1.0;
        }
        double hunt_eff = max_p > 0.05 ? max_p : 0.05;
        double after_miss = remain_cells / hunt_eff;
        double after_hit = (remain_cells - 1.0) / hunt_eff + (hits > 0 ? 1.2 : 2.4);
        double expected_left = 1.0 + p * after_hit + (1.0 - p) * after_miss;

        /* Non-greedy objective: lower expected remaining shots is better.
           Information value rewards shots that split the placement set,
           which a pure max-probability rule ignores. */
        double score = 1.0 / expected_left;
        score += 0.18 * info;
        score += 0.55 * p;

        if (hits > 0) {
            if (adjacent_to_hit(board, i)) {
                score += 1.15 + 0.35 * p;
            }
            int ext = line_extension_score(board, i);
            if (ext > 0) {
                score += 0.40 * ext + 0.25 * p;
            }
            /* A distant high-probability hunt cell is usually worse than
               finishing an open hit, unless its hit chance is overwhelming. */
            if (!adjacent_to_hit(board, i) && p < 0.92) {
                score *= 0.42;
            }
        } else {
            /* Hunt: slightly prefer informative mid-probability shots that
               also keep hit chance high. */
            score += 0.12 * info * (0.35 + p);
        }
        raw[i] = score;
        if (score > max_raw) {
            max_raw = score;
        }
    }

    int order[BS_CELLS];
    int n = 0;
    for (int i = 0; i < BS_CELLS; i++) {
        if (board->cells[i] == BS_UNKNOWN) {
            order[n++] = i;
        }
    }
    for (int i = 0; i < n; i++) {
        for (int j = i + 1; j < n; j++) {
            if (raw[order[j]] > raw[order[i]]) {
                int t = order[i];
                order[i] = order[j];
                order[j] = t;
            }
        }
    }
    out->best_cell = n > 0 ? order[0] : -1;
    int show = n < 8 ? n : 8;
    for (int k = 0; k < n; k++) {
        int cell = order[k];
        out->rec_rank[cell] = k + 1;
        if (max_raw > 0) {
            double rel = raw[cell] / max_raw;
            if (k < show) {
                out->rec_score[cell] = rel;
            } else {
                out->rec_score[cell] = rel * 0.25;
            }
        }
    }
}

int bs_analyze(const BsConfig *cfg_in, const BsBoard *board, BsResult *out) {
    BsConfig cfg = *cfg_in;
    memset(out, 0, sizeof(*out));
    out->best_cell = -1;
    out->greedy_cell = -1;
    out->ok = 0;
    for (int i = 0; i < BS_CELLS; i++) {
        out->hit_prob[i] = board->cells[i] == BS_UNKNOWN ? 0.0 : -1.0;
    }
    if (cfg.n_ships <= 0 || cfg.n_ships > BS_MAX_SHIPS) {
        snprintf(out->message, sizeof(out->message), "invalid-fleet");
        return 0;
    }
    if (cfg.time_budget_ms <= 0) {
        cfg.time_budget_ms = DEFAULT_BUDGET_MS;
    }
    if (cfg.sample_count <= 0) {
        cfg.sample_count = DEFAULT_SAMPLES;
    }

    int unknown = count_state(board, BS_UNKNOWN);
    int shots = BS_CELLS - unknown;
    int classic_open = shots == 0 && remaining_ship_count(&cfg, board) == cfg.n_ships &&
                       cfg.n_ships == 5 && cfg.lengths[0] == 5 && cfg.lengths[1] == 4 &&
                       cfg.lengths[2] == 3 && cfg.lengths[3] == 3 && cfg.lengths[4] == 2 &&
                       cfg.ships_may_touch;
    if (classic_open) {
        fill_empty_prior(&cfg, board, out);
        score_recommendations(&cfg, board, out);
        out->ok = 1;
        return 1;
    }

    Search s;
    memset(&s, 0, sizeof(s));
    s.cfg = &cfg;
    s.board = board;
    s.deadline_ms = now_ms() + cfg.time_budget_ms;
    s.sunk_block = bits_zero();
    for (int i = 0; i < BS_CELLS; i++) {
        if (board->cells[i] == BS_SUNK || board->cells[i] == BS_MISS) {
            bits_set(&s.sunk_block, i);
        }
        if (board->cells[i] == BS_HIT) {
            s.hit_cells[s.n_hits++] = i;
        }
    }
    for (int i = 0; i < cfg.n_ships; i++) {
        if (!ship_sunk(board, i)) {
            s.ships[s.n_remain] = i;
            build_placements(&cfg, board, i, &s.lists[s.n_remain]);
            if (s.lists[s.n_remain].n == 0) {
                snprintf(out->message, sizeof(out->message), "no-legal-placement");
                score_recommendations(&cfg, board, out);
                return 0;
            }
            s.n_remain++;
        }
    }
    if (!hits_compatible_with_some_ship(s.lists, s.ships, s.n_remain, board) && s.n_hits > 0) {
        snprintf(out->message, sizeof(out->message), "hits-inconsistent");
        return 0;
    }

    rng_state = 2463534242u ^ (unsigned)shots * 97u ^ (unsigned)s.n_hits * 13u;

    dfs_exact(&s, 0, bits_zero());
    int exact_done = !s.timed_out && s.configs > 0;
    if (!exact_done) {
        /* Incomplete DFS is not a uniform sample, so restart with
           consistent fleet samples when the full enumeration cannot finish. */
        memset(s.cell_weight, 0, sizeof(s.cell_weight));
        s.total_weight = 0;
        s.configs = 0;
        s.timed_out = 0;
        sample_configurations(&s, cfg.sample_count);
    }
    if (s.configs == 0) {
        fill_empty_prior(&cfg, board, out);
        /* fill_empty_prior overwrites unknown cells; restore shot cells */
        for (int i = 0; i < BS_CELLS; i++) {
            if (board->cells[i] != BS_UNKNOWN) {
                out->hit_prob[i] = -1.0;
            }
        }
        score_recommendations(&cfg, board, out);
        out->ok = 1;
        snprintf(out->message, sizeof(out->message), "fallback-prior");
        return 1;
    }

    for (int i = 0; i < BS_CELLS; i++) {
        if (board->cells[i] != BS_UNKNOWN) {
            out->hit_prob[i] = -1.0;
        } else {
            out->hit_prob[i] = s.cell_weight[i] / s.total_weight;
        }
    }
    out->exact = exact_done && s.configs > 0;
    out->configurations = s.configs;
    out->samples_used = exact_done ? 0 : s.configs;
    snprintf(out->message, sizeof(out->message), out->exact ? "exact" : "sampled");
    score_recommendations(&cfg, board, out);
    out->ok = 1;
    return 1;
}
