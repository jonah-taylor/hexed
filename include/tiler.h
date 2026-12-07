#pragma once

#include "tile.h"
#include "types/dir.h"

typedef struct Tiler Tiler;
struct Tiler {
    Tile **tiles;
    int ts_len, ts_cap;
    int sel_idx;
};

Tiler *initTiler(Buf *buf);
void freeTiler(Tiler *tiler);

Tile *getSel(Tiler *tiler);
void roundAllCursInBounds(Tiler *tiler);

void newTile(Tiler *tiler, Dir dir, Buf *buf);

void selTileInCursDir(Tiler *tiler, Dir dir);
void swapCursDir(Tiler *tiler, Dir);

void rmSel(Tiler *tiler);
void reszSel(Tiler *tiler, Dir dir, int is_growing);
void rotTilesCW(Tiler *tiler);

void gotoPrevStrInBufs(Tiler *t, char *str);
void gotoNextStrInBufs(Tiler *t, char *str);
