#pragma once

#include <stdbool.h>

#include "buf.h"
#include "cursor.h"

#include "types/mode.h"
#include "types/rect.h"

typedef struct BkCv BkCv;
struct BkCv {
    Buf *buf; // key
    Cursor *curs; // val
};

DEF_LIST(LBkCv, BkCv, lbkcv)

typedef struct Tile Tile;
struct Tile {
    Buf *buf;
    LBkCv *lbkcv;
    Cursor *curs;
    Rect *rect;
};

Tile *initTile(Rect rect, Buf *buf);
void freeTile(Tile *tile);

void saveCursToBkCv(Tile *t);
Cursor getCursFromBkCv(Tile *t);
void rmBkCv(Tile *t, Buf *buf);

void roundCursInBounds(Tile *t);
void updateCurs(Tile *t);

void typeChar(Tile *t, char ch);
int typeEnter(Tile *t);

void clearLn(Tile *t);
void rmLn(Tile *t);
void rmLnBeforeCurs(Tile *t);
void rmLnAfterCurs(Tile *t);
void rmLnBelow(Tile *t);
void rmLnAbove(Tile *t);

void typeBksp(Tile *t);
void rmLnNL(Tile *t);

void typeTab(Tile *t);

void mvLeft(Tile *t);
void mvDown(Tile *t);
void mvUp(Tile *t);
void mvRight(Tile *t);

void jmpDown(Tile *t, int x);
void jmpUp(Tile *t, int x);

void newLnBelow(Tile *t);
void newLnAbove(Tile *t);

void mvFastLeft(Tile *t);
void mvFullLeft(Tile *t);

void mvFastRight(Tile *t);
void mvFullRight(Tile *t);

void rmNextCh(Tile *t);

void unindentLnFront(Tile *t);
void indentLnFront(Tile *t);

void mvToFirstKeyLeft(Tile *t, char ch);
void mvToFirstKeyBelow(Tile *t, char ch);
void mvToFirstKeyAbove(Tile *t, char ch);
void mvToFirstKeyRight(Tile *t, char ch);

int isChHilit(Tile *t, int *ln, int *ch);
int isLnHilit(Tile *t, int *ln);

bool gotoPrevStr(Tile *t, char *str);
bool gotoNextStr(Tile *t, char *str);

char *strFromHL(Tile *t, Mode m);

