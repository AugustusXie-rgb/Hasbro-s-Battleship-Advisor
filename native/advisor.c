#define _POSIX_C_SOURCE 200809L

#include "advisor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

static unsigned adv_rng = 1;

static unsigned adv_next(void) {
    adv_rng = adv_rng * 1664525u + 1013904223u;
    return adv_rng;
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

int bs_db_load(BsDatabase *db, const char *path) {
    bs_db_clear(db);
    if (!path || !path[0]) {
        return 0;
    }
    FILE *fp = fopen(path, "r");
    if (!fp) {
        return 0;
    }
    char line[512];
    if (!fgets(line, sizeof(line), fp) || strncmp(line, "HBA1", 4) != 0) {
        fclose(fp);
        return 0;
    }
    while (db->n < BS_DB_MAX && fgets(line, sizeof(line), fp)) {
        BsGameRecord rec;
        memset(&rec, 0, sizeof(rec));
        char own[128];
        char enemy[128];
        int got = sscanf(line, "game win=%d shots=%d own=%d enemy=%d %127s %127s", &rec.win, &rec.shots,
                         &rec.has_own, &rec.enemy_complete, own, enemy);
        if (got != 6) {
            continue;
        }
        if (rec.has_own && !parse_occ(own, rec.own_occ)) {
            continue;
        }
        if (rec.enemy_complete && !parse_occ(enemy, rec.enemy_occ)) {
            continue;
        }
        rec.win = rec.win ? 1 : 0;
        db->games[db->n++] = rec;
    }
    fclose(fp);
    return 1;
}

#ifdef _WIN32
static FILE *open_wide(const wchar_t *path, const wchar_t *mode) {
    return path ? _wfopen(path, mode) : NULL;
}

int bs_db_load_w(BsDatabase *db, const wchar_t *path) {
    bs_db_clear(db);
    FILE *fp = open_wide(path, L"r");
    if (!fp) {
        return 0;
    }
    /* Reuse the text parser by copying through a temp narrow read. */
    char line[512];
    if (!fgets(line, sizeof(line), fp) || strncmp(line, "HBA1", 4) != 0) {
        fclose(fp);
        return 0;
    }
    while (db->n < BS_DB_MAX && fgets(line, sizeof(line), fp)) {
        BsGameRecord rec;
        memset(&rec, 0, sizeof(rec));
        char own[128];
        char enemy[128];
        int got = sscanf(line, "game win=%d shots=%d own=%d enemy=%d %127s %127s", &rec.win, &rec.shots,
                         &rec.has_own, &rec.enemy_complete, own, enemy);
        if (got != 6) {
            continue;
        }
        if (rec.has_own && !parse_occ(own, rec.own_occ)) {
            continue;
        }
        if (rec.enemy_complete && !parse_occ(enemy, rec.enemy_occ)) {
            continue;
        }
        rec.win = rec.win ? 1 : 0;
        db->games[db->n++] = rec;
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
        fprintf(fp, "game win=%d shots=%d own=%d enemy=%d %s %s\n", rec->win, rec->shots, rec->has_own,
                rec->enemy_complete, own, enemy);
    }
    fclose(fp);
    return 1;
}
#endif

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
        fprintf(fp, "game win=%d shots=%d own=%d enemy=%d %s %s\n", rec->win, rec->shots, rec->has_own,
                rec->enemy_complete, own, enemy);
    }
    fclose(fp);
    return 1;
}

