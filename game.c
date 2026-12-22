/* Tile Quest - Programming Fundamentals project
   Controls: mouse to select and swap adjacent tiles.
   Use H for hint, P to pause, R to restart.
*/

#include "raylib.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>

#define BOARD_SIZE 8
#define TILE_SIZE 62
#define BOARD_X 284
#define BOARD_Y 135
#define SCREEN_WIDTH 1280
#define SCREEN_HEIGHT 720
#define HIGH_SCORE_FILE "tile_quest_highscore.txt"

#define NORMAL_TILE_COUNT 5
#define POINTS_PER_TILE 10
#define CASCADE_BONUS 50
#define LEVEL_BONUS_PER_MOVE 20

typedef enum {
    EMPTY = -1,
    TILE_RED = 0,
    TILE_GREEN,
    TILE_BLUE,
    TILE_YELLOW,
    TILE_PURPLE,
    TILE_BLOCKER
} TileType;

typedef enum {
    SPECIAL_NONE = 0,
    SPECIAL_ROW,
    SPECIAL_COLUMN,
    SPECIAL_COLOR
} SpecialType;

typedef enum {
    STATE_MENU = 0,
    STATE_INSTRUCTIONS,
    STATE_HIGH_SCORES,
    STATE_PLAYING,
    STATE_PAUSED,
    STATE_LEVEL_COMPLETE,
    STATE_GAME_OVER
} GameState;

typedef enum {
    OBJECTIVE_SCORE = 0,
    OBJECTIVE_COLLECT,
    OBJECTIVE_BLOCKERS
} ObjectiveType;

typedef struct {
    TileType type;
    SpecialType special;
} Tile;

typedef struct {
    int number;
    int moves;
    ObjectiveType objective;
    int targetScore;
    TileType collectType1;
    TileType collectType2;
    int collectAmount;
    int blockerCount;
} Level;

typedef struct {
    Tile board[BOARD_SIZE][BOARD_SIZE];
    GameState state;
    int levelIndex;
    int score;
    int moves;
    int collected[TILE_PURPLE + 1];
    int blockersRemoved;
    int hammerUses;
    int shuffleUses;
    int bestScore;
    int unlockedLevel;
    int selectedRow;
    int selectedCol;
    bool hasSelection;
    bool hammerMode;
    char status[128];
    int hintRow;
    int hintCol;
    int hintRow2;
    int hintCol2;
    bool hasHint;
    bool levelCompleteBonusAwarded;
} Game;

static const Level LEVELS[5] = {
    {1, 25, OBJECTIVE_SCORE, 500, EMPTY, EMPTY, 0, 0},
    {2, 22, OBJECTIVE_SCORE, 900, EMPTY, EMPTY, 0, 0},
    {3, 25, OBJECTIVE_COLLECT, 0, TILE_RED, TILE_GREEN, 8, 0},
    {4, 25, OBJECTIVE_BLOCKERS, 1000, EMPTY, EMPTY, 0, 5},
    {5, 20, OBJECTIVE_SCORE, 1500, EMPTY, EMPTY, 0, 9}
};

static Color TileColor(TileType type) {
    switch (type) {
        case TILE_RED: return (Color){220, 70, 70, 255};
        case TILE_GREEN: return (Color){70, 180, 110, 255};
        case TILE_BLUE: return (Color){70, 130, 220, 255};
        case TILE_YELLOW: return (Color){235, 195, 70, 255};
        case TILE_PURPLE: return (Color){155, 95, 205, 255};
        default: return (Color){55, 58, 68, 255};
    }
}

static const char *TileName(TileType type) {
    switch (type) {
        case TILE_RED: return "Red";
        case TILE_GREEN: return "Green";
        case TILE_BLUE: return "Blue";
        case TILE_YELLOW: return "Yellow";
        case TILE_PURPLE: return "Purple";
        default: return "Blocker";
    }
}

static bool InsideBoard(int row, int col) {
    return row >= 0 && row < BOARD_SIZE && col >= 0 && col < BOARD_SIZE;
}

static bool IsAdjacent(int row1, int col1, int row2, int col2) {
    return abs(row1 - row2) + abs(col1 - col2) == 1;
}

static void ClearBoard(Game *game) {
    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            game->board[row][col].type = EMPTY;
            game->board[row][col].special = SPECIAL_NONE;
        }
    }
}

static void LoadHighScore(Game *game) {
    FILE *file = fopen(HIGH_SCORE_FILE, "r");
    if (file == NULL) {
        game->bestScore = 0;
        return;
    }
    fscanf(file, "%d", &game->bestScore);
    fclose(file);
}

