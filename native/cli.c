#include "engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int parse_cell(const char *s) {
    if (!s || !s[0] || !s[1]) {
        return -1;
    }
    int row = -1;
    if (s[0] >= 'A' && s[0] <= 'J') {
        row = s[0] - 'A';
    } else if (s[0] >= 'a' && s[0] <= 'j') {
        row = s[0] - 'a';
    }
    int col = atoi(s + 1) - 1;
    if (row < 0 || col < 0 || col > 9) {
        return -1;
    }
    return row * 10 + col;
}

int main(int argc, char **argv) {
    BsConfig cfg;
    BsBoard board;
    BsResult out;
    bs_default_config(&cfg);
    bs_clear_board(&board);
    cfg.time_budget_ms = 700;
    cfg.sample_count = 20000;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--miss") == 0 && i + 1 < argc) {
            int c = parse_cell(argv[++i]);
            if (c >= 0) {
                board.cells[c] = BS_MISS;
            }
        } else if (strcmp(argv[i], "--hit") == 0 && i + 1 < argc) {
            int c = parse_cell(argv[++i]);
            if (c >= 0) {
                board.cells[c] = BS_HIT;
            }
        } else if (strcmp(argv[i], "--sunk") == 0 && i + 2 < argc) {
            int ship = atoi(argv[++i]);
            int c = parse_cell(argv[++i]);
            if (c >= 0 && ship >= 0 && ship < cfg.n_ships) {
                board.cells[c] = BS_SUNK;
                board.sunk_owner[c] = ship;
                board.sunk_mask |= 1 << ship;
            }
        }
    }

    if (!bs_analyze(&cfg, &board, &out)) {
        fprintf(stderr, "analyze failed: %s\n", out.message);
        return 1;
    }
    printf("exact=%d configs=%llu mode=%s best=%d greedy=%d msg=%s\n", out.exact,
           (unsigned long long)out.configurations, out.mode, out.best_cell, out.greedy_cell, out.message);
    for (int r = 0; r < 10; r++) {
        for (int c = 0; c < 10; c++) {
            int i = r * 10 + c;
            if (board.cells[i] != BS_UNKNOWN) {
                printf("  ---");
            } else {
                printf("%5.1f", out.hit_prob[i] * 100.0);
            }
        }
        printf("\n");
    }
    return 0;
}
