#pragma once

#include "types/mode.h"
#include "types/tab.h"
#include "utils/list.h"

typedef struct Cell Cell;
struct Cell {
    char str[5];
    int fg;
    int bg;
};

DEF_LIST(LCell, Cell, lc)
DEF_LIST(LLCell, LCell*, llc)

typedef struct Frame Frame;
struct Frame {
    LLCell *prev;
    LLCell *curr;
};

typedef struct Tiler Tiler;

Frame *initFrame();
void freeFrame(Frame *frame);

void reszFrame(Frame *frame, Tab tab);
void setFrameCell(Frame *frame, int row, int col, Cell cell);
void drawFrame(Frame *frame);
void clearPrevFrame(Frame *frame);

void drawAllTilesOnFrame(Frame *frame, Tiler *tiler, Mode mode, char *cmd_str);

