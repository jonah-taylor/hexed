#pragma once

typedef struct Cursor Cursor;
struct Cursor {
    int ln;
    int ch;
    int ideal_ch;

    int x;
    int y;

    int vln;
    int vch;
};

void swapCursToBot(Cursor *curs);
void swapCursToTop(Cursor *curs);
