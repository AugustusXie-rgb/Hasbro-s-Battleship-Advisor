#include "engine.h"

#include <math.h>
#include <stdio.h>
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

    if (failures) {
        fprintf(stderr, "%d tests failed\n", failures);
        return 1;
    }
    printf("all native tests passed\n");
    return 0;
}