static void SaveHighScore(Game *game) {
    if (game->score <= game->bestScore) return;
    game->bestScore = game->score;
    FILE *file = fopen(HIGH_SCORE_FILE, "w");
    if (file != NULL) {
        fprintf(file, "%d\n", game->bestScore);
        fclose(file);
    }
}

static int FindMatches(Game *game, bool marked[BOARD_SIZE][BOARD_SIZE]) {
    int count = 0;
    memset(marked, 0, BOARD_SIZE * BOARD_SIZE * sizeof(bool));

    for (int row = 0; row < BOARD_SIZE; row++) {
        int col = 0;
        while (col < BOARD_SIZE) {
            TileType type = game->board[row][col].type;
            if (type < TILE_RED || type > TILE_PURPLE) {
                col++;
                continue;
            }
            int end = col + 1;
            while (end < BOARD_SIZE && game->board[row][end].type == type) end++;
            if (end - col >= 3) {
                for (int c = col; c < end; c++) {
                    marked[row][c] = true;
                    count++;
                }
            }
            col = end;
        }
    }

    for (int col = 0; col < BOARD_SIZE; col++) {
        int row = 0;
        while (row < BOARD_SIZE) {
            TileType type = game->board[row][col].type;
            if (type < TILE_RED || type > TILE_PURPLE) {
                row++;
                continue;
            }
            int end = row + 1;
            while (end < BOARD_SIZE && game->board[end][col].type == type) end++;
            if (end - row >= 3) {
                for (int r = row; r < end; r++) {
                    marked[r][col] = true;
                    count++;
                }
            }
            row = end;
        }
    }
    return count;
}

static bool HasAvailableMove(Game *game) {
    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            if (game->board[row][col].type == TILE_BLOCKER || game->board[row][col].type == EMPTY) continue;
            const int dr[2] = {1, 0};
            const int dc[2] = {0, 1};
            for (int d = 0; d < 2; d++) {
                int nr = row + dr[d];
                int nc = col + dc[d];
                if (!InsideBoard(nr, nc)) continue;
                if (game->board[nr][nc].type == TILE_BLOCKER || game->board[nr][nc].type == EMPTY) continue;
                Tile temp = game->board[row][col];
                game->board[row][col] = game->board[nr][nc];
                game->board[nr][nc] = temp;
                bool marked[BOARD_SIZE][BOARD_SIZE];
                bool possible = FindMatches(game, marked) > 0;
                temp = game->board[row][col];
                game->board[row][col] = game->board[nr][nc];
                game->board[nr][nc] = temp;
                if (possible) return true;
            }
        }
    }
    return false;
}

static void ApplySegmentGravity(Game *game, int col, int startRow, int endRow) {
    Tile tiles[BOARD_SIZE];
    int count = 0;

    for (int row = endRow; row >= startRow; row--) {
        if (game->board[row][col].type >= TILE_RED && game->board[row][col].type <= TILE_PURPLE) {
            tiles[count++] = game->board[row][col];
        }
    }

    for (int row = startRow; row <= endRow; row++) {
        game->board[row][col].type = EMPTY;
        game->board[row][col].special = SPECIAL_NONE;
    }

    int row = endRow;
    for (int i = 0; i < count; i++) {
        game->board[row--][col] = tiles[i];
    }
}

static void ApplyGravity(Game *game) {
    for (int col = 0; col < BOARD_SIZE; col++) {
        int segmentStart = 0;
        for (int row = 0; row <= BOARD_SIZE; row++) {
            if (row == BOARD_SIZE || game->board[row][col].type == TILE_BLOCKER) {
                if (row > segmentStart) ApplySegmentGravity(game, col, segmentStart, row - 1);
                segmentStart = row + 1;
            }
        }
    }
}

static Tile RandomTile(void) {
    Tile tile;
    tile.type = (TileType)(rand() % NORMAL_TILE_COUNT);
    tile.special = SPECIAL_NONE;
    return tile;
}

static void RefillBoard(Game *game) {
    for (int col = 0; col < BOARD_SIZE; col++) {
        for (int row = BOARD_SIZE - 1; row >= 0; row--) {
            if (game->board[row][col].type == EMPTY) {
                game->board[row][col] = RandomTile();
            }
        }
    }
}

