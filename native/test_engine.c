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
    expect(pick.prior_played == 16 && pick.prior_sims == 16, "empty database prior reports the small simulation count");
    expect(bs_layout_legal(&open_cfg, &pick.layout), "recommended opening layout is legal");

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

    expect(hba_algorithm_api() == 2, "algorithm api version stays 2");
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
    BsOpeningPick loss_pick;
    expect(bs_recommend_opening(&open_cfg, &partial, 19u, &loss_pick), "opening recommendation uses a partial loss");
    expect(loss_pick.enemy_records == 1, "opening recommendation counts the partial loss");

    if (failures) {
        fprintf(stderr, "%d tests failed\n", failures);
        return 1;
    }
    printf("all native tests passed\n");
    return 0;
}