int bs_db_add(BsDatabase *db, const BsGameRecord *rec) {
    if (!db || !rec) {
        return 0;
    }
    if (db->n >= BS_DB_MAX) {
        memmove(&db->games[0], &db->games[1], sizeof(BsGameRecord) * (BS_DB_MAX - 1));
        db->n = BS_DB_MAX - 1;
    }
    db->games[db->n++] = *rec;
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

static const double OPEN_PRIOR[BS_CELLS] = {
    0.080, 0.115, 0.143, 0.159, 0.167, 0.167, 0.159, 0.143, 0.115, 0.080, 0.115, 0.143, 0.166, 0.178,
    0.184, 0.184, 0.178, 0.166, 0.143, 0.115, 0.143, 0.166, 0.184, 0.194, 0.199, 0.199, 0.194, 0.184,
    0.166, 0.143, 0.159, 0.178, 0.194, 0.203, 0.208, 0.208, 0.203, 0.194, 0.178, 0.159, 0.167, 0.184,
    0.199, 0.208, 0.214, 0.214, 0.208, 0.199, 0.184, 0.167, 0.167, 0.184, 0.199, 0.208, 0.214, 0.214,
    0.208, 0.199, 0.184, 0.167, 0.159, 0.178, 0.194, 0.203, 0.208, 0.208, 0.203, 0.194, 0.178, 0.159,
    0.143, 0.166, 0.184, 0.194, 0.199, 0.199, 0.194, 0.184, 0.166, 0.143, 0.115, 0.143, 0.166, 0.178,
    0.184, 0.184, 0.178, 0.166, 0.143, 0.115, 0.080, 0.115, 0.143, 0.159, 0.167, 0.167, 0.159, 0.143,
    0.115, 0.080};

static int shots_to_clear(const unsigned char *occ) {
    unsigned char shot[BS_CELLS];
    unsigned char hit[BS_CELLS];
    memset(shot, 0, sizeof(shot));
    memset(hit, 0, sizeof(hit));
    int left = 0;
    for (int i = 0; i < BS_CELLS; i++) {
        left += occ[i] ? 1 : 0;
    }
    int shots = 0;
    while (left > 0 && shots < BS_CELLS) {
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
            for (int i = 0; i < BS_CELLS; i++) {
                if (!shot[i] && OPEN_PRIOR[i] > best) {
                    best = OPEN_PRIOR[i];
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
        }
    }
    return shots;
}

static double simulate_prior(const BsConfig *cfg, const BsLayout *own, int sims, int *wins_out, int *played_out) {
    unsigned char own_occ[BS_CELLS];
    bs_layout_occupancy(own, own_occ);
    int own_shots_needed = shots_to_clear(own_occ);
    int wins = 0;
    int played = 0;
    for (int i = 0; i < sims; i++) {
        BsLayout enemy;
        if (!random_layout(cfg, &enemy)) {
            continue;
        }
        unsigned char enemy_occ[BS_CELLS];
        bs_layout_occupancy(&enemy, enemy_occ);
        int enemy_shots_needed = shots_to_clear(enemy_occ);
        /* Player shoots first. A tie counts as the first player still being ahead. */
        if (enemy_shots_needed >= own_shots_needed) {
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

static int occ_overlap(const unsigned char *a, const unsigned char *b) {
    int n = 0;
    for (int i = 0; i < BS_CELLS; i++) {
        if (a[i] && b[i]) {
            n++;
        }
    }
    return n;
}

int bs_enemy_history(const BsDatabase *db, double *prior, int *games_used) {
    if (prior) {
        memset(prior, 0, sizeof(double) * BS_CELLS);
    }
    int used = 0;
    if (!db) {
        if (games_used) {
            *games_used = 0;
        }
        return 0;
    }
    for (int g = 0; g < db->n; g++) {
        if (!db->games[g].enemy_complete) {
            continue;
        }
        used++;
        if (prior) {
            for (int i = 0; i < BS_CELLS; i++) {
                prior[i] += db->games[g].enemy_occ[i] ? 1.0 : 0.0;
            }
        }
    }
    if (prior && used > 0) {
        for (int i = 0; i < BS_CELLS; i++) {
            prior[i] /= (double)used;
        }
    }
    if (games_used) {
        *games_used = used;
    }
    return used;
}

int bs_recommend_opening(const BsConfig *cfg, const BsDatabase *db, unsigned seed, BsOpeningPick *out) {
    if (!cfg || !out) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    adv_rng = seed ? seed : 1u;
    out->db_games = db ? db->n : 0;
    out->prior_sims = 16;
    out->candidates = 18;

    BsOpeningPick best[24];
    int nbest = 0;
    double best_rate = -1.0;
    int generated = 0;

    for (int cand = 0; cand < out->candidates; cand++) {
        BsLayout layout;
        if (!random_layout(cfg, &layout)) {
            continue;
        }
        generated++;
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
                if (!db->games[g].has_own) {
                    continue;
                }
                if (occ_overlap(occ, db->games[g].own_occ) >= need) {
                    similar_n++;
                    similar_wins += db->games[g].win ? 1 : 0;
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
        if (rate > best_rate + 1e-12) {
            best_rate = rate;
            best[0] = pick;
            nbest = 1;
        } else if (rate >= best_rate - 1e-12 && nbest < 24) {
            best[nbest++] = pick;
        }
    }
    out->candidates = generated;
    if (nbest <= 0) {
        return 0;
    }
    *out = best[adv_next() % (unsigned)nbest];
    out->candidates = generated;
    return 1;
}