static void GenerateBoard(Game *game) {
    const Level *level = &LEVELS[game->levelIndex];
    ClearBoard(game);

    for (int i = 0; i < level->blockerCount; i++) {
        int row = rand() % BOARD_SIZE;
        int col = rand() % BOARD_SIZE;
        if (game->board[row][col].type == EMPTY && row > 2) {
            game->board[row][col].type = TILE_BLOCKER;
            game->board[row][col].special = SPECIAL_NONE;
        } else {
            i--;
        }
    }

    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            if (game->board[row][col].type == TILE_BLOCKER) continue;

            Tile tile = RandomTile();
            while ((col >= 2 && game->board[row][col - 1].type == tile.type && game->board[row][col - 2].type == tile.type) ||
                   (row >= 2 && game->board[row - 1][col].type == tile.type && game->board[row - 2][col].type == tile.type)) {
                tile = RandomTile();
            }
            game->board[row][col] = tile;
        }
    }

    if (!HasAvailableMove(game)) {
        for (int row = 0; row < BOARD_SIZE; row++) {
            for (int col = 0; col < BOARD_SIZE; col++) {
                if (game->board[row][col].type != TILE_BLOCKER) {
                    game->board[row][col] = RandomTile();
                }
            }
        }
    }
}

static void RemoveAdjacentBlockers(Game *game, int row, int col) {
    const int dr[4] = {-1, 1, 0, 0};
    const int dc[4] = {0, 0, -1, 1};
    for (int d = 0; d < 4; d++) {
        int nr = row + dr[d];
        int nc = col + dc[d];
        if (InsideBoard(nr, nc) && game->board[nr][nc].type == TILE_BLOCKER) {
            game->board[nr][nc].type = EMPTY;
            game->board[nr][nc].special = SPECIAL_NONE;
            game->blockersRemoved++;
        }
    }
}

static int ClearMatches(Game *game, int cascadeNumber) {
    bool marked[BOARD_SIZE][BOARD_SIZE];
    int matchCount = FindMatches(game, marked);
    if (matchCount == 0) return 0;

    /* Special tile activation and run-based special creation. */
    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            if (!marked[row][col]) continue;
            Tile tile = game->board[row][col];
            if (tile.special == SPECIAL_ROW) {
                for (int c = 0; c < BOARD_SIZE; c++) marked[row][c] = true;
            } else if (tile.special == SPECIAL_COLUMN) {
                for (int r = 0; r < BOARD_SIZE; r++) marked[r][col] = true;
            } else if (tile.special == SPECIAL_COLOR) {
                for (int r = 0; r < BOARD_SIZE; r++) {
                    for (int c = 0; c < BOARD_SIZE; c++) {
                        if (game->board[r][c].type == tile.type) marked[r][c] = true;
                    }
                }
            }
        }
    }

    int newSpecialRow = -1;
    int newSpecialCol = -1;
    SpecialType newSpecial = SPECIAL_NONE;

    if (cascadeNumber == 1) {
        for (int row = 0; row < BOARD_SIZE; row++) {
            int col = 0;
            while (col < BOARD_SIZE) {
                if (!marked[row][col]) { col++; continue; }
                int end = col;
                while (end < BOARD_SIZE && marked[row][end]) end++;
                if (end - col >= 5) {
                    newSpecialRow = row;
                    newSpecialCol = col + (end - col) / 2;
                    newSpecial = SPECIAL_COLOR;
                } else if (end - col >= 4 && newSpecial == SPECIAL_NONE) {
                    newSpecialRow = row;
                    newSpecialCol = col + (end - col) / 2;
                    newSpecial = SPECIAL_ROW;
                }
                col = end;
            }
        }

        if (newSpecial == SPECIAL_NONE) {
            for (int col = 0; col < BOARD_SIZE; col++) {
                int row = 0;
                while (row < BOARD_SIZE) {
                    if (!marked[row][col]) { row++; continue; }
                    int end = row;
                    while (end < BOARD_SIZE && marked[end][col]) end++;
                    if (end - row >= 5) {
                        newSpecialRow = row + (end - row) / 2;
                        newSpecialCol = col;
                        newSpecial = SPECIAL_COLOR;
                    } else if (end - row >= 4 && newSpecial == SPECIAL_NONE) {
                        newSpecialRow = row + (end - row) / 2;
                        newSpecialCol = col;
                        newSpecial = SPECIAL_COLUMN;
                    }
                    row = end;
                }
            }
        }
    }

    int cleared = 0;
    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            if (!marked[row][col]) continue;
            if (row == newSpecialRow && col == newSpecialCol) continue;

            TileType type = game->board[row][col].type;
            if (type >= TILE_RED && type <= TILE_PURPLE) {
                cleared++;
                game->collected[type]++;
                RemoveAdjacentBlockers(game, row, col);
                game->score += POINTS_PER_TILE;
            }
            game->board[row][col].type = EMPTY;
            game->board[row][col].special = SPECIAL_NONE;
        }
    }

    if (newSpecial != SPECIAL_NONE) {
        game->board[newSpecialRow][newSpecialCol].special = newSpecial;
    }

    if (cascadeNumber > 1) game->score += CASCADE_BONUS;
    return cleared;
}

