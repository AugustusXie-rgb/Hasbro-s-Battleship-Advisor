#include "advisor.h"
#include "engine.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

static void expect(int cond, const char *msg) {
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", msg);
        failures++;
    } else {
        printf("ok: %s\n", msg);
    }
}

static int cell(int row, int col) {
    return row * BS_SIZE + col;
}

int main(void) {
    BsConfig cfg;
    BsBoard board;
    BsResult out;
    bs_default_config(&cfg);
    cfg.time_budget_ms = 800;
    cfg.sample_count = 20000;

    bs_clear_board(&board);
    expect(bs_analyze(&cfg, &board, &out), "empty board analyzes");
    expect(out.hit_prob[cell(0, 0)] < out.hit_prob[cell(4, 4)], "empty: corner below center");
    expect(fabs(out.hit_prob[cell(4, 4)] - 0.214) < 0.002, "empty: center near 0.214");
    expect(fabs(out.hit_prob[cell(0, 0)] - 0.080) < 0.002, "empty: corner near 0.080");
    expect(out.best_cell >= 0, "empty: has recommendation");

    bs_clear_board(&board);
    board.cells[cell(4, 4)] = BS_MISS;
    expect(bs_analyze(&cfg, &board, &out), "after miss analyzes");
    expect(out.hit_prob[cell(4, 4)] < 0, "miss cell has no remaining probability");
    expect(out.hit_prob[cell(4, 5)] >= 0.0, "neighbor of miss still open");
    expect(out.hit_prob[cell(4, 5)] < 0.214, "miss lowers nearby occupancy vs opening center");

    bs_clear_board(&board);
    board.cells[cell(4, 4)] = BS_HIT;
    expect(bs_analyze(&cfg, &board, &out), "after hit analyzes");
    expect(out.hit_prob[cell(4, 3)] > out.hit_prob[cell(0, 0)], "after hit, adjacent beats far corner");
    expect(out.best_cell == cell(4, 3) || out.best_cell == cell(4, 5) ||
               out.best_cell == cell(3, 4) || out.best_cell == cell(5, 4),
           "after isolated hit, recommend an adjacent cell");
    expect(strcmp(out.mode, "target") == 0, "after hit, target mode");

    bs_clear_board(&board);
    board.cells[cell(0, 0)] = BS_SUNK;
    board.cells[cell(0, 1)] = BS_SUNK;
    board.sunk_owner[cell(0, 0)] = 4;
    board.sunk_owner[cell(0, 1)] = 4;
    board.sunk_mask = 1 << 4; /* patrol boat */
    expect(bs_analyze(&cfg, &board, &out), "after sunk analyzes");
    expect(out.hit_prob[cell(0, 0)] < 0 && out.hit_prob[cell(0, 1)] < 0, "sunk cells closed");
    expect(out.hit_prob[cell(9, 9)] >= 0.0, "far cell still open after one sunk ship");
    expect(out.best_cell != cell(0, 0) && out.best_cell != cell(0, 1), "do not recommend sunk cells");

    /* Old sunk marking flood-filled every adjacent hit. Side-by-side ships
       A1-A2 and B1-B3 then look like one length-5 group, which matches no
       remaining patrol boat or destroyer. */
    {
        int cells_state[BS_CELLS];
        memset(cells_state, 0, sizeof(cells_state));
        cells_state[cell(0, 0)] = BS_HIT;
        cells_state[cell(0, 1)] = BS_HIT;
        cells_state[cell(1, 0)] = BS_HIT;
        cells_state[cell(1, 1)] = BS_HIT;
        cells_state[cell(1, 2)] = BS_HIT;
        int seen[BS_CELLS] = {0};
        int stack[BS_CELLS];
        int sp = 0;
        int group = 0;
        stack[sp++] = cell(0, 0);
        seen[cell(0, 0)] = 1;
        while (sp > 0) {
            int cur = stack[--sp];
            group++;
            int r = cur / 10, c = cur % 10;
            const int dr[4] = {-1, 1, 0, 0};
            const int dc[4] = {0, 0, -1, 1};
            for (int k = 0; k < 4; k++) {
                int rr = r + dr[k], cc = c + dc[k];
                if (rr < 0 || rr > 9 || cc < 0 || cc > 9) {
                    continue;
                }
                int nb = cell(rr, cc);
                if (!seen[nb] && cells_state[nb] == BS_HIT) {
                    seen[nb] = 1;
                    stack[sp++] = nb;
                }
            }
        }
        expect(group == 5, "side-by-side hits form one connected group of length 5");
        expect(cfg.lengths[4] != group && cfg.lengths[2] != group,
               "connected side-by-side hits do not match patrol boat or destroyer length");
    }

    /* Two ships side by side: sinking each by its own cells must stay legal. */
    bs_clear_board(&board);
    board.cells[cell(0, 0)] = BS_SUNK;
    board.cells[cell(0, 1)] = BS_SUNK;
    board.sunk_owner[cell(0, 0)] = 4;
    board.sunk_owner[cell(0, 1)] = 4;
    board.cells[cell(1, 0)] = BS_SUNK;
    board.cells[cell(1, 1)] = BS_SUNK;
    board.cells[cell(1, 2)] = BS_SUNK;
    board.sunk_owner[cell(1, 0)] = 2;
    board.sunk_owner[cell(1, 1)] = 2;
    board.sunk_owner[cell(1, 2)] = 2;
    board.sunk_mask = (1 << 4) | (1 << 2);
    expect(bs_analyze(&cfg, &board, &out), "side-by-side sunk ships still analyze");
    expect(out.hit_prob[cell(0, 0)] < 0 && out.hit_prob[cell(1, 2)] < 0, "side-by-side sunk cells closed");
    expect(out.hit_prob[cell(0, 2)] >= 0.0, "cell beside a sunk ship stays open when ships may touch");
    expect(strcmp(out.message, "no-legal-placement") != 0, "side-by-side sunk is not treated as one long ship");

    int patrol[6];
    int destroyer[6];
    int beside[6];
    expect(bs_ship_cells(0, 0, 2, 0, patrol) == 2, "patrol icon covers two cells");
    expect(bs_ship_cells(0, 1, 3, 0, destroyer) == 3, "destroyer icon covers three cells");
    expect(bs_ship_cells(1, 0, 3, 0, beside) == 3, "adjacent destroyer stays on the board");
    expect(bs_cells_overlap(patrol, 2, destroyer, 3), "overlapping ship icons are rejected");
    expect(!bs_cells_overlap(patrol, 2, beside, 3), "side-by-side ship icons do not overlap");
    expect(bs_ship_cells(0, 9, 2, 0, patrol) == 0, "icon hanging off the board is rejected");

    BsConfig open_cfg;
    bs_default_config(&open_cfg);
    BsDatabase db;
    bs_db_clear(&db);
    BsOpeningPick pick;
    expect(bs_recommend_opening(&open_cfg, &db, 7u, &pick), "empty database still recommends an opening layout");
    expect(pick.db_games == 0 && !pick.used_history, "empty database uses the prior, not a measured win rate");
    expect(pick.prior_played == 48 && pick.prior_sims == 48, "empty database prior reports the small simulation count");
    expect(bs_layout_legal(&open_cfg, &pick.layout), "recommended opening layout is legal");
    BsLayout packed;
    memset(&packed, 0, sizeof(packed));
    packed.n_ships = 5;
    for (int s = 0; s < 5; s++) {
        packed.lengths[s] = open_cfg.lengths[s];
        packed.row[s] = s;
        packed.col[s] = 0;
        packed.vertical[s] = 0;
    }
    expect(bs_layout_legal(&open_cfg, &packed), "adjacent opening layout stays legal under official rules");
    int packed_touch = 0;
    int pick_touch = 0;
    unsigned char packed_owner[BS_CELLS];
    unsigned char pick_owner[BS_CELLS];
    memset(packed_owner, 0xff, sizeof(packed_owner));
    memset(pick_owner, 0xff, sizeof(pick_owner));
    for (int s = 0; s < 5; s++) {
        int cells[6];
        int n = bs_ship_cells(packed.row[s], packed.col[s], packed.lengths[s], packed.vertical[s], cells);
        for (int k = 0; k < n; k++) {
            packed_owner[cells[k]] = (unsigned char)s;
        }
        n = bs_ship_cells(pick.layout.row[s], pick.layout.col[s], pick.layout.lengths[s], pick.layout.vertical[s], cells);
        for (int k = 0; k < n; k++) {
            pick_owner[cells[k]] = (unsigned char)s;
        }
    }
    for (int r = 0; r < BS_SIZE; r++) {
        for (int c = 0; c < BS_SIZE; c++) {
            int i = r * BS_SIZE + c;
            if (c + 1 < BS_SIZE && packed_owner[i] != 0xff && packed_owner[i + 1] != 0xff &&
                packed_owner[i] != packed_owner[i + 1]) {
                packed_touch++;
            }
            if (r + 1 < BS_SIZE && packed_owner[i] != 0xff && packed_owner[i + BS_SIZE] != 0xff &&
                packed_owner[i] != packed_owner[i + BS_SIZE]) {
                packed_touch++;
            }
            if (c + 1 < BS_SIZE && pick_owner[i] != 0xff && pick_owner[i + 1] != 0xff && pick_owner[i] != pick_owner[i + 1]) {
                pick_touch++;
            }
            if (r + 1 < BS_SIZE && pick_owner[i] != 0xff && pick_owner[i + BS_SIZE] != 0xff &&
                pick_owner[i] != pick_owner[i + BS_SIZE]) {
                pick_touch++;
            }
        }
    }
    expect(packed_touch > 0, "packed adjacent layout has touching ships");
    expect(pick_touch < packed_touch, "recommended opening layout touches less than a packed adjacent layout");
    expect(pick_touch == 0, "recommended opening layout keeps own ships from sharing an edge");
    int separated = 0;
    for (int seed = 1; seed <= 24; seed++) {
        BsOpeningPick spaced_pick;
        if (!bs_recommend_opening(&open_cfg, &db, (unsigned)seed * 31u, &spaced_pick)) {
            continue;
        }
        int spaced_touch = 0;
        unsigned char spaced_owner[BS_CELLS];
        memset(spaced_owner, 0xff, sizeof(spaced_owner));
        for (int s = 0; s < 5; s++) {
            int cells[6];
            int n = bs_ship_cells(spaced_pick.layout.row[s], spaced_pick.layout.col[s], spaced_pick.layout.lengths[s],
                                  spaced_pick.layout.vertical[s], cells);
            for (int k = 0; k < n; k++) {
                spaced_owner[cells[k]] = (unsigned char)s;
            }
        }
        for (int r = 0; r < BS_SIZE; r++) {
            for (int c = 0; c < BS_SIZE; c++) {
                int i = r * BS_SIZE + c;
                if (c + 1 < BS_SIZE && spaced_owner[i] != 0xff && spaced_owner[i + 1] != 0xff &&
                    spaced_owner[i] != spaced_owner[i + 1]) {
                    spaced_touch++;
                }
                if (r + 1 < BS_SIZE && spaced_owner[i] != 0xff && spaced_owner[i + BS_SIZE] != 0xff &&
                    spaced_owner[i] != spaced_owner[i + BS_SIZE]) {
                    spaced_touch++;
                }
            }
        }
        if (spaced_touch == 0 && bs_layout_legal(&open_cfg, &spaced_pick.layout)) {
            separated++;
        }
    }
    expect(separated >= 22, "most opening recommendations keep ships from sharing an edge");

    BsGameRecord rec;
    memset(&rec, 0, sizeof(rec));
    rec.win = 1;
    rec.shots = 42;
    rec.has_own = 1;
    rec.enemy_complete = 1;
    bs_layout_occupancy(&pick.layout, rec.own_occ);
    rec.enemy_occ[cell(4, 4)] = 1;
    expect(bs_db_add(&db, &rec), "finished game can be stored in memory");
    expect(bs_db_store(&db, "/tmp/hba-games-test.txt"), "local database writes a file");
    BsDatabase loaded;
    expect(bs_db_load(&loaded, "/tmp/hba-games-test.txt"), "local database reloads");
    expect(loaded.n == 1 && loaded.games[0].win == 1 && loaded.games[0].has_own, "reloaded game keeps win and own layout");
    BsOpeningPick hist_pick;
    expect(bs_recommend_opening(&open_cfg, &loaded, 11u, &hist_pick), "database with games still recommends a layout");
    expect(hist_pick.db_games == 1, "opening recommendation sees the saved game count");
    double enemy_prior[BS_CELLS];
    int used = 0;
    bs_enemy_history(&loaded, enemy_prior, &used);
    expect(used == 1 && enemy_prior[cell(4, 4)] > 0.9, "complete enemy layout updates shot history");

    expect(hba_algorithm_api() == 3, "algorithm api version stays 3");
    BsGameRecord loss;
    memset(&loss, 0, sizeof(loss));
    loss.win = 0;
    loss.shots = 6;
    loss.n_ships = 5;
    loss.lengths[0] = 5;
    loss.lengths[1] = 4;
    loss.lengths[2] = 3;
    loss.lengths[3] = 3;
    loss.lengths[4] = 2;
    loss.enemy_known = 1;
    loss.enemy_mark[cell(1, 1)] = BS_MARK_HIT;
    loss.enemy_mark[cell(1, 2)] = BS_MARK_MISS;
    loss.enemy_mark[cell(6, 6)] = BS_MARK_SUNK;
    loss.enemy_mark[cell(6, 7)] = BS_MARK_SUNK;
    loss.sunk_n = 1;
    loss.sunk_len[0] = 2;
    loss.sunk_row[0] = 6;
    loss.sunk_col[0] = 6;
    loss.sunk_vertical[0] = 0;
    system("rm -rf /tmp/hba-games-dir && mkdir -p /tmp/hba-games-dir");
    char written[256];
    expect(bs_game_save_dir(&loss, "/tmp/hba-games-dir", written, (int)sizeof(written)), "lost game writes its own file");
    BsGameRecord loaded_loss;
    expect(bs_game_read(&loaded_loss, written), "lost game file reloads");
    expect(!loaded_loss.win && loaded_loss.enemy_known && !loaded_loss.enemy_complete, "loss keeps a partial enemy board");
    expect(loaded_loss.enemy_mark[cell(1, 1)] == BS_MARK_HIT && loaded_loss.enemy_mark[cell(1, 2)] == BS_MARK_MISS,
           "loss keeps hits and misses");
    expect(loaded_loss.sunk_n == 1 && loaded_loss.enemy_mark[cell(6, 6)] == BS_MARK_SUNK, "loss keeps the placed sunk ship");
    BsDatabase partial;
    expect(bs_games_load_dir(&partial, "/tmp/hba-games-dir") && partial.n == 1, "game directory loads the lost game");
    double partial_prior[BS_CELLS];
    int partial_used = 0;
    bs_enemy_history(&partial, partial_prior, &partial_used);
    expect(partial_used == 1 && partial_prior[cell(1, 1)] > 0.9, "partial loss updates shot history");
    expect(partial_prior[cell(1, 2)] < 0.1, "recorded miss lowers that cell in shot history");
    loss.shot_n = 2;
    loss.shot_cell[0] = cell(1, 1);
    loss.shot_hit[0] = 1;
    loss.shot_cell[1] = cell(1, 2);
    loss.shot_hit[1] = 0;
    expect(bs_game_write(&loss, written), "shot steps rewrite the lost game");
    BsGameRecord stepped;
    expect(bs_game_read(&stepped, written) && stepped.shot_n == 2 && stepped.shot_cell[0] == cell(1, 1) &&
               stepped.shot_hit[0] == 1 && stepped.shot_cell[1] == cell(1, 2) && stepped.shot_hit[1] == 0,
           "saved game keeps each shot cell and whether it hit");
    BsDatabase cold_db;
    bs_db_clear(&cold_db);
    for (int g = 0; g < 3; g++) {
        BsGameRecord cold = loss;
        cold.shot_n = 2;
        cold.shot_cell[0] = cell(0, 0);
        cold.shot_hit[0] = 0;
        cold.shot_cell[1] = cell(4, 4);
        cold.shot_hit[1] = 1;
        cold.enemy_mark[cell(0, 0)] = BS_MARK_MISS;
        cold.enemy_mark[cell(4, 4)] = BS_MARK_HIT;
        expect(bs_db_add(&cold_db, &cold), "cold-cell game can be stored");
    }
    double cold_rate[BS_CELLS];
    int cold_samples[BS_CELLS];
    int cold_games = 0;
    bs_history_detail(&cold_db, cold_rate, cold_samples, &cold_games);
    expect(cold_games == 3 && cold_samples[cell(0, 0)] == 3 && cold_rate[cell(0, 0)] < 0.05,
           "repeated misses make that coordinate history hit rate low");
    BsResult cold_result;
    BsBoard cold_board;
    bs_clear_board(&cold_board);
    expect(bs_analyze(&cfg, &cold_board, &cold_result), "empty board still analyzes before history");
    double cold_score_before = cold_result.rec_score[cell(0, 0)];
    double hot_score_before = cold_result.rec_score[cell(4, 4)];
    bs_apply_history(&cold_db, &cold_board, &cold_result);
    expect(cold_result.rec_score[cell(0, 0)] < cold_score_before &&
               cold_result.rec_score[cell(0, 0)] < cold_result.rec_score[cell(4, 4)] &&
               cold_result.best_cell != cell(0, 0),
           "clearly low history hit rate lowers that shot recommendation");
    (void)hot_score_before;
    BsOpeningPick loss_pick;
    expect(bs_recommend_opening(&open_cfg, &partial, 19u, &loss_pick), "opening recommendation uses a partial loss");
    expect(loss_pick.enemy_records == 1, "opening recommendation counts the partial loss");
    expect(loss_pick.used_history, "opening recommendation uses the partial loss history");

    int even_even = 0;
    for (int seed = 1; seed <= 12; seed++) {
        BsOpeningPick spread;
        expect(bs_recommend_opening(&open_cfg, &cold_db, (unsigned)seed * 13u, &spread), "history opening layout builds");
        unsigned char occ[BS_CELLS];
        bs_layout_occupancy(&spread.layout, occ);
        for (int r = 0; r < BS_SIZE; r += 2) {
            for (int c = 0; c < BS_SIZE; c += 2) {
                even_even += occ[cell(r, c)] ? 1 : 0;
            }
        }
    }
    expect(even_even > 0, "opening layouts can occupy cells that history marked");

    BsDatabase empty_open;
    BsDatabase corner_db;
    bs_db_clear(&empty_open);
    bs_db_clear(&corner_db);
    int corner_cells[8] = {cell(0, 0), cell(0, 1), cell(1, 0), cell(0, 9),
                           cell(9, 0), cell(9, 9), cell(9, 8), cell(8, 9)};
    for (int g = 0; g < 4; g++) {
        BsGameRecord corner;
        memset(&corner, 0, sizeof(corner));
        corner.enemy_known = 1;
        corner.n_ships = 5;
        corner.lengths[0] = 5;
        corner.lengths[1] = 4;
        corner.lengths[2] = 3;
        corner.lengths[3] = 3;
        corner.lengths[4] = 2;
        corner.shot_n = 9;
        for (int i = 0; i < 8; i++) {
            corner.shot_cell[i] = corner_cells[i];
            corner.shot_hit[i] = 0;
            corner.enemy_mark[corner_cells[i]] = BS_MARK_MISS;
        }
        corner.shot_cell[8] = cell(4, 4);
        corner.shot_hit[8] = 1;
        corner.enemy_mark[cell(4, 4)] = BS_MARK_HIT;
        expect(bs_db_add(&corner_db, &corner), "corner-miss game can be stored");
    }
    int plain_cold = 0;
    int hist_cold = 0;
    int hist_used = 0;
    for (int seed = 1; seed <= 20; seed++) {
        BsOpeningPick plain_pick;
        BsOpeningPick hist_pick_cold;
        expect(bs_recommend_opening(&open_cfg, &empty_open, (unsigned)seed * 17u, &plain_pick), "plain opening layout builds");
        expect(bs_recommend_opening(&open_cfg, &corner_db, (unsigned)seed * 17u, &hist_pick_cold),
               "cold-history opening layout builds");
        unsigned char plain_occ[BS_CELLS];
        unsigned char hist_occ[BS_CELLS];
        bs_layout_occupancy(&plain_pick.layout, plain_occ);
        bs_layout_occupancy(&hist_pick_cold.layout, hist_occ);
        for (int i = 0; i < 8; i++) {
            plain_cold += plain_occ[corner_cells[i]];
            hist_cold += hist_occ[corner_cells[i]];
        }
        hist_used += hist_pick_cold.used_history ? 1 : 0;
    }
    expect(hist_used == 20, "opening recommendation records that cold-cell history was used");
    expect(hist_cold > plain_cold, "clearly low history hit rate changes opening layout choice");

    BsGameRecord unfinished;
    memset(&unfinished, 0, sizeof(unfinished));
    unfinished.outcome = BS_OUTCOME_UNFINISHED;
    unfinished.win = 0;
    unfinished.shots = 4;
    unfinished.n_ships = 5;
    unfinished.lengths[0] = 5;
    unfinished.lengths[1] = 4;
    unfinished.lengths[2] = 3;
    unfinished.lengths[3] = 3;
    unfinished.lengths[4] = 2;
    unfinished.enemy_known = 1;
    unfinished.enemy_mark[cell(2, 2)] = BS_MARK_HIT;
    unfinished.enemy_mark[cell(2, 3)] = BS_MARK_MISS;
    unfinished.shot_n = 2;
    unfinished.shot_cell[0] = cell(2, 2);
    unfinished.shot_hit[0] = 1;
    unfinished.shot_cell[1] = cell(2, 3);
    unfinished.shot_hit[1] = 0;
    system("rm -rf /tmp/hba-unfinished-dir && mkdir -p /tmp/hba-unfinished-dir");
    char unfinished_path[256];
    expect(bs_game_save_dir(&unfinished, "/tmp/hba-unfinished-dir", unfinished_path, (int)sizeof(unfinished_path)),
           "unfinished game writes its own file");
    FILE *unfinished_fp = fopen(unfinished_path, "r");
    char unfinished_text[2048];
    size_t unfinished_n = unfinished_fp ? fread(unfinished_text, 1, sizeof(unfinished_text) - 1, unfinished_fp) : 0;
    if (unfinished_fp) {
        fclose(unfinished_fp);
    }
    unfinished_text[unfinished_n] = 0;
    expect(strstr(unfinished_text, "result unfinished") != NULL, "unfinished game stores result unfinished");
    BsGameRecord loaded_unfinished;
    expect(bs_game_read(&loaded_unfinished, unfinished_path), "unfinished game file reloads");
    expect(loaded_unfinished.outcome == BS_OUTCOME_UNFINISHED && !loaded_unfinished.win,
           "reloaded unfinished game keeps the unfinished outcome");
    expect(loaded_unfinished.enemy_mark[cell(2, 2)] == BS_MARK_HIT &&
               loaded_unfinished.enemy_mark[cell(2, 3)] == BS_MARK_MISS,
           "unfinished game keeps the partial enemy positions");
    BsDatabase unfinished_db;
    expect(bs_games_load_dir(&unfinished_db, "/tmp/hba-unfinished-dir") && unfinished_db.n == 1,
           "game directory loads the unfinished game");
    double unfinished_prior[BS_CELLS];
    int unfinished_used = 0;
    bs_enemy_history(&unfinished_db, unfinished_prior, &unfinished_used);
    expect(unfinished_used == 1 && unfinished_prior[cell(2, 2)] > 0.9, "unfinished game updates shot history");
    expect(unfinished_prior[cell(2, 3)] < 0.1, "unfinished miss lowers that cell in shot history");

    FILE *old_fp = fopen("/tmp/hba-old-result.hbg", "w");
    expect(old_fp != NULL, "old result file can be created");
    if (old_fp) {
        fprintf(old_fp,
                "HBA-GAME 1\nresult loss\nshots 2\nfleet 5 5 4 3 3 2\nown 0\nown-occ -\n"
                "enemy-known 1\nenemy-complete 0\nenemy-board ");
        for (int i = 0; i < BS_CELLS; i++) {
            fputc(i == cell(3, 3) ? 'h' : '.', old_fp);
        }
        fprintf(old_fp, "\nsunk 0\n");
        fclose(old_fp);
    }
    BsGameRecord old_loss;
    expect(bs_game_read(&old_loss, "/tmp/hba-old-result.hbg") && old_loss.outcome == BS_OUTCOME_LOSS && !old_loss.win,
           "older loss file stays readable");
    old_fp = fopen("/tmp/hba-old-win.hbg", "w");
    expect(old_fp != NULL, "old win file can be created");
    if (old_fp) {
        fprintf(old_fp,
                "HBA-GAME 1\nresult win\nshots 1\nfleet 5 5 4 3 3 2\nown 0\nown-occ -\n"
                "enemy-known 1\nenemy-complete 0\nenemy-board ");
        for (int i = 0; i < BS_CELLS; i++) {
            fputc(i == cell(5, 5) ? 'm' : '.', old_fp);
        }
        fprintf(old_fp, "\nsunk 0\n");
        fclose(old_fp);
    }
    BsGameRecord old_win;
    expect(bs_game_read(&old_win, "/tmp/hba-old-win.hbg") && old_win.outcome == BS_OUTCOME_WIN && old_win.win,
           "older win file stays readable");

    if (failures) {
        fprintf(stderr, "%d tests failed\n", failures);
        return 1;
    }
    printf("all native tests passed\n");
    return 0;
}