static void ProcessCascades(Game *game) {
    int cascade = 1;
    for (;;) {
        bool marked[BOARD_SIZE][BOARD_SIZE];
        if (FindMatches(game, marked) == 0) break;

        int cleared = ClearMatches(game, cascade);
        if (cleared == 0) break;
        ApplyGravity(game);
        RefillBoard(game);

        if (cascade > 1) {
            snprintf(game->status, sizeof(game->status), "Cascade x%d! +%d bonus", cascade, CASCADE_BONUS);
        } else {
            snprintf(game->status, sizeof(game->status), "Matched %d tiles", cleared);
        }
        cascade++;
    }

    if (!HasAvailableMove(game)) {
        snprintf(game->status, sizeof(game->status), "No valid move. Use Shuffle!");
    }
}

static bool ObjectiveComplete(Game *game) {
    const Level *level = &LEVELS[game->levelIndex];
    if (level->objective == OBJECTIVE_SCORE) return game->score >= level->targetScore;
    if (level->objective == OBJECTIVE_COLLECT) {
        return game->collected[level->collectType1] >= level->collectAmount &&
               game->collected[level->collectType2] >= level->collectAmount;
    }
    return game->score >= level->targetScore && game->blockersRemoved >= level->blockerCount;
}

static void LoadLevel(Game *game, int levelIndex) {
    if (levelIndex < 0) levelIndex = 0;
    if (levelIndex >= 5) levelIndex = 4;
    game->levelIndex = levelIndex;
    game->moves = LEVELS[levelIndex].moves;
    game->hammerUses = 2;
    game->shuffleUses = 2;
    game->selectedRow = -1;
    game->selectedCol = -1;
    game->hasSelection = false;
    game->hammerMode = false;
    game->hasHint = false;
    game->levelCompleteBonusAwarded = false;
    memset(game->collected, 0, sizeof(game->collected));
    game->blockersRemoved = 0;
    game->state = STATE_PLAYING;
    snprintf(game->status, sizeof(game->status), "Level %d started", levelIndex + 1);
    GenerateBoard(game);
}

static void ShuffleBoard(Game *game) {
    if (game->shuffleUses <= 0) {
        snprintf(game->status, sizeof(game->status), "No Shuffle uses remaining");
        return;
    }

    Tile flat[BOARD_SIZE * BOARD_SIZE];
    int count = 0;
    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            if (game->board[row][col].type != TILE_BLOCKER) {
                flat[count++] = game->board[row][col];
            }
        }
    }

    for (int i = count - 1; i > 0; i--) {
        int j = rand() % (i + 1);
        Tile temp = flat[i];
        flat[i] = flat[j];
        flat[j] = temp;
    }

    count = 0;
    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            if (game->board[row][col].type != TILE_BLOCKER) {
                game->board[row][col] = flat[count++];
            }
        }
    }

    bool marked[BOARD_SIZE][BOARD_SIZE];
    if (FindMatches(game, marked) > 0 || !HasAvailableMove(game)) {
        GenerateBoard(game);
    }

    game->shuffleUses--;
    snprintf(game->status, sizeof(game->status), "Board shuffled");
}

static void FindHint(Game *game) {
    game->hasHint = false;
    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            if (game->board[row][col].type == TILE_BLOCKER) continue;
            const int dr[2] = {1, 0};
            const int dc[2] = {0, 1};
            for (int d = 0; d < 2; d++) {
                int nr = row + dr[d];
                int nc = col + dc[d];
                if (!InsideBoard(nr, nc)) continue;
                if (game->board[nr][nc].type == TILE_BLOCKER) continue;

                Tile temp = game->board[row][col];
                game->board[row][col] = game->board[nr][nc];
                game->board[nr][nc] = temp;
                bool marked[BOARD_SIZE][BOARD_SIZE];
                bool valid = FindMatches(game, marked) > 0;
                temp = game->board[row][col];
                game->board[row][col] = game->board[nr][nc];
                game->board[nr][nc] = temp;

                if (valid) {
                    game->hintRow = row;
                    game->hintCol = col;
                    game->hintRow2 = nr;
                    game->hintCol2 = nc;
                    game->hasHint = true;
                    snprintf(game->status, sizeof(game->status), "Hint highlighted");
                    return;
                }
            }
        }
    }

    snprintf(game->status, sizeof(game->status), "No move found. Use Shuffle");
}

static void CompleteOrContinue(Game *game) {
    if (!ObjectiveComplete(game)) return;

    if (!game->levelCompleteBonusAwarded) {
        int bonus = game->moves * LEVEL_BONUS_PER_MOVE;
        game->score += bonus;
        game->levelCompleteBonusAwarded = true;
        snprintf(game->status, sizeof(game->status), "Level complete! Bonus: %d", bonus);
    }
    SaveHighScore(game);
    game->state = STATE_LEVEL_COMPLETE;
}

static Rectangle BoardRect(void) {
    return (Rectangle){BOARD_X, BOARD_Y, BOARD_SIZE * TILE_SIZE, BOARD_SIZE * TILE_SIZE};
}

static bool PointInRect(Vector2 point, Rectangle rect) {
    return point.x >= rect.x && point.x <= rect.x + rect.width && point.y >= rect.y && point.y <= rect.y + rect.height;
}

static void AttemptSwap(Game *game, int row1, int col1, int row2, int col2) {
    if (!InsideBoard(row1, col1) || !InsideBoard(row2, col2)) return;
    if (!IsAdjacent(row1, col1, row2, col2)) {
        snprintf(game->status, sizeof(game->status), "Tiles must be adjacent");
        return;
    }
    if (game->board[row1][col1].type == TILE_BLOCKER || game->board[row2][col2].type == TILE_BLOCKER) {
        snprintf(game->status, sizeof(game->status), "Blockers cannot be swapped");
        return;
    }

    Tile temp = game->board[row1][col1];
    game->board[row1][col1] = game->board[row2][col2];
    game->board[row2][col2] = temp;

    bool marked[BOARD_SIZE][BOARD_SIZE];
    if (FindMatches(game, marked) == 0) {
        temp = game->board[row1][col1];
        game->board[row1][col1] = game->board[row2][col2];
        game->board[row2][col2] = temp;
        snprintf(game->status, sizeof(game->status), "Invalid swap - reversed");
        return;
    }

    game->moves--;
    ProcessCascades(game);
    CompleteOrContinue(game);

    if (game->moves <= 0 && game->state == STATE_PLAYING) {
        SaveHighScore(game);
        game->state = STATE_GAME_OVER;
    }
}

static void HandleBoardMouse(Game *game) {
    if (!IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) return;

    Vector2 mouse = GetMousePosition();
    Rectangle boardRect = BoardRect();
    if (!PointInRect(mouse, boardRect)) return;

    int col = (int)((mouse.x - BOARD_X) / TILE_SIZE);
    int row = (int)((mouse.y - BOARD_Y) / TILE_SIZE);
    if (!InsideBoard(row, col)) return;

    if (game->hammerMode) {
        if (game->hammerUses <= 0) {
            snprintf(game->status, sizeof(game->status), "No Hammer uses remaining");
            game->hammerMode = false;
            return;
        }
        if (game->board[row][col].type == TILE_BLOCKER) {
            snprintf(game->status, sizeof(game->status), "Hammer cannot remove a blocker");
            game->hammerMode = false;
            return;
        }

        game->board[row][col].type = EMPTY;
        game->board[row][col].special = SPECIAL_NONE;
        game->hammerUses--;
        ApplyGravity(game);
        RefillBoard(game);
        ProcessCascades(game);
        CompleteOrContinue(game);
        game->hammerMode = false;
        snprintf(game->status, sizeof(game->status), "Hammer used");
        return;
    }

    if (game->board[row][col].type == TILE_BLOCKER) {
        snprintf(game->status, sizeof(game->status), "Blockers cannot be selected");
        return;
    }

    if (!game->hasSelection) {
        game->selectedRow = row;
        game->selectedCol = col;
        game->hasSelection = true;
        game->hasHint = false;
    } else {
        if (row == game->selectedRow && col == game->selectedCol) {
            game->hasSelection = false;
            return;
        }
        if (!IsAdjacent(game->selectedRow, game->selectedCol, row, col)) {
            game->selectedRow = row;
            game->selectedCol = col;
            snprintf(game->status, sizeof(game->status), "Select an adjacent tile");
            return;
        }

        AttemptSwap(game, game->selectedRow, game->selectedCol, row, col);
        game->hasSelection = false;
    }
}

static bool Button(Rectangle rect, const char *text) {
    Vector2 mouse = GetMousePosition();
    bool hovered = PointInRect(mouse, rect);
    DrawRectangleRounded(rect, 0.12f, 8, hovered ? (Color){80, 125, 170, 255} : (Color){45, 55, 75, 255});
    DrawRectangleRoundedLines(rect, 0.12f, 8, hovered ? RAYWHITE : (Color){120, 130, 150, 255});
    int fontSize = 24;
    int textWidth = MeasureText(text, fontSize);
    DrawText(text, (int)(rect.x + (rect.width - textWidth) / 2), (int)(rect.y + (rect.height - fontSize) / 2), fontSize, RAYWHITE);
    return hovered && IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
}

static void DrawBoard(Game *game) {
    DrawRectangle(BOARD_X - 12, BOARD_Y - 12, BOARD_SIZE * TILE_SIZE + 24, BOARD_SIZE * TILE_SIZE + 24, (Color){25, 32, 45, 255});

    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            Rectangle rect = {(float)(BOARD_X + col * TILE_SIZE), (float)(BOARD_Y + row * TILE_SIZE), (float)TILE_SIZE - 4, (float)TILE_SIZE - 4};
            Tile tile = game->board[row][col];

            if (tile.type == EMPTY) {
                DrawRectangleRounded(rect, 0.12f, 6, (Color){35, 40, 50, 255});
                continue;
            }

            if (tile.type == TILE_BLOCKER) {
                DrawRectangleRounded(rect, 0.14f, 8, (Color){75, 78, 82, 255});
                DrawRectangleLinesEx(rect, 3, (Color){155, 155, 145, 255});
                DrawRectangle((int)rect.x + 20, (int)rect.y + 20, 18, 18, (Color){35, 38, 42, 255});
            } else {
                Color color = TileColor(tile.type);
                DrawRectangleRounded(rect, 0.18f, 8, color);
                DrawRectangleRoundedLines(rect, 0.18f, 8, Fade(RAYWHITE, 0.35f));

                if (tile.special == SPECIAL_ROW) {
                    DrawRectangle((int)rect.x + 8, (int)rect.y + 26, 43, 7, RAYWHITE);
                } else if (tile.special == SPECIAL_COLUMN) {
                    DrawRectangle((int)rect.x + 26, (int)rect.y + 8, 7, 43, RAYWHITE);
                } else if (tile.special == SPECIAL_COLOR) {
                    DrawCircle((int)(rect.x + rect.width / 2), (int)(rect.y + rect.height / 2), 14, RAYWHITE);
                    DrawCircle((int)(rect.x + rect.width / 2), (int)(rect.y + rect.height / 2), 8, Fade(color, 0.5f));
                }
            }

            if (game->hasSelection && game->selectedRow == row && game->selectedCol == col) {
                DrawRectangleLinesEx(rect, 4, RAYWHITE);
            }
        }
    }

    if (game->hasHint) {
        DrawRectangleLinesEx((Rectangle){BOARD_X + game->hintCol * TILE_SIZE, BOARD_Y + game->hintRow * TILE_SIZE, TILE_SIZE - 4, TILE_SIZE - 4}, 4, GOLD);
        DrawRectangleLinesEx((Rectangle){BOARD_X + game->hintCol2 * TILE_SIZE, BOARD_Y + game->hintRow2 * TILE_SIZE, TILE_SIZE - 4, TILE_SIZE - 4}, 4, GOLD);
    }
}

static void DrawObjective(Game *game) {
    const Level *level = &LEVELS[game->levelIndex];
    DrawText("OBJECTIVE", 38, 280, 22, RAYWHITE);

    if (level->objective == OBJECTIVE_SCORE) {
        DrawText(TextFormat("Reach %d points", level->targetScore), 38, 315, 20, RAYWHITE);
            DrawText(TextFormat("Progress: %d / %d", game->score, level->targetScore), 38, 350, 18, LIGHTGRAY);
    } else if (level->objective == OBJECTIVE_COLLECT) {
        DrawText(TextFormat("Collect %d %s", level->collectAmount, TileName(level->collectType1)), 38, 315, 18, RAYWHITE);
        DrawText(TextFormat("and %d %s", level->collectAmount, TileName(level->collectType2)), 38, 342, 18, RAYWHITE);
        DrawText(TextFormat("Red: %d  Green: %d", game->collected[level->collectType1], game->collected[level->collectType2]), 38, 375, 16, LIGHTGRAY);
    } else {
        DrawText(TextFormat("Reach %d points", level->targetScore), 38, 315, 18, RAYWHITE);
        DrawText(TextFormat("Remove blockers: %d / %d", game->blockersRemoved, level->blockerCount), 38, 350, 18, LIGHTGRAY);
    }

    if (Button((Rectangle){38, 420, 210, 48}, TextFormat("HAMMER x%d", game->hammerUses))) game->hammerMode = true;
    if (Button((Rectangle){38, 478, 210, 48}, TextFormat("SHUFFLE x%d", game->shuffleUses))) ShuffleBoard(game);
    if (Button((Rectangle){38, 536, 210, 48}, "HINT")) FindHint(game);
}

static void DrawHUD(Game *game) {
    DrawRectangle(0, 0, SCREEN_WIDTH, 96, (Color){24, 31, 43, 255});
    DrawText(TextFormat("LEVEL %d", game->levelIndex + 1), 38, 24, 28, RAYWHITE);
    DrawText(TextFormat("SCORE %d", game->score), 300, 24, 28, RAYWHITE);
    DrawText(TextFormat("BEST %d", game->bestScore), 565, 24, 28, RAYWHITE);
    DrawText(TextFormat("MOVES %d", game->moves), 790, 24, 28, RAYWHITE);
    DrawText(game->status, 38, 78, 16, (Color){190, 205, 220, 255});

    DrawObjective(game);

    if (Button((Rectangle){1040, 24, 190, 48}, "PAUSE")) game->state = STATE_PAUSED;
}

static void DrawMenu(Game *game) {
    DrawRectangleGradientV(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, (Color){24, 34, 48, 255}, (Color){12, 18, 28, 255});
    DrawText("TILE QUEST", 430, 110, 64, RAYWHITE);
    DrawText("Match. Clear. Complete.", 485, 190, 24, (Color){170, 190, 210, 255});

    if (Button((Rectangle){490, 280, 300, 58}, "START GAME")) {
        game->score = 0;
        game->unlockedLevel = 0;
        LoadLevel(game, 0);
    }
    if (Button((Rectangle){490, 350, 300, 58}, "INSTRUCTIONS")) game->state = STATE_INSTRUCTIONS;
    if (Button((Rectangle){490, 420, 300, 58}, "HIGH SCORES")) game->state = STATE_HIGH_SCORES;
    if (Button((Rectangle){490, 490, 300, 58}, "EXIT")) game->state = STATE_MENU;

    /* The Exit button closes the window on the next frame. */
}

static void DrawInstructions(void) {
    DrawRectangleGradientV(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, (Color){24, 34, 48, 255}, (Color){12, 18, 28, 255});
    DrawText("HOW TO PLAY", 470, 40, 44, RAYWHITE);

    const char *lines[] = {
        "1. Click one tile, then an adjacent tile to swap.",
        "2. Make horizontal or vertical runs of three or more.",
        "3. Invalid swaps return to the board and cost no move.",
        "4. Cascades add extra 50-point bonuses.",
        "5. Matching 4 tiles creates a line-clearing tile.",
        "6. Matching 5 tiles creates a color-clearing tile.",
        "7. Blockers stay fixed and must be removed beside matches.",
        "8. Hammer removes one tile; Shuffle rearranges the board.",
        "9. Complete the objective before your moves reach zero."
    };

    for (int i = 0; i < 9; i++) DrawText(lines[i], 210, 125 + i * 48, 22, RAYWHITE);
    if (Button((Rectangle){490, 590, 300, 58}, "BACK")) {}
}

static void DrawHighScores(Game *game) {
    DrawRectangleGradientV(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, (Color){24, 34, 48, 255}, (Color){12, 18, 28, 255});
    DrawText("HIGH SCORES", 460, 110, 48, RAYWHITE);
    DrawText(TextFormat("Best score: %d", game->bestScore), 470, 230, 32, (Color){245, 205, 95, 255});
    if (Button((Rectangle){490, 500, 300, 58}, "BACK")) {}
}

static void DrawPause(Game *game) {
    DrawRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, Fade(BLACK, 0.72f));
    DrawRectangleRounded((Rectangle){420, 150, 440, 420}, 0.08f, 10, (Color){38, 48, 64, 255});
    DrawText("PAUSED", 540, 190, 44, RAYWHITE);

    if (Button((Rectangle){490, 280, 300, 58}, "RESUME")) game->state = STATE_PLAYING;
    if (Button((Rectangle){490, 350, 300, 58}, "RESTART LEVEL")) LoadLevel(game, game->levelIndex);
    if (Button((Rectangle){490, 420, 300, 58}, "MAIN MENU")) game->state = STATE_MENU;
    if (Button((Rectangle){490, 490, 300, 58}, "EXIT")) game->state = STATE_MENU;
}

static void DrawLevelComplete(Game *game) {
    DrawRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, Fade(BLACK, 0.78f));
    DrawRectangleRounded((Rectangle){360, 150, 560, 430}, 0.08f, 10, (Color){38, 48, 64, 255});
    DrawText("LEVEL COMPLETE", 450, 190, 44, (Color){245, 205, 95, 255});
    DrawText(TextFormat("Score: %d", game->score), 510, 280, 28, RAYWHITE);
    DrawText(TextFormat("Moves remaining: %d", game->moves), 510, 320, 24, RAYWHITE);

    if (game->levelIndex < 4) {
        if (Button((Rectangle){490, 400, 300, 58}, "NEXT LEVEL")) {
            game->unlockedLevel = game->levelIndex + 1;
            game->score += 0;
            LoadLevel(game, game->levelIndex + 1);
        }
    } else {
        DrawText("ALL LEVELS COMPLETE!", 480, 410, 28, (Color){135, 220, 155, 255});
    }

    if (Button((Rectangle){490, 480, 300, 58}, "MAIN MENU")) game->state = STATE_MENU;
}

static void DrawGameOver(Game *game) {
    DrawRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, Fade(BLACK, 0.78f));
    DrawRectangleRounded((Rectangle){360, 150, 560, 430}, 0.08f, 10, (Color){38, 48, 64, 255});
    DrawText("GAME OVER", 500, 190, 44, RAYWHITE);
    DrawText(TextFormat("Final score: %d", game->score), 510, 280, 28, RAYWHITE);
    DrawText(TextFormat("Best score: %d", game->bestScore), 510, 320, 28, (Color){245, 205, 95, 255});

    if (Button((Rectangle){490, 390, 300, 58}, "RETRY")) {
        game->score = 0;
        LoadLevel(game, game->levelIndex);
    }
    if (Button((Rectangle){490, 460, 300, 58}, "MAIN MENU")) game->state = STATE_MENU;
}

static void HandleKeyboard(Game *game) {
    if (IsKeyPressed(KEY_P) && game->state == STATE_PLAYING) game->state = STATE_PAUSED;
    else if (IsKeyPressed(KEY_P) && game->state == STATE_PAUSED) game->state = STATE_PLAYING;

    if (IsKeyPressed(KEY_R) && game->state == STATE_PLAYING) LoadLevel(game, game->levelIndex);
    if (IsKeyPressed(KEY_H) && game->state == STATE_PLAYING) FindHint(game);

    if (game->state == STATE_INSTRUCTIONS && IsKeyPressed(KEY_ESCAPE)) game->state = STATE_MENU;
    if (game->state == STATE_HIGH_SCORES && IsKeyPressed(KEY_ESCAPE)) game->state = STATE_MENU;
}

int main(void) {
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Tile Quest - Programming Fundamentals");
    SetTargetFPS(60);
    srand((unsigned int)time(NULL));

    Game game;
    memset(&game, 0, sizeof(game));
    game.state = STATE_MENU;
    game.levelIndex = 0;
    game.unlockedLevel = 0;
    game.selectedRow = -1;
    game.selectedCol = -1;
    strcpy(game.status, "Choose Start Game");
    LoadHighScore(&game);

    while (!WindowShouldClose()) {
        HandleKeyboard(&game);

        if (game.state == STATE_MENU) {
            if (IsKeyPressed(KEY_ESCAPE)) break;
        } else if (game.state == STATE_PLAYING) {
            HandleBoardMouse(&game);
        }

        BeginDrawing();
        ClearBackground((Color){18, 24, 34, 255});

        if (game.state == STATE_MENU) {
            DrawMenu(&game);
            /* Exit button: close only after it is pressed. */
            if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
                Rectangle exitRect = {490, 490, 300, 58};
                if (PointInRect(GetMousePosition(), exitRect)) break;
            }
        } else if (game.state == STATE_INSTRUCTIONS) {
            DrawInstructions();
            if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && PointInRect(GetMousePosition(), (Rectangle){490, 590, 300, 58})) game.state = STATE_MENU;
        } else if (game.state == STATE_HIGH_SCORES) {
            DrawHighScores(&game);
            if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && PointInRect(GetMousePosition(), (Rectangle){490, 500, 300, 58})) game.state = STATE_MENU;
        } else if (game.state == STATE_PLAYING) {
            DrawHUD(&game);
            DrawBoard(&game);
        } else if (game.state == STATE_PAUSED) {
            DrawHUD(&game);
            DrawBoard(&game);
            DrawPause(&game);
        } else if (game.state == STATE_LEVEL_COMPLETE) {
            DrawBoard(&game);
            DrawLevelComplete(&game);
        } else if (game.state == STATE_GAME_OVER) {
            DrawBoard(&game);
            DrawGameOver(&game);
        }

        EndDrawing();
    }

    SaveHighScore(&game);
    CloseWindow();
    return 0;
}
